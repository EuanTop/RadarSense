#include "lidar_server.h"
#include "websocket_handler.h"
#include "osc_sender.h"
#include <iostream>
#include <csignal>
#include <memory>
#include <fstream>
#include <filesystem>
#include <limits>

#ifdef _WIN32
#include <windows.h>
#endif

namespace fs = std::filesystem;

// 宽字符转UTF-8
#ifdef _WIN32
std::string wstringToUtf8(const std::wstring& wstr) {
    if (wstr.empty()) return "";
    int size_needed = WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), (int)wstr.size(), NULL, 0, NULL, NULL);
    std::string result(size_needed, 0);
    WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), (int)wstr.size(), &result[0], size_needed, NULL, NULL);
    return result;
}

// UTF-8转宽字符
std::wstring utf8ToWstring(const std::string& str) {
    if (str.empty()) return L"";
    int size_needed = MultiByteToWideChar(CP_UTF8, 0, str.c_str(), (int)str.size(), NULL, 0);
    std::wstring result(size_needed, 0);
    MultiByteToWideChar(CP_UTF8, 0, str.c_str(), (int)str.size(), &result[0], size_needed);
    return result;
}

// 创建目录（支持中文路径）
void createDirectoriesUtf8(const std::string& path) {
    fs::create_directories(fs::path(utf8ToWstring(path)));
}

// 打开输入文件流（支持中文路径）
std::ifstream openIfstreamUtf8(const std::string& path) {
    return std::ifstream(fs::path(utf8ToWstring(path)));
}

// 打开输出文件流（支持中文路径）
std::ofstream openOfstreamUtf8(const std::string& path) {
    return std::ofstream(fs::path(utf8ToWstring(path)));
}

// 检查文件是否存在（支持中文路径）
bool fileExistsUtf8(const std::string& path) {
    return fs::exists(fs::path(utf8ToWstring(path)));
}

// 删除文件（支持中文路径）
bool removeFileUtf8(const std::string& path) {
    std::error_code ec;
    return fs::remove(fs::path(utf8ToWstring(path)), ec);
}
#else
void createDirectoriesUtf8(const std::string& path) {
    fs::create_directories(path);
}

std::ifstream openIfstreamUtf8(const std::string& path) {
    return std::ifstream(path);
}

std::ofstream openOfstreamUtf8(const std::string& path) {
    return std::ofstream(path);
}

bool fileExistsUtf8(const std::string& path) {
    return fs::exists(path);
}

bool removeFileUtf8(const std::string& path) {
    std::error_code ec;
    return fs::remove(path, ec);
}
#endif

// 获取可执行文件所在目录
std::string getExeDirectory() {
#ifdef _WIN32
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(NULL, path, MAX_PATH);
    std::wstring exe_path(path);
    size_t last_slash = exe_path.find_last_of(L"\\/");
    if (last_slash != std::wstring::npos) {
        return wstringToUtf8(exe_path.substr(0, last_slash));
    }
    return ".";
#else
    // Linux/Mac: 使用 /proc/self/exe
    char path[1024];
    ssize_t len = readlink("/proc/self/exe", path, sizeof(path) - 1);
    if (len != -1) {
        path[len] = '\0';
        std::string exe_path(path);
        size_t last_slash = exe_path.find_last_of('/');
        if (last_slash != std::string::npos) {
            return exe_path.substr(0, last_slash);
        }
    }
    return ".";
#endif
}

// 全局：exe所在目录
std::string g_exe_dir;

// 获取config文件的完整路径
std::string getConfigPath(const std::string& filename) {
    return g_exe_dir + "/config/" + filename;
}

std::unique_ptr<LidarServer> g_lidar_server;
std::unique_ptr<WebSocketServer> g_websocket_server;
std::unique_ptr<OSCSender> g_osc_sender;

// OSC配置
std::string g_osc_target_ip = "127.0.0.1";
int g_osc_target_port = 7000;
std::string g_osc_address = "/lidar/projection";
ProjectionMode g_current_projection_mode = ProjectionMode::NONE;

