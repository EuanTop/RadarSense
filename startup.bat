@echo off
set DESKTOP=%USERPROFILE%\Desktop
set PROJECT_DIR=%DESKTOP%\浮生一梦
cd /d "%PROJECT_DIR%\release"
if exist "lidar_server.exe" start "" "lidar_server.exe"
timeout /t 30 /nobreak >nul
cd /d "%PROJECT_DIR%"
if exist "TeaDreamTD.toe" start "" "TeaDreamTD.toe"
