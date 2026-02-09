# Windows 平台编译完整指南

## 问题说明

Unitree SDK提供的是Linux格式的静态库（`.a`文件），Windows MSVC无法直接使用。

## 解决方案：安装MinGW-w64

### 方案 A：使用 WinLibs MinGW（最快，推荐）

#### 1. 下载 WinLibs MinGW
访问：https://winlibs.com/
或直接下载（推荐）：
- **GCC 13.2.0**: https://github.com/brechtsanders/winlibs_mingw/releases/download/13.2.0-16.0.6-11.0.0-msvcrt-r1/winlibs-x86_64-posix-seh-gcc-13.2.0-mingw-w64msvcrt-11.0.0-r1.zip

#### 2. 解压到固定位置
解压到 `C:\mingw64` 或 `D:\mingw64`（推荐简短路径）

#### 3. 添加到系统PATH
将以下路径添加到系统环境变量：
```
C:\mingw64\bin
```

**操作步骤**：
1. 右键"此电脑" → 属性 → 高级系统设置
2. 环境变量 → 系统变量 → Path → 编辑
3. 新建 → 输入 `C:\mingw64\bin`
4. 确定保存，**重启PowerShell**

#### 4. 验证安装
```powershell
g++ --version
mingw32-make --version
```

#### 5. 编译项目
```powershell
cd F:\unilidar_art\backend
Remove-Item -Recurse -Force build
mkdir build
cd build

# 使用MinGW生成器
cmake .. -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
mingw32-make
```

---

### 方案 B：使用 MSYS2（如果你想用包管理器）

#### 1. 下载安装 MSYS2
访问：https://www.msys2.org/
下载并安装 `msys2-x86_64-latest.exe`

#### 2. 更新 MSYS2
打开 "MSYS2 MSYS" 终端，运行：
```bash
pacman -Syu
```
关闭终端后重新打开，再次运行：
```bash
pacman -Su
```

#### 3. 安装开发工具
```bash
pacman -S mingw-w64-x86_64-gcc
pacman -S mingw-w64-x86_64-cmake
pacman -S mingw-w64-x86_64-asio
pacman -S mingw-w64-x86_64-nlohmann-json
pacman -S make
```

#### 4. 添加到PATH
将以下路径添加到系统环境变量：
```
C:\msys64\mingw64\bin
```

#### 5. 编译项目
打开 PowerShell：
```powershell
cd F:\unilidar_art\backend
Remove-Item -Recurse -Force build
mkdir build
cd build

# 使用MinGW生成器
cmake .. -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
mingw32-make
```

可执行文件位置：`F:\unilidar_art\backend\build\bin\lidar_server.exe`

---

### 方案 B：使用 vcpkg + MinGW

#### 1. 安装 MinGW
```powershell
# 使用 vcpkg 安装 MinGW 工具链
cd F:\vcpkg
.\vcpkg install mingw:x64-windows
```

#### 2. 下载独立 MinGW
或直接下载：https://github.com/niXman/mingw-builds-binaries/releases
选择 `x86_64-posix-seh` 版本

---

### 方案 C：快速测试（不重新编译）

如果只是想快速测试，可以：

1. 在 WSL2 (Windows Subsystem for Linux) 中编译
2. 使用 Docker 容器
3. 下载预编译的 MinGW 版本

---

## 完整编译步骤（使用MSYS2）

### 1. 安装依赖后验证
```powershell
g++ --version
cmake --version
```

### 2. 清理并重新编译
```powershell
cd F:\unilidar_art\backend
Remove-Item -Recurse -Force build -ErrorAction SilentlyContinue
mkdir build
cd build

# 配置（使用MinGW）
cmake .. -G "MinGW Makefiles" `
  -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_CXX_COMPILER=g++ `
  -DCMAKE_C_COMPILER=gcc

# 编译
mingw32-make -j4
```

### 3. 运行程序
```powershell
cd bin
.\lidar_server.exe --port COM8 --balanced
```

---

## 前端编译（不受影响）

前端使用 Node.js，不需要 MinGW：

```powershell
cd F:\unilidar_art\frontend
npm install
npm run dev
```

---

## 故障排查

### 问题 1: 找不到 g++
**解决**：确保 `C:\msys64\mingw64\bin` 在 PATH 中，重启 PowerShell

### 问题 2: CMake 找不到编译器
**解决**：明确指定编译器：
```powershell
cmake .. -G "MinGW Makefiles" `
  -DCMAKE_CXX_COMPILER=C:/msys64/mingw64/bin/g++.exe `
  -DCMAKE_C_COMPILER=C:/msys64/mingw64/bin/gcc.exe
```

### 问题 3: 链接错误
**解决**：检查库路径，确保使用的是 MinGW 版本的依赖库

---

## 需要我帮助吗？

请告诉我你选择哪个方案，我可以协助你完成安装和编译！

推荐顺序：
1. **方案 A（MSYS2）** - 最完整，适合长期开发
2. **方案 B** - 如果你已经有 vcpkg
3. **方案 C** - 快速测试原型
