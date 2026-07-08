param(
    [string] $CaptureDir = "E:\RA8P1_1\基于RA8P1中医四诊的望闻问切的智能终端\captures"
)

$ErrorActionPreference = "Stop"

$repo = Split-Path -Parent (Split-Path -Parent $PSCommandPath)
$tools = Join-Path $repo "tools"

if (-not (Test-Path $CaptureDir)) {
    throw "Capture directory does not exist: $CaptureDir"
}

function Invoke-PythonChecked {
    param(
        [Parameter(ValueFromRemainingArguments = $true)]
        [string[]] $Arguments
    )

    python @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "python failed with exit code $LASTEXITCODE`: $($Arguments -join ' ')"
    }
}

Invoke-PythonChecked (Join-Path $tools "yuv422_to_bmp.py") `
    (Join-Path $CaptureDir "01_camera_yuv422.bin") `
    (Join-Path $CaptureDir "01_camera.bmp") `
    --width 800 `
    --height 600

Invoke-PythonChecked (Join-Path $tools "mask_to_bmp.py") `
    (Join-Path $CaptureDir "02_raw_mask.bin") `
    (Join-Path $CaptureDir "02_raw_mask.bmp") `
    --width 800 `
    --height 600

Invoke-PythonChecked (Join-Path $tools "mask_to_bmp.py") `
    (Join-Path $CaptureDir "03_mask.bin") `
    (Join-Path $CaptureDir "03_mask.bmp") `
    --width 800 `
    --height 600

Invoke-PythonChecked (Join-Path $tools "rgb888_to_bmp.py") `
    (Join-Path $CaptureDir "04_model_input.rgb") `
    (Join-Path $CaptureDir "04_model_input.bmp") `
    --width 256 `
    --height 256

Write-Host "Wrote BMP files:"
Write-Host "  $CaptureDir\01_camera.bmp"
Write-Host "  $CaptureDir\02_raw_mask.bmp"
Write-Host "  $CaptureDir\03_mask.bmp"
Write-Host "  $CaptureDir\04_model_input.bmp"
