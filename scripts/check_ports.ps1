$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot

$idfImage = 'espressif/idf:v6.1.1@sha256:2b4f966c37eaedc19542b0637a5f850b2eff9478d8e858192aa0073d92c2dc91'
$picoImage = 'corely-devices/pico:local'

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

Wait-FreeMemory
docker run --rm --volume "${root}:/work" --workdir /work $idfImage bash scripts/check_ports.sh esp_idf
if ($LASTEXITCODE -ne 0) { throw 'The ESP-IDF build or its emulator tests failed' }

docker build --quiet --tag $picoImage (Join-Path $root 'scripts/docker/pico')
if ($LASTEXITCODE -ne 0) { throw 'The Pico image did not build' }

Wait-FreeMemory
docker run --rm --volume "${root}:/work" $picoImage bash scripts/check_ports.sh pico_sdk
if ($LASTEXITCODE -ne 0) { throw 'The Pico SDK build failed' }

Write-Host 'Both ports build, and the ESP-IDF one passes in the emulator.'
