# Build script for AIOpenDAQ_Demo
# Run from the project root: .\build.ps1

$ErrorActionPreference = "Stop"
$projDir = $PSScriptRoot

# Stop any running instance so the linker can overwrite the exe
Get-Process -Name "OpenDAQExplorer" -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
Start-Sleep -Milliseconds 500

# Load MSVC environment
$vsDevCmd = "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\VsDevCmd.bat"
if (-not (Test-Path $vsDevCmd)) {
    Write-Error "VS Build Tools not found at $vsDevCmd"
    exit 1
}
$envStr = cmd /c "call `"$vsDevCmd`" -arch=x64 > nul 2>&1 && set"
foreach ($line in $envStr) {
    if ($line -match '^([^=]+)=(.*)$') {
        [System.Environment]::SetEnvironmentVariable($Matches[1], $Matches[2], 'Process')
    }
}

# Add Qt6 bin (needed for moc.exe DLL resolution)
$env:PATH = "C:\Users\Spectra\radioconda\Library\bin;$env:PATH"

$cmake = "C:\Users\Spectra\AppData\Local\Python\pythoncore-3.14-64\Scripts\cmake.exe"

# Guard against a stale Debug cache: the deployed openDAQ DLLs are Release
# (link the release CRT). A Debug app links the *debug* CRT, and mixing the two
# CRT heaps corrupts memory -> nondeterministic startup hangs/crashes. If the
# existing cache isn't a Release build, force a clean reconfigure.
$cache = "$projDir\build\CMakeCache.txt"
if (Test-Path $cache) {
    $bt = (Select-String -Path $cache -Pattern '^CMAKE_BUILD_TYPE:\w+=(.*)$').Matches.Groups[1].Value
    if ($bt -and $bt -ne "Release") {
        Write-Host "=== Cache is '$bt', expected Release. Forcing clean reconfigure to avoid CRT mismatch. ===" -ForegroundColor Yellow
        Remove-Item "$projDir\build\CMakeCache.txt","$projDir\build\build.ninja" -Force -ErrorAction SilentlyContinue
        Remove-Item "$projDir\build\CMakeFiles" -Recurse -Force -ErrorAction SilentlyContinue
        # Drop any debug-CRT redistributables left over from the Debug deploy
        Get-ChildItem "$projDir\build\*.dll" -ErrorAction SilentlyContinue |
            Where-Object { $_.Name -match '140d' } |
            ForEach-Object { Remove-Item $_.FullName -Force -ErrorAction SilentlyContinue }
    }
}

# Configure if build dir doesn't exist
if (-not (Test-Path "$projDir\build\build.ninja")) {
    Write-Host "=== Configuring ===" -ForegroundColor Cyan
    $winsdk = "C:\Program Files (x86)\Windows Kits\10\bin\10.0.26100.0\x64"
    $env:PATH = "$winsdk;$env:PATH"
    & $cmake -S $projDir -B "$projDir\build" `
        -G Ninja `
        -DCMAKE_BUILD_TYPE=Release `
        "-DCMAKE_MT=$winsdk\mt.exe" `
        "-DQt6_DIR=C:\Users\Spectra\radioconda\Library\lib\cmake\Qt6" `
        "-Dopendaq_DIR=C:\opendaq-3.41\lib\cmake\opendaq"
    if ($LASTEXITCODE -ne 0) { Write-Error "Configure failed"; exit 1 }
}

# Build
Write-Host "=== Building ===" -ForegroundColor Cyan
& $cmake --build "$projDir\build" --parallel 4
if ($LASTEXITCODE -ne 0) { Write-Error "Build failed"; exit 1 }

# Sanity check: the exe must link the RELEASE CRT to match the openDAQ DLLs.
# A debug-CRT exe (VCRUNTIME140D) against release openDAQ corrupts the heap.
$deps = & dumpbin /dependents "$projDir\build\OpenDAQExplorer.exe" 2>$null
if ($deps -match 'VCRUNTIME140D\.dll|MSVCP140D\.dll') {
    Write-Error "OpenDAQExplorer.exe links the DEBUG CRT but openDAQ is Release -> heap corruption at startup. Delete build/ and rebuild Release."
    exit 1
}

# Deploy Qt6 DLLs + all runtime dependencies so the exe runs from Explorer
Write-Host "=== Deploying DLLs ===" -ForegroundColor Cyan
$buildDir = "$projDir\build"
$qtBin    = "C:\Users\Spectra\radioconda\Library\bin"
$qtPlugins = "C:\Users\Spectra\radioconda\Library\lib\qt6\plugins"

# Core Qt DLLs
foreach ($dll in @("Qt6Core","Qt6Gui","Qt6Widgets")) {
    Copy-Item "$qtBin\$dll.dll" $buildDir -Force
}

# Qt runtime dependencies (libpng, freetype, harfbuzz, ICU, PCRE2, etc.)
foreach ($dll in @(
    "libpng16","zlib","zlib1","freetype","harfbuzz",
    "brotlicommon","brotlidec","brotlienc",
    "icudt75","icuuc75","icuin75",
    "pcre2-16","double-conversion","zstd"
)) {
    $src = "$qtBin\$dll.dll"
    if (Test-Path $src) { Copy-Item $src $buildDir -Force }
}

# Qt platform plugin
New-Item -ItemType Directory -Force "$buildDir\platforms" | Out-Null
Copy-Item "$qtPlugins\platforms\qwindows.dll" "$buildDir\platforms\" -Force

# Qt styles: qmodernwindowsstyle.dll is intentionally excluded.
# It blocks on GDI/Direct2D init during first HWND creation and causes the app to hang.
# We use QStyleFactory::create("Fusion") instead, which is fully safe.
New-Item -ItemType Directory -Force "$buildDir\styles" | Out-Null
Remove-Item "$buildDir\styles\qmodernwindowsstyle.dll" -ErrorAction SilentlyContinue
# Prefer 3.41 DLLs (compiled against 3.41 headers)
Copy-Item "C:\opendaq-3.41\bin\*.dll" $buildDir -Force -ErrorAction SilentlyContinue
Remove-Item "$buildDir\modules\*.dll" -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force "$buildDir\modules" | Out-Null
Copy-Item "C:\opendaq-3.41\bin\modules\*.dll" "$buildDir\modules\" -Force -ErrorAction SilentlyContinue

Write-Host "=== Done! Run: ===" -ForegroundColor Green
Write-Host "  cd `"$buildDir`""
Write-Host "  `$env:QT_QPA_PLATFORM_PLUGIN_PATH = `"$buildDir\platforms`"; .\OpenDAQExplorer.exe"
