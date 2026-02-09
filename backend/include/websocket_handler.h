#pragma once

#include <boost/beast/core.hpp>
#include <boost/beast/websocket.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <memory>
#include <set>
#include <mutex>
#include <thread>
#include <string>
#include <functional>
#include "unitree_lidar_sdk.h"
#include "detection_region.h"

// 前向声明连接模式枚举
enum class ConnectionMode;

namespace beast = boost::beast;
namespace http = beast::http;
namespace websocket = beast::websocket;
namespace net = boost::asio;
using tcp = net::ip::tcp;
using namespace unitree_lidar_sdk;

class WebSocketSession : public std::enable_shared_from_this<WebSocketSession> {
public:
    explicit WebSocketSession(tcp::socket socket);
    void start();
    void sendPointCloud(const std::string& json_data);
    void sendBinary(const std::vector<uint8_t>& binary_data);
    void sendMessage(const std::string& message);
    bool isConnected() const { return connected_; }

    // 设置消息处理回调
    void setMessageHandler(std::function<void(const std::string&)> handler) {
        message_handler_ = handler;
    }

private:
    void doAccept();
    void doRead();
    void onRead(beast::error_code ec, std::size_t bytes_transferred);

    websocket::stream<tcp::socket> ws_;
    beast::flat_buffer buffer_;
    std::mutex write_mutex_;
    bool connected_;
    std::function<void(const std::string&)> message_handler_;
};

class WebSocketServer {
public:
    explicit WebSocketServer(int port);
    ~WebSocketServer();

    void start();
    void stop();
    void broadcastPointCloud(const PointCloudUnitree& cloud, const std::unordered_set<size_t>& intrusion_indices, const std::vector<vec3>& projection_points, float sample_rate, float motion_intensity = 0.0f, int cluster_count = 0, float avg_motion_intensity = 0.0f, float max_motion_intensity = 0.0f, const std::vector<vec3>& cluster_bbox_mins = {}, const std::vector<vec3>& cluster_bbox_maxs = {});
    void broadcastIntrusionAlert(const std::vector<IntrusionEvent>& events);
    void broadcastCalibrationProgress(const std::string& region_id, int current, int total);
    void broadcastCalibrationComplete(const std::string& region_id, int baseline_count);
    
    // 设置区域配置回调
    void setRegionConfigHandler(std::function<void(std::vector<DetectionRegion>&&)> handler) {
        region_config_handler_ = handler;
    }

    // 设置DBSCAN配置回调
    void setDBSCANConfigHandler(std::function<void(const std::string&, const DBSCANConfig&)> handler) {
        dbscan_config_handler_ = handler;
    }

    // 设置交互面配置回调
    void setPlaneConfigHandler(std::function<void(const std::string&, const std::vector<InteractionPlane>&)> handler) {
        plane_config_handler_ = handler;
    }

    // 设置投影配置回调
    void setProjectionConfigHandler(std::function<void(const std::string&, ProjectionMode, const vec3&)> handler) {
        projection_config_handler_ = handler;
    }

    // 设置模拟控制回调
    void setSimulationHandler(std::function<void(bool)> handler) {
        simulation_handler_ = handler;
    }

    // 设置连接模式变更回调
    void setConnectionModeHandler(std::function<void(ConnectionMode)> handler) {
        connection_mode_handler_ = handler;
    }

    // 设置获取连接状态回调
    void setGetConnectionStatusHandler(std::function<void()> handler) {
        get_connection_status_handler_ = handler;
    }

    // 设置请求保存配置回调
    void setRequestSavedConfigHandler(std::function<void()> handler) {
        request_saved_config_handler_ = handler;
    }

    // 设置清除校准数据回调
    void setClearCalibrationHandler(std::function<void()> handler) {
        clear_calibration_handler_ = handler;
    }

    // 设置检测参数更新回调（实时更新，不触发重新校准）
    void setDetectionParamsHandler(std::function<void(int)> handler) {
        detection_params_handler_ = handler;
    }

    // 广播消息到所有客户端
    void broadcast(const std::string& message);

    // 发送服务器就绪通知
    void broadcastServerReady();

    // 发送保存的配置
    void sendSavedConfig(const json& config);

    int getClientCount() const;

private:
    void doAccept();
    void cleanupDisconnected();
    void handleClientMessage(const std::string& message);
    std::string cloudToJson(const PointCloudUnitree& cloud, float sample_rate);
    std::vector<uint8_t> cloudToBinary(const PointCloudUnitree& cloud, const std::unordered_set<size_t>& intrusion_indices, const std::vector<vec3>& projection_points, float sample_rate, float motion_intensity, int cluster_count, float avg_motion_intensity, const std::vector<vec3>& cluster_bbox_mins = {}, const std::vector<vec3>& cluster_bbox_maxs = {});
    void writeHistory(const std::string& json_data);

    net::io_context io_context_;
    tcp::acceptor acceptor_;
    std::set<std::shared_ptr<WebSocketSession>> sessions_;
    mutable std::mutex sessions_mutex_;
    std::thread io_thread_;
    bool running_;

    std::function<void(std::vector<DetectionRegion>&&)> region_config_handler_;
    std::function<void(const std::string&, const DBSCANConfig&)> dbscan_config_handler_;
    std::function<void(const std::string&, const std::vector<InteractionPlane>&)> plane_config_handler_;
    std::function<void(const std::string&, ProjectionMode, const vec3&)> projection_config_handler_;
    std::function<void(bool)> simulation_handler_;
    std::function<void(ConnectionMode)> connection_mode_handler_;
    std::function<void()> get_connection_status_handler_;
    std::function<void()> request_saved_config_handler_;
    std::function<void()> clear_calibration_handler_;
    std::function<void(int)> detection_params_handler_;

    // 历史记录
    std::mutex history_mutex_;
    size_t history_frame_count_;
    size_t history_max_frames_;
};
