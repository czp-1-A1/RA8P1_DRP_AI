param(
    [string] $JLinkExe = "JLink.exe",
    [string] $Device = "R7KA8P1KF",
    [string] $UiAssetsBin = "",
    [uint32] $UiAddress = 2164260864,
    [uint32] $OspiWindowStart = 2147483648,
    [uint32] $OspiWindowSize = 33554432,
    [switch] $GenerateOnly,
    [switch] $NoReset
)

$ErrorActionPreference = "Stop"

$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
if ([string]::IsNullOrWhiteSpace($UiAssetsBin)) {
    $UiAssetsBin = Join-Path $ProjectRoot "Debug\ui_assets_ospi.bin"
}

if (-not (Test-Path -LiteralPath $UiAssetsBin)) {
    throw "Missing UI assets binary: $UiAssetsBin. Run tools\build_ui_assets_ospi.ps1 first."
}

[uint64] $start = $OspiWindowStart
[uint64] $end = $start + [uint64] $OspiWindowSize
[uint64] $itemStart = $UiAddress
[uint64] $itemEnd = $itemStart + [uint64] (Get-Item -LiteralPath $UiAssetsBin).Length

if (($itemStart -lt $start) -or ($itemEnd -gt $end)) {
    throw ("UI assets do not fit physical OSPI window: addr=0x{0:X8}, end=0x{1:X8}, window=0x{2:X8}..0x{3:X8}" -f $itemStart, $itemEnd, $start, $end)
}

$scriptPath = Join-Path $ProjectRoot "Debug\flash_ui_assets_ospi.jlink"
$commands = New-Object System.Collections.Generic.List[string]
$commands.Add("device $Device")
$commands.Add("if SWD")
$commands.Add("speed 4000")
$commands.Add("connect")
$commands.Add("halt")
$commands.Add(("loadbin `"{0}`", 0x{1:X8}" -f $UiAssetsBin, $UiAddress))
$commands.Add(("verifybin `"{0}`", 0x{1:X8}" -f $UiAssetsBin, $UiAddress))
if (-not $NoReset) {
    $commands.Add("r")
}
$commands.Add("q")

Set-Content -LiteralPath $scriptPath -Value ($commands -join "`r`n") -Encoding ASCII
Write-Host "wrote: $scriptPath"
Write-Host ("ui assets: {0} -> 0x{1:X8}" -f $UiAssetsBin, $UiAddress)

if ($GenerateOnly) {
    exit 0
}

& $JLinkExe -CommanderScript $scriptPath
exit $LASTEXITCODE
