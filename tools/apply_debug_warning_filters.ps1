param(
    [string] $BuildDir = "Debug"
)

$ErrorActionPreference = "Stop"

$repoRoot = Resolve-Path (Join-Path $PSScriptRoot "..")
$buildPath = Join-Path $repoRoot $BuildDir
$repoRootForMake = $repoRoot.Path.Replace("\", "\\")

if (-not (Test-Path -LiteralPath $buildPath)) {
    throw "Build directory not found: $buildPath"
}

function Add-FlagsAfter {
    param(
        [string] $Text,
        [string] $Anchor,
        [string[]] $Flags
    )

    $result = $Text
    foreach ($flag in $Flags) {
        if ($result -notlike "*$flag*") {
            $result = $result.Replace($Anchor, "$Anchor $flag")
        }
    }

    return $result
}

function Convert-IncludeToSystem {
    param(
        [string] $Text,
        [string] $Path
    )

    $include = "-I`"$Path`""
    $system = "-isystem `"$Path`""
    return $Text.Replace($include, $system)
}

$changedFiles = 0

$thirdPartyRules = @()
$thirdPartyRules += Get-ChildItem -Path (Join-Path $buildPath "src\lvgl") -Recurse -Filter "subdir.mk" -ErrorAction SilentlyContinue
$thirdPartyRules += Get-ChildItem -Path (Join-Path $buildPath "ra\arm") -Recurse -Filter "subdir.mk" -ErrorAction SilentlyContinue
$thirdPartyRules += Get-Item -LiteralPath (Join-Path $buildPath "src\SEGGER_RTT\subdir.mk") -ErrorAction SilentlyContinue

foreach ($file in $thirdPartyRules) {
    $text = [System.IO.File]::ReadAllText($file.FullName)
    $newText = Add-FlagsAfter $text "-Wconversion" @(
        "-Wno-conversion",
        "-Wno-sign-conversion",
        "-Wno-implicit-int-conversion"
    )

    if ($file.FullName -like "*\src\lvgl\*") {
        $newText = Add-FlagsAfter $newText "-Wconversion" @(
            "-Wno-unused-parameter",
            "-Wno-unused-but-set-parameter"
        )
    }

    if ($newText -ne $text) {
        [System.IO.File]::WriteAllText($file.FullName, $newText)
        $changedFiles++
    }
}

$cmsisIncludes = @(
    "$repoRootForMake\\ra\\arm\\CMSIS_6\\CMSIS\\Core\\Include",
    "$repoRootForMake\\ra\\arm\\CMSIS-DSP\\PrivateInclude",
    "$repoRootForMake\\ra\\arm\\CMSIS-DSP\\Include",
    "$repoRootForMake\\ra\\arm\\CMSIS-NN\\Include",
    "$repoRootForMake\\ra\\arm\\CMSIS-NN"
)

foreach ($file in Get-ChildItem -Path $buildPath -Recurse -Filter "subdir.mk") {
    $text = [System.IO.File]::ReadAllText($file.FullName)
    $newText = $text

    foreach ($includePath in $cmsisIncludes) {
        $newText = Convert-IncludeToSystem $newText $includePath
    }

    if ($newText -ne $text) {
        [System.IO.File]::WriteAllText($file.FullName, $newText)
        $changedFiles++
    }
}

$lvglCount = 0
$cmsisCount = 0
$systemCount = 0

$lvglPath = Join-Path $buildPath "src\lvgl"
if (Test-Path -LiteralPath $lvglPath) {
    $lvglCount = (Get-ChildItem -Path $lvglPath -Recurse -Filter "subdir.mk" |
        Select-String -Pattern "-Wno-conversion" | Measure-Object).Count
}

$armPath = Join-Path $buildPath "ra\arm"
if (Test-Path -LiteralPath $armPath) {
    $cmsisCount = (Get-ChildItem -Path $armPath -Recurse -Filter "subdir.mk" |
        Select-String -Pattern "-Wno-conversion" | Measure-Object).Count
}

$systemCount = (Get-ChildItem -Path $buildPath -Recurse -Filter "subdir.mk" |
    Select-String -Pattern "-isystem" | Measure-Object).Count

Write-Host "changedFiles=$changedFiles"
Write-Host "lvglRulesWithFilters=$lvglCount"
Write-Host "cmsisRulesWithFilters=$cmsisCount"
Write-Host "rulesWithSystemIncludes=$systemCount"
