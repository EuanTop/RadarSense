#include "process_manager.h"
#include <sstream>

#ifdef _WIN32
#include <shellapi.h>
#pragma comment(lib, "shell32.lib")
#else
#include <sys/wait.h>
#include <signal.h>
#include <fcntl.h>
#endif

ProcessManager::ProcessManager() {}

ProcessManager::~ProcessManager() {
    stopBackend();
    closePipes();
}

#ifdef _WIN32

bool ProcessManager::createPipes() {
    SECURITY_ATTRIBUTES sa;
    sa.nLength = sizeof(SECURITY_ATTRIBUTES);
    sa.bInheritHandle = TRUE;
    sa.lpSecurityDescriptor = nullptr;

    if (!CreatePipe(&stdout_read_, &stdout_write_, &sa, 0)) {
        return false;
    }

    // 确保读取端不被子进程继承
    SetHandleInformation(stdout_read_, HANDLE_FLAG_INHERIT, 0);

    return true;
}

void ProcessManager::closePipes() {
    if (stdout_read_) {
        CloseHandle(stdout_read_);
        stdout_read_ = nullptr;
    }
    if (stdout_write_) {
        CloseHandle(stdout_write_);
        stdout_write_ = nullptr;
    }
}

bool ProcessManager::startBackend(const std::string& exe_path, const std::vector<std::string>& args) {
    // 如果已经在运行，先停止
    if (isBackendRunning()) {
        stopBackend();
    }

    // 创建管道
    closePipes();
    if (!createPipes()) {
        return false;
    }

    // 构建命令行
    std::ostringstream cmd;
    cmd << "\"" << exe_path << "\"";
    for (const auto& arg : args) {
        cmd << " " << arg;
    }
    std::string cmdLine = cmd.str();

    // 设置启动信息
    STARTUPINFOA si = {};
    si.cb = sizeof(si);
    si.hStdOutput = stdout_write_;
    si.hStdError = stdout_write_;
    si.dwFlags |= STARTF_USESTDHANDLES;

    PROCESS_INFORMATION pi = {};

    // 创建进程
    if (!CreateProcessA(
            nullptr,
            const_cast<char*>(cmdLine.c_str()),
            nullptr,
            nullptr,
            TRUE,  // 继承句柄
            CREATE_NO_WINDOW,  // 不创建控制台窗口
            nullptr,
            nullptr,
            &si,
            &pi)) {
        closePipes();
        return false;
    }

    backend_process_ = pi.hProcess;
    backend_thread_ = pi.hThread;
    backend_pid_ = pi.dwProcessId;

    // 关闭写入端（子进程会使用它）
    CloseHandle(stdout_write_);
    stdout_write_ = nullptr;

    return true;
}

void ProcessManager::stopBackend() {
    if (backend_process_) {
        // 先尝试优雅关闭
        TerminateProcess(backend_process_, 0);
        WaitForSingleObject(backend_process_, 3000);

        CloseHandle(backend_process_);
        backend_process_ = nullptr;
    }

    if (backend_thread_) {
        CloseHandle(backend_thread_);
        backend_thread_ = nullptr;
    }

    backend_pid_ = 0;
    closePipes();
}

bool ProcessManager::isBackendRunning() const {
    if (!backend_process_) {
        return false;
    }

    DWORD exitCode;
    if (GetExitCodeProcess(backend_process_, &exitCode)) {
        return exitCode == STILL_ACTIVE;
    }

    return false;
}

std::string ProcessManager::readBackendOutput() {
    if (!stdout_read_) {
        return "";
    }

    std::string output;
    char buffer[4096];
    DWORD bytesRead;
    DWORD bytesAvailable;

    // 检查是否有数据可读
    if (PeekNamedPipe(stdout_read_, nullptr, 0, nullptr, &bytesAvailable, nullptr)) {
        while (bytesAvailable > 0) {
            DWORD toRead = (bytesAvailable < sizeof(buffer)) ? bytesAvailable : sizeof(buffer) - 1;
            if (ReadFile(stdout_read_, buffer, toRead, &bytesRead, nullptr) && bytesRead > 0) {
                buffer[bytesRead] = '\0';
                output += buffer;
                bytesAvailable -= bytesRead;
            } else {
                break;
            }
        }
    }

    return output;
}

