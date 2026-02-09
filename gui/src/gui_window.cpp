#include "gui_window.h"
#include "i18n.h"

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#include <GLFW/glfw3.h>

#include <fstream>
#include <sstream>
#include <regex>
#include <filesystem>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#else
#include <unistd.h>
#endif

// 错误回调
static void glfw_error_callback(int error, const char* description) {
    fprintf(stderr, "GLFW Error %d: %s\n", error, description);
}

GUIWindow::GUIWindow() {
    log_buffer_.setMaxEntries(1000);
}

GUIWindow::~GUIWindow() {
    shutdown();
}

bool GUIWindow::initialize(int width, int height) {
    // 获取可执行文件目录
    exe_dir_ = getExePath();

    // 设置错误回调
    glfwSetErrorCallback(glfw_error_callback);

    // 初始化 GLFW
    if (!glfwInit()) {
        return false;
    }

    // GL 3.0 + GLSL 130
    const char* glsl_version = "#version 130";
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);

    // 创建窗口
    window_ = glfwCreateWindow(width, height, TR(TK::WINDOW_TITLE), nullptr, nullptr);
    if (!window_) {
        glfwTerminate();
        return false;
    }

    glfwMakeContextCurrent(window_);
    glfwSwapInterval(1);  // 启用垂直同步

    // 初始化 ImGui
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    // 设置中文字体
    io.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/msyh.ttc", 24.0f, nullptr,
                                  io.Fonts->GetGlyphRangesChineseFull());

    // 设置样式
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 5.0f;
    style.FrameRounding = 3.0f;
    style.ScrollbarRounding = 3.0f;

    // 初始化平台/渲染器后端
    ImGui_ImplGlfw_InitForOpenGL(window_, true);
    ImGui_ImplOpenGL3_Init(glsl_version);

    // 加载设置
    loadSettings();

    // 启动内置HTTP服务器（提供前端静态文件）
    http_server_ = std::make_unique<SimpleHttpServer>();
    std::string web_root = exe_dir_ + "/web";
    if (http_server_->start(5173, web_root)) {
        if (logging_enabled_) log_buffer_.info(TR(TK::HTTP_SERVER_STARTED));
    } else {
        if (logging_enabled_) log_buffer_.error(TR(TK::HTTP_SERVER_FAILED));
    }

    // 自动启动后端
    startBackend();

    return true;
}

void GUIWindow::run() {
    while (!glfwWindowShouldClose(window_)) {
        glfwPollEvents();

        // 读取后端输出
        if (status_.backend_running) {
            std::string output = process_mgr_.readBackendOutput();
            if (!output.empty()) {
                parseBackendOutput(output);
            }

            // 检查后端是否仍在运行
            if (!process_mgr_.isBackendRunning()) {
                status_.backend_running = false;
                if (logging_enabled_) log_buffer_.warn(TR(TK::BACKEND_EXITED));
            }

            // 检查LiDAR连接超时（5秒无数据视为断开）
            if (status_.lidar_status.find(TR(TK::CONNECTED)) != std::string::npos ||
                status_.lidar_status.find(TR(TK::DATA_RECOVERED)) != std::string::npos ||
                status_.lidar_status.find(TR(TK::RECEIVING)) != std::string::npos) {
                auto now = std::chrono::steady_clock::now();
                auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
                    now - status_.last_data_time).count();
                if (elapsed > 5) {
                    status_.lidar_status = TR(TK::DATA_TIMEOUT);
                    status_.fps = 0.0f;
                }
            }
        }

        // 开始新帧
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        // 创建主窗口（全屏）
        ImGuiViewport* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(viewport->Pos);
        ImGui::SetNextWindowSize(viewport->Size);

        ImGuiWindowFlags window_flags = ImGuiWindowFlags_NoTitleBar |
                                        ImGuiWindowFlags_NoResize |
                                        ImGuiWindowFlags_NoMove |
                                        ImGuiWindowFlags_NoCollapse |
                                        ImGuiWindowFlags_NoBringToFrontOnFocus;

        ImGui::Begin("MainWindow", nullptr, window_flags);

        // 状态面板
        renderStatusPanel();

        ImGui::Spacing();

        // 控制面板
        renderControlPanel();

        ImGui::Spacing();

        // 日志面板
        renderLogPanel();

        // 状态栏
        renderStatusBar();

        ImGui::End();

        // 设置弹窗
        if (show_settings_) {
            renderSettingsPopup();
        }

        // 渲染
        ImGui::Render();
        int display_w, display_h;
        glfwGetFramebufferSize(window_, &display_w, &display_h);
        glViewport(0, 0, display_w, display_h);
        glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        glfwSwapBuffers(window_);
    }
}

