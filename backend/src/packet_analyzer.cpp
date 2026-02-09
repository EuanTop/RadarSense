#include <iostream>
#include <map>
#include <thread>
#include <chrono>
#include "unitree_lidar_sdk.h"
#include "unitree_lidar_protocol.h"
#include "unitree_lidar_reader_windows.h"

using namespace unitree_lidar_sdk;

int main(int argc, char* argv[]) {
    std::cout << "=== L2 LiDAR Ring Detection Tool ===" << std::endl;

    UnitreeLidarReader* reader = createUnitreeLidarReaderWindows();
    if (!reader) {
        std::cerr << "Failed to create reader" << std::endl;
        std::cin.get();
        return -1;
    }

    std::string port = "COM8";
    if (argc > 1) {
        port = argv[1];
    }
    std::cout << "Using port: " << port << std::endl;

    uint32_t baudrate = 4000000;
    uint16_t test_scan_nums[] = {1, 9, 18, 36};

    for (int test_idx = 0; test_idx < 4; test_idx++) {
        uint16_t scan_num = test_scan_nums[test_idx];

        std::cout << "\n========================================" << std::endl;
        std::cout << "Testing cloud_scan_num = " << scan_num << std::endl;
        std::cout << "========================================" << std::endl;

        int init_result = reader->initializeSerial(port, baudrate, scan_num);
        if (init_result != 0) {
            std::cerr << "Init failed with code " << init_result << std::endl;
            continue;
        }
        std::cout << "Initialized successfully" << std::endl;

        PointCloudUnitree cloud;
        int packet_count = 0;
        int max_packets = 10;
        int loop_count = 0;

        std::cout << "Collecting data..." << std::endl;
        while (packet_count < max_packets && loop_count < 10000) {
            loop_count++;
            int result = reader->runParse();

            if (result == LIDAR_POINT_DATA_PACKET_TYPE) {
                const LidarPointDataPacket& raw_packet = reader->getLidarPointDataPacket();

                if (reader->getPointCloud(cloud)) {
                    packet_count++;

                    std::cout << "\n--- Packet #" << packet_count << " ---" << std::endl;
                    std::cout << "  Raw packet.point_num: " << raw_packet.data.point_num << std::endl;
                    std::cout << "  Raw packet.angle_min: " << (raw_packet.data.angle_min * 180.0 / 3.14159) << " deg" << std::endl;
                    std::cout << "  Parsed cloud.points.size(): " << cloud.points.size() << std::endl;
                    std::cout << "  Parsed cloud.ringNum: " << cloud.ringNum << std::endl;
                    std::cout << "  Parsed cloud.id: " << cloud.id << std::endl;

                    std::map<int, int> ring_dist;
                    for (size_t i = 0; i < cloud.points.size(); i++) {
                        ring_dist[cloud.points[i].ring]++;
                    }
                    std::cout << "  Ring distribution: ";
                    for (std::map<int, int>::iterator it = ring_dist.begin(); it != ring_dist.end(); ++it) {
                        std::cout << "ring" << it->first << "=" << it->second << " ";
                    }
                    std::cout << std::endl;
                }
            }

            std::this_thread::sleep_for(std::chrono::microseconds(100));
        }

        std::cout << "\nTotal packets collected: " << packet_count << std::endl;
        reader->closeSerial();
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }

    std::cout << "\n=== Analysis Complete ===" << std::endl;
    std::cout << "Press Enter to exit..." << std::endl;
    std::cin.get();

    delete reader;
    return 0;
}
