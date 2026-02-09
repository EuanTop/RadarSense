#include "lidar_server.h"
#include <iostream>
#include <fstream>
#include <chrono>
#include <random>
#include <cmath>
#include <sstream>
#include <iomanip>
#include <nlohmann/json.hpp>

LidarServer::LidarServer(const ServerConfig& config)
    : config_(config)
    , lidar_reader_(nullptr)
    , udp_receiver_(nullptr)
    , running_(false)
    , simulating_(false)
    , frame_count_(0)
    , sent_count_(0)
    , last_send_time_(0.0)
    , data_collection_enabled_(false)
    , collected_packets_(0)
    , connection_status_(ConnectionStatus::DISCONNECTED)
{
}

LidarServer::~LidarServer() {
    stop();
}

bool LidarServer::initialize() {
    std::cout << "Initializing Unitree LiDAR..." << std::endl;
    std::cout << "  Connection mode: " << (config_.connection_mode == ConnectionMode::AUTO ? "AUTO" :
                                           config_.connection_mode == ConnectionMode::UDP ? "UDP" : "SERIAL") << std::endl;

    // AUTO 或 UDP 模式：使用自定义UDP接收器
    if (config_.connection_mode == ConnectionMode::AUTO ||
        config_.connection_mode == ConnectionMode::UDP) {
        connection_status_ = ConnectionStatus::CONNECTING_UDP;
        broadcastConnectionStatus();
        std::cout << "[LiDAR] Trying UDP connection (custom receiver)..." << std::endl;
        std::cout << "  Binding to: " << config_.local_ip << ":" << config_.local_port << std::endl;
        std::cout << "  Expecting data from: " << config_.lidar_ip << ":" << config_.lidar_port << std::endl;

        // 创建自定义UDP接收器
        udp_receiver_ = std::make_unique<UDPReceiver>();

        if (udp_receiver_->initialize(config_.local_ip, config_.local_port)) {
            // 设置点云回调
            udp_receiver_->setPointCloudCallback([this](const PointCloudUnitree& cloud) {
                // 将点云放入队列
                {
                    std::lock_guard<std::mutex> lock(udp_queue_mutex_);
                    udp_cloud_queue_.push(cloud);
                }
                udp_queue_cv_.notify_one();
            });

            connection_status_ = ConnectionStatus::CONNECTED_UDP;
            broadcastConnectionStatus();
            std::cout << "[LiDAR] UDP receiver initialized successfully!" << std::endl;
            return true;
        }

        std::cout << "[LiDAR] UDP connection failed: " << udp_receiver_->getLastError() << std::endl;
        udp_receiver_.reset();

        if (config_.connection_mode == ConnectionMode::UDP) {
            connection_status_ = ConnectionStatus::FAILED;
            connection_error_ = "UDP connection failed";
            broadcastConnectionStatus();
            return false;
        }
    }

    // AUTO 或 SERIAL 模式：尝试串口（使用SDK）
    if (config_.connection_mode == ConnectionMode::AUTO ||
        config_.connection_mode == ConnectionMode::SERIAL) {
        connection_status_ = ConnectionStatus::CONNECTING_SERIAL;
        broadcastConnectionStatus();
        std::cout << "[LiDAR] Trying Serial connection: " << config_.serial_port
                  << " @ " << config_.baudrate << " baud" << std::endl;

        lidar_reader_ = createUnitreeLidarReaderWindows();

        if (lidar_reader_->initializeSerial(config_.serial_port, config_.baudrate) == 0) {
            connection_status_ = ConnectionStatus::CONNECTED_SERIAL;
            broadcastConnectionStatus();
            std::cout << "[LiDAR] Serial connection successful!" << std::endl;
            return true;
        }

        connection_status_ = ConnectionStatus::FAILED;
        connection_error_ = "All connection methods failed";
        broadcastConnectionStatus();
        std::cerr << "[LiDAR] All connection methods failed" << std::endl;
        return false;
    }

    return false;
}

