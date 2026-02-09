# 🎨 前端启动指南

非常简单！前端使用React + Vite，只需几个命令。

## 📋 前置要求

### 安装 Node.js

下载并安装 Node.js 18 或更高版本：
**下载地址**: https://nodejs.org/

推荐安装 LTS 版本（长期支持版）。

安装后验证：
```powershell
node --version
# 应该显示 v18.x.x 或更高

npm --version
# 应该显示 9.x.x 或更高
```

---

## 🚀 启动步骤

### 1. 打开 PowerShell

```powershell
cd F:\unilidar_art\frontend
```

### 2. 安装依赖（首次需要）

```powershell
npm install
```

这会下载所有需要的包，第一次可能需要几分钟。

### 3. 启动开发服务器

```powershell
npm run dev
```

你会看到：
```
  VITE v5.0.8  ready in 500 ms

  ➜  Local:   http://localhost:5173/
  ➜  Network: http://192.168.1.100:5173/
  ➜  press h to show help
```

### 4. 打开浏览器

访问 http://localhost:5173/

---

## 🎯 使用说明

### 确保后端已运行

在另一个PowerShell窗口中运行后端：
```powershell
cd F:\unilidar_art\backend\build\bin\Release
.\lidar_server.exe --port COM8 --balanced
```

### 前端界面功能

1. **连接状态**: 右上角显示WebSocket连接状态
   - 绿色 = 已连接
   - 红色 = 未连接

2. **统计信息**: 左侧面板实时显示
   - 帧率 (FPS)
   - 点云点数
   - 总帧数
   - 数据传输速率

3. **点云数据**: 显示最新接收的点云信息和样本点

---

## 🔧 其他命令

### 构建生产版本

```powershell
npm run build
```

生成的文件在 `dist/` 目录。

### 预览生产构建

```powershell
npm run preview
```

---

## 🐛 常见问题

### 端口被占用

如果5173端口被占用，Vite会自动使用5174, 5175等。

或者手动指定端口：
```powershell
npm run dev -- --port 3000
```

### npm install 失败

尝试：
```powershell
# 清理缓存
npm cache clean --force

# 重新安装
Remove-Item -Recurse -Force node_modules
Remove-Item package-lock.json
npm install
```

### 无法连接WebSocket

1. 确认后端已启动
2. 检查WebSocket地址（默认 ws://localhost:8080）
3. 查看浏览器控制台错误信息

---

## 📱 开发调试

### 打开浏览器开发者工具

- Chrome/Edge: 按 `F12` 或 `Ctrl+Shift+I`
- 查看 `Console` 标签页可以看到WebSocket连接日志
- 查看 `Network` -> `WS` 可以看到WebSocket通信

### 热更新

修改代码后，页面会自动刷新，无需手动重启。

---

## ✅ 完整测试流程

```powershell
# 终端1: 启动后端
cd F:\unilidar_art\backend\build\bin\Release
.\lidar_server.exe --port COM8 --balanced

# 终端2: 启动前端
cd F:\unilidar_art\frontend
npm install  # 仅首次
npm run dev

# 浏览器: 访问
# http://localhost:5173
```

成功后你应该看到：
- ✅ 连接状态显示"已连接"
- ✅ 统计信息开始更新
- ✅ 可以看到点云数据实时接收

---

## 🎨 下一步

现在数据已经成功传输到前端了！

下一阶段我们将：
1. 集成 Three.js 进行3D渲染
2. 实现点云可视化
3. 添加交互控制（旋转、缩放等）

准备好了吗？😊
