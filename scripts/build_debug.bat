@echo off
REM ============================================================
REM UniLiDAR Art - Debug Build (Windows CMD/PowerShell)
REM ============================================================
REM 用法: 双击运行或在命令行执行 scripts\build_debug.bat
REM ============================================================
REM
REM 路径配置（两种模式）：
REM   模式1：环境变量（推荐）
REM     set MSYS2_MINGW64=D:\msys2\mingw64
REM   模式2：手动设置
REM     直接修改下面的 MSYS2_PATH 变量
REM ============================================================

REM 手动设置模式：默认路径（如果不使用环境变量，请修改这里）
set MSYS2_PATH_DEFAULT=D:\msys2\mingw64

REM 自动选择：优先使用环境变量
if defined MSYS2_MINGW64 (
    set MSYS2_PATH=%MSYS2_MINGW64%
    echo Using MSYS2 from environment: %MSYS2_MINGW64%
) else (
    set MSYS2_PATH=%MSYS2_PATH_DEFAULT%
    echo Using MSYS2 from default: %MSYS2_PATH_DEFAULT%
)

echo ============================================================
echo   UniLiDAR Art - Debug Build
echo ============================================================
echo.

REM 设置 MSYS2 PATH
set PATH=%MSYS2_PATH%\bin;%MSYS2_PATH%\..\usr\bin;%PATH%

REM 项目路径
set PROJECT_ROOT=%~dp0..
set BUILD_DIR=%PROJECT_ROOT%\backend\build

echo Project Root: %PROJECT_ROOT%
echo Build Dir:    %BUILD_DIR%
echo.

REM 检查编译工具
echo [1/3] Checking build tools...
where g++ >nul 2>&1
if %ERRORLEVEL% neq 0 (
    echo ERROR: g++ not found! Please check MSYS2 installation.
    pause
    exit /b 1
)
where cmake >nul 2>&1
if %ERRORLEVEL% neq 0 (
    echo ERROR: cmake not found! Please check MSYS2 installation.
    pause
    exit /b 1
)
echo   Build tools OK!

REM 创建 build 目录
echo.
echo [2/3] Preparing build directory...
if not exist "%BUILD_DIR%" (
    mkdir "%BUILD_DIR%"
    echo   Created build directory
)

REM 编译
echo.
echo [3/3] Building (Debug mode)...
cd /d "%BUILD_DIR%"

REM 如果没有 CMakeCache.txt，运行 cmake 配置
if not exist "CMakeCache.txt" (
    echo   Running CMake configuration...
    cmake .. -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug
    if %ERRORLEVEL% neq 0 (
        echo ERROR: CMake configuration failed!
        pause
        exit /b 1
    )
)

REM 编译
echo   Compiling...
cmake --build . -- -j4
if %ERRORLEVEL% neq 0 (
    echo ERROR: Build failed!
    pause
    exit /b 1
)

echo.
echo ============================================================
echo   Build completed!
echo ============================================================
echo.
echo Executable: %BUILD_DIR%\bin\lidar_server.exe
echo.
echo To run:
echo   cd %BUILD_DIR%\bin
echo   lidar_server.exe --port COM8 --fps 30
echo.
pause
