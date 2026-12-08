$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot

function Wait-FreeMemory([double]$MinimumGB = 2) {
    if (-not $IsWindows) { return }
    for ($i = 0; $i -lt 60; $i++) {
        $freeGB = (Get-CimInstance Win32_OperatingSystem).FreePhysicalMemory / 1MB
        if ($freeGB -ge $MinimumGB) { return }
        if ($i -eq 0) { Write-Host ("Waiting for {0} GB free memory, {1:N1} GB now" -f $MinimumGB, $freeGB) }
        Start-Sleep -Seconds 10
    }
    throw "Less than $MinimumGB GB free memory after ten minutes"
}

python (Join-Path $root 'scripts/no_comments.py')
if ($LASTEXITCODE -ne 0) { throw 'Comments found' }

$image = 'corely-devices/host:local'
docker build --quiet --tag $image (Join-Path $root 'scripts/docker/host')
if ($LASTEXITCODE -ne 0) { throw 'The host image did not build' }

Wait-FreeMemory
docker run --rm --volume "${root}:/work" $image bash scripts/check.sh
if ($LASTEXITCODE -ne 0) { throw 'A check failed' }
