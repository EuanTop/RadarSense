#include "websocket_handler.h"
#include "lidar_server.h"
#include <nlohmann/json.hpp>
#include <iostream>
#include <thread>
#include <fstream>
#include <limits>
#include <filesystem>

using json = nlohmann::json;
namespace fs = std::filesystem;

// 外部声明：归一化范围（定义在main.cpp）
struct NormalizationRange {
    float x_min, x_max;
    float y_min, y_max;
    float z_min, z_max;
};
extern NormalizationRange g_norm_range;

// 外部声明：配置路径函数（定义在main.cpp）
extern std::string getConfigPath(const std::string& filename);

// 外部声明：UTF-8文件操作函数（定义在main.cpp）
extern std::ifstream openIfstreamUtf8(const std::string& path);
extern std::ofstream openOfstreamUtf8(const std::string& path);

// WebSocketSession implementation
WebSocketSession::WebSocketSession(tcp::socket socket)
    : ws_(std::move(socket))
    , connected_(true)
{
}

void WebSocketSession::start() {
    doAccept();
}

void WebSocketSession::doAccept() {
    auto self(shared_from_this());
    
    // Set suggested timeout settings for the websocket
    ws_.set_option(websocket::stream_base::timeout::suggested(beast::role_type::server));
    
    // Set a decorator to change the Server of the handshake
    ws_.set_option(websocket::stream_base::decorator(
        [](websocket::response_type& res)
        {
            res.set(http::field::server, "Unitree-LiDAR-Server");
        }));
    
    // Accept the websocket handshake
    ws_.async_accept(
        [this, self](beast::error_code ec)
        {
            if (!ec) {
                std::cout << "WebSocket connection accepted!" << std::endl;
                doRead();
            } else {
                std::cout << "WebSocket accept error: " << ec.message() << std::endl;
                connected_ = false;
            }
        });
}

void WebSocketSession::doRead() {
    auto self(shared_from_this());
    
    // Read a message into our buffer
    ws_.async_read(
        buffer_,
        [this, self](beast::error_code ec, std::size_t bytes_transferred)
        {
            onRead(ec, bytes_transferred);
        });
}

void WebSocketSession::onRead(beast::error_code ec, std::size_t bytes_transferred) {
    boost::ignore_unused(bytes_transferred);
    
    if (ec == websocket::error::closed) {
        std::cout << "WebSocket closed by client" << std::endl;
        connected_ = false;
        return;
    }
    
    if (ec) {
        std::cout << "WebSocket read error: " << ec.message() << std::endl;
        connected_ = false;
        return;
    }
    
    // 处理客户端消息
    if (message_handler_) {
        std::string message = beast::buffers_to_string(buffer_.data());
        message_handler_(message);
    }
    
    buffer_.consume(buffer_.size());
    
    // Continue reading
    doRead();
}

void WebSocketSession::sendMessage(const std::string& message) {
    sendPointCloud(message);  // 复用相同的发送逻辑
}

void WebSocketSession::sendPointCloud(const std::string& json_data) {
    if (!connected_) return;

    auto t0 = std::chrono::high_resolution_clock::now();

    std::lock_guard<std::mutex> lock(write_mutex_);

    try {
        beast::error_code ec;
        ws_.text(true);
        ws_.write(net::buffer(json_data), ec);

        auto t1 = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0);

        static int log_count = 0;
        if (++log_count % 100 == 0) {
            fprintf(stdout, "[WebSocket] Send time: %.2fms | Size: %zu bytes\n",
                    duration.count() / 1000.0, json_data.size());
        }

        if (ec) {
            std::cout << "WebSocket write error: " << ec.message() << std::endl;
            connected_ = false;
        }
    } catch (std::exception& e) {
        std::cout << "WebSocket write exception: " << e.what() << std::endl;
        connected_ = false;
    }
}

void WebSocketSession::sendBinary(const std::vector<uint8_t>& binary_data) {
    if (!connected_) return;

    std::lock_guard<std::mutex> lock(write_mutex_);

    try {
        beast::error_code ec;
        ws_.binary(true);
        ws_.write(net::buffer(binary_data), ec);

        if (ec) {
            std::cout << "WebSocket write error: " << ec.message() << std::endl;
            connected_ = false;
        }
    } catch (std::exception& e) {
        std::cout << "WebSocket write exception: " << e.what() << std::endl;
        connected_ = false;
    }
}


// WebSocketServer implementation
WebSocketServer::WebSocketServer(int port)
    : acceptor_(io_context_, tcp::endpoint(tcp::v4(), port))
    , running_(false)
    , history_frame_count_(0)
    , history_max_frames_(50)  // 每50帧覆盖一次
{
    std::cout << "WebSocket server initialized on port " << port << std::endl;
    
    // 启动时清空历史文件
    std::ofstream file("history.json", std::ios::trunc);
    if (file.is_open()) {
        file << "{\"frames\":[]}" << std::endl;
        file.close();
    }
}

