$env:MSBUILDDISABLENODEREUSE = '1'
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot

function Wait-FreeMemory([double]$MinimumGB = 2) {
    if (-not $IsWindows) { return }
    for ($i = 0; $i -lt 60; $i++) {
        $freeGB = (Get-CimInstance Win32_OperatingSystem).FreePhysicalMemory / 1MB
        if ($freeGB -ge $MinimumGB) { return }
        if ($i -eq 0) { Write-Host ("Waiting for {0} GB free memory, {1:N1} GB now" -f $MinimumGB, $freeGB) }
        Start-Sleep -Seconds 10
    }
    Write-Warning "Starting with less than $MinimumGB GB free memory"
}

$failed = @()

Push-Location $root
try {
    dotnet tool restore
    dotnet csharpier format .
    dotnet clean Corely.DeviceLink.slnx --verbosity minimal -m:1
    dotnet build Corely.DeviceLink.slnx --verbosity minimal -m:1
    if ($LASTEXITCODE -ne 0) { $failed += 'build' }
    dotnet build-server shutdown | Out-Null

    $projects = dotnet sln Corely.DeviceLink.slnx list | Where-Object { $_ -match 'Tests\.csproj$' }
    foreach ($project in $projects) {
        Wait-FreeMemory
        dotnet test --project $project --no-build --coverage --ignore-exit-code 8
        if ($LASTEXITCODE -ne 0) { $failed += $project }
    }

    python (Join-Path $root 'scripts/deps.py')
    Push-Location (Join-Path $root 'micropython/tests')
    try {
        python -m unittest discover -s . -t .
        if ($LASTEXITCODE -ne 0) { $failed += 'micropython' }
    }
    finally { Pop-Location }
    python (Join-Path $root 'scripts/micropython.py') check
    if ($LASTEXITCODE -ne 0) { $failed += 'mpy-cross' }
    python (Join-Path $root 'scripts/micropython.py') package-check
    if ($LASTEXITCODE -ne 0) { $failed += 'package.json' }

    if (Get-Command dart -ErrorAction SilentlyContinue) {
        Push-Location (Join-Path $root 'dart')
        try {
            dart pub get
            dart analyze --fatal-infos
            if ($LASTEXITCODE -ne 0) { $failed += 'dart analyze' }
            dart test
            if ($LASTEXITCODE -ne 0) { $failed += 'dart test' }
        }
        finally { Pop-Location }
    }
    else {
        Write-Warning 'dart is not on PATH: the Dart package was not tested'
        $failed += 'dart (not found)'
    }

    python (Join-Path $root '../scripts/no_comments.py') devicelink
    if ($LASTEXITCODE -ne 0) { $failed += 'no comments' }
}
finally { Pop-Location }

if ($failed) {
    Write-Host "Failed: $($failed -join ', ')" -ForegroundColor Red
    exit 1
}
Write-Host 'All passed.' -ForegroundColor Green
