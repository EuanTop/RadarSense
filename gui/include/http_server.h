#pragma once

#include <string>
#include <thread>
#include <atomic>
#include <functional>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
#endif

// 简单的 HTTP 静态文件服务器
class SimpleHttpServer {
public:
    SimpleHttpServer();
    ~SimpleHttpServer();

    // 启动服务器
    bool start(int port, const std::string& doc_root);

    // 停止服务器
    void stop();

    // 检查是否运行中
    bool isRunning() const { return running_; }

    // 获取端口
    int getPort() const { return port_; }

private:
    void serverLoop();
    void handleClient(SOCKET client_socket);
    std::string getMimeType(const std::string& path);
    std::string urlDecode(const std::string& str);
    bool readFile(const std::string& path, std::string& content);

    SOCKET server_socket_;
    std::thread server_thread_;
    std::atomic<bool> running_;
    std::string doc_root_;
    int port_;
    bool wsa_initialized_;
};
