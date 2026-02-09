@echo off
REM ============================================================
REM UniLiDAR Art - Release Build (Double-click to run)
REM ============================================================
cd /d "%~dp0"
powershell -ExecutionPolicy Bypass -File "build_release.ps1" -CreateZip
pause
