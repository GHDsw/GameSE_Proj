Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$terrainRoot = Split-Path -Parent $PSScriptRoot
$terrainOutput = Join-Path $terrainRoot '.build/terrain-rebuild'
New-Item -ItemType Directory -Force -Path $terrainOutput | Out-Null
if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    $terrainVswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    $terrainInstallation = & $terrainVswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $terrainInstallation) { throw 'Visual Studio C++ tools were not found.' }
    & (Join-Path $terrainInstallation 'Common7/Tools/Launch-VsDevShell.ps1') -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
}
Push-Location $terrainRoot
try {
    foreach ($terrainTest in @('WorldCoreTests', 'TerrainTests', 'ContinuousMovementTests')) {
        $terrainObjects = Join-Path $terrainOutput $terrainTest
        New-Item -ItemType Directory -Force -Path $terrainObjects | Out-Null
        $terrainSources = @("Tests/$terrainTest.cpp")
        if ($terrainTest -eq 'TerrainTests') { $terrainSources += 'SimpleGame/World/Terrain.cpp' }
        & cl.exe /nologo /std:c++17 /EHsc /W4 /utf-8 @terrainSources "/Fo$terrainObjects\" "/Fe$terrainOutput/$terrainTest.exe"
        if ($LASTEXITCODE -ne 0) { throw "$terrainTest compilation failed." }
        & (Join-Path $terrainOutput "$terrainTest.exe")
        if ($LASTEXITCODE -ne 0) { throw "$terrainTest failed." }
    }
    & cl.exe /nologo /std:c++17 /EHsc /utf-8 /Zs /Y- /I SimpleGame SimpleGame/World/TerrainDebugView.cpp SimpleGame/SimpleGame.cpp
    if ($LASTEXITCODE -ne 0) { throw 'Game source syntax verification failed.' }
} finally { Pop-Location }
