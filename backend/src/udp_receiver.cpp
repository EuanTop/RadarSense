/**
 * Custom UDP Receiver for Unitree L2 LiDAR
 * Implementation
 */

#include "udp_receiver.h"
#include <iostream>
#include <chrono>

UDPReceiver::UDPReceiver()
    : socket_(INVALID_SOCKET)
    , local_port_(0)
    , running_(false)
    , packets_received_(0)
    , packets_invalid_(0)
#ifdef _WIN32
    , wsa_initialized_(false)
#endif
{
    memset(recv_buffer_, 0, RECV_BUFFER_SIZE);
}

UDPReceiver::~UDPReceiver() {
    stop();

    if (socket_ != INVALID_SOCKET) {
        closesocket(socket_);
        socket_ = INVALID_SOCKET;
    }

#ifdef _WIN32
    if (wsa_initialized_) {
        WSACleanup();
        wsa_initialized_ = false;
    }
#endif
}

bool UDPReceiver::initialize(const std::string& local_ip, unsigned short local_port) {
    local_ip_ = local_ip;
    local_port_ = local_port;

#ifdef _WIN32
    // Initialize Winsock
    WSADATA wsaData;
    int result = WSAStartup(MAKEWORD(2, 2), &wsaData);
    if (result != 0) {
        last_error_ = "WSAStartup failed: " + std::to_string(result);
        return false;
    }
    wsa_initialized_ = true;
#endif

    // Create UDP socket
    socket_ = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (socket_ == INVALID_SOCKET) {
#ifdef _WIN32
        last_error_ = "Failed to create socket: " + std::to_string(WSAGetLastError());
#else
        last_error_ = "Failed to create socket";
#endif
        return false;
    }

    // Set socket options
    int reuse = 1;
    if (setsockopt(socket_, SOL_SOCKET, SO_REUSEADDR, (const char*)&reuse, sizeof(reuse)) < 0) {
        last_error_ = "Failed to set SO_REUSEADDR";
        closesocket(socket_);
        socket_ = INVALID_SOCKET;
        return false;
    }

    // Set receive timeout (1 second)
    struct timeval tv;
    tv.tv_sec = 1;
    tv.tv_usec = 0;
#ifdef _WIN32
    DWORD timeout = 1000; // milliseconds
    setsockopt(socket_, SOL_SOCKET, SO_RCVTIMEO, (const char*)&timeout, sizeof(timeout));
#else
    setsockopt(socket_, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
#endif

    // Bind to local address
    struct sockaddr_in local_addr;
    memset(&local_addr, 0, sizeof(local_addr));
    local_addr.sin_family = AF_INET;
    local_addr.sin_port = htons(local_port_);

    if (local_ip_.empty() || local_ip_ == "0.0.0.0") {
        local_addr.sin_addr.s_addr = INADDR_ANY;
    } else {
        local_addr.sin_addr.s_addr = inet_addr(local_ip_.c_str());
    }

    if (bind(socket_, (struct sockaddr*)&local_addr, sizeof(local_addr)) < 0) {
#ifdef _WIN32
        last_error_ = "Failed to bind socket to " + local_ip_ + ":" +
                      std::to_string(local_port_) + " - Error: " +
                      std::to_string(WSAGetLastError());
#else
        last_error_ = "Failed to bind socket to " + local_ip_ + ":" +
                      std::to_string(local_port_);
#endif
        closesocket(socket_);
        socket_ = INVALID_SOCKET;
        return false;
    }

    printf("[UDPReceiver] Bound to %s:%d\n", local_ip_.c_str(), local_port_);
    return true;
}

void UDPReceiver::start() {
    if (running_) return;
    if (socket_ == INVALID_SOCKET) {
        printf("[UDPReceiver] Cannot start: socket not initialized\n");
        return;
    }

    running_ = true;
    receive_thread_ = std::thread(&UDPReceiver::receiveLoop, this);
    printf("[UDPReceiver] Started receiving\n");
}

void UDPReceiver::stop() {
    if (!running_) return;

    running_ = false;

    if (receive_thread_.joinable()) {
        receive_thread_.join();
    }

    printf("[UDPReceiver] Stopped\n");
}

void UDPReceiver::receiveLoop() {
    struct sockaddr_in from_addr;
    socklen_t from_len = sizeof(from_addr);

    printf("[UDPReceiver] Waiting for packets on %s:%d...\n",
           local_ip_.c_str(), local_port_);

    auto last_status_time = std::chrono::steady_clock::now();
    uint64_t last_received = 0;
    uint64_t last_invalid = 0;

    while (running_) {
        memset(&from_addr, 0, sizeof(from_addr));
        from_len = sizeof(from_addr);

        int recv_len = recvfrom(socket_, (char*)recv_buffer_, RECV_BUFFER_SIZE, 0,
                                (struct sockaddr*)&from_addr, &from_len);

        if (recv_len > 0) {
            packets_received_++;

            // Debug: print first packet info
            static bool first_packet = true;
            if (first_packet) {
                char from_ip[INET_ADDRSTRLEN];
                inet_ntop(AF_INET, &from_addr.sin_addr, from_ip, INET_ADDRSTRLEN);
                printf("[UDPReceiver] First packet received from %s:%d, size=%d bytes\n",
                       from_ip, ntohs(from_addr.sin_port), recv_len);
                first_packet = false;
            }

            processPacket(recv_buffer_, recv_len);
        } else if (recv_len < 0) {
#ifdef _WIN32
            int err = WSAGetLastError();
            if (err != WSAETIMEDOUT && err != WSAEWOULDBLOCK) {
                printf("[UDPReceiver] Receive error: %d\n", err);
            }
#endif
        }

        // 每秒输出一次状态（用于GUI检测）
        auto now = std::chrono::steady_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - last_status_time).count();
        if (elapsed >= 1) {
            uint64_t new_received = packets_received_ - last_received;
            uint64_t new_invalid = packets_invalid_ - last_invalid;
            if (new_received > 0 || new_invalid > 0) {
                printf("[UDPReceiver] Status: received=%llu (+%llu), invalid=%llu (+%llu)\n",
                       (unsigned long long)packets_received_, (unsigned long long)new_received,
                       (unsigned long long)packets_invalid_, (unsigned long long)new_invalid);
                fflush(stdout);  // 确保输出及时刷新，避免GUI读取延迟
            }
            last_received = packets_received_;
            last_invalid = packets_invalid_;
            last_status_time = now;
        }
    }
}

