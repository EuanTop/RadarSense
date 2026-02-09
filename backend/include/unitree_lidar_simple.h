#pragma once

// 使用Unitree SDK的协议定义和数据结构
#include "unitree_lidar_protocol.h"
#include "unitree_lidar_utilities.h"
#include <windows.h>
#include <string>
#include <vector>
#include <cstring>

namespace unitree_lidar_sdk {

/**
 * @brief 简化的Unitree雷达读取器实现
 * 直接使用串口API，不依赖预编译库
 */
class SimpleLidarReader {
private:
    HANDLE hSerial;
    bool initialized;
    std::vector<uint8_t> buffer;
    LidarPointDataPacket lastPacket;
    bool hasNewData;
    
public:
    SimpleLidarReader() : hSerial(INVALID_HANDLE_VALUE), initialized(false), hasNewData(false) {
        buffer.reserve(4096);
    }
    
    ~SimpleLidarReader() {
        closeSerial();
    }
    
    /**
     * @brief 初始化串口
     */
    int initializeSerial(const std::string& port, uint32_t baudrate) {
        // 打开串口
        std::string portName = "\\\\.\\" + port;
        hSerial = CreateFileA(
            portName.c_str(),
            GENERIC_READ | GENERIC_WRITE,
            0,
            NULL,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            NULL
        );
        
        if (hSerial == INVALID_HANDLE_VALUE) {
            return -1;
        }
        
        // 配置串口参数
        DCB dcbSerialParams = {0};
        dcbSerialParams.DCBlength = sizeof(dcbSerialParams);
        
        if (!GetCommState(hSerial, &dcbSerialParams)) {
            CloseHandle(hSerial);
            return -1;
        }
        
        dcbSerialParams.BaudRate = baudrate;
        dcbSerialParams.ByteSize = 8;
        dcbSerialParams.StopBits = ONESTOPBIT;
        dcbSerialParams.Parity = NOPARITY;
        
        if (!SetCommState(hSerial, &dcbSerialParams)) {
            CloseHandle(hSerial);
            return -1;
        }
        
        // 设置超时
        COMMTIMEOUTS timeouts = {0};
        timeouts.ReadIntervalTimeout = 50;
        timeouts.ReadTotalTimeoutConstant = 50;
        timeouts.ReadTotalTimeoutMultiplier = 10;
        timeouts.WriteTotalTimeoutConstant = 50;
        timeouts.WriteTotalTimeoutMultiplier = 10;
        
        if (!SetCommTimeouts(hSerial, &timeouts)) {
            CloseHandle(hSerial);
            return -1;
        }
        
        initialized = true;
        return 0;
    }
    
    /**
     * @brief 关闭串口
     */
    bool closeSerial() {
        if (hSerial != INVALID_HANDLE_VALUE) {
            CloseHandle(hSerial);
            hSerial = INVALID_HANDLE_VALUE;
        }
        initialized = false;
        return true;
    }
    
    /**
     * @brief 发送命令到雷达
     */
    bool sendCommand(uint32_t cmdType, uint32_t value = 0) {
        if (!initialized) return false;
        
        // 构建命令包
        struct CommandPacket {
            FrameHeader header;
            struct {
                DataInfo info;
                uint32_t cmd;
                uint32_t value;
            } data;
            FrameTail tail;
        } packet;
        
        // 填充头部
        packet.header.header[0] = FRAME_HEADER_ARRAY_0;
        packet.header.header[1] = FRAME_HEADER_ARRAY_1;
        packet.header.header[2] = FRAME_HEADER_ARRAY_2;
        packet.header.header[3] = FRAME_HEADER_ARRAY_3;
        packet.header.packet_type = LIDAR_USER_CMD_PACKET_TYPE;
        packet.header.packet_size = sizeof(CommandPacket);
        
        // 填充数据
        packet.data.info.seq = 0;
        packet.data.info.payload_size = sizeof(packet.data);
        packet.data.cmd = cmdType;
        packet.data.value = value;
        
        // 填充尾部
        packet.tail.tail[0] = FRAME_TAIL_ARRAY_0;
        packet.tail.tail[1] = FRAME_TAIL_ARRAY_1;
        
        // 发送
        DWORD bytesWritten;
        return WriteFile(hSerial, &packet, sizeof(packet), &bytesWritten, NULL);
    }
    
    /**
     * @brief 启动雷达旋转
     */
    bool startLidarRotation() {
        return sendCommand(USER_CMD_STANDBY_TYPE, 0);
    }
    
    /**
     * @brief 停止雷达旋转
     */
    bool stopLidarRotation() {
        return sendCommand(USER_CMD_STANDBY_TYPE, 1);
    }
    
    /**
     * @brief 设置工作模式
     */
    bool setLidarWorkMode(uint32_t mode) {
        return sendCommand(USER_CMD_CONFIG_GET, mode);
    }
    
    /**
     * @brief 解析数据
     */
    int runParse() {
        if (!initialized) return 0;
        
        // 读取数据
        uint8_t tempBuffer[1024];
        DWORD bytesRead;
        
        if (!ReadFile(hSerial, tempBuffer, sizeof(tempBuffer), &bytesRead, NULL)) {
            return 0;
        }
        
        if (bytesRead == 0) return 0;
        
        // 添加到缓冲区
        buffer.insert(buffer.end(), tempBuffer, tempBuffer + bytesRead);
        
        // 查找完整数据包
        return parseBuffer();
    }
    
