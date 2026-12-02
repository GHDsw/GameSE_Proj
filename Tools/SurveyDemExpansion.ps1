param(
    [string]$OutputDirectory = '.build/dem-survey',
    [UInt64]$Seed = 20261116,
    [Int64]$OriginX = -256,
    [Int64]$OriginY = -256,
    [ValidateRange(1,4096)][int]$Stride = 1,
    [ValidateRange(8,2048)][int]$Side = 512,
    [ValidateRange(1,1000000)][double]$HeightRange = 195
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$surveyRoot = Split-Path -Parent $PSScriptRoot
$surveyBuild = Join-Path $surveyRoot '.build/dem-survey-tool'
New-Item -ItemType Directory -Force $surveyBuild | Out-Null
if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    $surveyLocator = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    $surveyInstallation = & $surveyLocator -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $surveyInstallation) { throw 'Visual Studio C++ tools were not found.' }
    & (Join-Path $surveyInstallation 'Common7/Tools/Launch-VsDevShell.ps1') -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
}
Push-Location $surveyRoot
try {
    & cl.exe /nologo /O2 /std:c++17 /EHsc /utf-8 /W4 Tools/SurveyDemExpansion.cpp SimpleGame/World/MacroTerrain.cpp SimpleGame/World/ModuleMap.cpp "/Fo$surveyBuild\" "/Fe$surveyBuild/SurveyDemExpansion.exe"
    if ($LASTEXITCODE -ne 0) { throw 'DEM survey compilation failed.' }
    $surveyRange = $HeightRange.ToString([Globalization.CultureInfo]::InvariantCulture)
    & (Join-Path $surveyBuild 'SurveyDemExpansion.exe') $OutputDirectory $Seed $OriginX $OriginY $Stride $Side $surveyRange
    if ($LASTEXITCODE -ne 0) { throw 'DEM survey failed.' }
} finally { Pop-Location }
