# Starts a bot match with no menu, saves a screenshot after some seconds, then quits.
# Example: .\Tools\shot.ps1 -Out C:\temp\city.png -Field 2
param(
    [Parameter(Mandatory)][string]$Out,
    [int]$Field = 0,          # 0 desert, 1 open field, 2 city
    [int]$TankMode = 0,       # 0 deathmatch, 1 team battle
    [int]$After = 20,
    [int]$CloseUp = -1,       # camera angle around your tank in degrees, for close-ups
    [string]$Engine = "$env:USERPROFILE\Epic Games\UE_5.9\Engine"
)
$project = Join-Path (Split-Path $PSScriptRoot) 'IronDunes.uproject'
$name = [IO.Path]::GetFileNameWithoutExtension($Out)
$arguments = "`"$project`" -game -windowed -ResX=1600 -ResY=900 -unattended -nosplash -autoplay -field=$Field -tankmode=$TankMode -shot=`"$Out`" -shotat=$After -log=$name.log"
if ($CloseUp -ge 0) { $arguments += " -closeup=$CloseUp" }
$process = Start-Process "$Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList $arguments -PassThru
if (-not $process.WaitForExit(480000)) { Stop-Process -Id $process.Id; 'timed out' }
