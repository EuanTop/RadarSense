# ============================================================
# UniLiDAR Art - Release Build Script
# ============================================================
# Usage: .\scripts\build_release.ps1
# Requirements: MSYS2 MinGW64 and Node.js
# ============================================================

param(
    [switch]$SkipBackend,
    [switch]$SkipFrontend,
    [switch]$CreateZip,
    [string]$OutputDir = "release"
)

$ErrorActionPreference = "Stop"
$ProjectRoot = Split-Path -Parent $PSScriptRoot
$BackendDir = Join-Path $ProjectRoot "backend"
$FrontendDir = Join-Path $ProjectRoot "frontend"
$ReleaseDir = Join-Path $ProjectRoot $OutputDir

# ============================================================
# 路径配置（两种模式）
# ============================================================
# 模式1：环境变量（推荐）
#   设置环境变量 MSYS2_MINGW64 和 NODEJS_PATH
#   PowerShell: $env:MSYS2_MINGW64 = "D:\msys2\mingw64"
#   PowerShell: $env:NODEJS_PATH = "D:\nodejs"
#
# 模式2：手动设置
#   直接修改下面的默认路径
# ============================================================

# 手动设置模式：默认路径（如果不使用环境变量，请修改这里）
$MSYS2_MINGW_DEFAULT = "D:\msys2\mingw64"
$NODEJS_PATH_DEFAULT = "D:\nodjsNVM"

# 自动选择：优先使用环境变量
if ($env:MSYS2_MINGW64) {
    $MSYS2_MINGW = $env:MSYS2_MINGW64
    Write-Host "Using MSYS2 from environment: $MSYS2_MINGW" -ForegroundColor Green
} else {
    $MSYS2_MINGW = $MSYS2_MINGW_DEFAULT
    Write-Host "Using MSYS2 from default: $MSYS2_MINGW" -ForegroundColor Yellow
}

if ($env:NODEJS_PATH) {
    $NODEJS_PATH = $env:NODEJS_PATH
    Write-Host "Using Node.js from environment: $NODEJS_PATH" -ForegroundColor Green
} else {
    $NODEJS_PATH = $NODEJS_PATH_DEFAULT
    Write-Host "Using Node.js from default: $NODEJS_PATH" -ForegroundColor Yellow
}

$MINGW_BIN = Join-Path $MSYS2_MINGW "bin"
$MSYS2_USR_BIN = Join-Path (Split-Path $MSYS2_MINGW -Parent) "usr\bin"

Write-Host "============================================================" -ForegroundColor Cyan
Write-Host "  UniLiDAR Art - Release Build Script" -ForegroundColor Cyan
Write-Host "============================================================" -ForegroundColor Cyan
Write-Host ""
Write-Host "Project Root: $ProjectRoot"
Write-Host "Output Dir:   $ReleaseDir"
Write-Host ""

# ============================================================
# Step 1: Prepare release directory
# ============================================================
Write-Host "[1/5] Preparing release directory..." -ForegroundColor Yellow

# Backup user config files if they exist
$BackupDir = Join-Path $ProjectRoot "release_backup_temp"
$UserConfigFiles = @("region_config.json", "calibration_data.json")
$HasBackup = $false

if (Test-Path $ReleaseDir) {
    $ConfigDir = Join-Path $ReleaseDir "config"
    if (Test-Path $ConfigDir) {
        foreach ($file in $UserConfigFiles) {
            $FilePath = Join-Path $ConfigDir $file
            if (Test-Path $FilePath) {
                if (-not $HasBackup) {
                    New-Item -ItemType Directory -Path $BackupDir -Force | Out-Null
                    $HasBackup = $true
                }
                Write-Host "  Backing up $file..."
                Copy-Item $FilePath $BackupDir
            }
        }
    }

    Write-Host "  Cleaning existing release directory..."
    Remove-Item -Recurse -Force $ReleaseDir
}

New-Item -ItemType Directory -Path $ReleaseDir | Out-Null
New-Item -ItemType Directory -Path (Join-Path $ReleaseDir "config") | Out-Null
New-Item -ItemType Directory -Path (Join-Path $ReleaseDir "web") | Out-Null

