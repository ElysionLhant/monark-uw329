param(
    [Parameter(Mandatory = $true)]
    [string]$MonarkPath
)

$ErrorActionPreference = "Stop"
$sourceRoot = Split-Path $PSScriptRoot -Parent
$expectedExeHash = "72A8D11AA372EFCA41BF92C4B90715B929A90FE345C7ED1B083B99F7209A5439"
$version = "1.1.3"
if (-not (Test-Path -LiteralPath $MonarkPath -PathType Leaf)) {
    throw "MONARK.exe not found: $MonarkPath"
}
$exe = (Resolve-Path -LiteralPath $MonarkPath).Path
if (Get-Process -Name MONARK -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $exe }) {
    throw "Close MONARK before installing the Steam autoloader."
}
$beforeHash = (Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash
if ($beforeHash -ne $expectedExeHash) {
    throw "Unsupported MONARK.exe hash: $beforeHash"
}
$gameDir = Split-Path $exe -Parent
$files = [ordered]@{
    "dinput8.dll" = "bin\dinput8.dll"
    "MonarkUW32\bin\MonarkUW32.dll" = "bin\MonarkUW32.dll"
    "MonarkUW32\bin\Injector.exe" = "bin\Injector.exe"
    "MonarkUW32\bin\HighspeedDI.exe" = "bin\HighspeedDI.exe"
    "MonarkUW32\scripts\Apply-MonarkUW32.ps1" = "scripts\Apply-MonarkUW32.ps1"
    "MonarkUW32\scripts\Install-MonarkUW32.ps1" = "scripts\Install-MonarkUW32.ps1"
    "MonarkUW32\scripts\chain_hook_ab.py" = "scripts\chain_hook_ab.py"
    "MonarkUW32\scripts\animation_delta_ab.py" = "scripts\animation_delta_ab.py"
    "MonarkUW32\scripts\movement_scale_ab.py" = "scripts\movement_scale_ab.py"
    "MonarkUW32\scripts\world_ui_projection_ab.py" = "scripts\world_ui_projection_ab.py"
    "MonarkUW32\scripts\component_camera_aspect_ab.py" = "scripts\component_camera_aspect_ab.py"
    "MonarkUW32\scripts\tick_scale_watch.py" = "scripts\tick_scale_watch.py"
    "MonarkUW32\MonarkUW32.ini" = "MonarkUW32.ini"
    "MonarkUW32\requirements.txt" = "requirements.txt"
    "MonarkUW32\README.md" = "README.md"
    "MonarkUW32\docs\TECHNICAL.md" = "docs\TECHNICAL.md"
    "MonarkUW32\docs\VALIDATION.md" = "docs\VALIDATION.md"
}
$manifestPath = Join-Path $gameDir "MonarkUW32\autoload-install-manifest.json"
$sourceHashes = @{}
foreach ($relative in $files.Keys) {
    $source = Join-Path $sourceRoot $files[$relative]
    if (-not (Test-Path -LiteralPath $source -PathType Leaf)) {
        throw "Package file not found: $source"
    }
    $sourceHashes[$relative] = (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash
    $target = Join-Path $gameDir $relative
    if ($relative -ne "MonarkUW32\MonarkUW32.ini" -and (Test-Path -LiteralPath $target)) {
        $targetHash = (Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash
        if ($targetHash -ne $sourceHashes[$relative]) {
            throw "Refusing to overwrite a different existing file: $target. Back up and remove the old autoload installation first."
        }
    }
}

$copied = 0
$skipped = 0
$records = @()
foreach ($relative in $files.Keys) {
    $source = Join-Path $sourceRoot $files[$relative]
    $target = Join-Path $gameDir $relative
    $parent = Split-Path $target -Parent
    if (-not (Test-Path -LiteralPath $parent)) {
        New-Item -ItemType Directory -Path $parent -Force | Out-Null
    }
    if (Test-Path -LiteralPath $target) {
        $skipped++
    } else {
        Copy-Item -LiteralPath $source -Destination $target -ErrorAction Stop
        $copied++
    }
    if ($relative -ne "MonarkUW32\MonarkUW32.ini") {
        $targetHash = (Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash
        if ($targetHash -ne $sourceHashes[$relative]) {
            throw "Installed hash mismatch: $target"
        }
    } else {
        $targetHash = (Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash
    }
    $records += [ordered]@{ path = $relative; sha256 = $targetHash }
}
$afterHash = (Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash
if ($afterHash -ne $beforeHash) {
    throw "MONARK.exe changed unexpectedly."
}
$manifest = [ordered]@{
    version = $version
    installed_utc = (Get-Date).ToUniversalTime().ToString("o")
    original_exe_sha256 = $afterHash
    original_exe_unchanged = $true
    tick_adaptive_compensation = $true
    victory_component_camera_aspect = $true
    files = $records
}
$manifest | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $manifestPath -Encoding UTF8
Write-Output "MONARK UW32 $version Steam autoload installed: $copied copied, $skipped existing."
Write-Output "Launch MONARK normally through Steam. Original EXE SHA-256: $afterHash"
Write-Output "Manifest: $manifestPath"
