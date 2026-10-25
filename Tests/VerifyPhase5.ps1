param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Debug'
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot
$outputRoot = Join-Path $repoRoot ".build\phase5\$Configuration"
New-Item -ItemType Directory -Force -Path $outputRoot | Out-Null
if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $installation = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $installation) { throw 'Visual Studio C++ tools were not found.' }
    & (Join-Path $installation 'Common7\Tools\Launch-VsDevShell.ps1') -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
}
$flags = @('/nologo', '/std:c++17', '/EHsc', '/W4', '/utf-8')
if ($Configuration -eq 'Debug') { $flags += @('/Od', '/RTC1', '/MDd') }
else { $flags += '/O2' }
Push-Location $repoRoot
try {
    & cl.exe @flags 'Tests\CityLayoutTests.cpp' 'SimpleGame\World\Terrain.cpp' `
        'SimpleGame\World\CityPlacement.cpp' 'SimpleGame\World\Transport.cpp' `
        'SimpleGame\World\CityLayout.cpp' 'SimpleGame\World\CityLayoutAudit.cpp' `
        'SimpleGame\World\CityStreets.cpp' `
        'SimpleGame\World\CityLots.cpp' `
        'SimpleGame\World\CityBuildings.cpp' `
        'SimpleGame\World\CityPublicSpaces.cpp' `
        'SimpleGame\World\CityDiagnostics.cpp' `
        'SimpleGame\World\CityDistrictCores.cpp' `
        'SimpleGame\World\CityInspection.cpp' `
        "/Fo$outputRoot\" "/Fe$outputRoot\CityLayoutTests.exe"
    if ($LASTEXITCODE -ne 0) { throw "City layout test build failed: $LASTEXITCODE" }
    & (Join-Path $outputRoot 'CityLayoutTests.exe')
    if ($LASTEXITCODE -ne 0) { throw "City layout tests failed: $LASTEXITCODE" }
    & cl.exe @flags 'Tests\PlayerMovementTests.cpp' "/Fo$outputRoot\" "/Fe$outputRoot\PlayerMovementTests.exe"
    if ($LASTEXITCODE -ne 0) { throw "Player movement test build failed: $LASTEXITCODE" }
    & (Join-Path $outputRoot 'PlayerMovementTests.exe')
    if ($LASTEXITCODE -ne 0) { throw "Player movement tests failed: $LASTEXITCODE" }
    Write-Host "Phase 5 city-layout, building, public-space and movement tests passed ($Configuration)."
}
finally { Pop-Location }
