Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$landformRoot = Split-Path -Parent $PSScriptRoot
$landformOutput = Join-Path $landformRoot '.build/terrain-elevation/landforms'
New-Item -ItemType Directory -Force -Path $landformOutput | Out-Null
if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    $landformVswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    $landformInstallation = & $landformVswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $landformInstallation) { throw 'Visual Studio C++ tools were not found.' }
    & (Join-Path $landformInstallation 'Common7/Tools/Launch-VsDevShell.ps1') -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
}
Push-Location $landformRoot
try {
    foreach ($landformTest in @('TerrainLandformTests', 'TerrainReliefTests', 'TerrainFeatureTests')) {
        $landformObjects = Join-Path $landformOutput $landformTest
        New-Item -ItemType Directory -Force -Path $landformObjects | Out-Null
        $landformSources = @("Tests/$landformTest.cpp")
        if ($landformTest -ne 'TerrainReliefTests') { $landformSources += 'SimpleGame/World/Terrain.cpp' }
        & cl.exe /nologo /std:c++17 /EHsc /W4 /utf-8 @landformSources "/Fo$landformObjects\" "/Fe$landformOutput/$landformTest.exe"
        if ($LASTEXITCODE -ne 0) { throw "$landformTest compilation failed." }
        & (Join-Path $landformOutput "$landformTest.exe")
        if ($LASTEXITCODE -ne 0) { throw "$landformTest failed." }
    }
} finally { Pop-Location }
