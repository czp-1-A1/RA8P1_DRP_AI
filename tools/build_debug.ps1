param(
    [string] $Target = "all",
    [string] $BuildDir = "Debug",
    [string] $E2StudioRoot = "",
    [switch] $Clean,
    [switch] $VerboseTools,
    [int] $Jobs = 0
)

$ErrorActionPreference = "Stop"

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$buildPath = Join-Path $repoRoot $BuildDir

if (-not (Test-Path -LiteralPath $buildPath)) {
    throw "Build directory not found: $buildPath"
}

function Get-LatestDirectory {
    param(
        [string] $Path,
        [string] $Filter
    )

    if (-not (Test-Path -LiteralPath $Path)) {
        return $null
    }

    return Get-ChildItem -Path $Path -Directory -Filter $Filter -ErrorAction SilentlyContinue |
        Sort-Object Name -Descending |
        Select-Object -First 1
}

function Get-FirstFile {
    param(
        [string] $Path,
        [string] $Filter
    )

    if (-not (Test-Path -LiteralPath $Path)) {
        return $null
    }

    return Get-ChildItem -Path $Path -Recurse -Filter $Filter -ErrorAction SilentlyContinue |
        Sort-Object FullName -Descending |
        Select-Object -First 1
}

function Get-ToolLine {
    param(
        [string] $Exe,
        [string[]] $Arguments
    )

    try {
        return (& $Exe @Arguments 2>&1 | Select-Object -First 1)
    }
    catch {
        return $_.Exception.Message
    }
}

if ([string]::IsNullOrWhiteSpace($E2StudioRoot)) {
    $renesasRaRoot = "C:\Renesas\RA"
    $e2Root = Get-LatestDirectory -Path $renesasRaRoot -Filter "e2studio_*"
    if ($null -eq $e2Root) {
        throw "Could not find e2studio under $renesasRaRoot. Pass -E2StudioRoot explicitly."
    }
    $E2StudioRoot = $e2Root.FullName
}

if (-not (Test-Path -LiteralPath $E2StudioRoot)) {
    throw "e2studio root not found: $E2StudioRoot"
}

$pluginsPath = Join-Path $E2StudioRoot "eclipse\plugins"
$makePlugin = Get-LatestDirectory -Path $pluginsPath -Filter "com.renesas.ide.exttools.gnumake.win32.x86_64_*"
$busyboxPlugin = Get-LatestDirectory -Path $pluginsPath -Filter "com.renesas.ide.exttools.busybox.win32.x86_64_*"
$clangFile = Get-FirstFile -Path (Join-Path $E2StudioRoot "toolchains\llvm_arm") -Filter "clang.exe"

if ($null -eq $makePlugin) {
    throw "Could not find e2studio GNU Make plugin under $pluginsPath"
}
if ($null -eq $busyboxPlugin) {
    throw "Could not find e2studio busybox plugin under $pluginsPath"
}
if ($null -eq $clangFile) {
    throw "Could not find Renesas LLVM clang.exe under $E2StudioRoot\toolchains\llvm_arm"
}

$makeExe = Join-Path $makePlugin.FullName "mk\make.exe"
$busyboxBin = Join-Path $busyboxPlugin.FullName "bin"
$llvmBin = Split-Path -Parent $clangFile.FullName

foreach ($requiredPath in @($makeExe, $busyboxBin, $llvmBin)) {
    if (-not (Test-Path -LiteralPath $requiredPath)) {
        throw "Required build tool path not found: $requiredPath"
    }
}

$repoLeaf = Split-Path -Leaf $repoRoot
$tempRoot = Join-Path "$((Get-Item $repoRoot).PSDrive.Name):\" "_ra8p1_build_tmp\$repoLeaf"
New-Item -ItemType Directory -Force -Path $tempRoot | Out-Null
$env:TEMP = $tempRoot
$env:TMP = $tempRoot

$oldPathParts = ($env:Path -split ';') |
    Where-Object { -not [string]::IsNullOrWhiteSpace($_) } |
    Where-Object { $_ -notmatch '(?i)\\yagarto-tools-' }

$makeBin = Split-Path -Parent $makeExe
$pathParts = @($llvmBin, $busyboxBin, $makeBin) + $oldPathParts
$env:Path = ($pathParts | Select-Object -Unique) -join ';'

if ($VerboseTools) {
    Write-Host "repoRoot=$repoRoot"
    Write-Host "buildPath=$buildPath"
    Write-Host "temp=$tempRoot"
    Write-Host "make=$makeExe"
    Write-Host "clang=$($clangFile.FullName)"
    Write-Host "busyboxBin=$busyboxBin"
    Write-Host "makeVersion=$(Get-ToolLine -Exe $makeExe -Arguments @('--version'))"
    Write-Host "clangVersion=$(Get-ToolLine -Exe $clangFile.FullName -Arguments @('--version'))"
    Write-Host "sh=$busyboxBin\sh.exe"
    Write-Host "rm=$busyboxBin\rm.exe"
    Write-Host "xargs=$busyboxBin\xargs.exe"
}

$makeArgs = @("-C", $buildPath)
if ($Jobs -gt 0) {
    $makeArgs += "-j$Jobs"
}

if ($Clean) {
    $makeArgs += "clean"
}
else {
    $makeArgs += $Target
}

& $makeExe @makeArgs
exit $LASTEXITCODE
