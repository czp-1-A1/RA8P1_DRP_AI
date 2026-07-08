$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Parent $PSScriptRoot
$fontPath = "C:\Windows\Fonts\simhei.ttf"
$npmCache = Join-Path $repoRoot ".fontgen/npm-cache"
$npmTemp = Join-Path $repoRoot ".fontgen/tmp"
$uiSource = Join-Path $repoRoot "src/ui/shizhen_ui.c"
$allTextSources = @(
    $uiSource,
    (Join-Path $repoRoot "src/common/shizhen_assessment.c")
)

if (-not (Test-Path $fontPath)) {
    throw "Missing font: $fontPath"
}

foreach ($source in $allTextSources) {
    if (-not (Test-Path $source)) {
        throw "Missing UI source: $source"
    }
}

New-Item -ItemType Directory -Force -Path $npmCache, $npmTemp | Out-Null
$env:npm_config_cache = $npmCache
$env:TEMP = $npmTemp
$env:TMP = $npmTemp

$extraCodepoints = @(
    0x3001, 0x3002, 0x300a, 0x300b,
    0xff01, 0xff08, 0xff09, 0xff0c, 0xff1a, 0xff1b, 0xff1f
)

function New-CodepointSet($sources) {
    $set = New-Object 'System.Collections.Generic.HashSet[int]'
    for ($code = 0x20; $code -le 0x7e; $code++) {
        [void] $set.Add($code)
    }
    foreach ($source in $sources) {
        $sourceText = Get-Content -Raw -Encoding UTF8 $source
        for ($i = 0; $i -lt $sourceText.Length; $i++) {
            $ch = [int][char] $sourceText[$i]
            if ($ch -gt 0x7f) {
                [void] $set.Add($ch)
            }
        }
    }
    foreach ($code in $extraCodepoints) {
        [void] $set.Add($code)
    }
    return $set
}

$fontCodepoints = @{
    24 = New-CodepointSet $allTextSources
    36 = New-Object 'System.Collections.Generic.HashSet[int]'
}

for ($code = 0x20; $code -le 0x7e; $code++) {
    [void] $fontCodepoints[36].Add($code)
}
foreach ($code in $extraCodepoints) {
    [void] $fontCodepoints[36].Add($code)
}

foreach ($size in @(24, 36)) {
    $bpp = 2
    $symbolBuilder = [System.Text.StringBuilder]::new()
    # Keep the --symbols argument from starting with an em dash; npm treats that as an option-like argument.
    [void] $symbolBuilder.Append([char] 0x4E00)
    foreach ($code in ($fontCodepoints[$size] | Sort-Object)) {
        if ($code -gt 0x7e) {
            [void] $symbolBuilder.Append([char] $code)
        }
    }
    $symbolText = $symbolBuilder.ToString()

    $outFile = Join-Path $repoRoot "src/ui/fonts/ui_font_zh_$size.c"
    & npx --yes lv_font_conv@latest `
        --font $fontPath `
        -r 0x20-0x7e `
        --symbols $symbolText `
        --size $size `
        --bpp $bpp `
        --format lvgl `
        --no-compress `
        --no-prefilter `
        --output $outFile
    if ($LASTEXITCODE -ne 0) {
        throw "lv_font_conv failed for size $size"
    }

    $fontSource = Get-Content -Raw -Encoding UTF8 $outFile
    $fontSource = $fontSource -replace '\.fallback = NULL', '.fallback = &lv_font_simsun_16_cjk'
    Set-Content -Path $outFile -Value $fontSource -Encoding UTF8
}