void LidarServer::start() {
    if (running_) return;

    // 启动数据采集（记录前1000个packet用于分析）
    data_collection_enabled_ = true;
    collected_packets_ = 0;

    // packet统计CSV
    data_log_file_.open("f:/unilidar_art/backend/build/bin/lidar_data_ringNum18.csv");
    data_log_file_ << "packet_id,timestamp,point_count,ring_num,min_angle,max_angle,angle_span,min_x,max_x,min_y,max_y,min_z,max_z,ring_distribution\n";

    // 具体点数据CSV（记录前500个packet的所有点）
    std::ofstream points_file("f:/unilidar_art/backend/build/bin/lidar_points_ringNum18.csv");
    points_file << "packet_id,point_index,x,y,z,intensity,ring,time,angle_deg,distance\n";
    points_file.close();

    running_ = true;

    // 根据连接模式启动不同的线程
    if (connection_status_ == ConnectionStatus::CONNECTED_UDP && udp_receiver_) {
        // UDP模式：启动UDP接收器和处理线程
        udp_receiver_->start();
        lidar_thread_ = std::thread(&LidarServer::lidarThreadUDP, this);
        std::cout << "LiDAR server started (UDP mode)" << std::endl;
    } else {
        // 串口模式：使用原有的线程
        lidar_thread_ = std::thread(&LidarServer::lidarThread, this);
        std::cout << "LiDAR server started (Serial mode)" << std::endl;
    }

    std::cout << "  Target FPS: " << config_.target_fps << std::endl;
    std::cout << "  Sample rate: " << (config_.sample_rate * 100) << "%" << std::endl;
    std::cout << "  Data collection: ENABLED (saving first 500 packets with ALL points)" << std::endl;
}

void LidarServer::stop() {
    if (!running_) return;

    running_ = false;

    // 通知UDP队列线程退出
    udp_queue_cv_.notify_all();

    if (lidar_thread_.joinable()) {
        lidar_thread_.join();
    }

    // 停止UDP接收器
    if (udp_receiver_) {
        udp_receiver_->stop();
        udp_receiver_.reset();
    }

    // 关闭串口连接
    if (lidar_reader_) {
        if (connection_status_ == ConnectionStatus::CONNECTED_SERIAL) {
            lidar_reader_->closeSerial();
        }
        delete lidar_reader_;
        lidar_reader_ = nullptr;
    }

    if (data_log_file_.is_open()) {
        data_log_file_.close();
        std::cout << "  Data collection: " << collected_packets_ << " packets saved to lidar_data_analysis.csv" << std::endl;
    }

    std::cout << "LiDAR server stopped" << std::endl;
    std::cout << "  Total frames received: " << frame_count_ << std::endl;
    std::cout << "  Total frames sent: " << sent_count_ << std::endl;
}

void LidarServer::setPointCloudCallback(std::function<void(const PointCloudUnitree&, const std::unordered_set<size_t>&, const std::vector<vec3>&, float, int, float, float, const std::vector<vec3>&, const std::vector<vec3>&)> callback) {
    cloud_callback_ = callback;
}

void LidarServer::setIntrusionCallback(std::function<void(const std::vector<IntrusionEvent>&)> callback) {
    intrusion_callback_ = callback;
}

