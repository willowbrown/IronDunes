# Builds IronDunes-Setup.zip from the packaged Windows build: runs Inno Setup, then zips the setup exe.
$iscc = @("$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe", "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe", "$env:ProgramFiles\Inno Setup 6\ISCC.exe") | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $iscc) { throw 'Inno Setup 6 (ISCC.exe) not found.' }
$out = Join-Path (Split-Path $PSScriptRoot) 'Package\Installer'
& $iscc /Q (Join-Path $PSScriptRoot 'IronDunes.iss')
if ($LASTEXITCODE -ne 0) { throw "ISCC failed ($LASTEXITCODE)" }
Compress-Archive -Path (Join-Path $out 'IronDunes-Setup.exe') -DestinationPath (Join-Path $out 'IronDunes-Setup.zip') -Force
Write-Host "Wrote $out\IronDunes-Setup.zip"