WebSocketServer::~WebSocketServer() {
    stop();
}

void WebSocketServer::start() {
    if (running_) return;
    
    running_ = true;
    doAccept();
    
    io_thread_ = std::thread([this]() {
        io_context_.run();
    });
    
    std::cout << "WebSocket server started" << std::endl;
}

void WebSocketServer::stop() {
    if (!running_) return;
    
    running_ = false;
    io_context_.stop();
    
    if (io_thread_.joinable()) {
        io_thread_.join();
    }
    
    std::lock_guard<std::mutex> lock(sessions_mutex_);
    sessions_.clear();
    
    std::cout << "WebSocket server stopped" << std::endl;
}

void WebSocketServer::doAccept() {
    acceptor_.async_accept(
        [this](beast::error_code ec, tcp::socket socket)
        {
            if (!ec) {
                std::cout << "New client connected from " 
                          << socket.remote_endpoint().address().to_string() << std::endl;
                
                auto session = std::make_shared<WebSocketSession>(std::move(socket));
                
                // 设置消息处理器
                session->setMessageHandler([this](const std::string& message) {
                    handleClientMessage(message);
                });
                
                {
                    std::lock_guard<std::mutex> lock(sessions_mutex_);
                    sessions_.insert(session);
                }
                
                session->start();
            } else {
                std::cerr << "Accept error: " << ec.message() << std::endl;
            }
            
            // Accept next connection
            if (running_) {
                doAccept();
            }
        });
}

void WebSocketServer::cleanupDisconnected() {
    std::lock_guard<std::mutex> lock(sessions_mutex_);
    
    auto it = sessions_.begin();
    while (it != sessions_.end()) {
        if (!(*it)->isConnected()) {
            std::cout << "Client disconnected" << std::endl;
            it = sessions_.erase(it);
        } else {
            ++it;
        }
    }
}

std::string WebSocketServer::cloudToJson(const PointCloudUnitree& cloud, float sample_rate) {
    auto start = std::chrono::high_resolution_clock::now();
    
    json j;
    j["type"] = "pointcloud";
    j["timestamp"] = cloud.stamp;
    j["frame_id"] = cloud.id;
    j["point_count"] = cloud.points.size();
    j["ring_num"] = cloud.ringNum;
    j["sample_rate"] = sample_rate;
    j["backend_serialize_time"] = cloud.stamp;  // 后端序列化时间戳
    
    // 优化：使用平坦数组代替对象数组，大幅减小JSON体积和序列化时间
    std::vector<float> x_array, y_array, z_array;
    std::vector<uint8_t> intensity_array, ring_array;
    
    x_array.reserve(cloud.points.size());
    y_array.reserve(cloud.points.size());
    z_array.reserve(cloud.points.size());
    intensity_array.reserve(cloud.points.size());
    ring_array.reserve(cloud.points.size());
    
    for (const auto& point : cloud.points) {
        x_array.push_back(point.x);
        y_array.push_back(point.y);
        z_array.push_back(point.z);
        intensity_array.push_back(point.intensity);
        ring_array.push_back(point.ring);
    }
    
    j["x"] = x_array;
    j["y"] = y_array;
    j["z"] = z_array;
    j["intensity"] = intensity_array;
    j["ring"] = ring_array;
    
    auto result = j.dump();
    
    auto end = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
    
    static int log_count = 0;
    if (++log_count % 100 == 0) {
        fprintf(stdout, "[Backend] JSON serialize: %.2fms | Size: %zu bytes\n", 
                duration.count() / 1000.0, result.size());
        fflush(stdout);
    }
    
    return result;
}