void LidarServer::lidarThread() {
    PointCloudUnitree cloud;
    const double frame_interval = 1.0 / config_.target_fps;
    
    while (running_) {
        int result = lidar_reader_->runParse();
        
        if (result == LIDAR_POINT_DATA_PACKET_TYPE) {
            if (lidar_reader_->getPointCloud(cloud)) {
                frame_count_++;
                
                // 数据采集：记录前1000个packet用于分析
                if (data_collection_enabled_ && collected_packets_ < 1000) {
                    analyzeAndLogPacket(cloud);
                    collected_packets_++;

                    // if (collected_packets_ % 200 == 0) {
                    //     std::cout << "✓ Collected " << collected_packets_ << " packets (ringNum=" << cloud.ringNum << ")..." << std::endl;
                    // }

                    if (collected_packets_ >= 1000) {
                        data_collection_enabled_ = false;
                        data_log_file_.close();
                        std::cout << "\n=== Data collection complete! ===" << std::endl;
                        std::cout << "Saved: lidar_data_ringNum18.csv (1000 packets)" << std::endl;
                        std::cout << "Saved: lidar_points_ringNum18.csv (first 500 packets - ALL points)\n" << std::endl;
                    }
                }

                // 入侵检测（先检测，再广播点云）
                std::unordered_set<size_t> intrusion_indices;
                std::vector<vec3> projection_points;
                if (intrusion_detector_.getRegionCount() > 0) {
                    // 转换点云为vec3数组
                    std::vector<vec3> points;
                    points.reserve(cloud.points.size());
                    for (const auto& p : cloud.points) {
                        points.emplace_back(p.x, p.y, p.z);
                    }

                    // 检测入侵
                    auto result = intrusion_detector_.checkIntrusion(points, cloud.stamp);
                    intrusion_indices = result.intrusion_indices;
                    projection_points = result.projection_points;
                    float motion_intensity = result.motion_intensity;

                    // 如果有入侵事件，触发回调
                    if (!result.events.empty() && intrusion_callback_) {
                        intrusion_callback_(result.events);
                    }

                    // 发送点云（带入侵标记、投影点和运动强度）
                    if (cloud_callback_) {
                        cloud_callback_(cloud, intrusion_indices, projection_points, motion_intensity, result.cluster_count, result.avg_motion_intensity, result.max_motion_intensity, result.cluster_bbox_mins, result.cluster_bbox_maxs);
                        sent_count_++;
                    }
                } else {
                    // 没有检测区域时，发送点云（运动强度为0）
                    if (cloud_callback_) {
                        cloud_callback_(cloud, intrusion_indices, projection_points, 0.0f, 0, 0.0f, 0.0f, {}, {});
                        sent_count_++;
                    }
                }
            }
        }
        
        // 短暂休眠避免CPU占用过高
        std::this_thread::sleep_for(std::chrono::microseconds(100));
    }
}

PointCloudUnitree LidarServer::downsampleCloud(const PointCloudUnitree& cloud) {
    if (config_.sample_rate >= 0.99f) {
        return cloud;  // 不需要降采样
    }
    
    PointCloudUnitree sampled;
    sampled.stamp = cloud.stamp;
    sampled.id = cloud.id;
    sampled.ringNum = cloud.ringNum;
    
    // 随机采样
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_real_distribution<> dis(0.0, 1.0);
    
    for (const auto& point : cloud.points) {
        if (dis(gen) < config_.sample_rate) {
            sampled.points.push_back(point);
        }
    }
    
    return sampled;
}

