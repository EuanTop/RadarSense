#pragma once

// 使用Windows版本的Unitree SDK实现
#include "unitree_lidar_reader_windows.h"
#include "detection_region.h"
#include "udp_receiver.h"
#include <string>
#include <memory>
#include <functional>
#include <atomic>
#include <thread>
#include <queue>
#include <mutex>
#include <condition_variable>

using namespace unitree_lidar_sdk;

// LiDAR 连接模式
enum class ConnectionMode {
    AUTO,      // 自动：先UDP后串口
    UDP,       // 仅UDP
    SERIAL     // 仅串口
};

// LiDAR 连接状态
enum class ConnectionStatus {
    DISCONNECTED,
    CONNECTING_UDP,
    CONNECTING_SERIAL,
    CONNECTED_UDP,
    CONNECTED_SERIAL,
    FAILED
};

struct ServerConfig {
    // 串口配置
    std::string serial_port = "COM8";
    uint32_t baudrate = 4000000;

    // UDP配置
    std::string lidar_ip = "192.168.55.62";
    std::string local_ip = "192.168.55.100";
    unsigned short lidar_port = 6101;
    unsigned short local_port = 6201;

    // 连接模式
    ConnectionMode connection_mode = ConnectionMode::AUTO;

    // 其他配置
    uint32_t work_mode = 8;  // 串口模式
    int target_fps = 10;
    float sample_rate = 1.0f;  // 默认100%不降采样
    int websocket_port = 8080;
};

class LidarServer {
public:
    explicit LidarServer(const ServerConfig& config);
    ~LidarServer();

    bool initialize();
    void start();
    void stop();

    // 历史数据模拟
    void startSimulation(const std::string& csv_path);
    void stopSimulation();
    bool isSimulating() const { return simulating_; }

    // 回调函数：当有新点云数据时调用
    void setPointCloudCallback(std::function<void(const PointCloudUnitree&, const std::unordered_set<size_t>&, const std::vector<vec3>&, float, int, float, float, const std::vector<vec3>&, const std::vector<vec3>&)> callback);

    // 入侵检测回调
    void setIntrusionCallback(std::function<void(const std::vector<IntrusionEvent>&)> callback);

    // 获取统计信息
    int getReceivedFrameCount() const { return frame_count_; }
    int getSentFrameCount() const { return sent_count_; }

    // 入侵检测管理
    IntrusionDetector& getDetector() { return intrusion_detector_; }

    // LiDAR 连接状态管理
    ConnectionStatus getConnectionStatus() const { return connection_status_; }
    std::string getConnectionStatusString() const;
    bool reconnect(ConnectionMode mode);
    void broadcastConnectionStatus();

    // 设置 WebSocket 广播回调
    void setConnectionStatusCallback(std::function<void(const std::string&)> callback) {
        connection_status_callback_ = callback;
    }

private:
    void lidarThread();
    void lidarThreadUDP();  // 新增：UDP模式的线程
    void simulationThread(const std::string& csv_path);
    PointCloudUnitree downsampleCloud(const PointCloudUnitree& cloud);
    void analyzeAndLogPacket(const PointCloudUnitree& cloud);
    void performDataAnalysis();
    void processPointCloud(const PointCloudUnitree& cloud);  // 新增：统一处理点云

    ServerConfig config_;
    UnitreeLidarReader* lidar_reader_;  // 使用官方SDK接口（串口模式）
    std::unique_ptr<UDPReceiver> udp_receiver_;  // 新增：自定义UDP接收器
    std::function<void(const PointCloudUnitree&, const std::unordered_set<size_t>&, const std::vector<vec3>&, float, int, float, float, const std::vector<vec3>&, const std::vector<vec3>&)> cloud_callback_;
    std::function<void(const std::vector<IntrusionEvent>&)> intrusion_callback_;
    std::function<void(const std::string&)> connection_status_callback_;  // 连接状态广播回调

    IntrusionDetector intrusion_detector_;  // 入侵检测器

    std::atomic<bool> running_;
    std::atomic<bool> simulating_;
    std::thread lidar_thread_;
    std::thread simulation_thread_;

    std::atomic<int> frame_count_;
    std::atomic<int> sent_count_;

    double last_send_time_;

    // 数据采集相关
    bool data_collection_enabled_;
    int collected_packets_;
    std::ofstream data_log_file_;

    // LiDAR 连接状态
    ConnectionStatus connection_status_ = ConnectionStatus::DISCONNECTED;
    std::string connection_error_;

    // UDP点云队列（用于从UDP回调传递数据到处理线程）
    std::queue<PointCloudUnitree> udp_cloud_queue_;
    std::mutex udp_queue_mutex_;
    std::condition_variable udp_queue_cv_;
};

