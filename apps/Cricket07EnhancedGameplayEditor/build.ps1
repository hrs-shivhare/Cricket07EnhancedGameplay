$ErrorActionPreference = 'Stop'
$compiler = Join-Path $env:WINDIR 'Microsoft.NET\Framework\v4.0.30319\csc.exe'
$dist = Join-Path $PSScriptRoot 'dist'
$defaults = Join-Path $PSScriptRoot 'defaults'
$output = Join-Path $dist 'Cricket07EnhancedGameplayEditor.exe'
$settings = Join-Path $defaults 'GameplaySettings.ini'
$sliders = Join-Path $defaults 'GameplaySliders.ini'

New-Item -ItemType Directory -Force -Path $dist | Out-Null
& $compiler /nologo /target:winexe /platform:anycpu /optimize+ /warnaserror+ `
    /r:System.Windows.Forms.dll /r:System.Drawing.dll /r:System.Core.dll `
    "/out:$output" "/resource:$settings,GameplaySettings.ini" "/resource:$sliders,GameplaySliders.ini" `
    (Join-Path $PSScriptRoot 'Program.cs') (Join-Path $PSScriptRoot 'IniFile.cs')
if ($LASTEXITCODE) {
    throw 'The Windows Forms editor build failed.'
}

foreach ($ini in @($settings, $sliders)) {
    $destination = Join-Path $dist (Split-Path -Leaf $ini)
    if (-not (Test-Path -LiteralPath $destination)) {
        Copy-Item -LiteralPath $ini -Destination $destination
    }
}
Get-Item -LiteralPath $output, (Join-Path $dist 'GameplaySettings.ini'), (Join-Path $dist 'GameplaySliders.ini')
