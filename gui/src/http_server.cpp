#include "http_server.h"
#include <fstream>
#include <sstream>
#include <iostream>
#include <algorithm>

SimpleHttpServer::SimpleHttpServer()
    : server_socket_(INVALID_SOCKET)
    , running_(false)
    , port_(0)
    , wsa_initialized_(false)
{
}

SimpleHttpServer::~SimpleHttpServer() {
    stop();
}

bool SimpleHttpServer::start(int port, const std::string& doc_root) {
    if (running_) {
        return true;
    }

    port_ = port;
    doc_root_ = doc_root;

    // 初始化 WinSock
    WSADATA wsa_data;
    if (WSAStartup(MAKEWORD(2, 2), &wsa_data) != 0) {
        std::cerr << "[HTTP] WSAStartup failed" << std::endl;
        return false;
    }
    wsa_initialized_ = true;

    // 创建 socket
    server_socket_ = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (server_socket_ == INVALID_SOCKET) {
        std::cerr << "[HTTP] Failed to create socket" << std::endl;
        WSACleanup();
        wsa_initialized_ = false;
        return false;
    }

    // 设置 SO_REUSEADDR
    int opt = 1;
    setsockopt(server_socket_, SOL_SOCKET, SO_REUSEADDR, (char*)&opt, sizeof(opt));

    // 绑定地址
    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(port);

    if (bind(server_socket_, (sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR) {
        std::cerr << "[HTTP] Failed to bind port " << port << std::endl;
        closesocket(server_socket_);
        WSACleanup();
        wsa_initialized_ = false;
        return false;
    }

    // 监听
    if (listen(server_socket_, SOMAXCONN) == SOCKET_ERROR) {
        std::cerr << "[HTTP] Failed to listen" << std::endl;
        closesocket(server_socket_);
        WSACleanup();
        wsa_initialized_ = false;
        return false;
    }

    running_ = true;
    server_thread_ = std::thread(&SimpleHttpServer::serverLoop, this);

    std::cout << "[HTTP] Server started on port " << port << std::endl;
    std::cout << "[HTTP] Document root: " << doc_root << std::endl;

    return true;
}

void SimpleHttpServer::stop() {
    if (!running_) {
        return;
    }

    running_ = false;

    // 关闭 socket 以中断 accept
    if (server_socket_ != INVALID_SOCKET) {
        closesocket(server_socket_);
        server_socket_ = INVALID_SOCKET;
    }

    // 等待线程结束
    if (server_thread_.joinable()) {
        server_thread_.join();
    }

    if (wsa_initialized_) {
        WSACleanup();
        wsa_initialized_ = false;
    }

    std::cout << "[HTTP] Server stopped" << std::endl;
}

void SimpleHttpServer::serverLoop() {
    while (running_) {
        sockaddr_in client_addr;
        int addr_len = sizeof(client_addr);

        SOCKET client_socket = accept(server_socket_, (sockaddr*)&client_addr, &addr_len);
        if (client_socket == INVALID_SOCKET) {
            if (running_) {
                // 真正的错误
                std::cerr << "[HTTP] Accept failed" << std::endl;
            }
            continue;
        }

        // 在新线程中处理客户端（简单实现，生产环境应使用线程池）
        std::thread([this, client_socket]() {
            handleClient(client_socket);
        }).detach();
    }
}

void SimpleHttpServer::handleClient(SOCKET client_socket) {
    // 读取请求
    char buffer[4096];
    int bytes_received = recv(client_socket, buffer, sizeof(buffer) - 1, 0);
    if (bytes_received <= 0) {
        closesocket(client_socket);
        return;
    }
    buffer[bytes_received] = '\0';

    // 解析请求行
    std::string request(buffer);
    std::istringstream iss(request);
    std::string method, path, version;
    iss >> method >> path >> version;

    // 只处理 GET 请求
    if (method != "GET") {
        std::string response = "HTTP/1.1 405 Method Not Allowed\r\n"
                               "Content-Type: text/plain\r\n"
                               "Content-Length: 18\r\n"
                               "\r\n"
                               "Method Not Allowed";
        send(client_socket, response.c_str(), response.size(), 0);
        closesocket(client_socket);
        return;
    }

    // URL 解码
    path = urlDecode(path);

    // 移除查询字符串
    size_t query_pos = path.find('?');
    if (query_pos != std::string::npos) {
        path = path.substr(0, query_pos);
    }

    // 默认页面
    if (path == "/" || path.empty()) {
        path = "/index.html";
    }

    // 安全检查：防止目录遍历
    if (path.find("..") != std::string::npos) {
        std::string response = "HTTP/1.1 403 Forbidden\r\n"
                               "Content-Type: text/plain\r\n"
                               "Content-Length: 9\r\n"
                               "\r\n"
                               "Forbidden";
        send(client_socket, response.c_str(), response.size(), 0);
        closesocket(client_socket);
        return;
    }

    // 构建文件路径
    std::string file_path = doc_root_ + path;

    // 读取文件
    std::string content;
    if (!readFile(file_path, content)) {
        // 文件不存在，尝试返回 index.html（SPA 支持）
        std::string ext = "";
        size_t dot_pos = path.rfind('.');
        if (dot_pos != std::string::npos) {
            ext = path.substr(dot_pos);
        }

        // 如果是静态资源但不存在，返回 404
        if (!ext.empty()) {
            std::string response = "HTTP/1.1 404 Not Found\r\n"
                                   "Content-Type: text/plain\r\n"
                                   "Content-Length: 9\r\n"
                                   "\r\n"
                                   "Not Found";
            send(client_socket, response.c_str(), response.size(), 0);
            closesocket(client_socket);
            return;
        }

        // 尝试返回 index.html
        file_path = doc_root_ + "/index.html";
        if (!readFile(file_path, content)) {
            std::string response = "HTTP/1.1 404 Not Found\r\n"
                                   "Content-Type: text/plain\r\n"
                                   "Content-Length: 9\r\n"
                                   "\r\n"
                                   "Not Found";
            send(client_socket, response.c_str(), response.size(), 0);
            closesocket(client_socket);
            return;
        }
    }

    // 构建响应
    std::string mime_type = getMimeType(file_path);
    std::ostringstream response;
    response << "HTTP/1.1 200 OK\r\n"
             << "Content-Type: " << mime_type << "\r\n"
             << "Content-Length: " << content.size() << "\r\n"
             << "Access-Control-Allow-Origin: *\r\n"
             << "Cache-Control: no-cache\r\n"
             << "Connection: close\r\n"
             << "\r\n";

    std::string header = response.str();
    send(client_socket, header.c_str(), header.size(), 0);
    send(client_socket, content.c_str(), content.size(), 0);

    closesocket(client_socket);
}

std::string SimpleHttpServer::getMimeType(const std::string& path) {
    size_t dot_pos = path.rfind('.');
    if (dot_pos == std::string::npos) {
        return "application/octet-stream";
    }

    std::string ext = path.substr(dot_pos);
    // 转换为小写
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);

    if (ext == ".html" || ext == ".htm") return "text/html; charset=utf-8";
    if (ext == ".css") return "text/css; charset=utf-8";
    if (ext == ".js") return "application/javascript; charset=utf-8";
    if (ext == ".json") return "application/json; charset=utf-8";
    if (ext == ".png") return "image/png";
    if (ext == ".jpg" || ext == ".jpeg") return "image/jpeg";
    if (ext == ".gif") return "image/gif";
    if (ext == ".svg") return "image/svg+xml";
    if (ext == ".ico") return "image/x-icon";
    if (ext == ".woff") return "font/woff";
    if (ext == ".woff2") return "font/woff2";
    if (ext == ".ttf") return "font/ttf";
    if (ext == ".glb") return "model/gltf-binary";
    if (ext == ".gltf") return "model/gltf+json";
    if (ext == ".stl") return "model/stl";
    if (ext == ".txt") return "text/plain; charset=utf-8";
    if (ext == ".xml") return "application/xml";
    if (ext == ".wasm") return "application/wasm";

    return "application/octet-stream";
}

std::string SimpleHttpServer::urlDecode(const std::string& str) {
    std::string result;
    result.reserve(str.size());

    for (size_t i = 0; i < str.size(); ++i) {
        if (str[i] == '%' && i + 2 < str.size()) {
            int value;
            std::istringstream iss(str.substr(i + 1, 2));
            if (iss >> std::hex >> value) {
                result += static_cast<char>(value);
                i += 2;
            } else {
                result += str[i];
            }
        } else if (str[i] == '+') {
            result += ' ';
        } else {
            result += str[i];
        }
    }

    return result;
}

bool SimpleHttpServer::readFile(const std::string& path, std::string& content) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        return false;
    }

    std::streamsize size = file.tellg();
    file.seekg(0, std::ios::beg);

    content.resize(size);
    if (!file.read(&content[0], size)) {
        return false;
    }

    return true;
}