    /**
     * @brief 解析缓冲区
     */
    int parseBuffer() {
        if (buffer.size() < sizeof(LidarPointDataPacket)) {
            return 0;
        }
        
        // 查找帧头
        for (size_t i = 0; i < buffer.size() - 3; i++) {
            if (buffer[i] == FRAME_HEADER_ARRAY_0 &&
                buffer[i+1] == FRAME_HEADER_ARRAY_1 &&
                buffer[i+2] == FRAME_HEADER_ARRAY_2 &&
                buffer[i+3] == FRAME_HEADER_ARRAY_3) {
                
                // 检查是否有完整数据包
                if (i + sizeof(LidarPointDataPacket) <= buffer.size()) {
                    // 复制数据包
                    memcpy(&lastPacket, &buffer[i], sizeof(LidarPointDataPacket));
                    
                    // 验证尾部
                    if (lastPacket.tail.tail[0] == FRAME_TAIL_ARRAY_0 &&
                        lastPacket.tail.tail[1] == FRAME_TAIL_ARRAY_1) {
                        
                        hasNewData = true;
                        
                        // 移除已处理的数据
                        buffer.erase(buffer.begin(), buffer.begin() + i + sizeof(LidarPointDataPacket));
                        
                        return lastPacket.header.packet_type;
                    }
                }
            }
        }
        
        // 清理过旧的数据
        if (buffer.size() > 8192) {
            buffer.erase(buffer.begin(), buffer.begin() + 4096);
        }
        
        return 0;
    }
    
    /**
     * @brief 获取点云数据
     */
    bool getPointCloud(PointCloudUnitree& cloud) {
        if (!hasNewData) return false;
        
        cloud.stamp = lastPacket.data.info.stamp.sec + lastPacket.data.info.stamp.nsec / 1.0e9;
        cloud.id = lastPacket.data.info.seq;
        cloud.ringNum = 1;
        cloud.points.clear();
        
        // Unitree L2 的垂直FOV信息 (根据实际雷达规格)
        // L2有多个扫描线，每个ring对应不同的俯仰角
        // 假设垂直FOV约±15度，多个ring分布
        const int MAX_RINGS = 16;  // L2可能有多个ring
        const float VERTICAL_FOV_DEG = 30.0f;  // 总垂直视场角(度)
        const float VERTICAL_ANGLE_STEP = VERTICAL_FOV_DEG / MAX_RINGS;  // 每个ring的角度间隔
        const float BASE_PITCH_ANGLE = -VERTICAL_FOV_DEG / 2.0f;  // 起始俯仰角
        
        // 转换点云数据
        for (uint32_t i = 0; i < lastPacket.data.point_num && i < 300; i++) {
            PointUnitree pt;
            
            float horizontal_angle = lastPacket.data.angle_min + i * lastPacket.data.angle_increment;
            float range = lastPacket.data.ranges[i] / 1000.0f; // mm to m
            
            if (range >= lastPacket.data.range_min && range <= lastPacket.data.range_max) {
                // 为每个点分配一个ring（模拟多线激光雷达）
                // 根据点的索引分配到不同的ring
                int ring_id = i % MAX_RINGS;
                
                // 计算该ring的俯仰角
                float pitch_angle_deg = BASE_PITCH_ANGLE + ring_id * VERTICAL_ANGLE_STEP;
                float pitch_angle_rad = pitch_angle_deg * M_PI / 180.0f;
                
                // 3D极坐标转笛卡尔坐标
                // x = r * cos(pitch) * cos(yaw)
                // y = r * cos(pitch) * sin(yaw)  
                // z = r * sin(pitch)
                float horizontal_range = range * cos(pitch_angle_rad);
                pt.x = horizontal_range * cos(horizontal_angle);
                pt.y = horizontal_range * sin(horizontal_angle);
                pt.z = range * sin(pitch_angle_rad);
                
                pt.intensity = lastPacket.data.intensities[i] / 255.0f;
                pt.time = i * lastPacket.data.time_increment;
                pt.ring = ring_id;
                
                cloud.points.push_back(pt);
            }
        }
        
        hasNewData = false;
        return true;
    }
    
    /**
     * @brief 获取SDK版本
     */
    bool getVersionOfSDK(std::string& version) const {
        version = "SimpleLidar 1.0.0";
        return true;
    }
    
    /**
     * @brief 获取固件版本（需要实现版本查询协议）
     */
    bool getVersionOfLidarFirmware(std::string& version) {
        // 简化实现，返回默认版本
        version = "Unknown";
        return true;
    }
    
    /**
     * @brief 获取硬件版本
     */
    bool getVersionOfLidarHardware(std::string& version) const {
        version = "L2";
        return true;
    }
};

/**
 * @brief 创建雷达读取器
 */
inline SimpleLidarReader* createSimpleLidarReader() {
    return new SimpleLidarReader();
}

} // namespace unitree_lidar_sdk