// 投影归一化范围（用于平面投影）
struct NormalizationRange {
    float x_min = -5.0f, x_max = 5.0f;
    float y_min = -5.0f, y_max = 5.0f;
    float z_min = 0.0f, z_max = 3.0f;
};
NormalizationRange g_norm_range;

// 归一化函数
float normalize(float value, float min_val, float max_val) {
    if (max_val <= min_val) return 0.5f;
    return (value - min_val) / (max_val - min_val);
}

// 归一化投影点
std::vector<vec3> normalizeProjectionPoints(const std::vector<vec3>& points, ProjectionMode mode) {
    std::vector<vec3> normalized;
    normalized.reserve(points.size());

    for (const auto& p : points) {
        vec3 np;
        switch (mode) {
            case ProjectionMode::PLANE_XOZ:
                np.x = normalize(p.x, g_norm_range.x_min, g_norm_range.x_max);
                np.y = normalize(p.z, g_norm_range.z_min, g_norm_range.z_max);
                np.z = 0;
                break;
            case ProjectionMode::PLANE_XOY:
                np.x = normalize(p.x, g_norm_range.x_min, g_norm_range.x_max);
                np.y = normalize(p.y, g_norm_range.y_min, g_norm_range.y_max);
                np.z = 0;
                break;
            case ProjectionMode::PLANE_YOZ:
                np.x = normalize(p.y, g_norm_range.y_min, g_norm_range.y_max);
                np.y = normalize(p.z, g_norm_range.z_min, g_norm_range.z_max);
                np.z = 0;
                break;
            default:
                // 3D模式不归一化
                np = p;
                break;
        }
        normalized.push_back(np);
    }
    return normalized;
}

