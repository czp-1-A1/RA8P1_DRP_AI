param(
    [string] $CaptureDir = "E:\RA8P1_1\基于RA8P1中医四诊的望闻问切的智能终端\captures"
)

$ErrorActionPreference = "Stop"

$repo = Split-Path -Parent (Split-Path -Parent $PSCommandPath)
$tools = Join-Path $repo "tools"

if (-not (Test-Path $CaptureDir)) {
    throw "Capture directory does not exist: $CaptureDir"
}

python (Join-Path $tools "rgb888_to_bmp.py") `
    (Join-Path $CaptureDir "04_model_input.rgb") `
    (Join-Path $CaptureDir "04_model_input.bmp") `
    --width 256 `
    --height 256

if ($LASTEXITCODE -ne 0) {
    throw "rgb888_to_bmp.py failed with exit code $LASTEXITCODE"
}

Write-Host "Wrote: $CaptureDir\04_model_input.bmp"
