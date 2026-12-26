@echo off
rem Runs an Iron Dunes server with nobody playing on it. Friends join this PC's IP address.
rem field: 0 desert, 1 open field, 2 city.  tankmode: 0 deathmatch, 1 team battle.  bots: 0 to 15.
set FIELD=0
set TANKMODE=1
set BOTS=7
cd /d "%~dp0"
powershell -NoProfile -Command "$p = Start-Process -PassThru -FilePath '.\IronDunes\Binaries\Win64\IronDunes-Win64-Shipping.exe' -ArgumentList '-hostonly -nullrhi -nosound -unattended -field=%FIELD% -tankmode=%TANKMODE% -bots=%BOTS%'; Write-Host 'Iron Dunes server is running. Friends join with this PC''s IP address (UDP port 7777).'; Read-Host 'Press Enter to stop the server'; if (-not $p.HasExited) { Stop-Process -Id $p.Id }"
