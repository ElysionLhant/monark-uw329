param(
    [string]$MonarkPath = ""
)
$ErrorActionPreference = "Stop"
[Console]::OutputEncoding = [Text.Encoding]::UTF8
$root = Split-Path $PSScriptRoot -Parent
Set-Location $root
New-Item -ItemType Directory -Path "$root\output" -Force | Out-Null
$expectedHash = "72A8D11AA372EFCA41BF92C4B90715B929A90FE345C7ED1B083B99F7209A5439"
$python = Get-Command python -ErrorAction SilentlyContinue
if ($null -eq $python) { throw "Python is required. Install Python and run: python -m pip install pymem" }
& $python.Source -c "import pymem" 2>$null
if ($LASTEXITCODE -ne 0) { throw "pymem is required. Run: python -m pip install pymem" }

$process = Get-Process -Name MONARK -ErrorAction SilentlyContinue
if (-not $process -and $MonarkPath -eq "") { throw "Start MONARK first, or pass -MonarkPath 'D:\\path\\to\\MONARK.exe'." }
if (-not $process) {
    if (-not (Test-Path -LiteralPath $MonarkPath)) { throw "MONARK.exe not found: $MonarkPath" }
    $env:SteamAppId = "1539620"
    $env:SteamGameId = "1539620"
    $process = Start-Process -FilePath $MonarkPath -WorkingDirectory (Split-Path $MonarkPath -Parent) -PassThru
    $ready = $false
    for ($i = 0; $i -lt 30; $i++) {
        Start-Sleep -Seconds 1
        $now = Get-Process -Id $process.Id -ErrorAction SilentlyContinue
        if ($now -and $now.MainWindowHandle -ne 0) { $ready = $true; break }
    }
    if (-not $ready) { throw "MONARK window did not become ready" }
    $process = Get-Process -Id $process.Id
}
$exePath = $process.Path
$hash = (Get-FileHash -LiteralPath $exePath -Algorithm SHA256).Hash
if ($hash -ne $expectedHash) { throw "Unsupported MONARK.exe. Use the original unmodified executable, not a statically patched v5 build." }

& "$root\bin\Injector.exe" "$root\bin\MonarkUW32.dll"
if ($LASTEXITCODE -ne 0) { throw "Injector failed with exit code $LASTEXITCODE. See %TEMP%\\MonarkUW32.log" }
& $python.Source "$root\scripts\chain_hook_ab.py" disable
if ($LASTEXITCODE -ne 0) { throw "chain_hook_ab.py failed" }
& $python.Source "$root\scripts\animation_delta_ab.py" halve
if ($LASTEXITCODE -ne 0) { throw "animation_delta_ab.py failed" }
& $python.Source "$root\scripts\movement_scale_ab.py" apply
if ($LASTEXITCODE -ne 0) { throw "movement_scale_ab.py failed" }
& $python.Source "$root\scripts\world_ui_projection_ab.py" apply
if ($LASTEXITCODE -ne 0) { throw "world_ui_projection_ab.py failed" }
& $python.Source "$root\scripts\component_camera_aspect_ab.py" apply
if ($LASTEXITCODE -ne 0) { throw "component_camera_aspect_ab.py failed" }

$pythonw = Join-Path (Split-Path $python.Source -Parent) "pythonw.exe"
if (-not (Test-Path -LiteralPath $pythonw)) { $pythonw = $python.Source }
$tickWatch = Start-Process -FilePath $pythonw -ArgumentList @("`"$root\scripts\tick_scale_watch.py`"", $process.Id) -WorkingDirectory $root -WindowStyle Hidden -PassThru
if ($tickWatch.WaitForExit(1500)) { throw "tick_scale_watch.py exited with code $($tickWatch.ExitCode). See output\tick-scale-watch.log" }

$state = Get-Content -LiteralPath "$root\output\movement-scale-hook-state.json" -Raw | ConvertFrom-Json
Start-Process -FilePath "$root\bin\HighspeedDI.exe" -ArgumentList @($state.pid, $state.cave, "`"$root\MonarkUW32.ini`"") -WorkingDirectory $root -WindowStyle Hidden
if ($LASTEXITCODE -ne 0) { throw "HighspeedDI failed with exit code $LASTEXITCODE" }
Write-Output "MONARK UW32 applied. R1+L1 toggles NORMAL_1X / HIGHSPEED_2X."
Write-Output "Logs: %TEMP%\\MonarkUW32.log and output\\highspeed-directinput.log"
