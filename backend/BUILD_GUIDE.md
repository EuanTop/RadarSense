# 🚀 C++ 后端编译详细指南

本指南将手把手教你如何在Windows平台上编译这个C++项目。

## 📋 前置准备

### 1. 安装 Visual Studio

下载并安装 Visual Studio 2019 或 2022（推荐2022）。

**下载地址**: https://visualstudio.microsoft.com/zh-hans/downloads/

安装时**必须**选择：
- ✅ **"使用C++的桌面开发"** 工作负载
- ✅ CMake工具
- ✅ Windows 10/11 SDK

<img src="https://docs.microsoft.com/zh-cn/cpp/build/media/vscpp-concierge-choose-workload.gif" width="600">

### 2. 安装 vcpkg (C++包管理器)

打开 **PowerShell** (管理员模式不是必须的)，执行：

```powershell
# 选择一个目录安装vcpkg，例如 C:\dev\
cd C:\dev

# 克隆vcpkg仓库
git clone https://github.com/Microsoft/vcpkg.git

# 进入目录并引导安装
cd vcpkg
.\bootstrap-vcpkg.bat
```

等待完成后，记住vcpkg的路径，例如：`C:\dev\vcpkg`

**可选：添加到PATH环境变量**
```powershell
# 将vcpkg添加到系统PATH (可选)
[Environment]::SetEnvironmentVariable("Path", $env:Path + ";C:\dev\vcpkg", [EnvironmentVariableTarget]::User)
```

### 3. 安装依赖包

使用vcpkg安装项目需要的库：

```powershell
# 在vcpkg目录下执行
cd C:\dev\vcpkg

# 安装asio (异步IO库)
.\vcpkg install asio:x64-windows

# 安装nlohmann-json (JSON库)
.\vcpkg install nlohmann-json:x64-windows
```

等待安装完成（第一次可能需要5-10分钟）。

---

## 🔨 编译步骤

### 步骤 1: 打开PowerShell

在项目后端目录打开PowerShell：
```powershell
cd F:\unilidar_art\backend
```

### 步骤 2: 创建编译目录

```powershell
mkdir build
cd build
```

### 步骤 3: 运行CMake配置

**关键命令**（请替换vcpkg路径为你的实际路径）：

```powershell
cmake .. -DCMAKE_TOOLCHAIN_FILE=C:\dev\vcpkg\scripts\buildsystems\vcpkg.cmake
```

如果成功，你会看到类似输出：
```
-- The C compiler identification is MSVC ...
-- The CXX compiler identification is MSVC ...
-- Detecting C compiler ABI info
-- Detecting C compiler ABI info - done
...
-- Configuring done
-- Generating done
-- Build files have been written to: F:/unilidar_art/backend/build
```

### 步骤 4: 编译项目

```powershell
# 编译Release版本（推荐）
cmake --build . --config Release

# 或者编译Debug版本（用于调试）
cmake --build . --config Debug
```

编译过程可能需要几分钟。成功后会显示：
```
Build succeeded.
    0 Warning(s)
    0 Error(s)
```

### 步骤 5: 查找可执行文件

编译完成后，可执行文件在：
```
F:\unilidar_art\backend\build\bin\Release\lidar_server.exe
```

---

## ▶️ 运行程序

### 基本运行

```powershell
# 进入可执行文件目录
cd F:\unilidar_art\backend\build\bin\Release

# 运行（使用默认参数，串口COM8）
.\lidar_server.exe
```

### 带参数运行

```powershell
# 指定串口号
.\lidar_server.exe --port COM8

# 设置帧率和采样率
.\lidar_server.exe --port COM8 --fps 15 --sample-rate 0.5

# 使用预设模式
.\lidar_server.exe --port COM8 --balanced
```

### 预设模式说明

| 模式 | 命令 | FPS | 采样率 | 适用场景 |
|------|------|-----|--------|----------|
| 低带宽 | `--low-bandwidth` | 10 | 20% | 网络慢 |
| 平衡 | `--balanced` | 15 | 50% | 日常使用 |
| 高质量 | `--high-quality` | 20 | 80% | 高质量 |
| 完整 | `--full` | 30 | 100% | 最高质量 |

### 查看帮助

```powershell
.\lidar_server.exe --help
```

---

## 🐛 常见问题排查

### 问题1: CMake找不到

**错误信息**: `'cmake' 不是内部或外部命令...`

**解决方案**:
1. 确认Visual Studio安装了CMake工具
2. 重新打开PowerShell（刷新环境变量）
3. 手动指定CMake路径：
   ```powershell
   & "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" ..
   ```

### 问题2: 找不到vcpkg toolchain文件

**错误信息**: `CMake Error: Could not find toolchain file`

**解决方案**: 检查vcpkg路径是否正确
```powershell
# 测试文件是否存在
Test-Path C:\dev\vcpkg\scripts\buildsystems\vcpkg.cmake
# 应该返回 True
```

