@echo off
REM ============================================================
REM UniLiDAR Art - Start Server (Copy to release folder)
REM ============================================================
REM This script will be copied to the release folder

echo ============================================================
echo   UniLiDAR Art - Server Startup
echo ============================================================
echo.

REM Default settings
set PORT=COM8
set FPS=30
set WS_PORT=8080

REM Check if config exists
if exist config\config.json (
    echo Config file found: config\config.json
) else (
    echo WARNING: config\config.json not found!
)

echo.
echo Starting lidar_server.exe with default settings...
echo   Port: %PORT%
echo   FPS: %FPS%
echo   WebSocket Port: %WS_PORT%
echo.
echo Press Ctrl+C to stop the server
echo ============================================================
echo.

lidar_server.exe --port %PORT% --fps %FPS% --websocket-port %WS_PORT%

pause