// 自动加载保存的配置
bool autoLoadSavedConfig() {
    try {
        // 检查是否有保存的区域配置
        std::ifstream region_file = openIfstreamUtf8(getConfigPath("region_config.json"));
        if (!region_file.good()) {
            std::cout << "[AutoLoad] No saved region config found at: " << getConfigPath("region_config.json") << std::endl;
            std::cout << "[AutoLoad] Waiting for frontend to send configuration..." << std::endl;
            fflush(stdout);
            return false;
        }

        // 检查是否有校准数据（必须同时存在才算有效配置）
        std::ifstream calib_check = openIfstreamUtf8(getConfigPath("calibration_data.json"));
        if (!calib_check.good()) {
            region_file.close();
            std::cout << "[AutoLoad] Found region_config.json but no calibration_data.json" << std::endl;
            std::cout << "[AutoLoad] Incomplete configuration - waiting for frontend..." << std::endl;
            // 删除孤立的 region_config.json，保持配置文件一致性
            removeFileUtf8(getConfigPath("region_config.json"));
            std::cout << "[AutoLoad] Removed orphan region_config.json" << std::endl;
            fflush(stdout);
            return false;
        }
        calib_check.close();

        json region_config;
        region_file >> region_config;
        region_file.close();

        std::cout << "[AutoLoad] Loading saved region config..." << std::endl;

        // 解析区域配置并创建DetectionRegion
        std::vector<DetectionRegion> regions;

        // 先加载校准数据（已确认文件存在）
        std::ifstream calib_file = openIfstreamUtf8(getConfigPath("calibration_data.json"));
        json calibration_data;
        calib_file >> calibration_data;
        calib_file.close();
        std::cout << "[AutoLoad] Calibration data loaded" << std::endl;

        // 计算所有shapes的组合边界框（用于归一化）
        BoundingBox combined_bounds;
        combined_bounds.min = vec3(std::numeric_limits<float>::max(),
                                   std::numeric_limits<float>::max(),
                                   std::numeric_limits<float>::max());
        combined_bounds.max = vec3(std::numeric_limits<float>::lowest(),
                                   std::numeric_limits<float>::lowest(),
                                   std::numeric_limits<float>::lowest());
        bool has_shapes = false;

        if (region_config.contains("regions") && region_config["regions"].is_array()) {
            for (const auto& regionJson : region_config["regions"]) {
                std::string id = regionJson.value("id", "");
                std::string name = regionJson.value("name", "Region");

                DetectionRegion region(id, name);

                // 解析形状
                if (regionJson.contains("shapes") && regionJson["shapes"].is_array()) {
                    for (const auto& shapeJson : regionJson["shapes"]) {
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
                        }
                    }
                }

                // 在添加到检测器之前，先加载校准数据
                if (calibration_data.contains("regions")) {
                    for (const auto& calib_region : calibration_data["regions"]) {
                        if (calib_region.contains("region_id") && calib_region["region_id"] == id) {
                            region.loadCalibrationFromJson(calib_region);
                            std::cout << "[AutoLoad] Loaded calibration for region '" << name << "'" << std::endl;
                            break;
                        }
                    }
                }

                regions.push_back(std::move(region));
            }
        }

        // 从shapes边界框设置归一化范围（覆盖配置文件中的值）
        if (has_shapes) {
            g_norm_range.x_min = combined_bounds.min.x;
            g_norm_range.x_max = combined_bounds.max.x;
            g_norm_range.y_min = combined_bounds.min.y;
            g_norm_range.y_max = combined_bounds.max.y;
            g_norm_range.z_min = combined_bounds.min.z;
            g_norm_range.z_max = combined_bounds.max.z;

            std::cout << "[AutoLoad] Normalization range from shapes: "
                      << "X[" << g_norm_range.x_min << ", " << g_norm_range.x_max << "] "
                      << "Y[" << g_norm_range.y_min << ", " << g_norm_range.y_max << "] "
                      << "Z[" << g_norm_range.z_min << ", " << g_norm_range.z_max << "]" << std::endl;
        }

        // 加载投影配置
        if (region_config.contains("projection_mode")) {
            std::string mode_str = region_config["projection_mode"];
            if (mode_str == "none") g_current_projection_mode = ProjectionMode::NONE;
            else if (mode_str == "radial_full") g_current_projection_mode = ProjectionMode::RADIAL_FULL;
            else if (mode_str == "radial_horizontal") g_current_projection_mode = ProjectionMode::RADIAL_HORIZONTAL;
            else if (mode_str == "plane_xoz") g_current_projection_mode = ProjectionMode::PLANE_XOZ;
            else if (mode_str == "plane_xoy") g_current_projection_mode = ProjectionMode::PLANE_XOY;
            else if (mode_str == "plane_yoz") g_current_projection_mode = ProjectionMode::PLANE_YOZ;

            std::cout << "[AutoLoad] Projection mode: " << mode_str << std::endl;

            // 警告：投影模式为无
            if (g_current_projection_mode == ProjectionMode::NONE) {
                std::cout << "[WARNING] Projection mode is NONE - no OSC data will be sent!" << std::endl;
                std::cout << "[WARNING] Please configure projection mode in the web interface." << std::endl;
                fflush(stdout);
            }
        } else {
            // 没有投影配置
            std::cout << "[WARNING] No projection mode configured - no OSC data will be sent!" << std::endl;
            std::cout << "[WARNING] Please configure projection mode in the web interface." << std::endl;
            fflush(stdout);
        }

        // 注意：归一化范围现在从shapes边界框自动计算，不再从配置文件加载
        // 这确保了归一化范围始终与实际模型边界一致

        // 加载OSC配置
        if (region_config.contains("osc_config")) {
            auto& osc = region_config["osc_config"];
            g_osc_target_ip = osc.value("target_ip", "127.0.0.1");
            g_osc_target_port = osc.value("target_port", 7000);
            g_osc_address = osc.value("address", "/lidar/projection");
        }

        // 设置区域到检测器（校准数据已在创建时加载）
        if (!regions.empty() && g_lidar_server) {
            // 设置投影模式
            for (auto& region : regions) {
                region.setProjectionMode(g_current_projection_mode);
            }

            g_lidar_server->getDetector().setRegions(std::move(regions));
            std::cout << "[AutoLoad] Loaded " << g_lidar_server->getDetector().getRegionCount() << " regions with calibration" << std::endl;
        }

        return true;
    } catch (const std::exception& e) {
        std::cerr << "[AutoLoad] Failed to load config: " << e.what() << std::endl;
        return false;
    }
}