void LidarServer::analyzeAndLogPacket(const PointCloudUnitree& cloud) {
    if (cloud.points.empty()) return;
    
    // 计算角度范围
    float min_angle = 360.0f, max_angle = 0.0f;
    float min_x = 1e6f, max_x = -1e6f;
    float min_y = 1e6f, max_y = -1e6f;
    float min_z = 1e6f, max_z = -1e6f;
    
    // 统计ring分布
    std::map<int, int> ring_count;
    
    for (const auto& pt : cloud.points) {
        float angle_rad = std::atan2(pt.y, pt.x);
        float angle_deg = angle_rad * 180.0f / 3.14159265f;
        if (angle_deg < 0) angle_deg += 360.0f;
        
        min_angle = std::min(min_angle, angle_deg);
        max_angle = std::max(max_angle, angle_deg);
        
        min_x = std::min(min_x, pt.x);
        max_x = std::max(max_x, pt.x);
        min_y = std::min(min_y, pt.y);
        max_y = std::max(max_y, pt.y);
        min_z = std::min(min_z, pt.z);
        max_z = std::max(max_z, pt.z);
        
        ring_count[pt.ring]++;
    }
    
    float angle_span = max_angle - min_angle;
    // 处理跨越0度的情况
    if (angle_span > 180.0f) {
        angle_span = 360.0f - angle_span;
    }
    
    // 写入packet统计CSV
    data_log_file_ << cloud.id << ","
                   << std::fixed << std::setprecision(6) << cloud.stamp << ","
                   << cloud.points.size() << ","
                   << cloud.ringNum << ","
                   << std::setprecision(2) << min_angle << ","
                   << max_angle << ","
                   << angle_span << ","
                   << std::setprecision(3) << min_x << ","
                   << max_x << ","
                   << min_y << ","
                   << max_y << ","
                   << min_z << ","
                   << max_z << ",\"";
    
    // 添加ring分布信息
    bool first = true;
    for (const auto& [ring, count] : ring_count) {
        if (!first) data_log_file_ << ";";
        data_log_file_ << "r" << ring << ":" << count;
        first = false;
    }
    data_log_file_ << "\"\n";
    
    // 记录前500个packet的所有点详细数据
    if (collected_packets_ < 500) {
        std::ofstream points_file("f:/unilidar_art/backend/build/bin/lidar_points_ringNum18.csv", std::ios::app);
        
        for (size_t i = 0; i < cloud.points.size(); i++) {
            const auto& pt = cloud.points[i];
            float angle_rad = std::atan2(pt.y, pt.x);
            float angle_deg = angle_rad * 180.0f / 3.14159265f;
            if (angle_deg < 0) angle_deg += 360.0f;
            
            float distance = std::sqrt(pt.x * pt.x + pt.y * pt.y + pt.z * pt.z);
            
            points_file << cloud.id << ","
                       << i << ","
                       << std::fixed << std::setprecision(4) << pt.x << ","
                       << pt.y << ","
                       << pt.z << ","
                       << (int)pt.intensity << ","
                       << (int)pt.ring << ","
                       << std::setprecision(8) << pt.time << ","
                       << std::setprecision(2) << angle_deg << ","
                       << std::setprecision(3) << distance << "\n";
        }
        
        points_file.close();
    }
    
    // 每1000个packet记录前3个点的详细信息
    if (collected_packets_ % 1000 == 0) {
        std::cout << "\n=== Packet " << cloud.id << " Point Details ===" << std::endl;
        int sample_count = std::min(5, (int)cloud.points.size());
        for (int i = 0; i < sample_count; i++) {
            const auto& pt = cloud.points[i];
            float angle_rad = std::atan2(pt.y, pt.x);
            float angle_deg = angle_rad * 180.0f / 3.14159265f;
            if (angle_deg < 0) angle_deg += 360.0f;
            
            std::cout << "  Point[" << i << "]: "
                      << "x=" << std::setprecision(3) << pt.x
                      << " y=" << pt.y
                      << " z=" << pt.z
                      << " intensity=" << (int)pt.intensity
                      << " ring=" << (int)pt.ring
                      << " time=" << std::setprecision(6) << pt.time
                      << " angle=" << std::setprecision(1) << angle_deg << "°"
                      << std::endl;
        }
        std::cout << "  Ring distribution: ";
        for (const auto& [ring, count] : ring_count) {
            std::cout << "ring" << ring << "=" << count << " ";
        }
        std::cout << std::endl;
        std::cout << "  Saved " << cloud.points.size() << " points to lidar_points_detail.csv" << std::endl;
    }
}

