@echo off
REM ============================================================
REM UniLiDAR Art - Start GUI Monitor
REM ============================================================

echo ============================================================
echo   UniLiDAR Art - GUI Monitor
echo ============================================================
echo.

cd /d "%~dp0"

if exist lidar_gui.exe (
    echo Starting GUI monitor...
    start "" lidar_gui.exe
) else (
    echo ERROR: lidar_gui.exe not found!
    echo Please run build_release.ps1 first.
    pause
)
