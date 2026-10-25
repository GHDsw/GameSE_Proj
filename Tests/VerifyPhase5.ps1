param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Debug',
    [ValidateSet('phase5', 'phase6')]
    [string]$OutputPhase = 'phase5'
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot
$outputRoot = Join-Path $repoRoot ".build\$OutputPhase\$Configuration"
New-Item -ItemType Directory -Force -Path $outputRoot | Out-Null
$verificationStarted = [DateTime]::UtcNow.ToString('o')
$runName = 'verification-' + [DateTime]::UtcNow.ToString('yyyyMMdd-HHmmss-fff') + '-' + $PID
$logRoot = Join-Path $outputRoot $runName
New-Item -ItemType Directory -Path $logRoot | Out-Null
$verificationStage = 'toolchain'
$verificationError = ''
$completedChecks = @()
$revision = 'unavailable'
$branch = 'unavailable'
$sourceChanges = @()
function Write-VerificationSummary([string]$State) {
    $finished = if ($State -eq 'running') { $null } else { [DateTime]::UtcNow.ToString('o') }
    $summary = [ordered]@{
        state = $State; scope = "CPU tests only; not a $OutputPhase completion decision"
        configuration = $Configuration; stage = $verificationStage
        startedUtc = $verificationStarted; finishedUtc = $finished
        revision = $revision; branch = $branch; sourceChanges = $sourceChanges
        completedChecks = $completedChecks; logDirectory = $logRoot; error = $verificationError
    }
    $json = $summary | ConvertTo-Json -Depth 4
    $json | Set-Content -LiteralPath (Join-Path $logRoot 'summary.json') -Encoding UTF8
    $json | Set-Content -LiteralPath (Join-Path $outputRoot 'verification-summary.json') -Encoding UTF8
}
Write-VerificationSummary 'running'
try {
    if (Get-Command git -ErrorAction SilentlyContinue) {
        $revision = (& git -C $repoRoot rev-parse HEAD) -join ''
        $branch = (& git -C $repoRoot branch --show-current) -join ''
        $sourceChanges = @(& git -C $repoRoot status --porcelain -- SimpleGame/World SimpleGame/Scene `
            SimpleGame/SimpleGame.cpp SimpleGame/SimpleGame.vcxproj Tests)
    }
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
        $verificationStage = 'city-build'
        Write-VerificationSummary 'running'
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
            'SimpleGame\World\CityDesignRules.cpp' `
            "/Fo$outputRoot\" "/Fe$outputRoot\CityLayoutTests.exe" 2>&1 |
            Tee-Object -FilePath (Join-Path $logRoot 'city-build.log')
        if ($LASTEXITCODE -ne 0) { throw "City layout test build failed: $LASTEXITCODE" }
        $completedChecks += 'city-build'
        $verificationStage = 'city-tests'
        Write-VerificationSummary 'running'
        & (Join-Path $outputRoot 'CityLayoutTests.exe') 2>&1 |
            Tee-Object -FilePath (Join-Path $logRoot 'city-tests.log')
        if ($LASTEXITCODE -ne 0) { throw "City layout tests failed: $LASTEXITCODE" }
        $completedChecks += 'city-tests'
        $verificationStage = 'movement-build'
        Write-VerificationSummary 'running'
        & cl.exe @flags 'Tests\PlayerMovementTests.cpp' "/Fo$outputRoot\" "/Fe$outputRoot\PlayerMovementTests.exe" 2>&1 |
            Tee-Object -FilePath (Join-Path $logRoot 'movement-build.log')
        if ($LASTEXITCODE -ne 0) { throw "Player movement test build failed: $LASTEXITCODE" }
        $completedChecks += 'movement-build'
        $verificationStage = 'movement-tests'
        Write-VerificationSummary 'running'
        & (Join-Path $outputRoot 'PlayerMovementTests.exe') 2>&1 |
            Tee-Object -FilePath (Join-Path $logRoot 'movement-tests.log')
        if ($LASTEXITCODE -ne 0) { throw "Player movement tests failed: $LASTEXITCODE" }
        $completedChecks += 'movement-tests'
        $verificationStage = 'complete'
        Write-VerificationSummary 'passed'
        Write-Host "$OutputPhase city-layout, building, public-space and movement tests passed ($Configuration)."
        Write-Host "CPU verification summary: $(Join-Path $outputRoot 'verification-summary.json')"
    }
    finally { Pop-Location }
}
catch {
    $verificationError = $_.Exception.Message
    Write-VerificationSummary 'failed'
    throw
}
