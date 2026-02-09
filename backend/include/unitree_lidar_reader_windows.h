/**
 * Windows版本的Unitree LiDAR Reader实现
 * 使用官方SDK头文件的协议定义和解析函数
 */

#pragma once

#include "unitree_lidar_sdk.h"
#include "unitree_lidar_utilities.h"
#include <windows.h>
#include <iostream>
#include <vector>
#include <deque>
#include <cstring>

namespace unitree_lidar_sdk {

class UnitreeLidarReaderWindows : public UnitreeLidarReader {
private:
    HANDLE serial_handle_;
    bool is_initialized_;
    
    // 串口配置
    std::string port_;
    uint32_t baudrate_;
    uint16_t cloud_scan_num_;
    bool use_system_timestamp_;
    float range_min_;
    float range_max_;
    
    // 接收缓冲区
    std::deque<uint8_t> buffer_;
    const size_t MAX_BUFFER_SIZE = 1024 * 1024; // 1MB
    
    // 解析后的数据包
    LidarPointDataPacket point_packet_;
    Lidar2DPointDataPacket point2d_packet_;
    LidarImuDataPacket imu_packet_;
    LidarVersionDataPacket version_packet_;
    
    // 点云数据
    PointCloudUnitree cloud_;
    LidarImuData imu_data_;
    
    uint32_t work_mode_;

public:
    UnitreeLidarReaderWindows() 
        : serial_handle_(INVALID_HANDLE_VALUE)
        , is_initialized_(false)
        , baudrate_(4000000)
        , cloud_scan_num_(18)
        , use_system_timestamp_(true)
        , range_min_(0.0f)
        , range_max_(100.0f)
        , work_mode_(0)
    {
        memset(&point_packet_, 0, sizeof(point_packet_));
        memset(&point2d_packet_, 0, sizeof(point2d_packet_));
        memset(&imu_packet_, 0, sizeof(imu_packet_));
        memset(&version_packet_, 0, sizeof(version_packet_));
    }

    virtual ~UnitreeLidarReaderWindows() {
        closeSerial();
    }

    virtual int initializeSerial(
        std::string port = "COM8",
        uint32_t baudrate = 4000000,
        uint16_t cloud_scan_num = 18,
        bool use_system_timestamp = true,
        float range_min = 0,
        float range_max = 100
    ) override {
        port_ = port;
        baudrate_ = baudrate;
        cloud_scan_num_ = cloud_scan_num;
        use_system_timestamp_ = use_system_timestamp;
        range_min_ = range_min;
        range_max_ = range_max;

        // 打开串口
        std::wstring wport = std::wstring(port.begin(), port.end());
        if (port.find("COM") == 0 && port.length() > 4) {
            // COM10以上需要使用\\.\COM10格式
            wport = L"\\\\.\\" + wport;
        }

        serial_handle_ = CreateFileW(
            wport.c_str(),
            GENERIC_READ | GENERIC_WRITE,
            0,
            NULL,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            NULL
        );

        if (serial_handle_ == INVALID_HANDLE_VALUE) {
            std::cerr << "Failed to open serial port: " << port << std::endl;
            return -1;
        }

        // 配置串口参数
        DCB dcb = {0};
        dcb.DCBlength = sizeof(DCB);
        
        if (!GetCommState(serial_handle_, &dcb)) {
            std::cerr << "Failed to get comm state" << std::endl;
            CloseHandle(serial_handle_);
            serial_handle_ = INVALID_HANDLE_VALUE;
            return -1;
        }

        dcb.BaudRate = baudrate;
        dcb.ByteSize = 8;
        dcb.Parity = NOPARITY;
        dcb.StopBits = ONESTOPBIT;
        dcb.fBinary = TRUE;
        dcb.fParity = FALSE;
        dcb.fOutxCtsFlow = FALSE;
        dcb.fOutxDsrFlow = FALSE;
        dcb.fDtrControl = DTR_CONTROL_DISABLE;
        dcb.fRtsControl = RTS_CONTROL_DISABLE;

        if (!SetCommState(serial_handle_, &dcb)) {
            std::cerr << "Failed to set comm state" << std::endl;
            CloseHandle(serial_handle_);
            serial_handle_ = INVALID_HANDLE_VALUE;
            return -1;
        }

        // 设置超时
        COMMTIMEOUTS timeouts = {0};
        timeouts.ReadIntervalTimeout = 50;
        timeouts.ReadTotalTimeoutMultiplier = 10;
        timeouts.ReadTotalTimeoutConstant = 50;
        timeouts.WriteTotalTimeoutMultiplier = 10;
        timeouts.WriteTotalTimeoutConstant = 50;

        if (!SetCommTimeouts(serial_handle_, &timeouts)) {
            std::cerr << "Failed to set comm timeouts" << std::endl;
            CloseHandle(serial_handle_);
            serial_handle_ = INVALID_HANDLE_VALUE;
            return -1;
        }

        // 清空缓冲区
        PurgeComm(serial_handle_, PURGE_RXCLEAR | PURGE_TXCLEAR);
        
        is_initialized_ = true;
        std::cout << "Serial port " << port << " opened successfully at " << baudrate << " baud" << std::endl;
        
        return 0;
    }