std::vector<uint8_t> WebSocketServer::cloudToBinary(const PointCloudUnitree& cloud, const std::unordered_set<size_t>& intrusion_indices, const std::vector<vec3>& projection_points, float sample_rate, float motion_intensity, int cluster_count, float avg_motion_intensity, const std::vector<vec3>& cluster_bbox_mins, const std::vector<vec3>& cluster_bbox_maxs) {
    // 二进制格式：
    // Header (40 bytes):
    //   uint32_t point_count
    //   float timestamp
    //   uint32_t frame_id
    //   uint32_t ring_num
    //   float sample_rate
    //   uint32_t has_intrusion_flags (0=no, 1=yes)
    //   uint32_t projection_count (投影点数量)
    //   float motion_intensity (运动强度 0.0-1.0)
    //   uint32_t cluster_count (聚类数量/人数)
    //   float avg_motion_intensity (人均运动强度 0.0-1.0)
    // Point data (point_count * 16 bytes):
    //   每个点: float x, float y, float z, float intensity
    // Intrusion flags (point_count * 1 byte, 仅当has_intrusion_flags=1时):
    //   每个点: uint8_t is_intrusion (0=normal, 1=intrusion)
    // Projection points (projection_count * 12 bytes):
    //   每个投影点: float x, float y, float z
    // Cluster bboxes (cluster_count * 24 bytes):
    //   每个cluster: float min_x, min_y, min_z, max_x, max_y, max_z

    uint32_t point_count = cloud.points.size();
    uint32_t has_intrusion_flags = intrusion_indices.empty() ? 0 : 1;
    uint32_t projection_count = projection_points.size();
    size_t total_size = 40 + point_count * 16 + (has_intrusion_flags ? point_count : 0) + projection_count * 12 + cluster_count * 24;
    std::vector<uint8_t> buffer(total_size);

    uint8_t* ptr = buffer.data();

    // 写入Header
    *reinterpret_cast<uint32_t*>(ptr) = point_count; ptr += 4;
    *reinterpret_cast<float*>(ptr) = cloud.stamp; ptr += 4;
    *reinterpret_cast<uint32_t*>(ptr) = cloud.id; ptr += 4;
    *reinterpret_cast<uint32_t*>(ptr) = cloud.ringNum; ptr += 4;
    *reinterpret_cast<float*>(ptr) = sample_rate; ptr += 4;
    *reinterpret_cast<uint32_t*>(ptr) = has_intrusion_flags; ptr += 4;
    *reinterpret_cast<uint32_t*>(ptr) = projection_count; ptr += 4;
    *reinterpret_cast<float*>(ptr) = motion_intensity; ptr += 4;  // 运动强度
    *reinterpret_cast<uint32_t*>(ptr) = static_cast<uint32_t>(cluster_count); ptr += 4;  // 人数
    *reinterpret_cast<float*>(ptr) = avg_motion_intensity; ptr += 4;  // 人均运动强度

    // 写入点数据
    for (const auto& point : cloud.points) {
        *reinterpret_cast<float*>(ptr) = point.x; ptr += 4;
        *reinterpret_cast<float*>(ptr) = point.y; ptr += 4;
        *reinterpret_cast<float*>(ptr) = point.z; ptr += 4;
        *reinterpret_cast<float*>(ptr) = point.intensity; ptr += 4;
    }

    // 写入入侵标记
    if (has_intrusion_flags) {
        for (size_t i = 0; i < point_count; i++) {
            *ptr = (intrusion_indices.find(i) != intrusion_indices.end()) ? 1 : 0;
            ptr++;
        }
    }

    // 写入投影点
    for (const auto& proj : projection_points) {
        *reinterpret_cast<float*>(ptr) = proj.x; ptr += 4;
        *reinterpret_cast<float*>(ptr) = proj.y; ptr += 4;
        *reinterpret_cast<float*>(ptr) = proj.z; ptr += 4;
    }

    // 写入cluster边界框
    for (size_t i = 0; i < static_cast<size_t>(cluster_count); i++) {
        if (i < cluster_bbox_mins.size() && i < cluster_bbox_maxs.size()) {
            *reinterpret_cast<float*>(ptr) = cluster_bbox_mins[i].x; ptr += 4;
            *reinterpret_cast<float*>(ptr) = cluster_bbox_mins[i].y; ptr += 4;
            *reinterpret_cast<float*>(ptr) = cluster_bbox_mins[i].z; ptr += 4;
            *reinterpret_cast<float*>(ptr) = cluster_bbox_maxs[i].x; ptr += 4;
            *reinterpret_cast<float*>(ptr) = cluster_bbox_maxs[i].y; ptr += 4;
            *reinterpret_cast<float*>(ptr) = cluster_bbox_maxs[i].z; ptr += 4;
        }
    }

    return buffer;
}

void WebSocketServer::broadcastPointCloud(const PointCloudUnitree& cloud, const std::unordered_set<size_t>& intrusion_indices, const std::vector<vec3>& projection_points, float sample_rate, float motion_intensity, int cluster_count, float avg_motion_intensity, float max_motion_intensity, const std::vector<vec3>& cluster_bbox_mins, const std::vector<vec3>& cluster_bbox_maxs) {
    cleanupDisconnected();

    std::lock_guard<std::mutex> lock(sessions_mutex_);

    if (sessions_.empty()) return;

    std::vector<uint8_t> binary_data = cloudToBinary(cloud, intrusion_indices, projection_points, sample_rate, motion_intensity, cluster_count, avg_motion_intensity, cluster_bbox_mins, cluster_bbox_maxs);

    for (const auto& session : sessions_) {
        if (session->isConnected()) {
            session->sendBinary(binary_data);
        }
    }
}

int WebSocketServer::getClientCount() const {
    std::lock_guard<std::mutex> lock(sessions_mutex_);
    return static_cast<int>(sessions_.size());
}

