param([switch]$Installer, [switch]$Restart)
$ErrorActionPreference = 'Stop'
$projectRoot = $PSScriptRoot
$zig = Join-Path $projectRoot 'tools\zig-x86_64-windows-0.15.2\zig.exe'
if (!(Test-Path -LiteralPath $zig)) { throw 'Run bootstrap.ps1 first to download the compiler.' }
$buildDir = Join-Path $projectRoot 'build'
$appPath = Join-Path $buildDir 'PieMenu.exe'
if ($Restart) {
    Get-Process -Name PieMenu -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $appPath } | Stop-Process
}
New-Item -ItemType Directory -Force -Path $buildDir | Out-Null
$env:ZIG_GLOBAL_CACHE_DIR = Join-Path $buildDir 'zig-cache'
Push-Location $projectRoot
try {
    & $zig c++ src/main.cpp app.rc -std=c++17 -O2 -s -municode '-Wl,--subsystem,windows' -luser32 -lgdi32 -lgdiplus -lshell32 -lcomctl32 -lcomdlg32 -ladvapi32 -ldwmapi -o build/PieMenu.exe
    if ($LASTEXITCODE -ne 0) { throw 'Compilation failed.' }
    $testLog = Join-Path $buildDir 'self-test.log'
    $testProcess = Start-Process -FilePath (Join-Path $buildDir 'PieMenu.exe') -ArgumentList '--self-test' -Wait -PassThru -WindowStyle Hidden -RedirectStandardOutput $testLog
    Get-Content -LiteralPath $testLog | Write-Host
    if ($testProcess.ExitCode -ne 0) { throw "Self-tests failed: $($testProcess.ExitCode)" }
    Write-Host 'Build and self-tests passed.'
    Get-Item -LiteralPath (Join-Path $buildDir 'PieMenu.exe') | Select-Object Name,Length
    if ($Installer) {
        $iscc = Join-Path $projectRoot 'tools\inno\ISCC.exe'
        if (!(Test-Path -LiteralPath $iscc)) { throw 'Run bootstrap.ps1 -Installer first.' }
        & $iscc installer.iss
        if ($LASTEXITCODE -ne 0) { throw 'Installer build failed.' }
    }
    if ($Restart) { Start-Process -FilePath $appPath -WindowStyle Hidden }
} finally { Pop-Location }