void LidarServer::performDataAnalysis() {
    std::cout << "=== LIDAR DATA ANALYSIS ===" << std::endl;
    std::cout << "Opening analysis file..." << std::endl;
    
    std::ifstream infile("f:/unilidar_art/backend/build/bin/lidar_data_analysis.csv");
    if (!infile.is_open()) {
        std::cerr << "Failed to open analysis file!" << std::endl;
        return;
    }
    
    // 跳过表头
    std::string header;
    std::getline(infile, header);
    
    struct PacketInfo {
        int id;
        double timestamp;
        int point_count;
        int ring_num;
        float min_angle, max_angle, angle_span;
    };
    
    std::vector<PacketInfo> packets;
    std::string line;
    
    while (std::getline(infile, line)) {
        std::stringstream ss(line);
        PacketInfo info;
        std::string temp;
        
        std::getline(ss, temp, ','); info.id = std::stoi(temp);
        std::getline(ss, temp, ','); info.timestamp = std::stod(temp);
        std::getline(ss, temp, ','); info.point_count = std::stoi(temp);
        std::getline(ss, temp, ','); info.ring_num = std::stoi(temp);
        std::getline(ss, temp, ','); info.min_angle = std::stof(temp);
        std::getline(ss, temp, ','); info.max_angle = std::stof(temp);
        std::getline(ss, temp, ','); info.angle_span = std::stof(temp);
        
        packets.push_back(info);
    }
    infile.close();
    
    if (packets.empty()) {
        std::cout << "No data to analyze!" << std::endl;
        return;
    }
    
    // 统计分析
    float avg_angle_span = 0;
    float avg_point_count = 0;
    std::map<int, int> ring_distribution;
    
    for (const auto& p : packets) {
        avg_angle_span += p.angle_span;
        avg_point_count += p.point_count;
        ring_distribution[p.ring_num]++;
    }
    
    avg_angle_span /= packets.size();
    avg_point_count /= packets.size();
    
    std::cout << "\n--- Basic Statistics ---" << std::endl;
    std::cout << "Total packets analyzed: " << packets.size() << std::endl;
    std::cout << "Average points per packet: " << avg_point_count << std::endl;
    std::cout << "Average angle span per packet: " << avg_angle_span << " degrees" << std::endl;
    std::cout << "Estimated packets per 360°: " << (360.0f / avg_angle_span) << std::endl;
    
    std::cout << "\n--- Ring Distribution ---" << std::endl;
    for (const auto& [ring, count] : ring_distribution) {
        std::cout << "Ring " << ring << ": " << count << " packets (" 
                  << (100.0f * count / packets.size()) << "%)" << std::endl;
    }
    
    // 分析时间序列（检查360度完整扫描周期）
    std::cout << "\n--- Temporal Analysis (first 100 packets) ---" << std::endl;
    std::map<int, std::vector<float>> angle_progression;
    
    for (int i = 0; i < std::min(100, (int)packets.size()); i++) {
        angle_progression[i / 10].push_back(packets[i].min_angle);
    }
    
    for (const auto& [group, angles] : angle_progression) {
        std::cout << "Packets " << (group * 10) << "-" << ((group + 1) * 10 - 1) << ": ";
        std::cout << "angles = [";
        for (size_t i = 0; i < std::min((size_t)5, angles.size()); i++) {
            std::cout << angles[i] << "° ";
        }
        std::cout << "...]" << std::endl;
    }
    
    std::cout << "\n=== Analysis complete! ===" << std::endl;
    std::cout << "Full data available in: lidar_data_analysis.csv" << std::endl;
}

// 历史数据模拟
void LidarServer::startSimulation(const std::string& csv_path) {
    if (simulating_) {
        std::cout << "Simulation already running" << std::endl;
        return;
    }

    simulating_ = true;
    simulation_thread_ = std::thread(&LidarServer::simulationThread, this, csv_path);
    std::cout << "Started simulation from: " << csv_path << std::endl;
}

void LidarServer::stopSimulation() {
    if (simulating_) {
        simulating_ = false;
        if (simulation_thread_.joinable()) {
            simulation_thread_.join();
        }
        std::cout << "Simulation stopped" << std::endl;
    }
}

