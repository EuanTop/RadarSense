#pragma once

#include <string>
#include <vector>
#include <functional>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/types.h>
#include <unistd.h>
#endif

class ProcessManager {
public:
    ProcessManager();
    ~ProcessManager();

    // 启动后端进程
    bool startBackend(const std::string& exe_path, const std::vector<std::string>& args = {});

    // 停止后端进程
    void stopBackend();

    // 检查后端是否运行
    bool isBackendRunning() const;

    // 读取后端输出（非阻塞）
    std::string readBackendOutput();

    // 获取后端退出码（如果已退出）
    int getBackendExitCode() const;

    // 用默认浏览器打开URL
    static bool openInBrowser(const std::string& url);

    // 用默认程序打开文件
    static bool openFile(const std::string& path);

private:
#ifdef _WIN32
    HANDLE backend_process_ = nullptr;
    HANDLE backend_thread_ = nullptr;
    HANDLE stdout_read_ = nullptr;
    HANDLE stdout_write_ = nullptr;
    DWORD backend_pid_ = 0;
#else
    pid_t backend_pid_ = 0;
    int stdout_pipe_[2] = {-1, -1};
#endif

    bool createPipes();
    void closePipes();
};
