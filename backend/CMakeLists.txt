cmake_minimum_required(VERSION 3.15)
project(LidarWebSocketServer)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ============== 构建模式配置 ==============
# Debug 模式：动态链接，编译快，方便调试，保存点云文件
# Release 模式：静态链接，用于发布，不保存点云文件
if(CMAKE_BUILD_TYPE STREQUAL "Release")
    message(STATUS "=== Release mode: Static linking enabled, no debug logging ===")
    set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -static-libgcc -static-libstdc++")
    set(Boost_USE_STATIC_LIBS ON)
    add_compile_definitions(RELEASE_BUILD)  # 禁用点云文件保存
else()
    message(STATUS "=== Debug mode: Dynamic linking (faster build), debug logging enabled ===")
    set(Boost_USE_STATIC_LIBS OFF)
endif()

set(Boost_USE_STATIC_RUNTIME OFF)

# 设置输出目录
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# ============== MSYS2 路径配置 ==============
# 两种模式：
#   1. 环境变量模式：设置 MSYS2_MINGW64 环境变量（推荐）
#   2. 手动设置模式：直接修改下面的 MSYS2_PATH 变量
#
# 使用环境变量（推荐）：
#   Windows: set MSYS2_MINGW64=D:\msys2\mingw64
#   PowerShell: $env:MSYS2_MINGW64 = "D:\msys2\mingw64"
# ============================================

# 手动设置模式：如果不使用环境变量，请修改此路径
set(MSYS2_PATH_MANUAL "D:/msys2/mingw64")

# 自动选择：优先使用环境变量，否则使用手动设置
if(DEFINED ENV{MSYS2_MINGW64})
    set(MSYS2_PATH "$ENV{MSYS2_MINGW64}")
    message(STATUS "Using MSYS2 from environment: ${MSYS2_PATH}")
else()
    set(MSYS2_PATH "${MSYS2_PATH_MANUAL}")
    message(STATUS "Using MSYS2 from manual setting: ${MSYS2_PATH}")
endif()

list(APPEND CMAKE_PREFIX_PATH "${MSYS2_PATH}")

# 查找依赖包
find_package(nlohmann_json CONFIG REQUIRED)
find_package(Boost REQUIRED COMPONENTS system)

# Unitree SDK路径
set(UNITREE_SDK_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../../edge/unilidar_sdk2-2.0.4/unitree_lidar_sdk")
set(UNITREE_LIB_PATH "${UNITREE_SDK_PATH}/lib/x86_64")

# 添加头文件目录
include_directories(
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${UNITREE_SDK_PATH}/include
    ${MSYS2_PATH}/include
)

# Windows版本不需要链接预编译库，使用头文件实现

# 源文件
set(SOURCES
    src/main.cpp
    src/lidar_server.cpp
    src/websocket_handler.cpp
    src/detection_region.cpp
    src/udp_receiver.cpp
    src/osc_sender.cpp
)

# 创建可执行文件
add_executable(lidar_server ${SOURCES})

# 链接库
target_link_libraries(lidar_server
    PRIVATE
    nlohmann_json::nlohmann_json
    Boost::system
    ws2_32  # Windows socket库
    wsock32
    setupapi  # Windows设备管理
)

# 创建packet分析工具
add_executable(packet_analyzer src/packet_analyzer.cpp)
target_link_libraries(packet_analyzer
    PRIVATE
    ${UNITREE_LIB_PATH}/libunitree_lidar_sdk.a
    ws2_32
    wsock32
    setupapi
)

# Windows特定设置
if(WIN32)
    target_compile_definitions(lidar_server PRIVATE 
        _WIN32_WINNT=0x0601
        ASIO_STANDALONE
        ASIO_HAS_STD_CHRONO
    )
endif()

# 复制配置文件
configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/config/config.json
    ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/config.json
    COPYONLY
)

message(STATUS "Unitree SDK Path: ${UNITREE_SDK_PATH}")
message(STATUS "Library Path: ${UNITREE_LIB_PATH}")
