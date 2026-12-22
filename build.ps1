param([string]$Zig)
$ErrorActionPreference='Stop'
if (-not $Zig) {
    $onPath = Get-Command zig.exe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    $workspaceZig = Join-Path $PSScriptRoot '../../work/toolchains/zig-x86_64-windows-0.15.2/zig.exe'
    if ($onPath) { $Zig = $onPath.Source }
    elseif (Test-Path -LiteralPath $workspaceZig -PathType Leaf) { $Zig = $workspaceZig }
    else { throw 'Zig 0.15.2 is required. Put zig.exe on PATH or pass -Zig with its full path.' }
}
$source=Join-Path $PSScriptRoot 'src'
$dist=Join-Path $PSScriptRoot 'dist'
New-Item -ItemType Directory -Force -Path $dist | Out-Null
$units=@(Get-ChildItem -LiteralPath $source -Recurse -File -Filter '*.c' | ForEach-Object {$_.FullName})
& $Zig cc -target x86-windows-gnu -std=c11 -O2 -Wall -Wextra -Werror -msse2 -mfpmath=sse -shared @units -I (Join-Path $source 'StrokeVariation') (Join-Path $source 'exports.def') -ladvapi32 -lkernel32 -o (Join-Path $dist 'Cricket07EnhancedGameplay.asi')
if($LASTEXITCODE){throw 'Build failed'}
Get-ChildItem -LiteralPath (Join-Path $PSScriptRoot 'config') -File | Copy-Item -Destination $dist -Force