void signalHandler(int signum) {
    std::cout << "\nReceived signal " << signum << ", shutting down..." << std::endl;

    if (g_lidar_server) {
        g_lidar_server->stop();
    }

    if (g_websocket_server) {
        g_websocket_server->stop();
    }

    if (g_osc_sender) {
        g_osc_sender->close();
    }

    exit(signum);
}

void printUsage(const char* program_name) {
    std::cout << "Usage: " << program_name << " [options]\n"
              << "Options:\n"
              << "  --port <COM>          Serial port (default: COM8)\n"
              << "  --fps <number>        Target FPS, 1-30 (default: 10)\n"
              << "  --sample-rate <0-1>   Point cloud sample rate (default: 1.0)\n"
              << "  --websocket-port <n>  WebSocket port (default: 8080)\n"
              << "  --osc-ip <ip>         OSC target IP (default: 127.0.0.1)\n"
              << "  --osc-port <port>     OSC target port (default: 7000)\n"
              << "  --help                Show this help\n"
              << "\nPreset modes:\n"
              << "  --low-bandwidth       10fps, 20% sampling\n"
              << "  --balanced            15fps, 50% sampling\n"
              << "  --high-quality        20fps, 80% sampling\n"
              << "  --full                30fps, 100% sampling\n"
              << std::endl;
}