bool UDPReceiver::validatePacket(const uint8_t* data, size_t len) {
    // Minimum packet size: header(12) + tail(12) = 24 bytes
    if (len < 24) {
        return false;
    }

    // Check header magic bytes
    if (data[0] != FRAME_HEADER_ARRAY_0 ||
        data[1] != FRAME_HEADER_ARRAY_1 ||
        data[2] != FRAME_HEADER_ARRAY_2 ||
        data[3] != FRAME_HEADER_ARRAY_3) {
        return false;
    }

    // Check tail magic bytes
    if (data[len - 2] != FRAME_TAIL_ARRAY_0 ||
        data[len - 1] != FRAME_TAIL_ARRAY_1) {
        return false;
    }

    // Verify packet size
    const FrameHeader* header = reinterpret_cast<const FrameHeader*>(data);
    if (header->packet_size != len) {
        return false;
    }

    // Verify CRC32 - 暂时跳过，和串口模式一样
    // const FrameTail* tail = reinterpret_cast<const FrameTail*>(data + len - sizeof(FrameTail));
    // uint32_t calculated_crc = crc32(data, len - sizeof(FrameTail));
    // if (calculated_crc != tail->crc32) {
    //     return false;
    // }

    return true;
}

void UDPReceiver::processPacket(const uint8_t* data, size_t len) {
    // Debug: print packet info for first few packets
    static int debug_count = 0;
    if (debug_count < 10) {
        printf("[UDPReceiver] Packet #%d: size=%zu, header=[0x%02X 0x%02X 0x%02X 0x%02X]\n",
               debug_count + 1, len, data[0], data[1], data[2], data[3]);

        const FrameHeader* hdr = reinterpret_cast<const FrameHeader*>(data);
        printf("  packet_type=%u, packet_size=%u\n", hdr->packet_type, hdr->packet_size);
        printf("  tail bytes: [0x%02X 0x%02X]\n", data[len-2], data[len-1]);
        printf("  Expected LidarPointDataPacket size: %zu\n", sizeof(LidarPointDataPacket));
        debug_count++;
    }

    if (!validatePacket(data, len)) {
        packets_invalid_++;

        // Debug: print why validation failed
        static int invalid_debug = 0;
        if (invalid_debug < 5) {
            printf("[UDPReceiver] Validation failed for packet size=%zu\n", len);

            // Check each condition
            if (len < 24) {
                printf("  Reason: packet too small\n");
            } else if (data[0] != FRAME_HEADER_ARRAY_0 || data[1] != FRAME_HEADER_ARRAY_1 ||
                       data[2] != FRAME_HEADER_ARRAY_2 || data[3] != FRAME_HEADER_ARRAY_3) {
                printf("  Reason: header magic mismatch\n");
            } else if (data[len-2] != FRAME_TAIL_ARRAY_0 || data[len-1] != FRAME_TAIL_ARRAY_1) {
                printf("  Reason: tail magic mismatch (got 0x%02X 0x%02X, expected 0x%02X 0x%02X)\n",
                       data[len-2], data[len-1], FRAME_TAIL_ARRAY_0, FRAME_TAIL_ARRAY_1);
            } else {
                const FrameHeader* header = reinterpret_cast<const FrameHeader*>(data);
                if (header->packet_size != len) {
                    printf("  Reason: packet_size mismatch (header says %u, actual %zu)\n",
                           header->packet_size, len);
                } else {
                    const FrameTail* tail = reinterpret_cast<const FrameTail*>(data + len - sizeof(FrameTail));
                    uint32_t calculated_crc = crc32(data, len - sizeof(FrameTail));
                    printf("  Reason: CRC mismatch (calculated 0x%08X, packet has 0x%08X)\n",
                           calculated_crc, tail->crc32);
                }
            }
            invalid_debug++;
        }
        return;
    }

    const FrameHeader* header = reinterpret_cast<const FrameHeader*>(data);

    // Debug: print valid packet info
    static int valid_debug = 0;
    if (valid_debug < 5) {
        printf("[UDPReceiver] Valid packet: type=%u, size=%zu\n", header->packet_type, len);
        valid_debug++;
    }

    switch (header->packet_type) {
        case LIDAR_POINT_DATA_PACKET_TYPE: {
            // 3D Point Cloud Data - 使用和串口模式相同的方式
            // 先复制到本地结构体，使用 std::min 处理大小差异
            LidarPointDataPacket point_packet;
            size_t copy_size = std::min(sizeof(point_packet), len);
            memcpy(&point_packet, data, copy_size);

            PointCloudUnitree cloud;
            parseFromPacketToPointCloud(cloud, point_packet, true, 0.0f, 100.0f);

            static int cloud_debug = 0;
            if (cloud_debug < 5) {
                printf("[UDPReceiver] Parsed cloud: %zu points, ringNum=%u\n",
                       cloud.points.size(), cloud.ringNum);
                cloud_debug++;
            }

            if (point_cloud_callback_ && !cloud.points.empty()) {
                point_cloud_callback_(cloud);
            }
            break;
        }

        case LIDAR_2D_POINT_DATA_PACKET_TYPE: {
            // 2D Point Cloud Data - 使用和串口模式相同的方式
            Lidar2DPointDataPacket point2d_packet;
            size_t copy_size = std::min(sizeof(point2d_packet), len);
            memcpy(&point2d_packet, data, copy_size);

            PointCloudUnitree cloud;
            parseFromPacketPointCloud2D(cloud, point2d_packet, true, 0.0f, 100.0f);

            if (point_cloud_callback_ && !cloud.points.empty()) {
                point_cloud_callback_(cloud);
            }
            break;
        }

        case LIDAR_IMU_DATA_PACKET_TYPE: {
            // IMU Data - 使用和串口模式相同的方式
            LidarImuDataPacket imu_packet;
            size_t copy_size = std::min(sizeof(imu_packet), len);
            memcpy(&imu_packet, data, copy_size);

            if (imu_callback_) {
                imu_callback_(imu_packet.data);
            }
            break;
        }

        default:
            // Other packet types (version, timestamp, etc.) - ignore for now
            static int unknown_debug = 0;
            if (unknown_debug < 5) {
                printf("[UDPReceiver] Unknown packet type: %u, size=%zu\n",
                       header->packet_type, len);
                unknown_debug++;
            }
            break;
    }
}