void GUIWindow::shutdown() {
    // 停止后端
    stopBackend();

    // 停止内置HTTP服务器
    if (http_server_) {
        http_server_->stop();
        http_server_.reset();
    }

    // 清理 ImGui
    if (window_) {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();

        glfwDestroyWindow(window_);
        glfwTerminate();
        window_ = nullptr;
    }
}

void GUIWindow::renderStatusPanel() {
    float panel_width = (ImGui::GetContentRegionAvail().x - 30) / 4;  // 4列布局
    float panel_height = 140;  // 固定高度，确保内容完全显示

    // 第一列：后端状态
    ImGui::BeginChild("BackendStatus", ImVec2(panel_width, panel_height), true);
    ImGui::Text("%s", TR(TK::BACKEND_STATUS));
    ImGui::Separator();

    if (status_.backend_running) {
        ImGui::TextColored(ImVec4(0.0f, 1.0f, 0.0f, 1.0f), "%s", TR(TK::STATUS_RUNNING));
        ImGui::Text("%s: %s", TR(TK::TIME), getUptimeString().c_str());
    } else {
        ImGui::TextColored(ImVec4(1.0f, 0.0f, 0.0f, 1.0f), "%s", TR(TK::STATUS_STOPPED));
    }

    if (ImGui::Button(TR(TK::STOP), ImVec2(60, 0))) {
        stopBackend();
    }
    ImGui::SameLine();
    if (ImGui::Button(TR(TK::RESTART), ImVec2(60, 0))) {
        restartBackend();
    }

    ImGui::EndChild();

    ImGui::SameLine();

    // 第二列：雷达状态
    ImGui::BeginChild("LidarStatus", ImVec2(panel_width, panel_height), true);
    ImGui::Text("%s", TR(TK::LIDAR_STATUS));
    ImGui::Separator();

    if (status_.lidar_status.find(TR(TK::CONNECTED)) != std::string::npos ||
        status_.lidar_status.find(TR(TK::DATA_RECOVERED)) != std::string::npos) {
        ImGui::TextColored(ImVec4(0.0f, 1.0f, 0.0f, 1.0f), "[OK] %s", status_.lidar_status.c_str());
    } else if (status_.lidar_status.find(TR(TK::TIMEOUT)) != std::string::npos ||
               status_.lidar_status.find(TR(TK::FAILED)) != std::string::npos) {
        ImGui::TextColored(ImVec4(1.0f, 0.0f, 0.0f, 1.0f), "[!!] %s", status_.lidar_status.c_str());
    } else if (status_.lidar_status.find(TR(TK::TRYING)) != std::string::npos ||
               status_.lidar_status.find(TR(TK::RECEIVING)) != std::string::npos) {
        ImGui::TextColored(ImVec4(1.0f, 1.0f, 0.0f, 1.0f), "[..] %s", status_.lidar_status.c_str());
    } else {
        ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "[--] %s", status_.lidar_status.c_str());
    }

    ImGui::Text("%s: %.1f fps", TR(TK::FPS), status_.fps);
    ImGui::Text("%s: %d", TR(TK::POINT_COUNT), status_.point_count);

    ImGui::EndChild();

    ImGui::SameLine();

    // 第三列：OSC状态
    ImGui::BeginChild("OSCStatus", ImVec2(panel_width, panel_height), true);
    ImGui::Text("%s", TR(TK::PROJECTION_OSC));
    ImGui::Separator();

    // 显示配置状态警告
    if (!status_.has_region_config) {
        ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.0f, 1.0f), "%s", TR(TK::NO_REGION_CONFIG));
    } else if (!status_.has_calibration) {
        ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.0f, 1.0f), "%s", TR(TK::NOT_CALIBRATED));
    } else if (!status_.projection_enabled) {
        ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.0f, 1.0f), "%s", TR(TK::PROJECTION_DISABLED));
    } else if (status_.osc_sent_frames > 0) {
        // 只有实际发送了帧才显示"正常发送"
        ImGui::TextColored(ImVec4(0.0f, 1.0f, 0.0f, 1.0f), "%s", TR(TK::SENDING_OK));
        ImGui::Text("%s: %d", TR(TK::FRAMES_SENT), status_.osc_sent_frames);
    } else if (status_.osc_initialized) {
        // OSC已初始化但还没发送过帧，等待入侵
        ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "%s", TR(TK::WAITING_INTRUSION));
    } else {
        ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "%s", TR(TK::NOT_INITIALIZED));
    }

    if (!status_.projection_mode.empty()) {
        ImGui::Text("%s: %s", TR(TK::MODE), status_.projection_mode.c_str());
    }

    ImGui::EndChild();

    ImGui::SameLine();

    // 第四列：快捷操作
    ImGui::BeginChild("QuickActions", ImVec2(panel_width, panel_height), true);
    ImGui::Text("%s", TR(TK::QUICK_ACTIONS));
    ImGui::Separator();

    if (ImGui::Button(TR(TK::OPEN_VISUALIZATION), ImVec2(-1, 0))) {
        openConfigPage();
    }

    if (ImGui::Button(TR(TK::SETTINGS), ImVec2(-1, 0))) {
        temp_settings_ = settings_;
        show_settings_ = true;
    }

    // 语言切换按钮
    const char* lang_btn = I18n::instance().getLanguage() == Language::English ? "中文" : "English";
    if (ImGui::Button(lang_btn, ImVec2(-1, 0))) {
        if (I18n::instance().getLanguage() == Language::English) {
            I18n::instance().setLanguage(Language::Chinese);
        } else {
            I18n::instance().setLanguage(Language::English);
        }
    }

    ImGui::EndChild();
}

