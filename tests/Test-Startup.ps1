param([Parameter(Mandatory)][string]$Game)
$ErrorActionPreference='Stop'
if(Get-Process Cricket07 -ErrorAction SilentlyContinue){throw 'Close Cricket07 before startup tests.'}
$settings=Join-Path $Game 'GameplaySettings.ini'
$log=Join-Path $Game 'EnhancedGameplay.log'
$original=[IO.File]::ReadAllBytes($settings)
$root=Split-Path -Parent $PSScriptRoot
$module='Cricket07EnhancedGameplay.asi'
$release=Join-Path $root "dist/$module"
$installed=Join-Path $Game $module
if((Get-FileHash -LiteralPath $release).Hash -ne (Get-FileHash -LiteralPath $installed).Hash){throw 'Install the current build before running startup tests.'}

function Invoke-Startup($case, $exe, $active, $disabled, [switch]$Modified){
    $sentinel=[Guid]::NewGuid().ToString()
    Add-Content -LiteralPath $log -Value $sentinel
    $p=Start-Process -FilePath $exe -WorkingDirectory $Game -WindowStyle Hidden -PassThru
    try{
        $end=(Get-Date).AddSeconds(20)
        $lines=@()
        do{
            Start-Sleep -Milliseconds 300
            $p.Refresh()
            $lines=@(Get-Content -LiteralPath $log -ErrorAction SilentlyContinue)
            if(($lines -notcontains $sentinel) -and ($lines -match 'Cricket07EnhancedGameplay 2\.4\.20 initializing') -and ($lines -match 'READY\. All requested modules applied\.|PARTIAL STARTUP')){break}
        }while(-not $p.HasExited -and (Get-Date) -lt $end)
        if($lines -contains $sentinel){throw "$case did not reset the startup log"}
        if($lines -match '\[(Bowling|FreeHit)\].*(CHECK OK:|Compatibility checks passed)'){throw "$case logged detailed Bowling or FreeHit success checks"}
        if(-not ($lines -match 'READY\. All requested modules applied\.')){throw "$case did not reach READY: $($lines -join ' | ')"}
        foreach($name in $active){if(-not ($lines -match "\[$name\] APPLIED$")){throw "$case expected $name active"}}
        foreach($name in $disabled){if(-not ($lines -match "\[$name\] Disabled by configuration\.$")){throw "$case expected $name disabled"}}
        if($Modified -and -not ($lines -match 'SHA-256 differs from reference')){throw 'Missing hash warning'}
        $until=(Get-Date).AddSeconds(10)
        do {
            Start-Sleep -Milliseconds 250
            $p.Refresh()
        } while(-not $p.HasExited -and -not $p.MainWindowHandle -and (Get-Date) -lt $until)
        if($p.HasExited -or -not $p.MainWindowHandle -or -not $p.Responding){throw "$case did not reach a responsive game window"}
        $loaded=@($p.Modules | Where-Object {$_.ModuleName -like '*.asi'} | Select-Object -ExpandProperty ModuleName)
        if($loaded -notcontains 'Cricket07EnhancedGameplay.asi'){throw 'Combined module not loaded'}
        if($loaded -match '^Cricket07(BowlingMarker|BowlingPlan|CpuVsCpu|FreeHit|Lineup|Sliders|StrokeVariation)\.asi$'){throw 'Legacy module loaded'}
        $lines | Set-Content -LiteralPath (Join-Path $PSScriptRoot "$case.log")
        Write-Output "$case passed. Responsive game, $($loaded.Count) loaded ASIs."
    }finally{
        if(-not $p.HasExited){
            [void]$p.CloseMainWindow()
            if(-not $p.WaitForExit(2500)){
                Stop-Process -Id $p.Id
                if(-not $p.WaitForExit(5000)){throw "$case test process did not exit"}
            }
        }
    }
}

$always=@('Bowling','BowlingSides','BallLength','StrokeVariation','HumanShotCandidates','Sliders')
$optional=@('BowlingRotations','FieldingRotations','CpuVsCpu','FreeHit','Lineup','LineupScreens')
$keys=@('EnableDynamicBowlingRotations','EnableDynamicFieldingRoatitions','EnableCPUvsCPU','EnableFreeHit','EnableLineupsFix','EnableBothTeamLineups')
$native=Join-Path $Game 'Cricket07.exe'
$fixture=Join-Path $Game 'Cricket07-EnhancedCompatibilityTest.exe'
if(Test-Path -LiteralPath $fixture){throw 'Compatibility fixture path already exists'}
try{
    foreach($i in 0,1){
        $text=[Text.Encoding]::UTF8.GetString($original)
        for($j=0;$j -lt $keys.Count;++$j){
            $key=$keys[$j]
            $value=[int]($i -eq $j)
            $text=[regex]::Replace($text,"(?m)^$key=[01](?=\r?$)","$key=$value")
        }
        [IO.File]::WriteAllBytes($settings,[Text.Encoding]::UTF8.GetBytes($text))
        Invoke-Startup ($optional[$i]+'Only') $native ($always+@($optional[$i])) @($optional | Where-Object {$_ -ne $optional[$i]})
    }
    [IO.File]::WriteAllBytes($settings,$original)
    Copy-Item -LiteralPath $native -Destination $fixture
    $stream=[IO.File]::Open($fixture,[IO.FileMode]::Append)
    try{$stream.WriteByte(79)}finally{$stream.Dispose()}
    Invoke-Startup 'ModifiedHash' $fixture ($always+$optional) @() -Modified
}finally{
    [IO.File]::WriteAllBytes($settings,$original)
    if(Test-Path -LiteralPath $fixture -PathType Leaf){[IO.File]::Delete($fixture)}
}
Invoke-Startup 'AllEnabled' $native ($always+$optional) @()
