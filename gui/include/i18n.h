#pragma once

#include <string>
#include <unordered_map>

enum class Language {
    English,
    Chinese
};

class I18n {
public:
    static I18n& instance();

    void setLanguage(Language lang);
    Language getLanguage() const { return current_language_; }
    void toggleLanguage();

    const char* get(const char* key) const;

private:
    I18n();
    Language current_language_ = Language::English;

    std::unordered_map<std::string, std::string> en_strings_;
    std::unordered_map<std::string, std::string> zh_strings_;
};

// Convenience macro for translation
#define TR(key) I18n::instance().get(key)

// Translation keys
namespace TK {
    // Window titles
    constexpr const char* WINDOW_TITLE = "window.title";
    constexpr const char* SETTINGS_TITLE = "settings.title";

    // Status panel
    constexpr const char* BACKEND_STATUS = "status.backend";
    constexpr const char* LIDAR_STATUS = "status.lidar";
    constexpr const char* OSC_STATUS = "status.osc";
    constexpr const char* QUICK_ACTIONS = "status.quickActions";

    constexpr const char* RUNNING = "status.running";
    constexpr const char* STOPPED = "status.stopped";
    constexpr const char* TIME_LABEL = "status.time";

    constexpr const char* STOP = "action.stop";
    constexpr const char* RESTART = "action.restart";

    // LiDAR status messages
    constexpr const char* FPS_LABEL = "stats.fps";
    constexpr const char* POINTS_LABEL = "stats.points";

    // OSC status
    constexpr const char* NO_REGION_CONFIG = "osc.noRegionConfig";
    constexpr const char* NOT_CALIBRATED = "osc.notCalibrated";
    constexpr const char* PROJECTION_DISABLED = "osc.projectionDisabled";
    constexpr const char* SENDING_OK = "osc.sendingOk";
    constexpr const char* SENT_FRAMES = "osc.sentFrames";
    constexpr const char* WAITING_INTRUSION = "osc.waitingIntrusion";
    constexpr const char* NOT_INITIALIZED = "osc.notInitialized";
    constexpr const char* MODE_LABEL = "osc.mode";

    // Quick actions
    constexpr const char* OPEN_VISUALIZATION = "action.openVisualization";
    constexpr const char* SETTINGS = "action.settings";

    // Log panel
    constexpr const char* LOG_TITLE = "log.title";
    constexpr const char* ENABLE_LOG = "log.enable";
    constexpr const char* AUTO_SCROLL = "log.autoScroll";
    constexpr const char* CLEAR = "log.clear";
    constexpr const char* COPY_ALL = "log.copyAll";
    constexpr const char* LOG_DISABLED = "log.disabled";

    // Settings
    constexpr const char* CONNECTION_SETTINGS = "settings.connection";
    constexpr const char* CONNECTION_MODE = "settings.connectionMode";
    constexpr const char* SERIAL_PORT = "settings.serialPort";
    constexpr const char* UDP_PORT = "settings.udpPort";

    constexpr const char* PERFORMANCE_SETTINGS = "settings.performance";
    constexpr const char* TARGET_FPS = "settings.targetFps";
    constexpr const char* SAMPLE_RATE = "settings.sampleRate";

    constexpr const char* OSC_SETTINGS = "settings.osc";
    constexpr const char* TARGET_IP = "settings.targetIp";
    constexpr const char* PORT = "settings.port";
    constexpr const char* ADDRESS = "settings.address";

    constexpr const char* WEBSOCKET_SETTINGS = "settings.websocket";

    constexpr const char* CANCEL = "action.cancel";
    constexpr const char* SAVE_RESTART = "action.saveRestart";

    // Status bar
    constexpr const char* WS_CLIENTS = "statusBar.wsClients";
    constexpr const char* UPTIME = "statusBar.uptime";

    // LiDAR connection status
    constexpr const char* CONNECTED_UDP = "lidar.connectedUdp";
    constexpr const char* CONNECTED_SERIAL = "lidar.connectedSerial";
    constexpr const char* DISCONNECTED = "lidar.disconnected";
    constexpr const char* DATA_TIMEOUT = "lidar.dataTimeout";
    constexpr const char* UDP_FAILED = "lidar.udpFailed";
    constexpr const char* SERIAL_FAILED = "lidar.serialFailed";
    constexpr const char* ALL_FAILED = "lidar.allFailed";
    constexpr const char* TRYING_UDP = "lidar.tryingUdp";
    constexpr const char* TRYING_SERIAL = "lidar.tryingSerial";
    constexpr const char* RECEIVING = "lidar.receiving";
    constexpr const char* TIMEOUT = "lidar.timeout";
    constexpr const char* FAILED = "lidar.failed";
    constexpr const char* IN_PROGRESS = "lidar.inProgress";
    constexpr const char* DATA_RECOVERED = "lidar.dataRecovered";

    // Log messages
    constexpr const char* HTTP_STARTED = "log.httpStarted";
    constexpr const char* HTTP_FAILED = "log.httpFailed";
    constexpr const char* BACKEND_EXITED = "log.backendExited";
    constexpr const char* STARTING_BACKEND = "log.startingBackend";
    constexpr const char* BACKEND_STARTED = "log.backendStarted";
    constexpr const char* BACKEND_START_FAILED = "log.backendStartFailed";
    constexpr const char* STOPPING_BACKEND = "log.stoppingBackend";
    constexpr const char* BACKEND_STOPPED = "log.backendStopped";
    constexpr const char* HTTP_NOT_RUNNING = "log.httpNotRunning";
    constexpr const char* OPENING_PAGE = "log.openingPage";
    constexpr const char* BROWSER_FAILED = "log.browserFailed";
    constexpr const char* SETTINGS_SAVED = "log.settingsSaved";
    constexpr const char* SETTINGS_SAVE_FAILED = "log.settingsSaveFailed";
    constexpr const char* CONFIG_NOT_FOUND = "log.configNotFound";
    constexpr const char* CONFIG_LOADED = "log.configLoaded";
}
