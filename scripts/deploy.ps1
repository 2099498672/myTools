$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root "build"
$msys = if ($env:MSYS2_ROOT) { $env:MSYS2_ROOT } else { "D:\software\msys64" }
$ucrt = Join-Path $msys "ucrt64\bin"
$exe = Join-Path $build "mTools.exe"

if (-not (Test-Path $exe)) {
    throw "mTools.exe not found. Run cmake --build build first."
}

& (Join-Path $ucrt "windeployqt6.exe") $exe

# windeployqt does not copy the MinGW runtime DLLs.
$runtime = @(
    "libgcc_s_seh-1.dll",
    "libstdc++-6.dll",
    "libwinpthread-1.dll"
)
foreach ($dll in $runtime) {
    $source = Join-Path $ucrt $dll
    if (Test-Path $source) {
        Copy-Item $source $build -Force
    }
}

$tools = Join-Path $build "tools"
New-Item -ItemType Directory -Force -Path $tools | Out-Null
$sevenZip = Join-Path $root "resources\tools\7zr.exe"
if (Test-Path $sevenZip) {
    Copy-Item $sevenZip $tools -Force
}

$extraDlls = @(
    "libssh2-1.dll",
    "libz-1.dll",
    "libcrypto-4-x64.dll"
)
foreach ($dll in $extraDlls) {
    $source = Join-Path $ucrt $dll
    if (Test-Path $source) {
        Copy-Item $source $build -Force
    }
}

$webViewLoader = Join-Path $root "third_party\webview2\WebView2Loader.dll"
if (Test-Path $webViewLoader) {
    Copy-Item $webViewLoader $build -Force
}

Write-Host "Deployed to $build"
