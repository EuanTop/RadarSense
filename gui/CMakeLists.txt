cmake_minimum_required(VERSION 3.15)
project(LidarGUI)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ============== 构建模式配置 ==============
if(CMAKE_BUILD_TYPE STREQUAL "Release")
    message(STATUS "=== Release mode: Static linking enabled ===")
    set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -static-libgcc -static-libstdc++")
else()
    message(STATUS "=== Debug mode ===")
endif()

# 设置输出目录
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# ============== MSYS2 路径配置 ==============
# 两种模式：
#   1. 环境变量模式：设置 MSYS2_MINGW64 环境变量（推荐）
#   2. 手动设置模式：直接修改下面的 MSYS2_PATH_MANUAL 变量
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

# 查找 OpenGL
find_package(OpenGL REQUIRED)

# GLFW 静态库路径
set(GLFW_STATIC_LIB "${MSYS2_PATH}/lib/libglfw3.a")

# ImGui 源文件
set(IMGUI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui)
set(IMGUI_SOURCES
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_demo.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_glfw.cpp
    ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp
)

# 添加头文件目录
include_directories(
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${IMGUI_DIR}
    ${IMGUI_DIR}/backends
    ${MSYS2_PATH}/include
)

# 源文件
set(SOURCES
    src/main.cpp
    src/gui_window.cpp
    src/process_manager.cpp
    src/log_buffer.cpp
    src/http_server.cpp
    src/i18n.cpp
    ${IMGUI_SOURCES}
)

# 创建可执行文件（WIN32 表示 Windows GUI 应用，不显示控制台）
add_executable(lidar_gui WIN32 ${SOURCES})

# 链接库
target_link_libraries(lidar_gui
    PRIVATE
    ${GLFW_STATIC_LIB}
    OpenGL::GL
)

# Windows 特定设置
if(WIN32)
    target_link_libraries(lidar_gui PRIVATE
        gdi32
        shell32
        ws2_32
    )
    target_compile_definitions(lidar_gui PRIVATE
        _WIN32_WINNT=0x0601
    )
endif()

message(STATUS "ImGui directory: ${IMGUI_DIR}")
message(STATUS "Output directory: ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
