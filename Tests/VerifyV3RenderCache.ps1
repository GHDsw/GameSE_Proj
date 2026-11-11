param(
    [ValidateSet('Debug','Release')][string]$Configuration = 'Release',
    [string]$PlatformToolset = 'v145',
    [switch]$Travel
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$cacheRoot = Split-Path -Parent $PSScriptRoot
& (Join-Path $PSScriptRoot 'VerifyV3Environment.ps1') -Configuration $Configuration
if (-not (Get-Command msbuild.exe -ErrorAction SilentlyContinue)) {
    $cacheVswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    $cacheInstallation = & $cacheVswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $cacheInstallation) { throw 'Visual Studio C++ tools were not found.' }
    & (Join-Path $cacheInstallation 'Common7/Tools/Launch-VsDevShell.ps1') -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
}
$cacheRun = 'verification-' + [DateTime]::UtcNow.ToString('yyyyMMdd-HHmmss-fff') + '-' + $PID
$cacheOutput = Join-Path $cacheRoot ".build/v3-render-cache/$Configuration/$cacheRun"
$cacheObjects = Join-Path $cacheOutput 'objects'
New-Item -ItemType Directory -Force -Path $cacheOutput | Out-Null
Push-Location $cacheRoot
$previousClOptions = [Environment]::GetEnvironmentVariable('_CL_', 'Process')
try {
    # Keep compiler debug records in the isolated object files instead of a shared PDB server.
    $env:_CL_ = "$previousClOptions /Z7"
    & msbuild.exe SimpleGame.sln /m /nologo /verbosity:minimal "/p:Configuration=$Configuration" /p:Platform=x64 `
        "/p:PlatformToolset=$PlatformToolset" "/p:OutDir=$cacheOutput\" "/p:IntDir=$cacheObjects\"
    [Environment]::SetEnvironmentVariable('_CL_', $previousClOptions, 'Process')
    if ($LASTEXITCODE -ne 0) { throw 'Render cache game build failed.' }
    [string[]]$runArgs = if ($Travel) { @('--verify-travel', "--verify-travel-captures=$cacheOutput") }
        else { @('--verify-render-cache', "--verify-render-cache-image=$cacheOutput/verified-frame.bmp") }
    $checkName = if ($Travel) { 'Continuous travel' } else { 'Render cache' }
    & (Join-Path $cacheOutput 'SimpleGame.exe') @runArgs 2>&1 | Tee-Object -FilePath (Join-Path $cacheOutput 'verification.log')
    if ($LASTEXITCODE -ne 0) { throw "$checkName OpenGL verification failed. Log: $cacheOutput" }
    Write-Host "$checkName verification passed: $cacheOutput"
} finally {
    [Environment]::SetEnvironmentVariable('_CL_', $previousClOptions, 'Process')
    Pop-Location
}