int main(int argc, char* argv[]) {
    try {
    // 初始化exe目录（用于查找config文件）
    g_exe_dir = getExeDirectory();
    std::cout << "[Init] Executable directory: " << g_exe_dir << std::endl;

    // 确保config目录存在
    createDirectoriesUtf8(g_exe_dir + "/config");

    std::cout << "====================================\n"
              << "  Unitree L2 LiDAR WebSocket Server\n"
              << "====================================\n" << std::endl;

    // 注册信号处理
    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);

    // 解析命令行参数
    ServerConfig config;
    
    for (int i = 1; i < argc; i++) {
        std::string arg = argv[i];
        
        if (arg == "--help") {
            printUsage(argv[0]);
            return 0;
        }
        else if (arg == "--port" && i + 1 < argc) {
            config.serial_port = argv[++i];
        }
        else if (arg == "--fps" && i + 1 < argc) {
            config.target_fps = std::stoi(argv[++i]);
            if (config.target_fps < 1) config.target_fps = 1;
            if (config.target_fps > 60) config.target_fps = 60;  // 提高到60以支持55Hz雷达
        }
        else if (arg == "--sample-rate" && i + 1 < argc) {
            config.sample_rate = std::stof(argv[++i]);
            if (config.sample_rate < 0.1f) config.sample_rate = 0.1f;
            if (config.sample_rate > 1.0f) config.sample_rate = 1.0f;
        }
        else if (arg == "--websocket-port" && i + 1 < argc) {
            config.websocket_port = std::stoi(argv[++i]);
        }
        else if (arg == "--low-bandwidth") {
            config.target_fps = 10;
            config.sample_rate = 0.2f;
        }
        else if (arg == "--balanced") {
            config.target_fps = 15;
            config.sample_rate = 0.5f;
        }
        else if (arg == "--high-quality") {
            config.target_fps = 20;
            config.sample_rate = 0.8f;
        }
        else if (arg == "--full") {
            config.target_fps = 30;
            config.sample_rate = 1.0f;
        }
        else if (arg == "--osc-ip" && i + 1 < argc) {
            g_osc_target_ip = argv[++i];
        }
        else if (arg == "--osc-port" && i + 1 < argc) {
            g_osc_target_port = std::stoi(argv[++i]);
        }
    }
    
    std::cout << "Configuration:\n"
              << "  Connection Mode: " << (config.connection_mode == ConnectionMode::AUTO ? "AUTO" :
                                           config.connection_mode == ConnectionMode::UDP ? "UDP" : "SERIAL") << "\n"
              << "  Serial Port: " << config.serial_port << "\n"
              << "  UDP: " << config.local_ip << ":" << config.local_port
              << " -> " << config.lidar_ip << ":" << config.lidar_port << "\n"
              << "  Target FPS: " << config.target_fps << "\n"
              << "  Sample Rate: " << (config.sample_rate * 100) << "%\n"
              << "  WebSocket Port: " << config.websocket_port << "\n"
              << "  OSC Target: " << g_osc_target_ip << ":" << g_osc_target_port << "\n"
              << std::endl;
    
    // 初始化LiDAR服务器
    g_lidar_server = std::make_unique<LidarServer>(config);
    
    if (!g_lidar_server->initialize()) {
        std::cerr << "Failed to initialize LiDAR server" << std::endl;
        return 1;
    }
    
    // 初始化WebSocket服务器
    g_websocket_server = std::make_unique<WebSocketServer>(config.websocket_port);
    
    // 设置区域配置处理器
    g_websocket_server->setRegionConfigHandler([](std::vector<DetectionRegion>&& regions) {
        if (g_lidar_server) {
            g_lidar_server->getDetector().setRegions(std::move(regions));
            std::cout << "Updated detection regions" << std::endl;
        }
    });

    // 设置DBSCAN配置处理器
    g_websocket_server->setDBSCANConfigHandler([](const std::string& region_id, const DBSCANConfig& config) {
        if (g_lidar_server) {
            g_lidar_server->getDetector().updateDBSCANConfig(region_id, config);
            std::cout << "Updated DBSCAN config for region: " << (region_id.empty() ? "all" : region_id) << std::endl;
        }
    });

    // 设置交互面配置处理器
    g_websocket_server->setPlaneConfigHandler([](const std::string& region_id, const std::vector<InteractionPlane>& planes) {
        if (g_lidar_server) {
            g_lidar_server->getDetector().updateInteractionPlanes(region_id, planes);
            std::cout << "Updated interaction planes for region: " << (region_id.empty() ? "all" : region_id) << std::endl;
        }
    });

    // 设置投影配置处理器
    g_websocket_server->setProjectionConfigHandler([](const std::string& region_id, ProjectionMode mode, const vec3& radialCenter) {
        if (g_lidar_server) {
            g_lidar_server->getDetector().updateProjectionConfig(region_id, mode, radialCenter);
            std::cout << "Updated projection config for region: " << (region_id.empty() ? "all" : region_id) << std::endl;
        }
    });

    // 设置检测参数更新处理器（实时更新，不触发重新校准）
    g_websocket_server->setDetectionParamsHandler([](int min_neighbor_voxels) {
        if (g_lidar_server) {
            auto& regions = g_lidar_server->getDetector().getRegions();
            for (auto& region : regions) {
                region.setMinNeighborVoxels(min_neighbor_voxels);
            }
            std::cout << "Updated min_neighbor_voxels to " << min_neighbor_voxels << " for all regions" << std::endl;
        }
    });

    // 设置模拟控制回调
    g_websocket_server->setSimulationHandler([](bool start) {
        if (g_lidar_server) {
            if (start) {
                std::string csv_path = "f:/unilidar_art/backend/build/bin/raw_points.csv";
                g_lidar_server->startSimulation(csv_path);
            } else {
                g_lidar_server->stopSimulation();
            }
        }
    });

    // 设置连接模式变更回调
    g_websocket_server->setConnectionModeHandler([](ConnectionMode mode) {
        if (g_lidar_server) {
            g_lidar_server->reconnect(mode);
        }
    });

    // 设置获取连接状态回调
    g_websocket_server->setGetConnectionStatusHandler([]() {
        if (g_lidar_server) {
            g_lidar_server->broadcastConnectionStatus();
        }
    });

    // 设置请求保存配置回调
    g_websocket_server->setRequestSavedConfigHandler([]() {
        if (g_websocket_server) {
            // 尝试加载保存的配置
            try {
                // 检查是否有保存的区域配置
                std::ifstream region_file = openIfstreamUtf8(getConfigPath("region_config.json"));
                if (!region_file.good()) {
                    // 没有保存的配置
                    json response;
                    response["type"] = "saved_config";
                    response["has_config"] = false;
                    g_websocket_server->broadcast(response.dump());
                    std::cout << "[Main] No saved config found" << std::endl;
                    return;
                }

                // 检查是否有校准数据（必须同时存在才算有效配置）
                std::ifstream calib_file = openIfstreamUtf8(getConfigPath("calibration_data.json"));
                if (!calib_file.good()) {
                    region_file.close();
                    // 只有 region_config 没有 calibration_data，视为无效配置
                    json response;
                    response["type"] = "saved_config";
                    response["has_config"] = false;
                    response["message"] = "Incomplete config (missing calibration data)";
                    g_websocket_server->broadcast(response.dump());
                    std::cout << "[Main] Incomplete config - missing calibration data" << std::endl;
                    return;
                }

                json region_config;
                region_file >> region_config;
                region_file.close();

                json calibration_data;
                calib_file >> calibration_data;
                calib_file.close();

                // 构建响应（两个文件都存在）
                json response;
                response["type"] = "saved_config";
                response["has_config"] = true;
                response["region_config"] = region_config;
                response["has_calibration"] = true;
                response["calibration_data"] = calibration_data;

                g_websocket_server->broadcast(response.dump());
                std::cout << "[Main] Sent saved config with calibration data" << std::endl;
            } catch (const std::exception& e) {
                std::cerr << "[Main] Failed to load saved config: " << e.what() << std::endl;
                json response;
                response["type"] = "saved_config";
                response["has_config"] = false;
                response["error"] = e.what();
                g_websocket_server->broadcast(response.dump());
            }
        }
    });

    // 设置清除校准数据回调
    g_websocket_server->setClearCalibrationHandler([]() {
        // 删除校准数据文件
        removeFileUtf8(getConfigPath("calibration_data.json"));
        std::cout << "[Main] Calibration data cleared" << std::endl;

        // 同时删除区域配置文件
        removeFileUtf8(getConfigPath("region_config.json"));
        std::cout << "[Main] Region config cleared" << std::endl;

        // 清除检测器中的区域
        if (g_lidar_server) {
            g_lidar_server->getDetector().clearRegions();
        }
    });

    // 设置连接状态广播回调
    g_lidar_server->setConnectionStatusCallback([](const std::string& message) {
        if (g_websocket_server) {
            g_websocket_server->broadcast(message);
        }
    });

    // 设置点云回调
    g_lidar_server->setPointCloudCallback([](const PointCloudUnitree& cloud, const std::unordered_set<size_t>& intrusion_indices, const std::vector<vec3>& projection_points, float motion_intensity, int cluster_count, float avg_motion_intensity, float max_motion_intensity, const std::vector<vec3>& cluster_bbox_mins, const std::vector<vec3>& cluster_bbox_maxs) {
        // 归一化投影点（WebSocket和OSC共用）
        std::vector<vec3> normalized_projection;
        if (!projection_points.empty()) {
            normalized_projection = normalizeProjectionPoints(projection_points, g_current_projection_mode);
        }

        if (g_websocket_server) {
            // 发送归一化后的投影点和运动强度给前端
            g_websocket_server->broadcastPointCloud(cloud, intrusion_indices, normalized_projection, 1.0f, motion_intensity, cluster_count, avg_motion_intensity, max_motion_intensity, cluster_bbox_mins, cluster_bbox_maxs);
        }

        // 通过OSC发送投影点给TouchDesigner
        if (g_osc_sender && g_osc_sender->isInitialized()) {
            static int osc_frame_counter = 0;
            static int heartbeat_counter = 0;
            osc_frame_counter++;

            // 每30帧发送一次心跳
            if (osc_frame_counter % 30 == 0) {
                OSCMessage heartbeat(g_osc_address + "/heartbeat");
                heartbeat.addInt(heartbeat_counter);
                g_osc_sender->send(heartbeat);
                heartbeat_counter = (heartbeat_counter + 1) % 3600;  // 0-3599循环
            }

            // 发送人均运动强度
            OSCMessage avg_intensity_msg(g_osc_address + "/avg_motion_intensity");
            avg_intensity_msg.addFloat(avg_motion_intensity);
            g_osc_sender->send(avg_intensity_msg);

            // 发送当前最强运动强度（所有人中运动最剧烈的那个人的强度）
            OSCMessage max_intensity_msg(g_osc_address + "/max_motion_intensity");
            max_intensity_msg.addFloat(max_motion_intensity);
            g_osc_sender->send(max_intensity_msg);

            // 暂时注释掉投影点OSC发送，只发送运动强度
            // // 总是发送投影点（包括空的情况，让TD知道清空）
            // g_osc_sender->sendProjectionPoints(g_osc_address, normalized_projection, g_current_projection_mode);

            // // 调试输出（每50帧打印一次）
            // if (osc_frame_counter % 50 == 0 && !normalized_projection.empty()) {
            //     std::cout << "[OSC] Sending " << normalized_projection.size() << " projection points" << std::endl;
            // }
        }
    });
    
    // 设置入侵检测回调
    g_lidar_server->setIntrusionCallback([](const std::vector<IntrusionEvent>& events) {
        if (g_websocket_server) {
            g_websocket_server->broadcastIntrusionAlert(events);
        }
    });

    // 设置校准进度回调
    g_lidar_server->getDetector().setCalibrationProgressCallback(
        [](const std::string& region_id, int current, int total) {
            if (g_websocket_server) {
                g_websocket_server->broadcastCalibrationProgress(region_id, current, total);
            }
        });

    // 设置校准完成回调
    g_lidar_server->getDetector().setCalibrationCompleteCallback(
        [](const std::string& region_id, int baseline_count) {
            if (g_websocket_server) {
                g_websocket_server->broadcastCalibrationComplete(region_id, baseline_count);
            }

            // 检查是否所有区域都已校准完成，如果是则保存校准数据
            if (g_lidar_server && g_lidar_server->getDetector().allRegionsCalibrated()) {
                // 保存校准数据到文件
                try {
                    json calibration_data = g_lidar_server->getDetector().calibrationDataToJson();

                    std::string calib_path = getConfigPath("calibration_data.json");
                    std::ofstream file = openOfstreamUtf8(calib_path);
                    file << calibration_data.dump(2);
                    file.close();

                    std::cout << "[Main] Calibration data saved to " << calib_path << std::endl;
                } catch (const std::exception& e) {
                    std::cerr << "[Main] Failed to save calibration data: " << e.what() << std::endl;
                }
            }
        });
    
    // 启动服务
    g_websocket_server->start();
    g_lidar_server->start();

    // 初始化OSC发送器
    g_osc_sender = std::make_unique<OSCSender>();
    if (g_osc_sender->initialize(g_osc_target_ip, g_osc_target_port)) {
        std::cout << "[OSC] Ready to send to TouchDesigner" << std::endl;
    }

    // 自动加载保存的配置（启动时）
    std::thread([]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(500));

        if (autoLoadSavedConfig()) {
            std::cout << "[AutoLoad] Configuration loaded successfully" << std::endl;
            std::cout << "[AutoLoad] Detection is now active (no frontend needed)" << std::endl;
        } else {
            std::cout << "[AutoLoad] No saved config, waiting for frontend..." << std::endl;
        }

        if (g_websocket_server) {
            g_websocket_server->broadcastServerReady();
        }
    }).detach();

    std::cout << "\nServer is running. Press Ctrl+C to stop.\n" << std::endl;
    
    // 主循环
    while (true) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }
    
    return 0;
    
    } catch (const std::exception& e) {
        std::cerr << "Exception: " << e.what() << std::endl;
        return 1;
    } catch (...) {
        std::cerr << "Unknown exception" << std::endl;
        return 1;
    }
}
