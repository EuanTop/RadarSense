$content = @'
@echo off
set DESKTOP=%USERPROFILE%\Desktop
set PROJECT_DIR=%DESKTOP%\浮生一梦
cd /d "%PROJECT_DIR%\release"
if exist "lidar_server.exe" start "" "lidar_server.exe"
timeout /t 30 /nobreak >nul
cd /d "%PROJECT_DIR%"
if exist "TeaDreamTD.toe" start "" "TeaDreamTD.toe"
'@
$path = "$env:APPDATA\Microsoft\Windows\Start Menu\Programs\Startup\startup.bat"
[System.IO.File]::WriteAllText($path, $content, [System.Text.Encoding]::Default)
Write-Host "Done! File saved to: $path"