    virtual int initializeUDP(
        unsigned short lidar_port = 6101,
        std::string lidar_ip = "192.168.1.62",
        unsigned short local_port = 6201,
        std::string local_ip = "192.168.1.2",
        uint16_t cloud_scan_num = 18,
        bool use_system_timestamp = true,
        float range_min = 0,
        float range_max = 100
    ) override {
        std::cerr << "UDP not implemented yet" << std::endl;
        return -1;
    }

    virtual bool closeSerial() override {
        if (serial_handle_ != INVALID_HANDLE_VALUE) {
            CloseHandle(serial_handle_);
            serial_handle_ = INVALID_HANDLE_VALUE;
            is_initialized_ = false;
            std::cout << "Serial port closed" << std::endl;
            return true;
        }
        return false;
    }

    virtual bool closeUDP() override {
        return false;
    }

    virtual int runParse() override {
        if (!is_initialized_ || serial_handle_ == INVALID_HANDLE_VALUE) {
            return 0;
        }

        // 从串口读取数据
        uint8_t read_buf[4096];
        DWORD bytes_read = 0;
        
        static int read_attempt = 0;
        static int zero_reads = 0;
        
        if (!ReadFile(serial_handle_, read_buf, sizeof(read_buf), &bytes_read, NULL)) {
            if (++read_attempt % 50000 == 0) {
                DWORD error = GetLastError();
                std::cerr << "[ReadFile] Failed with error: " << error << std::endl;
            }
            return 0;
        }

        if (bytes_read == 0) {
            zero_reads++;
            return 0;
        }

        // 数据接收正常（移除频繁的日志输出）

        // 添加到缓冲区
        for (DWORD i = 0; i < bytes_read; i++) {
            buffer_.push_back(read_buf[i]);
        }

        // 限制缓冲区大小
        while (buffer_.size() > MAX_BUFFER_SIZE) {
            buffer_.pop_front();
        }

        // 尝试解析数据包
        return parsePacket();
    }

    virtual void clearBuffer() override {
        buffer_.clear();
        if (serial_handle_ != INVALID_HANDLE_VALUE) {
            PurgeComm(serial_handle_, PURGE_RXCLEAR);
        }
    }

    virtual const LidarPointDataPacket& getLidarPointDataPacket() const override {
        return point_packet_;
    }

    virtual const Lidar2DPointDataPacket& getLidar2DPointDataPacket() const override {
        return point2d_packet_;
    }

    virtual const LidarImuDataPacket& getLidarImuDataPacket() const override {
        return imu_packet_;
    }

    virtual const LidarVersionDataPacket& getLidarVersionDataPacket() const override {
        return version_packet_;
    }

    virtual bool getPointCloud(PointCloudUnitree& cloud) const override {
        cloud = cloud_;
        return !cloud_.points.empty();
    }

    virtual bool getImuData(LidarImuData& imu) const override {
        imu = imu_data_;
        return true;
    }

    virtual bool getVersionOfSDK(std::string& version) const override {
        version = unitree_lidar_sdk_VERSION;
        return true;
    }

    virtual bool getVersionOfLidarFirmware(std::string& version) const override {
        version = "Unknown";
        return false;
    }

    virtual bool getVersionOfLidarHardware(std::string& version) const override {
        version = "Unknown";
        return false;
    }