void LidarServer::simulationThread(const std::string& csv_path) {
    std::ifstream file(csv_path);
    if (!file.is_open()) {
        std::cerr << "Failed to open simulation file: " << csv_path << std::endl;
        simulating_ = false;
        return;
    }

    std::string header;
    std::getline(file, header);

    std::cout << "Loading simulation data..." << std::endl;

    struct PointData {
        double timestamp;
        float x, y, z;
    };
    std::vector<PointData> all_points;

    std::string line;
    while (std::getline(file, line) && simulating_) {
        std::istringstream iss(line);
        PointData pt;
        char comma;
        if (iss >> pt.timestamp >> comma >> pt.x >> comma >> pt.y >> comma >> pt.z) {
            all_points.push_back(pt);
        }
    }
    file.close();

    if (all_points.empty()) {
        std::cerr << "No data loaded from simulation file" << std::endl;
        simulating_ = false;
        return;
    }

    std::cout << "Loaded " << all_points.size() << " points" << std::endl;

    std::map<int, std::vector<vec3>> frames;
    double start_ts = all_points[0].timestamp;

    for (const auto& pt : all_points) {
        int frame_id = static_cast<int>((pt.timestamp - start_ts) / 0.02);
        frames[frame_id].push_back(vec3(pt.x, pt.y, pt.z));
    }

    std::cout << "Grouped into " << frames.size() << " frames" << std::endl;
    std::cout << "Starting playback..." << std::endl;

    auto playback_start = std::chrono::steady_clock::now();

    for (const auto& [frame_id, points] : frames) {
        if (!simulating_) break;

        double target_time = frame_id * 0.02;
        auto target_tp = playback_start + std::chrono::milliseconds(static_cast<int>(target_time * 1000));
        std::this_thread::sleep_until(target_tp);

        double current_ts = start_ts + target_time;

        std::unordered_set<size_t> intrusion_indices;
        std::vector<vec3> projection_points;
        float motion_intensity = 0.0f;
        int cluster_count = 0;
        float avg_motion_intensity = 0.0f;
        float max_motion_intensity = 0.0f;
        std::vector<vec3> cluster_bbox_mins;
        std::vector<vec3> cluster_bbox_maxs;
        if (intrusion_detector_.getRegionCount() > 0) {
            auto result = intrusion_detector_.checkIntrusion(points, current_ts);
            intrusion_indices = result.intrusion_indices;
            projection_points = result.projection_points;
            motion_intensity = result.motion_intensity;
            cluster_count = result.cluster_count;
            avg_motion_intensity = result.avg_motion_intensity;
            max_motion_intensity = result.max_motion_intensity;
            cluster_bbox_mins = result.cluster_bbox_mins;
            cluster_bbox_maxs = result.cluster_bbox_maxs;

            if (!result.events.empty() && intrusion_callback_) {
                intrusion_callback_(result.events);
            }
        }

        PointCloudUnitree cloud;
        cloud.stamp = current_ts;
        cloud.id = frame_id;
        cloud.points.resize(points.size());

        for (size_t i = 0; i < points.size(); i++) {
            cloud.points[i].x = points[i].x;
            cloud.points[i].y = points[i].y;
            cloud.points[i].z = points[i].z;
            cloud.points[i].intensity = 100;
            cloud.points[i].ring = 0;
            cloud.points[i].time = 0;
        }

        if (cloud_callback_) {
            cloud_callback_(cloud, intrusion_indices, projection_points, motion_intensity, cluster_count, avg_motion_intensity, max_motion_intensity, cluster_bbox_mins, cluster_bbox_maxs);
        }

        frame_count_++;
        sent_count_++;

        if (frame_id % 100 == 0) {
            std::cout << "Simulated frame " << frame_id << " (" << points.size() << " points)" << std::endl;
        }
    }

    std::cout << "Simulation completed" << std::endl;
    simulating_ = false;
}

// LiDAR 连接状态管理方法
std::string LidarServer::getConnectionStatusString() const {
    switch (connection_status_) {
        case ConnectionStatus::DISCONNECTED: return "disconnected";
        case ConnectionStatus::CONNECTING_UDP: return "connecting_udp";
        case ConnectionStatus::CONNECTING_SERIAL: return "connecting_serial";
        case ConnectionStatus::CONNECTED_UDP: return "connected_udp";
        case ConnectionStatus::CONNECTED_SERIAL: return "connected_serial";
        case ConnectionStatus::FAILED: return "failed";
        default: return "unknown";
    }
}

bool LidarServer::reconnect(ConnectionMode mode) {
    std::cout << "[LiDAR] Reconnecting with mode: "
              << (mode == ConnectionMode::AUTO ? "AUTO" :
                  mode == ConnectionMode::UDP ? "UDP" : "SERIAL") << std::endl;

    // 停止当前连接
    stop();

    // 更新连接模式
    config_.connection_mode = mode;

    // 重新初始化
    bool success = initialize();

    // 如果成功，重新启动
    if (success) {
        start();
    }

    return success;
}