void WebSocketServer::writeHistory(const std::string& json_data) {
    std::lock_guard<std::mutex> lock(history_mutex_);
    
    try {
        // 解析当前帧数据
        json current_frame = json::parse(json_data);
        
        // 读取现有历史
        json history;
        std::ifstream infile("history.json");
        if (infile.is_open()) {
            infile >> history;
            infile.close();
        } else {
            history["frames"] = json::array();
        }
        
        // 添加当前帧
        if (!history.contains("frames")) {
            history["frames"] = json::array();
        }
        history["frames"].push_back(current_frame);
        
        history_frame_count_++;
        
        // 如果超过最大帧数，清空重新开始
        if (history_frame_count_ >= history_max_frames_) {
            history["frames"] = json::array();
            history["frames"].push_back(current_frame);
            history_frame_count_ = 1;
        }
        
        // 写回文件
        std::ofstream outfile("history.json");
        if (outfile.is_open()) {
            outfile << history.dump(2) << std::endl;
            outfile.close();
        }
    } catch (const std::exception& e) {
        // 忽略JSON解析错误，不影响主流程
    }
}

// 处理客户端消息
void WebSocketServer::handleClientMessage(const std::string& message) {
    try {
        json j = json::parse(message);
        std::string type = j["type"];

        if (type == "region_config" && region_config_handler_) {
            std::cout << "Received region configuration" << std::endl;

            // 保存配置到JSON文件
            std::ofstream config_file = openOfstreamUtf8(getConfigPath("region_config.json"));
            config_file << j.dump(2);  // 格式化输出
            config_file.close();
            std::cout << "  Saved configuration to " << getConfigPath("region_config.json") << std::endl;

            std::vector<DetectionRegion> regions;
            int totalShapes = 0;

            // 记录已加载校准的区域（用于后续发送calibration_complete）
            std::vector<std::pair<std::string, int>> calibrated_regions;

            // 计算所有shapes的组合边界框（用于归一化）
            BoundingBox combined_bounds;
            combined_bounds.min = vec3(std::numeric_limits<float>::max(),
                                       std::numeric_limits<float>::max(),
                                       std::numeric_limits<float>::max());
            combined_bounds.max = vec3(std::numeric_limits<float>::lowest(),
                                       std::numeric_limits<float>::lowest(),
                                       std::numeric_limits<float>::lowest());
            bool has_shapes = false;

            for (const auto& regionJson : j["regions"]) {
                DetectionRegion region(
                    regionJson["id"],
                    regionJson["name"]
                );

                region.setEnabled(regionJson["enabled"]);

                // 解析shapes
                for (const auto& shapeJson : regionJson["shapes"]) {
                    try {
                        // 打印区域配置详情（根据类型打印不同信息）
                        std::string shapeType = shapeJson["type"];
                        if (shapeType == "mesh") {
                            size_t vertexCount = shapeJson["vertices"].size() / 3;
                            size_t triangleCount = shapeJson["indices"].size() / 3;
                            std::cout << "    Shape type: mesh, vertices: " << vertexCount
                                      << ", triangles: " << triangleCount << std::endl;
                        } else {
                            std::cout << "    Shape type: " << shapeJson["type"]
                                      << ", center: (" << shapeJson["center"]["x"] << ", "
                                      << shapeJson["center"]["y"] << ", "
                                      << shapeJson["center"]["z"] << ")"
                                      << ", size: (" << shapeJson["size"]["x"] << ", "
                                      << shapeJson["size"]["y"] << ", "
                                      << shapeJson["size"]["z"] << ")" << std::endl;
                        }

                        auto shape = ShapeFactory::createFromJson(shapeJson);
                        if (shape) {
                            // 更新组合边界框
                            const auto& bounds = shape->getBounds();
                            combined_bounds.min.x = std::min(combined_bounds.min.x, bounds.min.x);
                            combined_bounds.min.y = std::min(combined_bounds.min.y, bounds.min.y);
                            combined_bounds.min.z = std::min(combined_bounds.min.z, bounds.min.z);
                            combined_bounds.max.x = std::max(combined_bounds.max.x, bounds.max.x);
                            combined_bounds.max.y = std::max(combined_bounds.max.y, bounds.max.y);
                            combined_bounds.max.z = std::max(combined_bounds.max.z, bounds.max.z);
                            has_shapes = true;

                            region.addShape(std::move(shape));
                            totalShapes++;
                        }
                    } catch (const std::exception& e) {
                        std::cerr << "Failed to create shape: " << e.what() << std::endl;
                    }
                }

                std::cout << "  Region '" << region.getName()
                          << "' with " << region.getShapeCount() << " shapes" << std::endl;

                // 尝试加载已有的校准数据，如果没有则启动新校准
                bool calibration_loaded = false;
                try {
                    std::ifstream calib_file = openIfstreamUtf8(getConfigPath("calibration_data.json"));
                    if (calib_file.good()) {
                        json calib_json;
                        calib_file >> calib_json;
                        calib_file.close();

                        // 查找对应区域的校准数据
                        if (calib_json.contains("regions")) {
                            for (const auto& region_data : calib_json["regions"]) {
                                if (region_data.contains("region_id") &&
                                    region_data["region_id"] == region.getId()) {
                                    region.loadCalibrationFromJson(region_data);
                                    calibration_loaded = true;
                                    // 记录已加载校准的区域信息（用于后续发送calibration_complete）
                                    calibrated_regions.push_back({region.getId(), region.getBaselineCount()});
                                    std::cout << "  [Calibration] Loaded existing calibration for region '"
                                              << region.getName() << "'" << std::endl;
                                    break;
                                }
                            }
                        }
                    }
                } catch (const std::exception& e) {
                    std::cerr << "  [Calibration] Failed to load calibration: " << e.what() << std::endl;
                }

                // 如果没有加载到校准数据，启动新校准
                if (!calibration_loaded) {
                    region.startCalibration(60.0);  // 60秒校准 + 30秒验证 = 90秒总时间
                    std::cout << "  [Calibration] Starting new calibration for region '"
                              << region.getName() << "'" << std::endl;
                }

                regions.push_back(std::move(region));
            }

            // 从shapes边界框设置归一化范围
            if (has_shapes) {
                g_norm_range.x_min = combined_bounds.min.x;
                g_norm_range.x_max = combined_bounds.max.x;
                g_norm_range.y_min = combined_bounds.min.y;
                g_norm_range.y_max = combined_bounds.max.y;
                g_norm_range.z_min = combined_bounds.min.z;
                g_norm_range.z_max = combined_bounds.max.z;

                std::cout << "  Normalization range from shapes: "
                          << "X[" << g_norm_range.x_min << ", " << g_norm_range.x_max << "] "
                          << "Y[" << g_norm_range.y_min << ", " << g_norm_range.y_max << "] "
                          << "Z[" << g_norm_range.z_min << ", " << g_norm_range.z_max << "]" << std::endl;
            }

            // 解析投影模式（如果存在）
            ProjectionMode projMode = ProjectionMode::NONE;
            if (j.contains("projection_mode")) {
                std::string mode_str = j["projection_mode"];
                if (mode_str == "none") projMode = ProjectionMode::NONE;
                else if (mode_str == "radial_full") projMode = ProjectionMode::RADIAL_FULL;
                else if (mode_str == "radial_horizontal") projMode = ProjectionMode::RADIAL_HORIZONTAL;
                else if (mode_str == "plane_xoz") projMode = ProjectionMode::PLANE_XOZ;
                else if (mode_str == "plane_xoy") projMode = ProjectionMode::PLANE_XOY;
                else if (mode_str == "plane_yoz") projMode = ProjectionMode::PLANE_YOZ;
                std::cout << "  Projection mode: " << mode_str << std::endl;

                // 设置投影模式到每个区域
                for (auto& region : regions) {
                    region.setProjectionMode(projMode);
                }
            }

            // 解析孤立体素过滤阈值（如果存在）
            if (j.contains("min_neighbor_voxels")) {
                int min_neighbors = j["min_neighbor_voxels"];
                std::cout << "  Min neighbor voxels: " << min_neighbors << std::endl;
                for (auto& region : regions) {
                    region.setMinNeighborVoxels(min_neighbors);
                }
            }

            // 触发回调（移动语义）
            region_config_handler_(std::move(regions));
            
            // 发送确认消息
            json ack;
            ack["type"] = "config_ack";
            ack["success"] = true;
            ack["message"] = "Received " + std::to_string(regions.size()) + " regions, " + std::to_string(totalShapes) + " shapes total";
            ack["region_count"] = regions.size();

            std::string ack_msg = ack.dump();
            {
                std::lock_guard<std::mutex> lock(sessions_mutex_);
                for (auto& session : sessions_) {
                    if (session->isConnected()) {
                        session->sendMessage(ack_msg);
                    }
                }
            }
            std::cout << "✓ Config ACK sent" << std::endl;

            // 为已加载校准的区域发送calibration_complete消息
            for (const auto& [region_id, baseline_count] : calibrated_regions) {
                json calib_msg;
                calib_msg["type"] = "calibration_complete";
                calib_msg["region_id"] = region_id;
                calib_msg["baseline_count"] = baseline_count;
                calib_msg["loaded_from_file"] = true;  // 标记是从文件加载的

                std::string calib_str = calib_msg.dump();
                std::lock_guard<std::mutex> lock(sessions_mutex_);
                for (auto& session : sessions_) {
                    if (session->isConnected()) {
                        session->sendMessage(calib_str);
                    }
                }
                std::cout << "✓ Calibration complete sent for region '" << region_id
                          << "' (loaded from file, baseline=" << baseline_count << ")" << std::endl;
            }
        }
        else if (type == "dbscan_config" && dbscan_config_handler_) {
            std::cout << "Received DBSCAN configuration" << std::endl;

            std::string region_id = j.value("region_id", "");
            DBSCANConfig config;
            config.epsilon = j["epsilon"];
            config.minPoints = j["minPoints"];

            std::cout << "  epsilon: " << config.epsilon << ", minPoints: " << config.minPoints << std::endl;

            dbscan_config_handler_(region_id, config);

            json ack;
            ack["type"] = "dbscan_config_ack";
            ack["success"] = true;
            ack["message"] = "DBSCAN config updated: epsilon=" + std::to_string(config.epsilon) +
                            ", minPoints=" + std::to_string(config.minPoints);

            std::string ack_msg = ack.dump();
            std::lock_guard<std::mutex> lock(sessions_mutex_);
            for (auto& session : sessions_) {
                if (session->isConnected()) {
                    session->sendMessage(ack_msg);
                }
            }
            std::cout << "✓ DBSCAN Config ACK sent" << std::endl;
        }
        else if (type == "plane_config" && plane_config_handler_) {
            std::cout << "Received Plane configuration" << std::endl;

            std::string region_id = j.value("region_id", "");
            std::vector<InteractionPlane> planes;

            for (const auto& planeJson : j["planes"]) {
                InteractionPlane plane;
                plane.id = planeJson["id"];
                plane.name = planeJson["name"];
                plane.origin.x = planeJson["origin"]["x"];
                plane.origin.y = planeJson["origin"]["y"];
                plane.origin.z = planeJson["origin"]["z"];
                plane.u_axis.x = planeJson["u_axis"]["x"];
                plane.u_axis.y = planeJson["u_axis"]["y"];
                plane.u_axis.z = planeJson["u_axis"]["z"];
                plane.v_axis.x = planeJson["v_axis"]["x"];
                plane.v_axis.y = planeJson["v_axis"]["y"];
                plane.v_axis.z = planeJson["v_axis"]["z"];
                plane.normal.x = planeJson["normal"]["x"];
                plane.normal.y = planeJson["normal"]["y"];
                plane.normal.z = planeJson["normal"]["z"];
                plane.width = planeJson["width"];
                plane.height = planeJson["height"];

                planes.push_back(plane);
                std::cout << "  Plane '" << plane.name << "': origin(" << plane.origin.x << ","
                         << plane.origin.y << "," << plane.origin.z << ")" << std::endl;
            }

            plane_config_handler_(region_id, planes);

            json ack;
            ack["type"] = "plane_config_ack";
            ack["success"] = true;
            ack["message"] = "Interaction planes updated: " + std::to_string(planes.size()) + " plane(s)";

            std::string ack_msg = ack.dump();
            std::lock_guard<std::mutex> lock(sessions_mutex_);
            for (auto& session : sessions_) {
                if (session->isConnected()) {
                    session->sendMessage(ack_msg);
                }
            }
            std::cout << "✓ Plane Config ACK sent" << std::endl;
        }
        else if (type == "projection_config" && projection_config_handler_) {
            std::cout << "Received Projection configuration" << std::endl;

            std::string region_id = j.value("region_id", "");
            std::string mode_str = j.value("projection_mode", "none");

            ProjectionMode mode = ProjectionMode::NONE;
            if (mode_str == "radial_full") {
                mode = ProjectionMode::RADIAL_FULL;
            } else if (mode_str == "radial_horizontal") {
                mode = ProjectionMode::RADIAL_HORIZONTAL;
            } else if (mode_str == "plane_xoz") {
                mode = ProjectionMode::PLANE_XOZ;
            } else if (mode_str == "plane_xoy") {
                mode = ProjectionMode::PLANE_XOY;
            } else if (mode_str == "plane_yoz") {
                mode = ProjectionMode::PLANE_YOZ;
            }

            vec3 radialCenter(0, 0, 0);
            if (j.contains("radial_center")) {
                radialCenter.x = j["radial_center"]["x"].get<float>();
                radialCenter.y = j["radial_center"]["y"].get<float>();
                radialCenter.z = j["radial_center"]["z"].get<float>();
            }

            std::cout << "  Projection mode: " << mode_str << std::endl;
            std::cout << "  Radial center: (" << radialCenter.x << ", " << radialCenter.y << ", " << radialCenter.z << ")" << std::endl;

            projection_config_handler_(region_id, mode, radialCenter);

            json ack;
            ack["type"] = "projection_config_ack";
            ack["success"] = true;
            ack["message"] = "Projection config updated: mode=" + mode_str;

            std::string ack_msg = ack.dump();
            std::lock_guard<std::mutex> lock(sessions_mutex_);
            for (auto& session : sessions_) {
                if (session->isConnected()) {
                    session->sendMessage(ack_msg);
                }
            }
            std::cout << "✓ Projection Config ACK sent" << std::endl;
        }
        else if (type == "detection_params") {
            // 实时更新检测参数（不触发重新校准）
            std::cout << "Received Detection Parameters update" << std::endl;

            int min_neighbor_voxels = j.value("min_neighbor_voxels", -1);

            if (min_neighbor_voxels >= 0 && detection_params_handler_) {
                std::cout << "  min_neighbor_voxels: " << min_neighbor_voxels << std::endl;
                detection_params_handler_(min_neighbor_voxels);
            }

            json ack;
            ack["type"] = "detection_params_ack";
            ack["success"] = true;
            ack["message"] = "Detection params updated: min_neighbor_voxels=" + std::to_string(min_neighbor_voxels);

            std::string ack_msg = ack.dump();
            std::lock_guard<std::mutex> lock(sessions_mutex_);
            for (auto& session : sessions_) {
                if (session->isConnected()) {
                    session->sendMessage(ack_msg);
                }
            }
            std::cout << "✓ Detection Params ACK sent" << std::endl;
        }
        else if (type == "start_simulation" && simulation_handler_) {
            std::cout << "Received start simulation request" << std::endl;
            simulation_handler_(true);

            json ack;
            ack["type"] = "simulation_ack";
            ack["success"] = true;
            ack["message"] = "Simulation started";

            std::string ack_msg = ack.dump();
            std::lock_guard<std::mutex> lock(sessions_mutex_);
            for (auto& session : sessions_) {
                if (session->isConnected()) {
                    session->sendMessage(ack_msg);
                }
            }
            std::cout << "✓ Simulation ACK sent" << std::endl;
        }
        else if (type == "stop_simulation" && simulation_handler_) {
            std::cout << "Received stop simulation request" << std::endl;
            simulation_handler_(false);

            json ack;
            ack["type"] = "simulation_ack";
            ack["success"] = true;
            ack["message"] = "Simulation stopped";

            std::string ack_msg = ack.dump();
            std::lock_guard<std::mutex> lock(sessions_mutex_);
            for (auto& session : sessions_) {
                if (session->isConnected()) {
                    session->sendMessage(ack_msg);
                }
            }
            std::cout << "✓ Simulation Stop ACK sent" << std::endl;
        }
        else if (type == "set_connection_mode" && connection_mode_handler_) {
            std::string mode_str = j.value("mode", "auto");
            std::cout << "Received connection mode change request: " << mode_str << std::endl;

            ConnectionMode mode;
            if (mode_str == "auto") {
                mode = ConnectionMode::AUTO;
            } else if (mode_str == "udp") {
                mode = ConnectionMode::UDP;
            } else if (mode_str == "serial") {
                mode = ConnectionMode::SERIAL;
            } else {
                std::cerr << "Unknown connection mode: " << mode_str << std::endl;
                return;
            }

            connection_mode_handler_(mode);
        }
        else if (type == "get_connection_status" && get_connection_status_handler_) {
            std::cout << "Received connection status request" << std::endl;
            get_connection_status_handler_();
        }
        else if (type == "request_saved_config" && request_saved_config_handler_) {
            std::cout << "Received request for saved config" << std::endl;
            request_saved_config_handler_();
        }
        else if (type == "clear_calibration" && clear_calibration_handler_) {
            std::cout << "Received clear calibration request" << std::endl;
            clear_calibration_handler_();

            json ack;
            ack["type"] = "clear_calibration_ack";
            ack["success"] = true;
            ack["message"] = "Calibration data cleared";

            std::string ack_msg = ack.dump();
            std::lock_guard<std::mutex> lock(sessions_mutex_);
            for (auto& session : sessions_) {
                if (session->isConnected()) {
                    session->sendMessage(ack_msg);
                }
            }
            std::cout << "✓ Clear Calibration ACK sent" << std::endl;
        }
    } catch (const std::exception& e) {
        std::cerr << "Failed to parse client message: " << e.what() << std::endl;
        
        // 发送错误确认
        json ack;
        ack["type"] = "config_ack";
        ack["success"] = false;
        ack["message"] = std::string("Config parse failed: ") + e.what();
        ack["region_count"] = 0;
        
        std::string ack_msg = ack.dump();
        std::lock_guard<std::mutex> lock(sessions_mutex_);
        for (auto& session : sessions_) {
            if (session->isConnected()) {
                session->sendMessage(ack_msg);
            }
        }
    }
}

