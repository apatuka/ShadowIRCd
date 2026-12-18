# Optional HTTPS download on Windows, for hosts using a corporate trust store.
$ErrorActionPreference = 'Stop'
$files = Join-Path $PSScriptRoot 'deps'
$manifest = Get-Content -Raw -LiteralPath (Join-Path $PSScriptRoot 'build-mingw-deps.sh')
$entries = [regex]::Matches($manifest, '(?m)^fetch (https://github\.com/\S+) \\\s+([a-f0-9]{64})')
if ($entries.Count -ne 3) { throw 'Unexpected dependency manifest' }
foreach ($entry in $entries) {
    $uri = [uri]$entry.Groups[1].Value
    $file = Join-Path $files ([IO.Path]::GetFileName($uri.AbsolutePath))
    $expected = $entry.Groups[2].Value
    if (!(Test-Path -LiteralPath $file) -or (Get-FileHash -LiteralPath $file).Hash -ne $expected) {
        Invoke-WebRequest -Uri $uri -OutFile $file
    }
    if ((Get-FileHash -LiteralPath $file).Hash -ne $expected) {
        throw "Invalid SHA-256 for $file"
    }
    Write-Output "Verified $file"
}