int ProcessManager::getBackendExitCode() const {
    if (!backend_process_) {
        return -1;
    }

    DWORD exitCode;
    if (GetExitCodeProcess(backend_process_, &exitCode)) {
        if (exitCode == STILL_ACTIVE) {
            return -1;
        }
        return static_cast<int>(exitCode);
    }

    return -1;
}

bool ProcessManager::openInBrowser(const std::string& url) {
    HINSTANCE result = ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return reinterpret_cast<intptr_t>(result) > 32;
}

bool ProcessManager::openFile(const std::string& path) {
    HINSTANCE result = ShellExecuteA(nullptr, "open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return reinterpret_cast<intptr_t>(result) > 32;
}

#else
// Linux/Mac 实现

bool ProcessManager::createPipes() {
    if (pipe(stdout_pipe_) == -1) {
        return false;
    }
    return true;
}

void ProcessManager::closePipes() {
    if (stdout_pipe_[0] != -1) {
        close(stdout_pipe_[0]);
        stdout_pipe_[0] = -1;
    }
    if (stdout_pipe_[1] != -1) {
        close(stdout_pipe_[1]);
        stdout_pipe_[1] = -1;
    }
}

bool ProcessManager::startBackend(const std::string& exe_path, const std::vector<std::string>& args) {
    if (isBackendRunning()) {
        stopBackend();
    }

    closePipes();
    if (!createPipes()) {
        return false;
    }

    backend_pid_ = fork();
    if (backend_pid_ == -1) {
        closePipes();
        return false;
    }

    if (backend_pid_ == 0) {
        // 子进程
        close(stdout_pipe_[0]);
        dup2(stdout_pipe_[1], STDOUT_FILENO);
        dup2(stdout_pipe_[1], STDERR_FILENO);
        close(stdout_pipe_[1]);

        std::vector<char*> argv;
        argv.push_back(const_cast<char*>(exe_path.c_str()));
        for (const auto& arg : args) {
            argv.push_back(const_cast<char*>(arg.c_str()));
        }
        argv.push_back(nullptr);

        execv(exe_path.c_str(), argv.data());
        _exit(1);
    }

    // 父进程
    close(stdout_pipe_[1]);
    stdout_pipe_[1] = -1;

    return true;
}

void ProcessManager::stopBackend() {
    if (backend_pid_ > 0) {
        kill(backend_pid_, SIGTERM);
        int status;
        waitpid(backend_pid_, &status, 0);
        backend_pid_ = 0;
    }
    closePipes();
}

bool ProcessManager::isBackendRunning() const {
    if (backend_pid_ <= 0) {
        return false;
    }

    int status;
    pid_t result = waitpid(backend_pid_, &status, WNOHANG);
    return result == 0;
}

std::string ProcessManager::readBackendOutput() {
    if (stdout_pipe_[0] == -1) {
        return "";
    }

    std::string output;
    char buffer[4096];

    // 设置非阻塞读取
    int flags = fcntl(stdout_pipe_[0], F_GETFL, 0);
    fcntl(stdout_pipe_[0], F_SETFL, flags | O_NONBLOCK);

    ssize_t bytesRead;
    while ((bytesRead = read(stdout_pipe_[0], buffer, sizeof(buffer) - 1)) > 0) {
        buffer[bytesRead] = '\0';
        output += buffer;
    }

    // 恢复阻塞模式
    fcntl(stdout_pipe_[0], F_SETFL, flags);

    return output;
}

int ProcessManager::getBackendExitCode() const {
    if (backend_pid_ <= 0) {
        return -1;
    }

    int status;
    pid_t result = waitpid(backend_pid_, &status, WNOHANG);
    if (result == 0) {
        return -1;  // 仍在运行
    }

    if (WIFEXITED(status)) {
        return WEXITSTATUS(status);
    }

    return -1;
}

bool ProcessManager::openInBrowser(const std::string& url) {
#ifdef __APPLE__
    return system(("open " + url).c_str()) == 0;
#else
    return system(("xdg-open " + url).c_str()) == 0;
#endif
}

bool ProcessManager::openFile(const std::string& path) {
#ifdef __APPLE__
    return system(("open \"" + path + "\"").c_str()) == 0;
#else
    return system(("xdg-open \"" + path + "\"").c_str()) == 0;
#endif
}

#endif
