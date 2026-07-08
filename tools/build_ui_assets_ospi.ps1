param(
    [string] $AssetDir = "",
    [string] $QrSource = "",
    [string] $OutputDir = "",
    [string] $OutputPack = ""
)

$ErrorActionPreference = "Stop"

$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
if ([string]::IsNullOrWhiteSpace($AssetDir)) {
    $AssetDir = (Get-ChildItem -LiteralPath (Join-Path $ProjectRoot "docs") -Directory -Recurse |
        Where-Object { $_.Name -like "*1024x600*" } |
        Select-Object -First 1).FullName
    if ([string]::IsNullOrWhiteSpace($AssetDir)) {
        throw "Could not find a 1024x600 asset directory under docs."
    }
}
if ([string]::IsNullOrWhiteSpace($QrSource)) {
    $qrRoot = Join-Path $ProjectRoot "docs"
    $qrMatch = Get-ChildItem -LiteralPath $qrRoot -Recurse -File -Filter "1.png" | Select-Object -First 1
    if ($null -eq $qrMatch) {
        $qrMatch = Get-ChildItem -LiteralPath $qrRoot -Recurse -File -Filter "1.jpg" | Select-Object -First 1
    }
    if ($null -eq $qrMatch) {
        $qrMatch = Get-ChildItem -LiteralPath $qrRoot -Recurse -File -Filter "1.jpeg" | Select-Object -First 1
    }
    if ($null -eq $qrMatch) {
        throw "Could not find docs QR source image named 1.png, 1.jpg, or 1.jpeg"
    }
    $QrSource = $qrMatch.FullName
}
if ([string]::IsNullOrWhiteSpace($OutputDir)) {
    $OutputDir = Join-Path $ProjectRoot "Debug\ui_assets"
}
if ([string]::IsNullOrWhiteSpace($OutputPack)) {
    $OutputPack = Join-Path $ProjectRoot "Debug\ui_assets_ospi.bin"
}

$Magic = 0x31414955 # UIA1 little-endian
$Version = 1
$FormatRgb565 = 1
$PackHeaderSize = 32
$EntrySize = 32
$DataAlign = 256

Add-Type -AssemblyName System.Drawing

$mainPng = Get-ChildItem -LiteralPath $AssetDir -Filter *.png |
    Where-Object { $_.Name -like "*背景*" -and $_.Name -like "*主*" } |
    Sort-Object Length -Descending |
    Select-Object -First 1
if ($null -eq $mainPng) {
    $mainPng = Get-ChildItem -LiteralPath $AssetDir -Filter *.png |
        Sort-Object Length -Descending |
        Select-Object -First 1
}
if ($null -eq $mainPng) {
    throw "Could not find main background PNG in $AssetDir"
}

$Assets = @(
    @{ Id = 1; Name = "main_bg"; SourcePath = $mainPng.FullName; Output = "main_bg.rgb565.bin"; Width = 1024; Height = 600; Kind = "fit" },
    @{ Id = 4; Name = "qr";      SourcePath = $QrSource;        Output = "qr.rgb565.bin";      Width = 260;  Height = 260; Kind = "qr" }
)

New-Item -ItemType Directory -Force -Path $OutputDir | Out-Null
New-Item -ItemType Directory -Force -Path (Split-Path -Parent $OutputPack) | Out-Null

function New-Crc32Table {
    $table = New-Object UInt32[] 256
    for ($i = 0; $i -lt 256; $i++) {
        [uint32] $crc = [uint32] $i
        for ($bit = 0; $bit -lt 8; $bit++) {
            if (($crc -band 1) -ne 0) {
                $crc = [uint32] (($crc -shr 1) -bxor 0xEDB88320)
            } else {
                $crc = [uint32] ($crc -shr 1)
            }
        }
        $table[$i] = $crc
    }
    return $table
}

$Crc32Table = New-Crc32Table

function Get-Crc32 {
    param([byte[]] $Bytes)
    [uint32] $crc = [uint32]::MaxValue
    foreach ($b in $Bytes) {
        $idx = ($crc -bxor [uint32] $b) -band 0xFF
        $crc = [uint32] (($crc -shr 8) -bxor $Crc32Table[$idx])
    }
    return [uint32] ($crc -bxor [uint32]::MaxValue)
}

function Add-U32Le {
    param(
        [System.Collections.Generic.List[byte]] $List,
        [uint32] $Value
    )
    $List.Add([byte] ($Value -band 0xFF))
    $List.Add([byte] (($Value -shr 8) -band 0xFF))
    $List.Add([byte] (($Value -shr 16) -band 0xFF))
    $List.Add([byte] (($Value -shr 24) -band 0xFF))
}

function Align-Up {
    param([uint32] $Value, [uint32] $Align)
    return [uint32] ([Math]::Ceiling([double] $Value / [double] $Align) * $Align)
}

