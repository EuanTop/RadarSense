#include "osc_sender.h"
#include <cstring>
#include <iostream>
#include <algorithm>

// ============== OSCMessage 实现 ==============

OSCMessage::OSCMessage(const std::string& address)
    : address_(address), typetag_(",") {
}

void OSCMessage::addFloat(float value) {
    typetag_ += 'f';

    // 转换为网络字节序（大端）
    uint32_t* ptr = reinterpret_cast<uint32_t*>(&value);
    uint32_t net_value = htonl(*ptr);

    uint8_t* bytes = reinterpret_cast<uint8_t*>(&net_value);
    arguments_.insert(arguments_.end(), bytes, bytes + 4);
}

void OSCMessage::addInt(int32_t value) {
    typetag_ += 'i';

    uint32_t net_value = htonl(static_cast<uint32_t>(value));
    uint8_t* bytes = reinterpret_cast<uint8_t*>(&net_value);
    arguments_.insert(arguments_.end(), bytes, bytes + 4);
}

void OSCMessage::addString(const std::string& value) {
    typetag_ += 's';

    // 字符串 + null终止符 + 填充到4字节对齐
    size_t padded_size = padTo4(value.size() + 1);
    for (char c : value) {
        arguments_.push_back(static_cast<uint8_t>(c));
    }
    // 填充null字节
    while (arguments_.size() % 4 != 0 || arguments_.back() != 0) {
        arguments_.push_back(0);
        if (arguments_.size() >= padded_size) break;
    }
}

std::vector<uint8_t> OSCMessage::getData() const {
    std::vector<uint8_t> data;

    // 地址（填充到4字节对齐）
    size_t addr_padded = padTo4(address_.size() + 1);
    for (char c : address_) {
        data.push_back(static_cast<uint8_t>(c));
    }
    while (data.size() < addr_padded) {
        data.push_back(0);
    }

    // 类型标签（填充到4字节对齐）
    size_t typetag_padded = padTo4(typetag_.size() + 1);
    for (char c : typetag_) {
        data.push_back(static_cast<uint8_t>(c));
    }
    while (data.size() < addr_padded + typetag_padded) {
        data.push_back(0);
    }

    // 参数
    data.insert(data.end(), arguments_.begin(), arguments_.end());

    return data;
}

// ============== OSCSender 实现 ==============

OSCSender::OSCSender()
    : socket_(
#ifdef _WIN32
        INVALID_SOCKET
#else
        -1
#endif
    ), initialized_(false) {
}

OSCSender::~OSCSender() {
    close();
}

bool OSCSender::initialize(const std::string& target_ip, int target_port) {
    std::lock_guard<std::mutex> lock(send_mutex_);

    if (initialized_) {
        close();
    }

#ifdef _WIN32
    // Windows需要初始化Winsock（通常在main中已经初始化）
    socket_ = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (socket_ == INVALID_SOCKET) {
        std::cerr << "[OSC] Failed to create socket" << std::endl;
        return false;
    }
#else
    socket_ = socket(AF_INET, SOCK_DGRAM, 0);
    if (socket_ < 0) {
        std::cerr << "[OSC] Failed to create socket" << std::endl;
        return false;
    }
#endif

    // 设置目标地址
    memset(&target_addr_, 0, sizeof(target_addr_));
    target_addr_.sin_family = AF_INET;
    target_addr_.sin_port = htons(static_cast<uint16_t>(target_port));

    if (inet_pton(AF_INET, target_ip.c_str(), &target_addr_.sin_addr) <= 0) {
        std::cerr << "[OSC] Invalid target IP: " << target_ip << std::endl;
        close();
        return false;
    }

    initialized_ = true;
    std::cout << "[OSC] Initialized: " << target_ip << ":" << target_port << std::endl;
    return true;
}