Write-Host "  Done!" -ForegroundColor Green

# ============================================================
# Step 2: Build backend (Release mode)
# ============================================================
if (-not $SkipBackend) {
    Write-Host ""
    Write-Host "[2/5] Building backend (Release mode)..." -ForegroundColor Yellow

    $BuildDir = Join-Path $BackendDir "build"

    # Clean old build directory
    if (Test-Path $BuildDir) {
        Write-Host "  Cleaning old build directory..."
        Remove-Item -Recurse -Force $BuildDir
    }

    New-Item -ItemType Directory -Path $BuildDir | Out-Null

    # Set PATH to use MSYS2 tools
    $env:PATH = "$MINGW_BIN;$MSYS2_USR_BIN;$env:PATH"

    Push-Location $BuildDir
    try {
        Write-Host "  Running CMake..."
        & cmake .. -G "MSYS Makefiles" -DCMAKE_BUILD_TYPE=Release
        if ($LASTEXITCODE -ne 0) { throw "CMake configuration failed" }

        Write-Host "  Building..."
        & cmake --build . -- -j4
        if ($LASTEXITCODE -ne 0) { throw "Build failed" }

        Write-Host "  Backend build completed!" -ForegroundColor Green
    }
    finally {
        Pop-Location
    }
} else {
    Write-Host ""
    Write-Host "[2/5] Skipping backend build (--SkipBackend)" -ForegroundColor Gray
}

# ============================================================
# Step 2.5: Build GUI (Release mode)
# ============================================================
if (-not $SkipBackend) {
    Write-Host ""
    Write-Host "[2.5/5] Building GUI (Release mode)..." -ForegroundColor Yellow

    $GUIDir = Join-Path $ProjectRoot "gui"
    $GUIBuildDir = Join-Path $GUIDir "build"

    # Check if GUI directory exists
    if (Test-Path $GUIDir) {
        # Clean old build directory
        if (Test-Path $GUIBuildDir) {
            Write-Host "  Cleaning old GUI build directory..."
            Remove-Item -Recurse -Force $GUIBuildDir
        }

        New-Item -ItemType Directory -Path $GUIBuildDir | Out-Null

        # Set PATH to use MSYS2 tools
        $env:PATH = "$MINGW_BIN;$MSYS2_USR_BIN;$env:PATH"

        Push-Location $GUIBuildDir
        try {
            Write-Host "  Running CMake for GUI..."
            & cmake .. -G "MSYS Makefiles" -DCMAKE_BUILD_TYPE=Release
            if ($LASTEXITCODE -ne 0) { throw "GUI CMake configuration failed" }

            Write-Host "  Building GUI..."
            & cmake --build . -- -j4
            if ($LASTEXITCODE -ne 0) { throw "GUI build failed" }

            Write-Host "  GUI build completed!" -ForegroundColor Green
        }
        finally {
            Pop-Location
        }
    } else {
        Write-Host "  GUI directory not found, skipping..." -ForegroundColor Gray
    }
}

# ============================================================
# Step 3: Build frontend
# ============================================================
if (-not $SkipFrontend) {
    Write-Host ""
    Write-Host "[3/5] Building frontend..." -ForegroundColor Yellow

    Push-Location $FrontendDir
    try {
        # Add Node.js to PATH
        $env:PATH = "$NODEJS_PATH;$env:PATH"

        Write-Host "  Installing dependencies..."
        & npm install
        if ($LASTEXITCODE -ne 0) { throw "npm install failed" }

        Write-Host "  Building production bundle..."
        & npx vite build
        if ($LASTEXITCODE -ne 0) { throw "vite build failed" }

        Write-Host "  Frontend build completed!" -ForegroundColor Green
    }
    finally {
        Pop-Location
    }
} else {
    Write-Host ""
    Write-Host "[3/5] Skipping frontend build (--SkipFrontend)" -ForegroundColor Gray
}

# ============================================================
# Step 4: Collect files to release directory
# ============================================================
Write-Host ""
Write-Host "[4/5] Collecting files..." -ForegroundColor Yellow