void GUIWindow::renderControlPanel() {
    // 控制面板已合并到状态面板中
}

void GUIWindow::renderLogPanel() {
    float log_height = ImGui::GetContentRegionAvail().y - 30;  // 留出状态栏空间

    ImGui::BeginChild("LogPanel", ImVec2(0, log_height), true);

    // 标题栏
    ImGui::Text("%s (%zu/1000)", TR(TK::LOG), log_buffer_.size());
    ImGui::SameLine();
    ImGui::Checkbox(TR(TK::ENABLE_LOG), &logging_enabled_);
    ImGui::SameLine();
    ImGui::Checkbox(TR(TK::AUTO_SCROLL), &auto_scroll_logs_);
    ImGui::SameLine();
    if (ImGui::Button(TR(TK::CLEAR))) {
        log_buffer_.clear();
    }
    ImGui::SameLine();
    if (ImGui::Button(TR(TK::COPY_ALL))) {
        // 将日志复制到剪贴板
        std::string all_logs;
        auto logs = log_buffer_.getLogs();
        for (const auto& entry : logs) {
            all_logs += "[" + entry.getTimeString() + "] [" + entry.getLevelString() + "] " + entry.message + "\n";
        }
        if (!all_logs.empty()) {
            ImGui::SetClipboardText(all_logs.c_str());
        }
    }

    ImGui::Separator();

    // 日志内容
    if (logging_enabled_) {
        ImGui::BeginChild("LogContent", ImVec2(0, 0), false, ImGuiWindowFlags_HorizontalScrollbar);

        auto logs = log_buffer_.getLogs();
        for (const auto& entry : logs) {
            ImVec4 color;
            switch (entry.level) {
                case LogLevel::LOG_INFO:
                    color = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
                    break;
                case LogLevel::LOG_WARN:
                    color = ImVec4(1.0f, 1.0f, 0.0f, 1.0f);
                    break;
                case LogLevel::LOG_ERROR:
                    color = ImVec4(1.0f, 0.3f, 0.3f, 1.0f);
                    break;
            }

            ImGui::TextColored(color, "[%s] [%s] %s",
                              entry.getTimeString().c_str(),
                              entry.getLevelString(),
                              entry.message.c_str());
        }

        if (auto_scroll_logs_ && ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) {
            ImGui::SetScrollHereY(1.0f);
        }

        ImGui::EndChild();
    } else {
        ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "(%s)", TR(TK::LOG_DISABLED));
    }

    ImGui::EndChild();
}