void OSCSender::close() {
    if (initialized_) {
#ifdef _WIN32
        if (socket_ != INVALID_SOCKET) {
            closesocket(socket_);
            socket_ = INVALID_SOCKET;
        }
#else
        if (socket_ >= 0) {
            ::close(socket_);
            socket_ = -1;
        }
#endif
        initialized_ = false;
    }
}

void OSCSender::send(const OSCMessage& message) {
    if (!initialized_) return;

    std::lock_guard<std::mutex> lock(send_mutex_);

    std::vector<uint8_t> data = message.getData();

    int result = sendto(socket_,
                        reinterpret_cast<const char*>(data.data()),
                        static_cast<int>(data.size()),
                        0,
                        reinterpret_cast<sockaddr*>(&target_addr_),
                        sizeof(target_addr_));

    if (result < 0) {
        // 静默失败，避免日志刷屏
    }
}

void OSCSender::sendProjectionPoints(const std::string& address,
                                     const std::vector<vec3>& points,
                                     ProjectionMode mode) {
    if (!initialized_) return;

    // 如果没有点，发送 count=0 和一个dummy points消息让 TD 知道清空
    if (points.empty()) {
        OSCMessage count_msg(address + "/count");
        count_msg.addInt(0);
        send(count_msg);

        // 发送一个dummy points消息来触发TD更新（清除旧数据）
        // 使用特殊值-1表示无效点
        OSCMessage points_msg(address + "/points");
        points_msg.addFloat(-1.0f);
        points_msg.addFloat(-1.0f);
        send(points_msg);
        return;
    }

    // 根据投影模式决定发送格式
    bool is_2d = (mode == ProjectionMode::PLANE_XOZ ||
                  mode == ProjectionMode::PLANE_XOY ||
                  mode == ProjectionMode::PLANE_YOZ);

    // UDP包大小限制：约65507字节，但实际建议不超过1472字节（MTU）
    // 每个float 4字节，加上OSC开销约50字节
    // 安全起见限制每个消息最多350个float = 1400字节
    // 2D模式：175个点 × 2坐标 = 350个float
    // 3D模式：116个点 × 3坐标 = 348个float
    size_t max_points_2d = std::min(points.size(), size_t(175));
    size_t max_points_3d = std::min(points.size(), size_t(116));

    if (is_2d) {
        // 发送点数量
        OSCMessage count_msg(address + "/count");
        count_msg.addInt(static_cast<int32_t>(max_points_2d));
        send(count_msg);

        // 2D模式：交错发送 u, v 坐标到同一个消息
        // 格式: [u0, v0, u1, v1, u2, v2, ...]
        // TouchDesigner中用 Script CHOP 分离
        // 注意：传入的points已经被normalizeProjectionPoints归一化，
        // 所有2D模式的坐标都已映射到 x 和 y，z 为 0
        OSCMessage points_msg(address + "/points");

        for (size_t i = 0; i < max_points_2d; ++i) {
            // 归一化后的点：x = u坐标, y = v坐标 (无论哪种投影模式)
            points_msg.addFloat(points[i].x);
            points_msg.addFloat(points[i].y);
        }
        send(points_msg);
    } else {
        // 发送点数量
        OSCMessage count_msg(address + "/count");
        count_msg.addInt(static_cast<int32_t>(max_points_3d));
        send(count_msg);

        // 3D模式：交错发送 x, y, z 坐标到同一个消息
        // 格式: [x0, y0, z0, x1, y1, z1, ...]
        OSCMessage points_msg(address + "/points");

        for (size_t i = 0; i < max_points_3d; ++i) {
            points_msg.addFloat(points[i].x);
            points_msg.addFloat(points[i].y);
            points_msg.addFloat(points[i].z);
        }
        send(points_msg);
    }
}

void OSCSender::sendIntrusionEvent(const std::string& address,
                                   const std::string& region_id,
                                   int point_count) {
    if (!initialized_) return;

    OSCMessage msg(address);
    msg.addString(region_id);
    msg.addInt(point_count);
    send(msg);
}
