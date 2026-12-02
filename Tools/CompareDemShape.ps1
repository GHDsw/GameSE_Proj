param([string]$OutputDirectory = '.build/dem-shape-comparison')
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$shapeRoot = Split-Path -Parent $PSScriptRoot
$shapeBuild = Join-Path $shapeRoot '.build/dem-shape-tool'
New-Item -ItemType Directory -Force $shapeBuild | Out-Null
if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    $shapeLocator = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    $shapeInstallation = & $shapeLocator -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $shapeInstallation) { throw 'Visual Studio C++ tools were not found.' }
    & (Join-Path $shapeInstallation 'Common7/Tools/Launch-VsDevShell.ps1') -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
}
Push-Location $shapeRoot
try {
    & cl.exe /nologo /O2 /std:c++17 /EHsc /utf-8 /W4 Tools/CompareDemShape.cpp SimpleGame/World/MacroTerrain.cpp SimpleGame/World/ModuleMap.cpp "/Fo$shapeBuild\" "/Fe$shapeBuild/CompareDemShape.exe"
    if ($LASTEXITCODE -ne 0) { throw 'DEM shape comparison compilation failed.' }
    & (Join-Path $shapeBuild 'CompareDemShape.exe') $OutputDirectory
    if ($LASTEXITCODE -ne 0) { throw 'DEM shape comparison failed.' }
    $shapeOutputPath = (Resolve-Path -LiteralPath $OutputDirectory).ProviderPath
    Add-Type -AssemblyName System.Drawing
    $shapeFiles = @('01-source','02-macro-raw','03-target','04-filtered','05-isolated-quantized','06-shape-change')
    $shapeLabels = @('1. 입력 DEM','2. 64×64 재표본','3. 높이 변환','4. 9×9 평활화','5. 정수 높이 시험','6. 원본 대비 형태 변화')
    foreach ($shapeRegion in @('WuyiRegion','HuangshanRegion','HuaiPlainRegion')) {
        $shapeFolder = Join-Path $shapeOutputPath $shapeRegion
        $shapeCanvas = [Drawing.Bitmap]::new(768, 584)
        $shapeGraphics = [Drawing.Graphics]::FromImage($shapeCanvas)
        $shapeFont = [Drawing.Font]::new('Malgun Gothic', 11)
        try {
            $shapeGraphics.Clear([Drawing.Color]::FromArgb(24,28,32))
            for ($shapeIndex=0; $shapeIndex -lt 6; $shapeIndex++) {
                $shapeX=($shapeIndex % 3)*256
                $shapeY=[Math]::Floor($shapeIndex/3)*292
                $shapeGraphics.DrawString($shapeLabels[$shapeIndex],$shapeFont,[Drawing.Brushes]::White,$shapeX+5,$shapeY+7)
                $shapeImage=[Drawing.Image]::FromFile((Join-Path $shapeFolder ($shapeFiles[$shapeIndex]+'.bmp')))
                try { $shapeGraphics.DrawImageUnscaled($shapeImage,$shapeX,$shapeY+36) } finally { $shapeImage.Dispose() }
            }
            $shapeCanvas.Save((Join-Path $shapeFolder 'comparison.png'),[Drawing.Imaging.ImageFormat]::Png)
        } finally { $shapeFont.Dispose(); $shapeGraphics.Dispose(); $shapeCanvas.Dispose() }
    }
} finally { Pop-Location }