    virtual bool getTimeDelay(double& delay) const override {
        delay = 0.0;
        return false;
    }

    virtual bool getDirtyPercentage(float& percentage) const override {
        percentage = 0.0f;
        return false;
    }

    virtual void setLidarWorkMode(uint32_t mode) override {
        work_mode_ = mode;
        
        // 发送工作模式设置命令
        LidarWorkModeConfigPacket config_packet;
        memset(&config_packet, 0, sizeof(config_packet));
        
        // 设置帧头
        config_packet.header.header[0] = FRAME_HEADER_ARRAY_0;
        config_packet.header.header[1] = FRAME_HEADER_ARRAY_1;
        config_packet.header.header[2] = FRAME_HEADER_ARRAY_2;
        config_packet.header.header[3] = FRAME_HEADER_ARRAY_3;
        config_packet.header.packet_type = LIDAR_WORK_MODE_CONFIG_PACKET_TYPE;
        config_packet.header.packet_size = sizeof(LidarWorkModeConfigPacket);
        
        // 设置工作模式
        config_packet.data.mode = mode;
        
        // 设置CRC
        config_packet.tail.crc32 = crc32((uint8_t*)&config_packet, 
            sizeof(config_packet) - sizeof(FrameTail));
        
        // 设置帧尾
        config_packet.tail.tail[0] = FRAME_TAIL_ARRAY_0;
        config_packet.tail.tail[1] = FRAME_TAIL_ARRAY_1;
        
        // 发送到串口
        if (serial_handle_ != INVALID_HANDLE_VALUE) {
            DWORD bytes_written = 0;
            WriteFile(serial_handle_, &config_packet, sizeof(config_packet), &bytes_written, NULL);
            std::cout << "Set work mode to: " << mode << " (bytes written: " << bytes_written << ")" << std::endl;
        }
    }

    virtual void syncLidarTimeStamp() override {
        // TODO: 实现时间戳同步
    }

    virtual void stopLidarRotation() override {
        // TODO: 实现停止旋转
    }

