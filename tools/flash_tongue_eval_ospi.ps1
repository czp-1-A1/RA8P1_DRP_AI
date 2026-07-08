param(
    [string] $JLinkExe = "JLink.exe",
    [string] $Device = "R7KA8P1KF",
    [string] $ModelBin = "",
    [string] $EvalPack = "",
    [uint32] $ModelAddress = 2147483648,
    [uint32] $EvalAddress = 2149580800,
    [uint32] $UiAssetsAddress = 2164260864,
    [uint32] $UiAssetsWindowSize = 33554432,
    [uint32] $OspiWindowStart = 2147483648,
    [uint32] $OspiWindowSize = 268435456,
    [switch] $IncludeEvalPack,
    [switch] $AllowEvalUiOverlap,
    [switch] $GenerateOnly,
    [switch] $NoReset
)

$ErrorActionPreference = "Stop"

$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
if ([string]::IsNullOrWhiteSpace($ModelBin)) {
    $ModelBin = Join-Path $ProjectRoot "Debug\model_ospi.bin"
}
if (-not (Test-Path -LiteralPath $ModelBin)) {
    throw "Missing file: $ModelBin"
}

if ($IncludeEvalPack) {
    if ([string]::IsNullOrWhiteSpace($EvalPack)) {
        $EvalPack = Join-Path $ProjectRoot "Debug\tongue_eval_pack.bin"
    }
    if (-not (Test-Path -LiteralPath $EvalPack)) {
        throw "Missing file: $EvalPack"
    }
}

function Assert-InOspiWindow {
    param(
        [string] $Name,
        [string] $Path,
        [uint32] $Address
    )

    [uint64] $start = $OspiWindowStart
    [uint64] $end = $start + [uint64]$OspiWindowSize
    [uint64] $itemStart = $Address
    [uint64] $itemEnd = $itemStart + [uint64](Get-Item -LiteralPath $Path).Length

    if (($itemStart -lt $start) -or ($itemEnd -gt $end)) {
        throw ("{0} does not fit OSPI window: addr=0x{1:X8}, end=0x{2:X8}, window=0x{3:X8}..0x{4:X8}" -f $Name, $itemStart, $itemEnd, $start, $end)
    }
}

Assert-InOspiWindow "model" $ModelBin $ModelAddress

if ($IncludeEvalPack) {
    Assert-InOspiWindow "eval pack" $EvalPack $EvalAddress

    [uint64] $evalStart = $EvalAddress
    [uint64] $evalEnd = $evalStart + [uint64](Get-Item -LiteralPath $EvalPack).Length
    [uint64] $uiStart = $UiAssetsAddress
    [uint64] $uiEnd = $uiStart + [uint64]$UiAssetsWindowSize
    if ((-not $AllowEvalUiOverlap) -and ($evalStart -lt $uiEnd) -and ($evalEnd -gt $uiStart)) {
        throw ("Eval pack overlaps UI assets window: eval=0x{0:X8}..0x{1:X8}, ui=0x{2:X8}..0x{3:X8}. Use -AllowEvalUiOverlap only if you intentionally want to overwrite UI assets." -f $evalStart, $evalEnd, $uiStart, $uiEnd)
    }
}

$scriptPath = Join-Path $ProjectRoot "Debug\flash_tongue_eval_ospi.jlink"
$commands = New-Object System.Collections.Generic.List[string]
$commands.Add("device $Device")
$commands.Add("if SWD")
$commands.Add("speed 4000")
$commands.Add("connect")
$commands.Add("halt")
$commands.Add(("loadbin `"{0}`", 0x{1:X8}" -f $ModelBin, $ModelAddress))
$commands.Add(("verifybin `"{0}`", 0x{1:X8}" -f $ModelBin, $ModelAddress))
if ($IncludeEvalPack) {
    $commands.Add(("loadbin `"{0}`", 0x{1:X8}" -f $EvalPack, $EvalAddress))
    $commands.Add(("verifybin `"{0}`", 0x{1:X8}" -f $EvalPack, $EvalAddress))
}
if (-not $NoReset) {
    $commands.Add("r")
}
$commands.Add("q")

Set-Content -LiteralPath $scriptPath -Value ($commands -join "`r`n") -Encoding ASCII
Write-Host "wrote: $scriptPath"
Write-Host ("model: {0} -> 0x{1:X8}" -f $ModelBin, $ModelAddress)
if ($IncludeEvalPack) {
    Write-Host ("eval:  {0} -> 0x{1:X8}" -f $EvalPack, $EvalAddress)
} else {
    Write-Host "eval:  skipped (use -IncludeEvalPack only for offline model evaluation)"
}

if ($GenerateOnly) {
    exit 0
}

& $JLinkExe -CommanderScript $scriptPath
exit $LASTEXITCODE
