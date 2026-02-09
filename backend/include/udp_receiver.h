/**
 * Custom UDP Receiver for Unitree L2 LiDAR
 * Directly receives UDP packets from LiDAR and parses them
 */

#pragma once

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define _WINSOCK_DEPRECATED_NO_WARNINGS
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#define SOCKET int
#define INVALID_SOCKET -1
#define SOCKET_ERROR -1
#define closesocket close
#endif

#include <string>
#include <vector>
#include <functional>
#include <thread>
#include <atomic>
#include <mutex>
#include <cstring>

// Include SDK protocol definitions
#include "unitree_lidar_protocol.h"
#include "unitree_lidar_utilities.h"

using namespace unitree_lidar_sdk;

/**
 * @brief Custom UDP Receiver for Unitree LiDAR
 */
class UDPReceiver {
public:
    using PointCloudCallback = std::function<void(const PointCloudUnitree&)>;
    using ImuCallback = std::function<void(const LidarImuData&)>;

    UDPReceiver();
    ~UDPReceiver();

    /**
     * @brief Initialize UDP socket
     * @param local_ip Local IP address to bind
     * @param local_port Local port to bind
     * @return true if successful
     */
    bool initialize(const std::string& local_ip, unsigned short local_port);

    /**
     * @brief Start receiving data in a background thread
     */
    void start();

    /**
     * @brief Stop receiving
     */
    void stop();

    /**
     * @brief Check if receiver is running
     */
    bool isRunning() const { return running_; }

    /**
     * @brief Set point cloud callback
     */
    void setPointCloudCallback(PointCloudCallback callback) {
        point_cloud_callback_ = callback;
    }

    /**
     * @brief Set IMU callback
     */
    void setImuCallback(ImuCallback callback) {
        imu_callback_ = callback;
    }

    /**
     * @brief Get last error message
     */
    std::string getLastError() const { return last_error_; }

    /**
     * @brief Get statistics
     */
    uint64_t getPacketsReceived() const { return packets_received_; }
    uint64_t getPacketsInvalid() const { return packets_invalid_; }

private:
    void receiveLoop();
    bool validatePacket(const uint8_t* data, size_t len);
    void processPacket(const uint8_t* data, size_t len);

    SOCKET socket_;
    std::string local_ip_;
    unsigned short local_port_;

    std::thread receive_thread_;
    std::atomic<bool> running_;

    PointCloudCallback point_cloud_callback_;
    ImuCallback imu_callback_;

    std::string last_error_;
    std::atomic<uint64_t> packets_received_;
    std::atomic<uint64_t> packets_invalid_;

    // Buffer for receiving
    static constexpr size_t RECV_BUFFER_SIZE = 8192;
    uint8_t recv_buffer_[RECV_BUFFER_SIZE];

#ifdef _WIN32
    bool wsa_initialized_;
#endif
};