# Copy backend exe
$ExePath = Join-Path $BackendDir "build\bin\lidar_server.exe"
if (Test-Path $ExePath) {
    Write-Host "  Copying lidar_server.exe..."
    Copy-Item $ExePath $ReleaseDir
} else {
    Write-Host "  WARNING: lidar_server.exe not found!" -ForegroundColor Red
}

# Copy GUI exe
$GUIExePath = Join-Path $ProjectRoot "gui\build\bin\lidar_gui.exe"
if (Test-Path $GUIExePath) {
    Write-Host "  Copying lidar_gui.exe..."
    Copy-Item $GUIExePath $ReleaseDir
} else {
    Write-Host "  WARNING: lidar_gui.exe not found!" -ForegroundColor Yellow
}

# Copy config file
$ConfigPath = Join-Path $BackendDir "config\config.json"
if (Test-Path $ConfigPath) {
    Write-Host "  Copying config.json..."
    Copy-Item $ConfigPath (Join-Path $ReleaseDir "config")
}

# Restore user config files from backup (check if backup dir exists, not just $HasBackup)
# This handles the case where a previous build failed after backup but before restore
if (Test-Path $BackupDir) {
    Write-Host "  Restoring user config files from backup..."
    foreach ($file in $UserConfigFiles) {
        $BackupFile = Join-Path $BackupDir $file
        if (Test-Path $BackupFile) {
            Copy-Item $BackupFile (Join-Path $ReleaseDir "config")
            Write-Host "    Restored $file" -ForegroundColor Green
        }
    }
    Remove-Item -Recurse -Force $BackupDir
}

# Collect dependency DLLs (backup in case static linking fails)
Write-Host "  Checking for required DLLs..."
$RequiredDLLs = @(
    "libgcc_s_seh-1.dll",
    "libwinpthread-1.dll",
    "libstdc++-6.dll"
)

$NeedDLLs = $false
foreach ($dll in $RequiredDLLs) {
    $DllPath = Join-Path $MINGW_BIN $dll
    if (Test-Path $DllPath) {
        Write-Host "  Copying $dll (backup)..."
        Copy-Item $DllPath $ReleaseDir
        $NeedDLLs = $true
    }
}

if ($NeedDLLs) {
    Write-Host "  Note: DLLs copied as backup. You can test without them if static linking worked." -ForegroundColor Gray
}

# Copy startup scripts
Write-Host "  Copying startup scripts..."
Copy-Item (Join-Path $PSScriptRoot "start_server.bat") $ReleaseDir
Copy-Item (Join-Path $PSScriptRoot "start_frontend.bat") $ReleaseDir
$StartGUIScript = Join-Path $PSScriptRoot "start_gui.bat"
if (Test-Path $StartGUIScript) {
    Copy-Item $StartGUIScript $ReleaseDir
}

# Copy frontend build files
$FrontendDist = Join-Path $FrontendDir "dist"
if (Test-Path $FrontendDist) {
    Write-Host "  Copying frontend files..."
    Copy-Item -Recurse "$FrontendDist\*" (Join-Path $ReleaseDir "web")
} else {
    Write-Host "  WARNING: Frontend dist not found!" -ForegroundColor Red
}

# Copy 3D model files
$PublicDir = Join-Path $FrontendDir "public"
$ModelFiles = @("space.glb", "spaceSolid.glb", "space.stl")
foreach ($model in $ModelFiles) {
    $ModelPath = Join-Path $PublicDir $model
    if (Test-Path $ModelPath) {
        Write-Host "  Copying $model..."
        Copy-Item $ModelPath (Join-Path $ReleaseDir "web")
    }
}

Write-Host "  File collection completed!" -ForegroundColor Green

# ============================================================
# Step 5: Create README
# ============================================================
Write-Host ""
Write-Host "[5/5] Creating README..." -ForegroundColor Yellow

$ReadmeContent = @"
============================================================
  UniLiDAR Art - Portable Release
============================================================

Quick Start:
1. Double-click start_server.bat to start backend
2. Double-click start_frontend.bat to start frontend
3. Open browser: http://localhost:5173

============================================================
  Backend Server
============================================================

Option A: Double-click start_server.bat (default config)

Option B: Command line with custom parameters
  lidar_server.exe --port COM8 --fps 30 --websocket-port 8080

