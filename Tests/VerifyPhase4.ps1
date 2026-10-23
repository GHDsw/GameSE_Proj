param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Debug',
    [string]$PlatformToolset = 'v145',
    [switch]$SkipGame
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot
$buildRoot = Join-Path $repoRoot ".build\phase4\$Configuration"
New-Item -ItemType Directory -Force -Path $buildRoot | Out-Null

if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $installation = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $installation) { throw 'Visual Studio C++ tools were not found.' }
    & (Join-Path $installation 'Common7\Tools\Launch-VsDevShell.ps1') -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
}

function Assert-Command([string]$Label) {
    if ($LASTEXITCODE -ne 0) { throw "$Label failed (exit $LASTEXITCODE)." }
}

function Build-ConsoleTest([string]$Name, [string[]]$Sources) {
    $flags = @('/nologo', '/std:c++17', '/EHsc', '/W4', '/utf-8')
    if ($Configuration -eq 'Release') { $flags += '/O2' }
    else { $flags += @('/Od', '/RTC1', '/MDd') }
    & cl.exe @flags @Sources "/Fo$buildRoot\" "/Fe$buildRoot\$Name.exe"
    Assert-Command "Build $Name"
}

Push-Location $repoRoot
try {
    $terrain = 'SimpleGame\World\Terrain.cpp'
    $cities = 'SimpleGame\World\CityPlacement.cpp'
    $transport = 'SimpleGame\World\Transport.cpp'
    $audit = 'SimpleGame\World\TransportAudit.cpp'
    $cases = @(
        @('WorldCoreTests', 'Tests\WorldCoreTests.cpp'),
        @('TransportBackboneTests', 'Tests\TransportBackboneTests.cpp'),
        @('PlayerMovementTests', 'Tests\PlayerMovementTests.cpp'),
        @('TerrainTests', 'Tests\TerrainTests.cpp', $terrain),
        @('CityPlacementTests', 'Tests\CityPlacementTests.cpp', $terrain, $cities),
        @('TransportTests', 'Tests\TransportTests.cpp', $terrain, $cities, $transport, $audit),
        @('ConnectedTransportTests', 'Tests\ConnectedTransportTests.cpp', $terrain, $cities, $transport, $audit)
    )
    foreach ($case in $cases) {
        $name = $case[0]
        Build-ConsoleTest $name $case[1..($case.Length - 1)]
        & (Join-Path $buildRoot "$name.exe")
        Assert-Command $name
    }
    Build-ConsoleTest 'TransportPlanningBenchmark' @('Tests\TransportPlanningBenchmark.cpp', $terrain, $cities, $transport)
    & (Join-Path $buildRoot 'TransportPlanningBenchmark.exe') |
        Tee-Object -FilePath (Join-Path $buildRoot 'planning.log')
    Assert-Command 'Transport planning benchmark'
    Build-ConsoleTest 'TransportSurvey' @('Tests\TransportSurvey.cpp', $terrain, $cities, $transport, $audit)
    $surveys = @(
        @('-11', '13', '8', '7'),
        @('-5', '-5', '11', '11'),
        @('-5', '-5', '11', '11', '42'),
        @('-5', '-5', '11', '11', '123456789'),
        @('-16', '-16', '32', '32'),
        @('-16', '-16', '32', '32', '42'),
        @('-16', '-16', '32', '32', '123456789'),
        @('64', '64', '24', '24'),
        @('-256', '-256', '24', '24'),
        @('128', '-128', '24', '24', '987654321')
    )
    foreach ($survey in $surveys) {
        & (Join-Path $buildRoot 'TransportSurvey.exe') @survey |
            Tee-Object -FilePath (Join-Path $buildRoot 'survey.log') -Append
        Assert-Command 'Transport survey'
    }

    if (-not $SkipGame) {
        $gameOutput = Join-Path $buildRoot 'game'
        $gameObjects = Join-Path $buildRoot 'game-obj'
        & msbuild.exe 'SimpleGame.sln' /m /nologo /verbosity:minimal "/p:Configuration=$Configuration" /p:Platform=x64 "/p:PlatformToolset=$PlatformToolset" "/p:OutDir=$gameOutput\" "/p:IntDir=$gameObjects\"
        Assert-Command 'Game build'
        Copy-Item -LiteralPath (Join-Path $repoRoot "x64\$Configuration\freeglut.dll"), (Join-Path $repoRoot "x64\$Configuration\glew32.dll") -Destination $gameOutput
        Push-Location (Join-Path $repoRoot 'SimpleGame')
        try {
            & (Join-Path $gameOutput 'SimpleGame.exe') --verify-phase4 (Join-Path $buildRoot 'phase4-frame.bmp') 2>&1 |
                Tee-Object -FilePath (Join-Path $buildRoot 'game.log')
            Assert-Command 'OpenGL verification'
        }
        finally { Pop-Location }
    }
    Write-Host "Phase 4 verification passed ($Configuration). Results: $buildRoot"
}
finally { Pop-Location }
