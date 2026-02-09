#include "i18n.h"

I18n& I18n::instance() {
    static I18n instance;
    return instance;
}

I18n::I18n() {
    // English translations (default)
    en_strings_ = {
        // Window titles
        {TK::WINDOW_TITLE, "UniLiDAR Art Control Panel"},
        {TK::SETTINGS_TITLE, "Backend Settings"},

        // Status panel
        {TK::BACKEND_STATUS, "Backend Status"},
        {TK::LIDAR_STATUS, "LiDAR Status"},
        {TK::OSC_STATUS, "Projection/OSC"},
        {TK::QUICK_ACTIONS, "Quick Actions"},

        {TK::RUNNING, "[OK] Running"},
        {TK::STOPPED, "[--] Stopped"},
        {TK::TIME_LABEL, "Time: %s"},

        {TK::STOP, "Stop"},
        {TK::RESTART, "Restart"},

        // LiDAR status
        {TK::FPS_LABEL, "FPS: %.1f fps"},
        {TK::POINTS_LABEL, "Points: %d"},

        // OSC status
        {TK::NO_REGION_CONFIG, "[!] No region config"},
        {TK::NOT_CALIBRATED, "[!] Not calibrated"},
        {TK::PROJECTION_DISABLED, "[!] Projection disabled"},
        {TK::SENDING_OK, "[OK] Sending normally"},
        {TK::SENT_FRAMES, "Sent: %d frames"},
        {TK::WAITING_INTRUSION, "[--] Waiting for intrusion"},
        {TK::NOT_INITIALIZED, "[--] Not initialized"},
        {TK::MODE_LABEL, "Mode: %s"},

        // Quick actions
        {TK::OPEN_VISUALIZATION, "Open Visualization Page"},
        {TK::SETTINGS, "Settings..."},

        // Log panel
        {TK::LOG_TITLE, "Log (%zu/1000)"},
        {TK::ENABLE_LOG, "Enable Log"},
        {TK::AUTO_SCROLL, "Auto Scroll"},
        {TK::CLEAR, "Clear"},
        {TK::COPY_ALL, "Copy All"},
        {TK::LOG_DISABLED, "(Log disabled to save resources)"},

        // Settings
        {TK::CONNECTION_SETTINGS, "Connection Settings"},
        {TK::CONNECTION_MODE, "Connection Mode"},
        {TK::SERIAL_PORT, "Serial Port"},
        {TK::UDP_PORT, "UDP Port"},

        {TK::PERFORMANCE_SETTINGS, "Performance Settings"},
        {TK::TARGET_FPS, "Target FPS"},
        {TK::SAMPLE_RATE, "Sample Rate"},

        {TK::OSC_SETTINGS, "OSC Settings"},
        {TK::TARGET_IP, "Target IP"},
        {TK::PORT, "Port"},
        {TK::ADDRESS, "Address"},

        {TK::WEBSOCKET_SETTINGS, "WebSocket Settings"},

        {TK::CANCEL, "Cancel"},
        {TK::SAVE_RESTART, "Save & Restart Backend"},

        // Status bar
        {TK::WS_CLIENTS, "WebSocket Clients: %d    Uptime: %s"},
        {TK::UPTIME, "Uptime"},

        // LiDAR connection status
        {TK::CONNECTED_UDP, "Connected (UDP)"},
        {TK::CONNECTED_SERIAL, "Connected (Serial)"},
        {TK::DISCONNECTED, "Disconnected"},
        {TK::DATA_TIMEOUT, "Data Timeout (Check cable/LiDAR)"},
        {TK::UDP_FAILED, "UDP Failed (Check cable/IP)"},
        {TK::SERIAL_FAILED, "Serial Failed (Check port/usage)"},
        {TK::ALL_FAILED, "All connection methods failed"},
        {TK::TRYING_UDP, "Trying UDP connection..."},
        {TK::TRYING_SERIAL, "Trying Serial connection..."},
        {TK::RECEIVING, "Receiving"},
        {TK::TIMEOUT, "Timeout"},
        {TK::FAILED, "Failed"},
        {TK::IN_PROGRESS, "In Progress"},
        {TK::DATA_RECOVERED, "Data Recovered"},

        // Log messages
        {TK::HTTP_STARTED, "HTTP server started: http://localhost:5173"},
        {TK::HTTP_FAILED, "HTTP server failed to start"},
        {TK::BACKEND_EXITED, "Backend process exited"},
        {TK::STARTING_BACKEND, "Starting backend: "},
        {TK::BACKEND_STARTED, "Backend started successfully"},
        {TK::BACKEND_START_FAILED, "Backend failed to start"},
        {TK::STOPPING_BACKEND, "Stopping backend..."},
        {TK::BACKEND_STOPPED, "Backend stopped"},
        {TK::HTTP_NOT_RUNNING, "HTTP server not running"},
        {TK::OPENING_PAGE, "Opening visualization page: "},
        {TK::BROWSER_FAILED, "Failed to open browser"},
        {TK::SETTINGS_SAVED, "Settings saved to "},
        {TK::SETTINGS_SAVE_FAILED, "Failed to save settings to "},
        {TK::CONFIG_NOT_FOUND, "Config file not found, using defaults"},
        {TK::CONFIG_LOADED, "Config file loaded"}
    };

    // Chinese translations
    zh_strings_ = {
        // Window titles
        {TK::WINDOW_TITLE, "UniLiDAR Art 监控面板"},
        {TK::SETTINGS_TITLE, "后端设置"},

        // Status panel
        {TK::BACKEND_STATUS, "后端状态"},
        {TK::LIDAR_STATUS, "雷达状态"},
        {TK::OSC_STATUS, "投影/OSC"},
        {TK::QUICK_ACTIONS, "快捷操作"},

        {TK::RUNNING, "[OK] 运行中"},
        {TK::STOPPED, "[--] 已停止"},
        {TK::TIME_LABEL, "时间: %s"},

        {TK::STOP, "停止"},
        {TK::RESTART, "重启"},

        // LiDAR status
        {TK::FPS_LABEL, "帧率: %.1f fps"},
        {TK::POINTS_LABEL, "点数: %d"},

        // OSC status
        {TK::NO_REGION_CONFIG, "[!] 无区域配置"},
        {TK::NOT_CALIBRATED, "[!] 未校准"},
        {TK::PROJECTION_DISABLED, "[!] 投影未启用"},
        {TK::SENDING_OK, "[OK] 正常发送"},
        {TK::SENT_FRAMES, "已发送: %d 帧"},
        {TK::WAITING_INTRUSION, "[--] 等待入侵"},
        {TK::NOT_INITIALIZED, "[--] 未初始化"},
        {TK::MODE_LABEL, "模式: %s"},

        // Quick actions
        {TK::OPEN_VISUALIZATION, "打开可视化页面"},
        {TK::SETTINGS, "设置..."},

        // Log panel
        {TK::LOG_TITLE, "日志 (%zu/1000条)"},
        {TK::ENABLE_LOG, "启用日志"},
        {TK::AUTO_SCROLL, "自动滚动"},
        {TK::CLEAR, "清空"},
        {TK::COPY_ALL, "复制全部"},
        {TK::LOG_DISABLED, "(日志已禁用以节省资源)"},

        // Settings
        {TK::CONNECTION_SETTINGS, "连接设置"},
        {TK::CONNECTION_MODE, "连接模式"},
        {TK::SERIAL_PORT, "串口"},
        {TK::UDP_PORT, "UDP端口"},

        {TK::PERFORMANCE_SETTINGS, "性能设置"},
        {TK::TARGET_FPS, "目标帧率"},
        {TK::SAMPLE_RATE, "采样率"},

        {TK::OSC_SETTINGS, "OSC设置"},
        {TK::TARGET_IP, "目标IP"},
        {TK::PORT, "端口"},
        {TK::ADDRESS, "地址"},

        {TK::WEBSOCKET_SETTINGS, "WebSocket设置"},

        {TK::CANCEL, "取消"},
        {TK::SAVE_RESTART, "保存并重启后端"},

        // Status bar
        {TK::WS_CLIENTS, "WebSocket客户端: %d    运行时间: %s"},
        {TK::UPTIME, "运行时间"},

        // LiDAR connection status
        {TK::CONNECTED_UDP, "已连接 (UDP)"},
        {TK::CONNECTED_SERIAL, "已连接 (串口)"},
        {TK::DISCONNECTED, "未连接"},
        {TK::DATA_TIMEOUT, "数据超时 (检查网线/雷达)"},
        {TK::UDP_FAILED, "UDP连接失败 (检查网线/IP)"},
        {TK::SERIAL_FAILED, "串口连接失败 (检查端口/占用)"},
        {TK::ALL_FAILED, "所有连接方式失败"},
        {TK::TRYING_UDP, "正在尝试UDP连接..."},
        {TK::TRYING_SERIAL, "正在尝试串口连接..."},
        {TK::RECEIVING, "接收中"},
        {TK::TIMEOUT, "超时"},
        {TK::FAILED, "失败"},
        {TK::IN_PROGRESS, "正在"},
        {TK::DATA_RECOVERED, "数据恢复"},

        // Log messages
        {TK::HTTP_STARTED, "HTTP服务器已启动: http://localhost:5173"},
        {TK::HTTP_FAILED, "HTTP服务器启动失败"},
        {TK::BACKEND_EXITED, "后端进程已退出"},
        {TK::STARTING_BACKEND, "正在启动后端: "},
        {TK::BACKEND_STARTED, "后端启动成功"},
        {TK::BACKEND_START_FAILED, "后端启动失败"},
        {TK::STOPPING_BACKEND, "正在停止后端..."},
        {TK::BACKEND_STOPPED, "后端已停止"},
        {TK::HTTP_NOT_RUNNING, "HTTP服务器未运行"},
        {TK::OPENING_PAGE, "正在打开点云可视化页面: "},
        {TK::BROWSER_FAILED, "无法打开浏览器"},
        {TK::SETTINGS_SAVED, "设置已保存到 "},
        {TK::SETTINGS_SAVE_FAILED, "无法保存设置到 "},
        {TK::CONFIG_NOT_FOUND, "配置文件不存在，使用默认设置"},
        {TK::CONFIG_LOADED, "已加载配置文件"}
    };
}

void I18n::setLanguage(Language lang) {
    current_language_ = lang;
}

void I18n::toggleLanguage() {
    current_language_ = (current_language_ == Language::English)
        ? Language::Chinese : Language::English;
}

const char* I18n::get(const char* key) const {
    const auto& strings = (current_language_ == Language::English)
        ? en_strings_ : zh_strings_;

    auto it = strings.find(key);
    if (it != strings.end()) {
        return it->second.c_str();
    }
    return key;  // Fallback to key if not found
}
