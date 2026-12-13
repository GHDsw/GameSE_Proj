param(
    [ValidateSet('Debug','Release')][string]$Configuration = 'Debug',
    [ValidateSet('WorldCoreTests','V3FoundationTests','EnvironmentTests','TerrainPresentationTests','TerrainCacheTests','HydrologyTests','ContinentTests','WaterBalanceTests','WatershedTests','ModuleMapTests','MacroTerrainTests','FarDemTests','AffinityTests','ContinuousWorldTests')]
    [string[]]$Tests = @('WorldCoreTests','V3FoundationTests','EnvironmentTests','TerrainPresentationTests','TerrainCacheTests','HydrologyTests','ContinentTests','WaterBalanceTests','WatershedTests','ModuleMapTests','MacroTerrainTests','FarDemTests','AffinityTests','ContinuousWorldTests')
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$v3Root = Split-Path -Parent $PSScriptRoot
$v3Output = Join-Path $v3Root ".build/v3-environment/$Configuration/tests"
New-Item -ItemType Directory -Path $v3Output -Force | Out-Null
if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    $v3Vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    $v3Installation = & $v3Vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $v3Installation) { throw 'Visual Studio C++ tools were not found.' }
    & (Join-Path $v3Installation 'Common7/Tools/Launch-VsDevShell.ps1') -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
}
Push-Location $v3Root
try {
    foreach ($v3Test in $Tests) {
        $v3Objects = Join-Path $v3Output $v3Test
        New-Item -ItemType Directory -Path $v3Objects -Force | Out-Null
        $v3Flags = @('/nologo','/std:c++17','/EHsc','/utf-8','/W4')
        if ($Configuration -eq 'Debug') { $v3Flags += @('/Od','/RTC1','/MDd') }
        else { $v3Flags += '/O2' }
        $v3Sources = @("Tests/$v3Test.cpp")
        if ($v3Test -eq 'AffinityTests') { $v3Sources += @('SimpleGame/World/Affinity.cpp','SimpleGame/World/VillagePopulation.cpp') }
        if ($v3Test -eq 'MacroTerrainTests') {
            $v3Sources += @('SimpleGame/World/Affinity.cpp','SimpleGame/World/VillagePopulation.cpp','SimpleGame/World/VillageMap.cpp','SimpleGame/World/CompoundLayout.cpp','SimpleGame/World/CityLayout.cpp','SimpleGame/World/NationalRoads.cpp')
        }
        if ($v3Test -eq 'ContinuousWorldTests') {
            $v3Sources += @('SimpleGame/World/ContinuousWorld.cpp','SimpleGame/World/BanditEncounters.cpp','SimpleGame/World/Affinity.cpp','SimpleGame/World/VillagePopulation.cpp','SimpleGame/World/VillageMap.cpp','SimpleGame/World/SettlementPopulation.cpp','SimpleGame/World/MinorSchools.cpp','SimpleGame/World/CityLayout.cpp','SimpleGame/World/CompoundLayout.cpp')
        }
        if ($v3Test -in @('ModuleMapTests','MacroTerrainTests','FarDemTests','ContinuousWorldTests')) { $v3Sources += 'SimpleGame/World/ModuleMap.cpp' }
        if ($v3Test -in @('MacroTerrainTests','FarDemTests')) { $v3Sources += 'SimpleGame/World/MacroTerrain.cpp' }
        if ($v3Test -in @('EnvironmentTests','TerrainPresentationTests','TerrainCacheTests')) { $v3Sources += 'SimpleGame/World/Environment.cpp' }
        if ($v3Test -in @('EnvironmentTests','WatershedTests')) { $v3Sources += 'SimpleGame/World/CitySiteSurvey.cpp' }
        if ($v3Test -eq 'HydrologyTests') { $v3Sources += @('SimpleGame/World/Hydrology.cpp','SimpleGame/World/LakeTopology.cpp') }
        if ($v3Test -eq 'ContinentTests') { $v3Sources += @('SimpleGame/World/Continent.cpp','SimpleGame/World/ContinentHydrology.cpp','SimpleGame/World/Hydrology.cpp','SimpleGame/World/LakeTopology.cpp') }
        if ($v3Test -in @('WaterBalanceTests','WatershedTests')) { $v3Sources += @('SimpleGame/World/WaterBalance.cpp','SimpleGame/World/Continent.cpp','SimpleGame/World/ContinentHydrology.cpp','SimpleGame/World/Hydrology.cpp','SimpleGame/World/LakeTopology.cpp') }
        if ($v3Test -eq 'WatershedTests') { $v3Sources += @('SimpleGame/World/WatershedPreparation.cpp','SimpleGame/World/WatershedSurface.cpp') }
        & cl.exe @v3Flags @v3Sources "/Fo$v3Objects\" "/Fe$v3Output/$v3Test.exe"
        if ($LASTEXITCODE -ne 0) { throw "$v3Test compilation failed." }
        if ($v3Test -eq 'ContinentTests') { & (Join-Path $v3Output "$v3Test.exe") (Join-Path $v3Output 'continent-map.bmp') }
        elseif ($v3Test -in @('WatershedTests','FarDemTests')) { & (Join-Path $v3Output "$v3Test.exe") $v3Objects }
        else { & (Join-Path $v3Output "$v3Test.exe") }
        if ($LASTEXITCODE -ne 0) { throw "$v3Test failed." }
    }
} finally { Pop-Location }