void LidarServer::broadcastConnectionStatus() {
    if (!connection_status_callback_) return;

    nlohmann::json msg;
    msg["type"] = "lidar_connection_status";
    msg["status"] = getConnectionStatusString();
    msg["mode"] = (connection_status_ == ConnectionStatus::CONNECTED_UDP) ? "udp" :
                  (connection_status_ == ConnectionStatus::CONNECTED_SERIAL) ? "serial" : "none";
    msg["error"] = connection_error_;

    connection_status_callback_(msg.dump());
}

// UDP模式的处理线程
void LidarServer::lidarThreadUDP() {
    std::cout << "[LiDAR] UDP processing thread started" << std::endl;

    while (running_) {
        PointCloudUnitree cloud;

        // 等待点云数据
        {
            std::unique_lock<std::mutex> lock(udp_queue_mutex_);
            udp_queue_cv_.wait_for(lock, std::chrono::milliseconds(100), [this] {
                return !udp_cloud_queue_.empty() || !running_;
            });

            if (!running_) break;

            if (udp_cloud_queue_.empty()) continue;

            cloud = std::move(udp_cloud_queue_.front());
            udp_cloud_queue_.pop();
        }

        // 处理点云
        processPointCloud(cloud);
    }

    std::cout << "[LiDAR] UDP processing thread stopped" << std::endl;
}

// 统一的点云处理方法
void LidarServer::processPointCloud(const PointCloudUnitree& cloud) {
    frame_count_++;

    // 数据采集：记录前1000个packet用于分析
    if (data_collection_enabled_ && collected_packets_ < 1000) {
        analyzeAndLogPacket(cloud);
        collected_packets_++;

        if (collected_packets_ >= 1000) {
            data_collection_enabled_ = false;
            data_log_file_.close();
            std::cout << "\n=== Data collection complete! ===" << std::endl;
            std::cout << "Saved: lidar_data_ringNum18.csv (1000 packets)" << std::endl;
            std::cout << "Saved: lidar_points_ringNum18.csv (first 500 packets - ALL points)\n" << std::endl;
        }
    }

    // 入侵检测（先检测，再广播点云）
    std::unordered_set<size_t> intrusion_indices;
    std::vector<vec3> projection_points;
    float motion_intensity = 0.0f;
    int cluster_count = 0;
    float avg_motion_intensity = 0.0f;
    float max_motion_intensity = 0.0f;
    std::vector<vec3> cluster_bbox_mins;
    std::vector<vec3> cluster_bbox_maxs;
    if (intrusion_detector_.getRegionCount() > 0) {
        // 转换点云为vec3数组
        std::vector<vec3> points;
        points.reserve(cloud.points.size());
        for (const auto& p : cloud.points) {
            points.emplace_back(p.x, p.y, p.z);
        }

        // 检测入侵
        auto result = intrusion_detector_.checkIntrusion(points, cloud.stamp);
        intrusion_indices = result.intrusion_indices;
        projection_points = result.projection_points;
        motion_intensity = result.motion_intensity;
        cluster_count = result.cluster_count;
        avg_motion_intensity = result.avg_motion_intensity;
        max_motion_intensity = result.max_motion_intensity;
        cluster_bbox_mins = result.cluster_bbox_mins;
        cluster_bbox_maxs = result.cluster_bbox_maxs;

        // 如果有入侵事件，触发回调
        if (!result.events.empty() && intrusion_callback_) {
            intrusion_callback_(result.events);
        }
    }

    // 发送点云（带入侵标记、投影点和运动强度）
    if (cloud_callback_) {
        cloud_callback_(cloud, intrusion_indices, projection_points, motion_intensity, cluster_count, avg_motion_intensity, max_motion_intensity, cluster_bbox_mins, cluster_bbox_maxs);
        sent_count_++;
    }
}