// 广播入侵警报
void WebSocketServer::broadcastIntrusionAlert(const std::vector<IntrusionEvent>& events) {
    if (events.empty()) return;
    
    try {
        json j;
        j["type"] = "intrusion_alert";
        j["events"] = json::array();
        
        for (const auto& event : events) {
            json eventJson;
            eventJson["region_id"] = event.region_id;
            eventJson["region_name"] = event.region_name;
            eventJson["timestamp"] = event.timestamp;
            eventJson["start_time"] = event.start_time;
            eventJson["duration"] = event.duration;
            eventJson["is_ongoing"] = event.is_ongoing;
            eventJson["total_point_count"] = event.total_point_count;

            // 聚类
            eventJson["clusters"] = json::array();
            for (const auto& cluster : event.clusters) {
                json clusterJson;
                clusterJson["centroid"] = {
                    {"x", cluster.centroid.x},
                    {"y", cluster.centroid.y},
                    {"z", cluster.centroid.z}
                };
                clusterJson["bbox_min"] = {
                    {"x", cluster.bbox_min.x},
                    {"y", cluster.bbox_min.y},
                    {"z", cluster.bbox_min.z}
                };
                clusterJson["bbox_max"] = {
                    {"x", cluster.bbox_max.x},
                    {"y", cluster.bbox_max.y},
                    {"z", cluster.bbox_max.z}
                };
                clusterJson["point_count"] = cluster.point_count;
                eventJson["clusters"].push_back(clusterJson);
            }

            // 投影点
            eventJson["projections"] = json::array();
            for (const auto& proj : event.projections) {
                json projJson;
                projJson["original"] = {
                    {"x", proj.original.x},
                    {"y", proj.original.y},
                    {"z", proj.original.z}
                };
                projJson["projected"] = {
                    {"x", proj.projected.x},
                    {"y", proj.projected.y},
                    {"z", proj.projected.z}
                };
                projJson["distance"] = proj.distance;
                eventJson["projections"].push_back(projJson);
            }

            j["events"].push_back(eventJson);
        }
        
        std::string message = j.dump();
        
        // 广播到所有客户端
        std::lock_guard<std::mutex> lock(sessions_mutex_);
        for (auto& session : sessions_) {
            if (session->isConnected()) {
                session->sendMessage(message);
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "Failed to broadcast intrusion alert: " << e.what() << std::endl;
    }
}

// 广播校准进度
void WebSocketServer::broadcastCalibrationProgress(const std::string& region_id, int current, int total) {
    try {
        json j;
        j["type"] = "calibration_progress";
        j["region_id"] = region_id;
        j["current"] = current;
        j["total"] = total;

        std::string message = j.dump();

        std::lock_guard<std::mutex> lock(sessions_mutex_);
        for (auto& session : sessions_) {
            if (session->isConnected()) {
                session->sendMessage(message);
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "Failed to broadcast calibration progress: " << e.what() << std::endl;
    }
}

// 广播校准完成
void WebSocketServer::broadcastCalibrationComplete(const std::string& region_id, int baseline_count) {
    try {
        json j;
        j["type"] = "calibration_complete";
        j["region_id"] = region_id;
        j["baseline_count"] = baseline_count;

        std::string message = j.dump();

        std::lock_guard<std::mutex> lock(sessions_mutex_);
        for (auto& session : sessions_) {
            if (session->isConnected()) {
                session->sendMessage(message);
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "Failed to broadcast calibration complete: " << e.what() << std::endl;
    }
}

// 广播消息到所有客户端
void WebSocketServer::broadcast(const std::string& message) {
    std::lock_guard<std::mutex> lock(sessions_mutex_);
    for (auto& session : sessions_) {
        if (session->isConnected()) {
            session->sendMessage(message);
        }
    }
}

// 发送服务器就绪通知
void WebSocketServer::broadcastServerReady() {
    try {
        json j;
        j["type"] = "server_ready";
        j["message"] = "Backend server is ready";

        std::string message = j.dump();
        std::cout << "[WebSocket] Broadcasting server_ready" << std::endl;

        std::lock_guard<std::mutex> lock(sessions_mutex_);
        for (auto& session : sessions_) {
            if (session->isConnected()) {
                session->sendMessage(message);
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "Failed to broadcast server ready: " << e.what() << std::endl;
    }
}

// 发送保存的配置
void WebSocketServer::sendSavedConfig(const json& config) {
    try {
        json j;
        j["type"] = "saved_config";
        j["config"] = config;

        std::string message = j.dump();
        std::cout << "[WebSocket] Sending saved config" << std::endl;

        std::lock_guard<std::mutex> lock(sessions_mutex_);
        for (auto& session : sessions_) {
            if (session->isConnected()) {
                session->sendMessage(message);
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "Failed to send saved config: " << e.what() << std::endl;
    }
}
