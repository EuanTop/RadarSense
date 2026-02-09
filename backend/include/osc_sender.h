#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include <mutex>
#include "detection_region.h"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#endif

// OSC消息构建器
class OSCMessage {
public:
    OSCMessage(const std::string& address);

    // 添加参数
    void addFloat(float value);
    void addInt(int32_t value);
    void addString(const std::string& value);

    // 获取打包后的数据
    std::vector<uint8_t> getData() const;

private:
    std::string address_;
    std::string typetag_;
    std::vector<uint8_t> arguments_;

    // OSC需要4字节对齐
    static size_t padTo4(size_t size) {
        return (size + 3) & ~3;
    }
};

// OSC发送器
class OSCSender {
public:
    OSCSender();
    ~OSCSender();

    // 初始化（目标IP和端口）
    bool initialize(const std::string& target_ip, int target_port);

    // 关闭
    void close();

    // 发送投影点（归一化坐标）
    // address: OSC地址，如 "/lidar/projection"
    // points: 投影点列表（已归一化到0-1）
    void sendProjectionPoints(const std::string& address,
                              const std::vector<vec3>& points,
                              ProjectionMode mode);

    // 发送入侵事件
    void sendIntrusionEvent(const std::string& address,
                            const std::string& region_id,
                            int point_count);

    // 发送原始OSC消息
    void send(const OSCMessage& message);

    bool isInitialized() const { return initialized_; }

private:
#ifdef _WIN32
    SOCKET socket_;
#else
    int socket_;
#endif
    sockaddr_in target_addr_;
    bool initialized_;
    std::mutex send_mutex_;
};