### 问题3: 找不到asio或nlohmann-json

**错误信息**: `Could not find package asio` 或 `Could not find nlohmann_json`

**解决方案**: 确保已安装依赖
```powershell
cd C:\dev\vcpkg
.\vcpkg list
# 应该看到 asio:x64-windows 和 nlohmann-json:x64-windows
```

如果没有，重新安装：
```powershell
.\vcpkg install asio:x64-windows nlohmann-json:x64-windows
```

### 问题4: 找不到Unitree SDK

**错误信息**: 包含unitree相关的链接错误

**解决方案**: 确认SDK路径正确
1. 检查 `F:\edge\unilidar_sdk2-2.0.4\unitree_lidar_sdk` 是否存在
2. 如果SDK在其他位置，修改 `CMakeLists.txt` 中的路径：
   ```cmake
   set(UNITREE_SDK_PATH "你的SDK路径")
   ```

### 问题5: 串口打开失败

**错误信息**: `Failed to initialize LiDAR on COM8`

**解决方案**:
1. 检查雷达是否已连接
2. 确认串口号（可以在设备管理器中查看）
3. 确保没有其他程序占用串口
4. 尝试指定正确的串口号：
   ```powershell
   .\lidar_server.exe --port COM8  # 或 COM3, COM4 等
   ```

### 问题6: 编译错误 - C2220 warning treated as error

**解决方案**: 使用Release模式编译
```powershell
cmake --build . --config Release
```

---

## 📝 完整示例流程

从头到尾的完整命令序列：

```powershell
# 1. 安装vcpkg（仅第一次需要）
cd C:\dev
git clone https://github.com/Microsoft/vcpkg.git
cd vcpkg
.\bootstrap-vcpkg.bat
.\vcpkg install asio:x64-windows nlohmann-json:x64-windows

# 2. 编译项目
cd F:\unilidar_art\backend
mkdir build
cd build
cmake .. -DCMAKE_TOOLCHAIN_FILE=C:\dev\vcpkg\scripts\buildsystems\vcpkg.cmake
cmake --build . --config Release

# 3. 运行
cd bin\Release
.\lidar_server.exe --port COM8 --balanced
```

---

## 💡 开发提示

### 修改代码后重新编译

```powershell
cd F:\unilidar_art\backend\build
cmake --build . --config Release
```

不需要重新运行cmake配置，除非：
- 添加了新的源文件
- 修改了CMakeLists.txt
- 更改了依赖项

### 清理编译文件

```powershell
cd F:\unilidar_art\backend
Remove-Item -Recurse -Force build
```

### 在Visual Studio中打开

1. 在Visual Studio中：`文件` -> `打开` -> `CMake...`
2. 选择 `F:\unilidar_art\backend\CMakeLists.txt`
3. Visual Studio会自动配置项目
4. 点击 `生成` -> `全部生成`

---

## ✅ 验证安装成功

当你看到以下输出时，说明一切正常：

```
====================================
  Unitree L2 LiDAR WebSocket Server
====================================

Initializing Unitree LiDAR...
  Port: COM8
  Baudrate: 4000000
  Work Mode: 8
LiDAR initialized successfully!
LiDAR rotation started
Hardware version: 1.1.1.1
Firmware version: 2.3.3.0
SDK version: 2.0.2
LiDAR server started
  Target FPS: 15
  Sample rate: 50%
WebSocket server started

Server is running. Press Ctrl+C to stop.
```

恭喜！🎉 你已成功编译并运行了后端服务器！

接下来可以启动前端查看效果，或者编译 GUI 监控面板。

---

## 🖥️ GUI 监控面板编译

GUI 监控面板是一个独立的项目，使用 Dear ImGui + GLFW + OpenGL3。

### 前置要求

确保已安装 GLFW3：
```bash
# 在 MSYS2 MinGW64 终端中
pacman -S mingw-w64-x86_64-glfw
```

### 编译步骤

```bash
# 设置 PATH
export PATH="/d/msys2/mingw64/bin:/d/msys2/usr/bin:$PATH"

# 进入 GUI 目录
cd /f/unilidar_art/gui

# 创建 build 目录
mkdir -p build && cd build

# 配置 CMake
cmake ..

# 编译
cmake --build .
```

### 一行命令

```bash
export PATH="/d/msys2/mingw64/bin:/d/msys2/usr/bin:$PATH" && cd /f/unilidar_art/gui/build && cmake --build .
```

### 编译产物

```
gui/build/bin/lidar_gui.exe
```

### GUI 功能

- **自动启动后端**: GUI 启动时自动运行 lidar_server.exe
- **内置 HTTP 服务器**: 无需单独启动前端服务，直接提供 web 静态文件
- **实时状态监控**: 显示雷达连接状态、帧率、点数、OSC 发送状态
- **日志查看**: 最多显示 1000 条后端日志
- **配置管理**: 可视化修改连接参数、OSC 设置等