function Convert-ImageToRgb565 {
    param(
        [string] $SourcePath,
        [string] $OutputPath,
        [int] $Width,
        [int] $Height,
        [string] $Kind
    )

    if (-not (Test-Path -LiteralPath $SourcePath)) {
        throw "Missing source image: $SourcePath"
    }

    $src = [System.Drawing.Image]::FromFile($SourcePath)
    try {
        $pixelFormat = [System.Drawing.Imaging.PixelFormat]::Format24bppRgb
        $bmp = New-Object System.Drawing.Bitmap -ArgumentList $Width, $Height, $pixelFormat
        try {
            $gfx = [System.Drawing.Graphics]::FromImage($bmp)
            try {
                $gfx.Clear([System.Drawing.Color]::White)
                if ($Kind -eq "qr") {
                    $gfx.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::NearestNeighbor
                    $gfx.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::Half
                    $cropSize = [int] [Math]::Min($src.Width, $src.Height)
                    $cropX = [int] [Math]::Floor(($src.Width - $cropSize) / 2)
                    $cropY = [int] [Math]::Floor(($src.Height - $cropSize) / 2)
                    $srcRect = New-Object System.Drawing.Rectangle $cropX, $cropY, $cropSize, $cropSize
                    $dstRect = New-Object System.Drawing.Rectangle 0, 0, $Width, $Height
                    $gfx.DrawImage($src, $dstRect, $srcRect, [System.Drawing.GraphicsUnit]::Pixel)
                } else {
                    $gfx.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
                    $gfx.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
                    $gfx.DrawImage($src, 0, 0, $Width, $Height)
                }
            } finally {
                $gfx.Dispose()
            }

            $rect = New-Object System.Drawing.Rectangle 0, 0, $Width, $Height
            $data = $bmp.LockBits($rect, [System.Drawing.Imaging.ImageLockMode]::ReadOnly, $pixelFormat)
            try {
                $stride = [Math]::Abs($data.Stride)
                $srcBytes = New-Object byte[] ($stride * $Height)
                [Runtime.InteropServices.Marshal]::Copy($data.Scan0, $srcBytes, 0, $srcBytes.Length)

                $dst = New-Object byte[] ($Width * $Height * 2)
                for ($y = 0; $y -lt $Height; $y++) {
                    $row = $y * $stride
                    $outRow = $y * $Width * 2
                    for ($x = 0; $x -lt $Width; $x++) {
                        $i = $row + ($x * 3)
                        [uint32] $b = $srcBytes[$i]
                        [uint32] $g = $srcBytes[$i + 1]
                        [uint32] $r = $srcBytes[$i + 2]
                        [uint32] $rgb565 = (($r -band 0xF8) -shl 8) -bor (($g -band 0xFC) -shl 3) -bor ($b -shr 3)
                        $o = $outRow + ($x * 2)
                        $dst[$o] = [byte] ($rgb565 -band 0xFF)
                        $dst[$o + 1] = [byte] (($rgb565 -shr 8) -band 0xFF)
                    }
                }

                [IO.File]::WriteAllBytes($OutputPath, $dst)
                return @{ Bytes = $dst; Crc32 = Get-Crc32 $dst }
            } finally {
                $bmp.UnlockBits($data)
            }
        } finally {
            $bmp.Dispose()
        }
    } finally {
        $src.Dispose()
    }
}

$converted = @()
foreach ($asset in $Assets) {
    $outputPath = Join-Path $OutputDir $asset.Output
    $result = Convert-ImageToRgb565 -SourcePath $asset.SourcePath -OutputPath $outputPath -Width $asset.Width -Height $asset.Height -Kind $asset.Kind
    $converted += [PSCustomObject]@{
        Id = [uint32] $asset.Id
        Name = $asset.Name
        Path = $outputPath
        Width = [uint32] $asset.Width
        Height = [uint32] $asset.Height
        Stride = [uint32] ($asset.Width * 2)
        Bytes = [byte[]] $result.Bytes
        Size = [uint32] $result.Bytes.Length
        Crc32 = [uint32] $result.Crc32
    }
    Write-Host ("converted: {0} -> {1} ({2}x{3}, {4} bytes, crc=0x{5:X8})" -f $asset.SourcePath, $outputPath, $asset.Width, $asset.Height, $result.Bytes.Length, $result.Crc32)
}

$dataStart = Align-Up ([uint32] ($PackHeaderSize + ($EntrySize * $converted.Count))) $DataAlign
[uint32] $offset = $dataStart

foreach ($item in $converted) {
    $item | Add-Member -NotePropertyName Offset -NotePropertyValue $offset
    $offset = Align-Up ([uint32] ($offset + $item.Size)) $DataAlign
}

$totalSize = $offset
$pack = New-Object System.Collections.Generic.List[byte]
Add-U32Le $pack $Magic
Add-U32Le $pack $Version
Add-U32Le $pack $PackHeaderSize
Add-U32Le $pack $EntrySize
Add-U32Le $pack ([uint32] $converted.Count)
Add-U32Le $pack $totalSize
Add-U32Le $pack 0
Add-U32Le $pack 0

foreach ($item in $converted) {
    Add-U32Le $pack $item.Id
    Add-U32Le $pack ([uint32] $item.Offset)
    Add-U32Le $pack $item.Width
    Add-U32Le $pack $item.Height
    Add-U32Le $pack $item.Stride
    Add-U32Le $pack $FormatRgb565
    Add-U32Le $pack $item.Size
    Add-U32Le $pack $item.Crc32
}

while ($pack.Count -lt $dataStart) {
    $pack.Add(0)
}

foreach ($item in $converted) {
    while ($pack.Count -lt $item.Offset) {
        $pack.Add(0)
    }
    $pack.AddRange($item.Bytes)
}

while ($pack.Count -lt $totalSize) {
    $pack.Add(0)
}

[IO.File]::WriteAllBytes($OutputPack, $pack.ToArray())
Write-Host ("wrote: {0} ({1} bytes)" -f $OutputPack, $pack.Count)
foreach ($item in $converted) {
    Write-Host ("asset id={0} name={1} offset=0x{2:X8} {3}x{4} size={5} crc=0x{6:X8}" -f $item.Id, $item.Name, $item.Offset, $item.Width, $item.Height, $item.Size, $item.Crc32)
}