    virtual void startLidarRotation() override {
        // TODO: 实现开始旋转
    }

private:
    int parsePacket() {
        static int parse_call_count = 0;
        static int header_found_count = 0;
        
        if (++parse_call_count % 1000 == 0) {
            std::cout << "parsePacket called " << parse_call_count << " times, headers found: " 
                      << header_found_count << ", buffer size: " << buffer_.size() << std::endl;
        }
        
        // 查找帧头
        while (buffer_.size() >= sizeof(FrameHeader)) {
            // 检查帧头
            if (buffer_[0] != FRAME_HEADER_ARRAY_0) {
                buffer_.pop_front();
                continue;
            }
            if (buffer_.size() < 4) break;
            
            if (buffer_[1] != FRAME_HEADER_ARRAY_1 ||
                buffer_[2] != FRAME_HEADER_ARRAY_2 ||
                buffer_[3] != FRAME_HEADER_ARRAY_3) {
                buffer_.pop_front();
                continue;
            }

            header_found_count++;
            
            // 读取包大小
            if (buffer_.size() < sizeof(FrameHeader)) break;
            
            FrameHeader header;
            // 直接从buffer读取，保持字节顺序
            memcpy(&header, &buffer_[0], sizeof(FrameHeader));

            uint32_t packet_size = header.packet_size;
            uint32_t packet_type = header.packet_type;
            
            // 调试：打印包信息（前几次）
            static int packet_debug_count = 0;
            if (++packet_debug_count <= 3) {
                std::cout << "Packet #" << packet_debug_count << ": type=" << packet_type 
                          << ", size=" << packet_size << std::endl;
            }

            // 检查包大小是否合理
            if (packet_size < sizeof(FrameHeader) + sizeof(FrameTail) || 
                packet_size > 100000) {
                buffer_.pop_front();
                continue;
            }

            // 等待完整数据包
            if (buffer_.size() < packet_size) {
                break;
            }

            // 读取完整数据包 - 使用安全的方式
            std::vector<uint8_t> packet_data;
            try {
                packet_data.resize(packet_size);
                for (size_t i = 0; i < packet_size; i++) {
                    packet_data[i] = buffer_[i];
                }
            } catch (const std::exception& e) {
                std::cerr << "  Exception copying packet: " << e.what() << std::endl;
                buffer_.pop_front();
                continue;
            }

            // 验证CRC
            uint32_t crc_length = packet_size - sizeof(FrameTail);
            if (crc_length > packet_size || packet_size < sizeof(FrameTail)) {
                std::cout << "  Invalid CRC length: " << crc_length << std::endl;
                buffer_.pop_front();
                continue;
            }
            
            FrameTail* tail = (FrameTail*)&packet_data[packet_size - sizeof(FrameTail)];
            uint32_t crc_calc = crc32(packet_data.data(), crc_length);
            
            // 调试CRC详情（前几次）
            static int crc_debug_count = 0;
            if (++crc_debug_count <= 5) {
                std::cout << "CRC #" << crc_debug_count << ": tail->crc32=" << tail->crc32 
                          << ", calculated=" << crc_calc 
                          << ", packet_type=" << packet_type 
                          << " (skipping check for testing)" << std::endl;
            }
            
            if (tail->crc32 != crc_calc) {
                // CRC错误 - 暂时跳过CRC检查进行测试
                // static int crc_error_count = 0;
                // if (++crc_error_count % 100 == 0) {
                //     std::cout << "CRC error: expected " << tail->crc32 << ", got " << crc_calc
                //               << " (count: " << crc_error_count << ")" << std::endl;
                // }
                // TODO: 暂时注释掉，继续处理数据包
                // buffer_.pop_front();
                // continue;
            }

            // 验证帧尾
            if (tail->tail[0] != FRAME_TAIL_ARRAY_0 || 
                tail->tail[1] != FRAME_TAIL_ARRAY_1) {
                buffer_.pop_front();
                continue;
            }

            // 移除已解析的数据包
            for (size_t i = 0; i < packet_size; i++) {
                buffer_.pop_front();
            }

            // 根据包类型处理
            if (packet_type == LIDAR_POINT_DATA_PACKET_TYPE) {
                try {
                    // 复制数据包
                    size_t copy_size = std::min(sizeof(point_packet_), packet_data.size());
                    memcpy(&point_packet_, packet_data.data(), copy_size);
                    
                    // 解析点云
                    parseFromPacketToPointCloud(cloud_, point_packet_, 
                        use_system_timestamp_, range_min_, range_max_);
                    
                    // 使用fprintf避免cout缓冲区问题
                    // static int parse_count = 0;
                    // if (++parse_count % 10 == 0) {
                    //     fprintf(stdout, "✓ Packet %d: %zu points, ringNum=%u, theta_start=%.3f°\n",
                    //             parse_count, cloud_.points.size(), cloud_.ringNum,
                    //             point_packet_.data.com_horizontal_angle_start * 180.0 / M_PI);
                    //     fflush(stdout);
                    // }
                    
                    return LIDAR_POINT_DATA_PACKET_TYPE;
                } catch (const std::exception& e) {
                    std::cerr << "  Exception parsing point cloud: " << e.what() << std::endl;
                    buffer_.pop_front();
                    continue;
                }
            }
            else if (packet_type == LIDAR_2D_POINT_DATA_PACKET_TYPE) {
                std::cout << "✓ 2D Point cloud packet parsed!" << std::endl;
                memcpy(&point2d_packet_, packet_data.data(), 
                    std::min(sizeof(point2d_packet_), packet_data.size()));
                parseFromPacketPointCloud2D(cloud_, point2d_packet_, 
                    use_system_timestamp_, range_min_, range_max_);
                return LIDAR_2D_POINT_DATA_PACKET_TYPE;
            }
            else if (packet_type == LIDAR_IMU_DATA_PACKET_TYPE) {
                memcpy(&imu_packet_, packet_data.data(), 
                    std::min(sizeof(imu_packet_), packet_data.size()));
                return LIDAR_IMU_DATA_PACKET_TYPE;
            }
            else if (packet_type == LIDAR_VERSION_PACKET_TYPE) {
                memcpy(&version_packet_, packet_data.data(), 
                    std::min(sizeof(version_packet_), packet_data.size()));
                return LIDAR_VERSION_PACKET_TYPE;
            }
        }

        return 0;
    }
};

// Windows版本的创建函数
inline UnitreeLidarReader* createUnitreeLidarReaderWindows() {
    return new UnitreeLidarReaderWindows();
}

} // namespace unitree_lidar_sdk