void GUIWindow::renderSettingsPopup() {
    ImGui::SetNextWindowSize(ImVec2(400, 450), ImGuiCond_FirstUseEver);
    ImGui::Begin(TR(TK::BACKEND_SETTINGS), &show_settings_, ImGuiWindowFlags_NoCollapse);

    // 连接设置
    if (ImGui::CollapsingHeader(TR(TK::CONNECTION_SETTINGS), ImGuiTreeNodeFlags_DefaultOpen)) {
        const char* modes[] = { "auto", "udp", "serial" };
        static int current_mode = 0;
        for (int i = 0; i < 3; i++) {
            if (strcmp(temp_settings_.connection_mode, modes[i]) == 0) {
                current_mode = i;
                break;
            }
        }
        if (ImGui::Combo(TR(TK::CONNECTION_MODE), &current_mode, modes, 3)) {
            strcpy(temp_settings_.connection_mode, modes[current_mode]);
        }

        ImGui::InputText(TR(TK::SERIAL_PORT), temp_settings_.serial_port, sizeof(temp_settings_.serial_port));
        ImGui::InputInt(TR(TK::UDP_PORT), &temp_settings_.udp_port);
    }

    // 性能设置
    if (ImGui::CollapsingHeader(TR(TK::PERFORMANCE_SETTINGS), ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::SliderInt(TR(TK::TARGET_FPS), &temp_settings_.target_fps, 1, 60);
        ImGui::SliderFloat(TR(TK::SAMPLE_RATE), &temp_settings_.sample_rate, 0.1f, 1.0f, "%.2f");
    }

    // OSC设置
    if (ImGui::CollapsingHeader(TR(TK::OSC_SETTINGS), ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::InputText(TR(TK::TARGET_IP), temp_settings_.osc_ip, sizeof(temp_settings_.osc_ip));
        ImGui::InputInt(TR(TK::PORT), &temp_settings_.osc_port);
        ImGui::InputText(TR(TK::ADDRESS), temp_settings_.osc_address, sizeof(temp_settings_.osc_address));
    }

    // WebSocket设置
    if (ImGui::CollapsingHeader(TR(TK::WEBSOCKET_SETTINGS), ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::InputInt(TR(TK::PORT), &temp_settings_.websocket_port);
    }

    ImGui::Separator();

    // 按钮
    if (ImGui::Button(TR(TK::CANCEL), ImVec2(120, 0))) {
        show_settings_ = false;
    }
    ImGui::SameLine();
    if (ImGui::Button(TR(TK::SAVE_AND_RESTART), ImVec2(180, 0))) {
        settings_ = temp_settings_;
        saveSettings();
        show_settings_ = false;
        restartBackend();
    }

    ImGui::End();
}

void GUIWindow::renderStatusBar() {
    ImGui::Separator();
    ImGui::Text("%s: %d    %s: %s",
                TR(TK::WS_CLIENTS), status_.ws_clients,
                TR(TK::UPTIME), getUptimeString().c_str());
}

void GUIWindow::startBackend() {
    if (status_.backend_running) {
        return;
    }

    std::string exe_path = exe_dir_ + "/lidar_server.exe";

    // 构建参数
    std::vector<std::string> args;
    args.push_back("--" + std::string(settings_.connection_mode));

    if (strcmp(settings_.connection_mode, "serial") == 0 ||
        strcmp(settings_.connection_mode, "auto") == 0) {
        args.push_back("--port");
        args.push_back(settings_.serial_port);
    }

    args.push_back("--fps");
    args.push_back(std::to_string(settings_.target_fps));

    args.push_back("--sample-rate");
    args.push_back(std::to_string(settings_.sample_rate));

    args.push_back("--websocket-port");
    args.push_back(std::to_string(settings_.websocket_port));

    args.push_back("--osc-ip");
    args.push_back(settings_.osc_ip);

    args.push_back("--osc-port");
    args.push_back(std::to_string(settings_.osc_port));

    if (logging_enabled_) log_buffer_.info(std::string(TR(TK::STARTING_BACKEND)) + exe_path);

    if (process_mgr_.startBackend(exe_path, args)) {
        status_.backend_running = true;
        status_.start_time = std::chrono::steady_clock::now();
        status_.last_data_time = std::chrono::steady_clock::now();
        status_.fps_start_time = std::chrono::steady_clock::now();
        status_.frame_count = 0;
        if (logging_enabled_) log_buffer_.info(TR(TK::BACKEND_START_SUCCESS));
    } else {
        if (logging_enabled_) log_buffer_.error(TR(TK::BACKEND_START_FAILED));
    }
}

void GUIWindow::stopBackend() {
    if (!status_.backend_running) {
        return;
    }

    if (logging_enabled_) log_buffer_.info(TR(TK::STOPPING_BACKEND));
    process_mgr_.stopBackend();
    status_.backend_running = false;
    status_.lidar_status = TR(TK::NOT_CONNECTED);
    status_.osc_initialized = false;
    status_.fps = 0.0f;
    if (logging_enabled_) log_buffer_.info(TR(TK::BACKEND_STOPPED));
}

void GUIWindow::restartBackend() {
    stopBackend();
    startBackend();
}

void GUIWindow::openConfigPage() {
    std::string url = "http://localhost:5173";

    // 检查内置HTTP服务器是否运行
    if (!http_server_ || !http_server_->isRunning()) {
        if (logging_enabled_) log_buffer_.error(TR(TK::HTTP_SERVER_NOT_RUNNING));
        return;
    }

    if (logging_enabled_) log_buffer_.info(std::string(TR(TK::OPENING_VISUALIZATION)) + url);

    if (!ProcessManager::openInBrowser(url)) {
        if (logging_enabled_) log_buffer_.error(TR(TK::CANNOT_OPEN_BROWSER));
    }
}

void GUIWindow::saveSettings() {
    std::string config_path = exe_dir_ + "/config/config.json";

    // 简单的JSON写入
    std::ofstream file(config_path);
    if (file.is_open()) {
        file << "{\n";
        file << "  \"connection_mode\": \"" << settings_.connection_mode << "\",\n";
        file << "  \"serial_port\": \"" << settings_.serial_port << "\",\n";
        file << "  \"udp_port\": " << settings_.udp_port << ",\n";
        file << "  \"target_fps\": " << settings_.target_fps << ",\n";
        file << "  \"sample_rate\": " << settings_.sample_rate << ",\n";
        file << "  \"osc_ip\": \"" << settings_.osc_ip << "\",\n";
        file << "  \"osc_port\": " << settings_.osc_port << ",\n";
        file << "  \"osc_address\": \"" << settings_.osc_address << "\",\n";
        file << "  \"websocket_port\": " << settings_.websocket_port << "\n";
        file << "}\n";
        file.close();
        if (logging_enabled_) log_buffer_.info(std::string(TR(TK::SETTINGS_SAVED)) + config_path);
    } else {
        if (logging_enabled_) log_buffer_.error(std::string(TR(TK::CANNOT_SAVE_SETTINGS)) + config_path);
    }
}

void GUIWindow::loadSettings() {
    std::string config_path = exe_dir_ + "/config/config.json";

    std::ifstream file(config_path);
    if (!file.is_open()) {
        if (logging_enabled_) log_buffer_.warn(TR(TK::CONFIG_NOT_FOUND));
        return;
    }

    std::string content((std::istreambuf_iterator<char>(file)),
                        std::istreambuf_iterator<char>());
    file.close();

    // 简单的JSON解析（使用正则表达式）
    auto extractString = [&content](const std::string& key) -> std::string {
        std::regex re("\"" + key + "\"\\s*:\\s*\"([^\"]+)\"");
        std::smatch match;
        if (std::regex_search(content, match, re)) {
            return match[1].str();
        }
        return "";
    };

    auto extractInt = [&content](const std::string& key) -> int {
        std::regex re("\"" + key + "\"\\s*:\\s*(\\d+)");
        std::smatch match;
        if (std::regex_search(content, match, re)) {
            return std::stoi(match[1].str());
        }
        return 0;
    };

    auto extractFloat = [&content](const std::string& key) -> float {
        std::regex re("\"" + key + "\"\\s*:\\s*([\\d.]+)");
        std::smatch match;
        if (std::regex_search(content, match, re)) {
            return std::stof(match[1].str());
        }
        return 0.0f;
    };

    std::string mode = extractString("connection_mode");
    if (!mode.empty()) {
        strncpy(settings_.connection_mode, mode.c_str(), sizeof(settings_.connection_mode) - 1);
    }

    std::string port = extractString("serial_port");
    if (!port.empty()) {
        strncpy(settings_.serial_port, port.c_str(), sizeof(settings_.serial_port) - 1);
    }

    int udp = extractInt("udp_port");
    if (udp > 0) settings_.udp_port = udp;

    int fps = extractInt("target_fps");
    if (fps > 0) settings_.target_fps = fps;

    float rate = extractFloat("sample_rate");
    if (rate > 0) settings_.sample_rate = rate;

    std::string osc_ip = extractString("osc_ip");
    if (!osc_ip.empty()) {
        strncpy(settings_.osc_ip, osc_ip.c_str(), sizeof(settings_.osc_ip) - 1);
    }

    int osc_port = extractInt("osc_port");
    if (osc_port > 0) settings_.osc_port = osc_port;

    std::string osc_addr = extractString("osc_address");
    if (!osc_addr.empty()) {
        strncpy(settings_.osc_address, osc_addr.c_str(), sizeof(settings_.osc_address) - 1);
    }

    int ws_port = extractInt("websocket_port");
    if (ws_port > 0) settings_.websocket_port = ws_port;

    if (logging_enabled_) log_buffer_.info(TR(TK::CONFIG_LOADED));
}

void GUIWindow::parseBackendOutput(const std::string& output) {
    // 按行分割
    std::istringstream stream(output);
    std::string line;

    while (std::getline(stream, line)) {
        if (line.empty()) continue;

        // 添加到日志（如果启用）
        if (logging_enabled_) {
            LogLevel level = LogLevel::LOG_INFO;
            if (line.find("ERROR") != std::string::npos ||
                line.find("error") != std::string::npos ||
                line.find("Failed") != std::string::npos) {
                level = LogLevel::LOG_ERROR;
            } else if (line.find("WARNING") != std::string::npos ||
                       line.find("warning") != std::string::npos ||
                       line.find("Intrusion") != std::string::npos) {
                level = LogLevel::LOG_WARN;
            }

            log_buffer_.addLog(level, line);
        }

        // 解析状态信息
        if (line.find("UDP receiver initialized successfully") != std::string::npos ||
            line.find("LiDAR server started (UDP mode)") != std::string::npos) {
            status_.lidar_status = TR(TK::CONNECTED_UDP);
            status_.last_data_time = std::chrono::steady_clock::now();
            status_.fps_start_time = std::chrono::steady_clock::now();
            status_.frame_count = 0;
        } else if (line.find("Serial connection successful") != std::string::npos ||
                   line.find("LiDAR server started (Serial mode)") != std::string::npos) {
            status_.lidar_status = TR(TK::CONNECTED_SERIAL);
            status_.last_data_time = std::chrono::steady_clock::now();
            status_.fps_start_time = std::chrono::steady_clock::now();
            status_.frame_count = 0;
        } else if (line.find("UDP connection failed") != std::string::npos) {
            status_.lidar_status = TR(TK::UDP_FAILED);
        } else if (line.find("Serial connection failed") != std::string::npos ||
                   line.find("Failed to open serial") != std::string::npos) {
            status_.lidar_status = TR(TK::SERIAL_FAILED);
        } else if (line.find("All connection methods failed") != std::string::npos) {
            status_.lidar_status = TR(TK::ALL_CONNECTIONS_FAILED);
        } else if (line.find("Trying UDP connection") != std::string::npos) {
            status_.lidar_status = TR(TK::TRYING_UDP);
        } else if (line.find("Trying Serial connection") != std::string::npos) {
            status_.lidar_status = TR(TK::TRYING_SERIAL);
        }

        // 解析配置状态
        if (line.find("[AutoLoad] Loaded") != std::string::npos && line.find("regions") != std::string::npos) {
            status_.has_region_config = true;
        }
        if (line.find("[AutoLoad] Calibration data loaded") != std::string::npos) {
            status_.has_calibration = true;
        }
        if (line.find("[AutoLoad] Projection mode:") != std::string::npos) {
            // 提取投影模式
            size_t pos = line.find("Projection mode:");
            if (pos != std::string::npos) {
                status_.projection_mode = line.substr(pos + 17);
                // 去除首尾空格
                while (!status_.projection_mode.empty() && status_.projection_mode.front() == ' ')
                    status_.projection_mode.erase(0, 1);
                while (!status_.projection_mode.empty() && status_.projection_mode.back() == ' ')
                    status_.projection_mode.pop_back();
                status_.projection_enabled = (status_.projection_mode != "none" && !status_.projection_mode.empty());
            }
        }

        // 检测前端配置保存（实时更新配置状态）
        if (line.find("Received region configuration") != std::string::npos) {
            status_.has_region_config = true;
        }
        if (line.find("Saved configuration to config/region_config.json") != std::string::npos) {
            status_.has_region_config = true;
        }
        if (line.find("Calibration data saved") != std::string::npos) {
            status_.has_calibration = true;
        }
        // 检测投影模式更新
        if (line.find("Projection mode set to:") != std::string::npos ||
            line.find("projection_mode") != std::string::npos) {
            // 检测具体模式
            if (line.find("centroid") != std::string::npos) {
                status_.projection_mode = "centroid";
                status_.projection_enabled = true;
            } else if (line.find("boundary") != std::string::npos) {
                status_.projection_mode = "boundary";
                status_.projection_enabled = true;
            } else if (line.find("none") != std::string::npos) {
                status_.projection_mode = "none";
                status_.projection_enabled = false;
            }
        }

        // 检测警告消息
        if (line.find("[WARNING] No detection regions configured") != std::string::npos) {
            status_.has_region_config = false;
        }
        if (line.find("[WARNING] No calibration data found") != std::string::npos) {
            status_.has_calibration = false;
        }
        if (line.find("[WARNING] Projection mode is NONE") != std::string::npos ||
            line.find("[WARNING] No projection mode configured") != std::string::npos) {
            status_.projection_enabled = false;
        }

        // WebSocket客户端连接/断开
        if (line.find("New client connected") != std::string::npos) {
            status_.ws_clients++;
        } else if (line.find("Client disconnected") != std::string::npos ||
                   line.find("WebSocket closed by client") != std::string::npos) {
            if (status_.ws_clients > 0) status_.ws_clients--;
        }

        if (line.find("OSC") != std::string::npos &&
            (line.find("Ready") != std::string::npos ||
             line.find("initialized") != std::string::npos)) {
            status_.osc_initialized = true;
            status_.osc_target = std::string(settings_.osc_ip) + ":" +
                                std::to_string(settings_.osc_port);
        }

        // 检测UDP数据包接收
        if (line.find("[UDPReceiver]") != std::string::npos) {
            status_.last_data_time = std::chrono::steady_clock::now();

            // 检测周期性状态消息：[UDPReceiver] Status: received=X (+Y), invalid=Z (+W)
            // 只要收到状态消息，说明数据在正常接收，雷达已连接
            // invalid 只是统计信息（网络丢包等），不代表连接有问题
            if (line.find("Status:") != std::string::npos && line.find("received=") != std::string::npos) {
                // 如果之前是超时或未连接状态，恢复为已连接
                if (status_.lidar_status.find(TR(TK::TIMEOUT)) != std::string::npos ||
                    status_.lidar_status == TR(TK::NOT_CONNECTED)) {
                    status_.lidar_status = TR(TK::CONNECTED_UDP);
                }

                // 解析包速率：received=X (+Y) 中的 +Y 就是每秒收到的包数
                std::regex rate_re("received=\\d+\\s+\\(\\+(\\d+)\\)");
                std::smatch rate_match;
                if (std::regex_search(line, rate_match, rate_re)) {
                    int packets_per_sec = std::stoi(rate_match[1].str());
                    // 每个包大约包含一帧点云数据，所以包速率约等于帧率
                    status_.fps = static_cast<float>(packets_per_sec);
                }
            }

            // 解析点云数量：Parsed cloud: X points
            std::regex cloud_re("Parsed cloud:\\s+(\\d+)\\s+points");
            std::smatch cloud_match;
            if (std::regex_search(line, cloud_match, cloud_re)) {
                status_.point_count = std::stoi(cloud_match[1].str());
            }
        }

        // 解析点数（从OSC发送日志）
        std::regex points_re("Sending\\s+(\\d+)\\s+projection\\s+points");
        std::smatch points_match;
        if (std::regex_search(line, points_match, points_re)) {
            status_.point_count = std::stoi(points_match[1].str());
            status_.last_data_time = std::chrono::steady_clock::now();
            status_.frame_count++;

            // 计算FPS（每秒更新一次）
            auto now = std::chrono::steady_clock::now();
            auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                now - status_.fps_start_time).count();
            if (elapsed >= 1000) {
                status_.fps = status_.frame_count * 1000.0f / elapsed;
                status_.fps_start_time = now;
                status_.frame_count = 0;
            }
        }

        // 解析OSC发送帧数
        if (line.find("[OSC]") != std::string::npos &&
            line.find("Sending") != std::string::npos) {
            status_.osc_sent_frames++;
        }
    }
}

std::string GUIWindow::getUptimeString() const {
    if (!status_.backend_running) {
        return "00:00:00";
    }

    auto now = std::chrono::steady_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::seconds>(
        now - status_.start_time);

    int hours = duration.count() / 3600;
    int minutes = (duration.count() % 3600) / 60;
    int seconds = duration.count() % 60;

    char buf[16];
    snprintf(buf, sizeof(buf), "%02d:%02d:%02d", hours, minutes, seconds);
    return buf;
}

std::string GUIWindow::getExePath() const {
#ifdef _WIN32
    char path[MAX_PATH];
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    std::string exe_path(path);
    size_t pos = exe_path.find_last_of("\\/");
    if (pos != std::string::npos) {
        return exe_path.substr(0, pos);
    }
    return ".";
#else
    char path[1024];
    ssize_t len = readlink("/proc/self/exe", path, sizeof(path) - 1);
    if (len != -1) {
        path[len] = '\0';
        std::string exe_path(path);
        size_t pos = exe_path.find_last_of('/');
        if (pos != std::string::npos) {
            return exe_path.substr(0, pos);
        }
    }
    return ".";
#endif
}
