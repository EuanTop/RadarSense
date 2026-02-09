#!/bin/bash
# ============================================================
# UniLiDAR Art - Debug Build Script (for MSYS2/Git Bash)
# ============================================================
# 用法: 在 MSYS2 MinGW64 Shell 或 Git Bash 中运行
#       ./scripts/build_debug.sh
# ============================================================

set -e

# 设置 MSYS2 PATH
export PATH="/d/msys2/mingw64/bin:/d/msys2/usr/bin:$PATH"

PROJECT_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BACKEND_DIR="$PROJECT_ROOT/backend"
BUILD_DIR="$BACKEND_DIR/build"

echo "============================================================"
echo "  UniLiDAR Art - Debug Build"
echo "============================================================"
echo ""
echo "Project Root: $PROJECT_ROOT"
echo "Build Dir:    $BUILD_DIR"
echo ""

# 检查编译工具
echo "[1/3] Checking build tools..."
which g++ > /dev/null 2>&1 || { echo "ERROR: g++ not found!"; exit 1; }
which cmake > /dev/null 2>&1 || { echo "ERROR: cmake not found!"; exit 1; }
echo "  g++:   $(which g++)"
echo "  cmake: $(which cmake)"
echo "  Done!"

# 创建 build 目录（如果不存在）
echo ""
echo "[2/3] Preparing build directory..."
if [ ! -d "$BUILD_DIR" ]; then
    mkdir -p "$BUILD_DIR"
    echo "  Created build directory"
fi

# 编译
echo ""
echo "[3/3] Building (Debug mode)..."
cd "$BUILD_DIR"

# 如果 CMakeCache.txt 不存在，运行 cmake 配置
if [ ! -f "CMakeCache.txt" ]; then
    echo "  Running CMake configuration..."
    cmake .. -DCMAKE_BUILD_TYPE=Debug
fi

# 编译
echo "  Compiling..."
cmake --build . -- -j4

echo ""
echo "============================================================"
echo "  Build completed!"
echo "============================================================"
echo ""
echo "Executable: $BUILD_DIR/bin/lidar_server.exe"
echo ""
echo "To run:"
echo "  cd $BUILD_DIR/bin"
echo "  ./lidar_server.exe --port COM8 --fps 30"
