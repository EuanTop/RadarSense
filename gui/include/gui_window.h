#pragma once

#include "log_buffer.h"
#include "process_manager.h"
#include "http_server.h"
#include <string>
#include <chrono>
#include <memory>

struct GLFWwindow;

// 设置数据结构
struct Settings {
    char connection_mode[32] = "auto";
    char serial_port[32] = "COM8";
    int udp_port = 12321;
    int target_fps = 30;
    float sample_rate = 1.0f;
    char osc_ip[64] = "127.0.0.1";
    int osc_port = 7000;
    char osc_address[64] = "/lidar/projection";
    int websocket_port = 8080;
};

// 状态数据结构
struct Status {
    bool backend_running = false;
    std::string lidar_status = "未连接";
    std::string connection_mode = "";
    float fps = 0.0f;
    int point_count = 0;
    int intrusion_count = 0;
    bool osc_initialized = false;
    std::string osc_target;
    int osc_sent_frames = 0;
    int ws_clients = 0;
    std::chrono::steady_clock::time_point start_time;
    std::chrono::steady_clock::time_point last_data_time;  // 最后收到数据的时间
    int frame_count = 0;  // 用于计算FPS
    std::chrono::steady_clock::time_point fps_start_time;  // FPS计算起始时间

    // 配置状态
    bool has_region_config = false;      // 是否有区域配置
    bool has_calibration = false;        // 是否有校准数据
    bool projection_enabled = false;     // 投影是否启用（非NONE模式）
    std::string projection_mode = "";    // 当前投影模式
};

class GUIWindow {
public:
    GUIWindow();
    ~GUIWindow();

    // 初始化窗口
    bool initialize(int width = 900, int height = 700);

    // 运行主循环
    void run();

    // 关闭窗口
    void shutdown();

private:
    // 渲染各个面板
    void renderStatusPanel();
    void renderControlPanel();
    void renderLogPanel();
    void renderSettingsPopup();
    void renderStatusBar();

    // 操作函数
    void startBackend();
    void stopBackend();
    void restartBackend();
    void openConfigPage();
    void saveSettings();
    void loadSettings();

    // 解析后端输出
    void parseBackendOutput(const std::string& output);

    // 获取运行时间字符串
    std::string getUptimeString() const;

    // 获取可执行文件路径
    std::string getExePath() const;

    GLFWwindow* window_ = nullptr;
    ProcessManager process_mgr_;
    LogBuffer log_buffer_;
    std::unique_ptr<SimpleHttpServer> http_server_;

    bool show_settings_ = false;
    bool auto_scroll_logs_ = true;
    bool logging_enabled_ = false;  // 日志开关（默认关闭）


    Status status_;
    Settings settings_;
    Settings temp_settings_;  // 设置弹窗中的临时设置

    std::string exe_dir_;  // 可执行文件所在目录
};
