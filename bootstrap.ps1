param([switch]$Installer)
$ErrorActionPreference = 'Stop'
$toolsDir = Join-Path $PSScriptRoot 'tools'
New-Item -ItemType Directory -Force -Path $toolsDir | Out-Null
$zigDir = Join-Path $toolsDir 'zig-x86_64-windows-0.15.2'
if (!(Test-Path -LiteralPath (Join-Path $zigDir 'zig.exe'))) {
    $archive = Join-Path $toolsDir 'zig.zip'
    $index = Invoke-RestMethod 'https://ziglang.org/download/index.json'
    $release = $index.'0.15.2'.'x86_64-windows'
    if (!$release -or !$release.shasum) { throw 'Official compiler release metadata is missing.' }
    Invoke-WebRequest -Uri $release.tarball -OutFile $archive
    if ((Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLowerInvariant() -ne $release.shasum) { throw 'Compiler checksum mismatch.' }
    Expand-Archive -LiteralPath $archive -DestinationPath $toolsDir -Force
}
if ($Installer -and !(Test-Path -LiteralPath (Join-Path $toolsDir 'inno\ISCC.exe'))) {
    $setup = Join-Path $toolsDir 'innosetup.exe'
    Invoke-WebRequest 'https://github.com/jrsoftware/issrc/releases/download/is-6_7_4/innosetup-6.7.4.exe' -OutFile $setup
    $signature = Get-AuthenticodeSignature -LiteralPath $setup
    if ($signature.Status -ne 'Valid' -or $signature.SignerCertificate.Subject -notmatch 'Pyrsys B.V.') { throw 'Installer compiler signature verification failed.' }
    $destination = Join-Path $toolsDir 'inno'
    $installProcess = Start-Process -FilePath $setup -ArgumentList @('/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART','/CURRENTUSER','/NOICONS',('/DIR="' + $destination + '"')) -Wait -PassThru -WindowStyle Hidden
    if ($installProcess.ExitCode -ne 0) { throw 'Installer compiler installation failed.' }
}
