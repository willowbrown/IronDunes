# Optional: installs Tailscale, which lets friends play over the internet without port forwarding.
# It asks first, downloads the official installer and runs it only if Tailscale's signature is valid.
$ErrorActionPreference = 'Stop'
try {
    if (Test-Path "$env:ProgramFiles\Tailscale\tailscale.exe") {
        Write-Host 'Tailscale is already installed.'
        return
    }
    Write-Host 'Tailscale is a free-for-personal-use private network made by Tailscale Inc. (not part of this game).'
    Write-Host 'It installs a network driver, keeps running in the background and needs you to sign in.'
    if ((Read-Host 'Download and install it now? (y/n)') -notmatch '^\s*y') { return }

    $folder = Join-Path $env:TEMP ('tailscale-' + [guid]::NewGuid())
    New-Item -ItemType Directory $folder | Out-Null
    $installer = Join-Path $folder 'tailscale-setup.exe'
    Write-Host 'Downloading from pkgs.tailscale.com ...'
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    $ProgressPreference = 'SilentlyContinue'
    Invoke-WebRequest 'https://pkgs.tailscale.com/stable/tailscale-setup-latest.exe' -OutFile $installer -UseBasicParsing

    $signature = Get-AuthenticodeSignature $installer
    if ($signature.Status -ne 'Valid' -or $signature.SignerCertificate.Subject -notmatch 'O=Tailscale') {
        Write-Host 'The download is not signed by Tailscale, so it was not run.'
        return
    }
    Start-Process $installer -Wait
    Write-Host 'Done. Sign in from the Tailscale icon near the clock, then see HOW TO PLAY.txt.'
}
catch {
    Write-Host "Could not install Tailscale: $_"
    Write-Host 'You can get it yourself from https://tailscale.com/download'
}
finally {
    Read-Host 'Press Enter to close'
}