Parameters:
  --port          Serial port (e.g. COM8) or UDP mode
  --fps           Target frame rate (default 30)
  --sample-rate   Sample rate 0.0-1.0 (default 1.0)
  --websocket-port WebSocket port (default 8080)
  --udp           Use UDP mode to connect LiDAR

Presets:
  --balanced      15fps, 50% sampling
  --high-quality  20fps, 80% sampling
  --full          30fps, 100% sampling

============================================================
  Frontend
============================================================

Option A: Double-click start_frontend.bat (auto-detect Python/Node.js)

Option B: Manual start
  cd web
  python -m http.server 5173

============================================================
  Directory Structure
============================================================

release/
  lidar_server.exe      Backend server
  start_server.bat      Backend startup script
  start_frontend.bat    Frontend startup script
  config/
    config.json         Configuration file
  web/                  Frontend static files
    index.html
    assets/
    *.glb               3D models
  *.dll                 Runtime libraries (if needed)

============================================================
  Requirements
============================================================

- Windows 10/11 64-bit
- Python 3.x or Node.js (for frontend HTTP server)
- Modern browser (Chrome/Firefox/Edge)

============================================================
  Notes
============================================================

- Ensure LiDAR is connected and serial port is correct
- Firewall must allow WebSocket port (default 8080)
- If frontend cannot connect, check WebSocket port

Build Date: $(Get-Date -Format "yyyy-MM-dd HH:mm:ss")
"@

$ReadmeContent | Out-File -FilePath (Join-Path $ReleaseDir "README.txt") -Encoding UTF8

Write-Host "  README created!" -ForegroundColor Green

# ============================================================
# Optional: Create ZIP archive
# ============================================================
if ($CreateZip) {
    Write-Host ""
    Write-Host "[Bonus] Creating ZIP archive..." -ForegroundColor Yellow

    $ZipName = "unilidar_art_release_$(Get-Date -Format 'yyyyMMdd_HHmmss').zip"
    $ZipPath = Join-Path $ProjectRoot $ZipName

    Compress-Archive -Path "$ReleaseDir\*" -DestinationPath $ZipPath -Force

    Write-Host "  ZIP created: $ZipPath" -ForegroundColor Green
}

# ============================================================
# Done
# ============================================================
Write-Host ""
Write-Host "============================================================" -ForegroundColor Cyan
Write-Host "  Build completed successfully!" -ForegroundColor Green
Write-Host "============================================================" -ForegroundColor Cyan
Write-Host ""
Write-Host "Release directory: $ReleaseDir"
Write-Host ""
Write-Host "Contents:"
Get-ChildItem $ReleaseDir -Recurse | Where-Object { -not $_.PSIsContainer } | ForEach-Object {
    $RelPath = $_.FullName.Substring($ReleaseDir.Length + 1)
    $Size = "{0:N0} KB" -f ($_.Length / 1KB)
    Write-Host "  $RelPath ($Size)"
}
Write-Host ""

# Note: libwinpthread-1.dll is always required for clock_gettime and pthread functions
# Even with -static-libgcc -static-libstdc++, winpthread cannot be fully statically linked
Write-Host "Checking DLL requirements..." -ForegroundColor Yellow

# Remove DLLs that are not needed (libgcc and libstdc++ are statically linked)
$OptionalDLLs = @("libgcc_s_seh-1.dll", "libstdc++-6.dll")
foreach ($dll in $OptionalDLLs) {
    $DllPath = Join-Path $ReleaseDir $dll
    if (Test-Path $DllPath) {
        Remove-Item $DllPath -Force
        Write-Host "  Removed $dll (statically linked)" -ForegroundColor Green
    }
}

# Keep libwinpthread-1.dll - it's required for clock_gettime
$WinPthreadDll = Join-Path $ReleaseDir "libwinpthread-1.dll"
if (Test-Path $WinPthreadDll) {
    Write-Host "  Keeping libwinpthread-1.dll (required for POSIX functions)" -ForegroundColor Yellow
}

Write-Host ""
Write-Host "Done! You can now copy the '$OutputDir' folder to another computer." -ForegroundColor Cyan
