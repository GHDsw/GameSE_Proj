Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$worldRoot = Split-Path -Parent $PSScriptRoot
$worldOutput = Join-Path $worldRoot '.build/continental-world/cpu'
New-Item -ItemType Directory -Force -Path $worldOutput | Out-Null
if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    $worldVswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    $worldInstallation = & $worldVswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $worldInstallation) { throw 'C++ tools were not found.' }
    & (Join-Path $worldInstallation 'Common7/Tools/Launch-VsDevShell.ps1') -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
}
Push-Location $worldRoot
try {
    foreach ($worldTest in @('TerrainTests', 'ContinentalTerrainTests', 'CityPlacementTests', 'PlayerMovementTests', 'TransportTests')) {
        $worldObjects = Join-Path $worldOutput $worldTest
        New-Item -ItemType Directory -Force -Path $worldObjects | Out-Null
        $worldSources = @("Tests/$worldTest.cpp")
        if ($worldTest -ne 'PlayerMovementTests') { $worldSources += 'SimpleGame/World/Terrain.cpp' }
        if ($worldTest -eq 'CityPlacementTests') { $worldSources += 'SimpleGame/World/CityPlacement.cpp' }
        if ($worldTest -eq 'TransportTests') {
            $worldSources += 'SimpleGame/World/CityPlacement.cpp', 'SimpleGame/World/Transport.cpp', 'SimpleGame/World/TransportAudit.cpp'
        }
        & cl.exe /nologo /std:c++17 /EHsc /W4 /utf-8 /O2 @worldSources "/Fo$worldObjects\" "/Fe$worldOutput/$worldTest.exe"
        if ($LASTEXITCODE -ne 0) { throw "$worldTest compilation failed." }
        & (Join-Path $worldOutput "$worldTest.exe")
        if ($LASTEXITCODE -ne 0) { throw "$worldTest failed." }
    }
} finally { Pop-Location }
