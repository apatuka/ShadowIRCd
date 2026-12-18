# Run the paired installation from Iniciar.cmd. The foreground Anope process
# can handle Ctrl+C and flush its database before the IRC daemon is stopped.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$daemon = Join-Path $root 'bin\ircd.exe'
$services = Join-Path $root 'anope\bin\anope.exe'
if (Get-Process -Name ircd,anope -ErrorAction SilentlyContinue |
        Where-Object { $_.Path -in @($daemon, $services) }) {
    throw 'This ShadowIRCd or Anope instance is already running.'
}
Set-Location -LiteralPath $root
$server = Start-Process -FilePath $daemon -ArgumentList '-foreground' -WorkingDirectory $root -WindowStyle Hidden -PassThru
try {
    $deadline = (Get-Date).AddSeconds(15)
    do {
        Start-Sleep -Milliseconds 250
        if ($server.HasExited -or (Get-Date) -gt $deadline) {
            throw 'ShadowIRCd did not start. Check logs\ircd.log.'
        }
        $listener = Get-NetTCPConnection -OwningProcess $server.Id -State Listen -ErrorAction SilentlyContinue
    } until ($listener)
    & $services --nofork
    if ($LASTEXITCODE -ne 0) {
        throw 'Anope stopped. Check anope\logs.'
    }
} finally {
    if (-not $server.HasExited) {
        Stop-Process -InputObject $server
    }
}
