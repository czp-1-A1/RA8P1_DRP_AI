param(
    [string] $CropDir = "D:\RA8P1\ai\application_examples\tongueexpert_seg_dataset\classifier_crops_256\test\images",
    [string] $LabelFile = "E:\RA8P1_1\date_T\TonguExpertDatabase\Phenotypes\L2_Labels_Predict.txt",
    [string] $OutBin = "",
    [string] $OutManifest = "",
    [int] $MaxSamples = 600
)

$ErrorActionPreference = "Stop"

$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
if ([string]::IsNullOrWhiteSpace($OutBin)) {
    $OutBin = Join-Path $ProjectRoot "Debug\tongue_eval_pack.bin"
}
if ([string]::IsNullOrWhiteSpace($OutManifest)) {
    $OutManifest = Join-Path $ProjectRoot "Debug\tongue_eval_manifest.csv"
}

$Magic = [uint32]0x56454754
$Version = [uint32]1
$ImageW = [uint32]256
$ImageH = [uint32]256
$ImageCh = [uint32]3
$ImageBytes = [uint32]($ImageW * $ImageH * $ImageCh)
$HeaderBytes = [uint32]64
$RecordBytes = [uint32]48

Add-Type -AssemblyName System.Drawing
Add-Type -ReferencedAssemblies "System.Drawing" -TypeDefinition @"
using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;

public static class TongueEvalPackNative
{
    public static uint Crc32(byte[] bytes)
    {
        uint crc = 0xFFFFFFFFu;
        foreach (byte value in bytes)
        {
            crc ^= value;
            for (int bit = 0; bit < 8; bit++)
            {
                uint mask = 0u - (crc & 1u);
                crc = (crc >> 1) ^ (0xEDB88320u & mask);
            }
        }

        return crc ^ 0xFFFFFFFFu;
    }

    public static byte[] ConvertToRgb888(string path, int width, int height)
    {
        using (Bitmap src = (Bitmap) Image.FromFile(path))
        using (Bitmap dst = new Bitmap(width, height, PixelFormat.Format24bppRgb))
        {
            using (Graphics g = Graphics.FromImage(dst))
            {
                g.InterpolationMode = InterpolationMode.HighQualityBilinear;
                g.PixelOffsetMode = PixelOffsetMode.HighQuality;
                g.DrawImage(src, 0, 0, width, height);
            }

            Rectangle rect = new Rectangle(0, 0, width, height);
            BitmapData data = dst.LockBits(rect, ImageLockMode.ReadOnly, PixelFormat.Format24bppRgb);
            try
            {
                int stride = Math.Abs(data.Stride);
                byte[] bgr = new byte[stride * height];
                Marshal.Copy(data.Scan0, bgr, 0, bgr.Length);

                byte[] rgb = new byte[width * height * 3];
                for (int y = 0; y < height; y++)
                {
                    int row = y * stride;
                    for (int x = 0; x < width; x++)
                    {
                        int srcIndex = row + (x * 3);
                        int dstIndex = ((y * width) + x) * 3;
                        rgb[dstIndex + 0] = bgr[srcIndex + 2];
                        rgb[dstIndex + 1] = bgr[srcIndex + 1];
                        rgb[dstIndex + 2] = bgr[srcIndex + 0];
                    }
                }

                return rgb;
            }
            finally
            {
                dst.UnlockBits(data);
            }
        }
    }
}
"@

$LabelMaps = @{
    tai = @{ white = 0; light_yellow = 1; yellow = 2 }
    zhi = @{ dark = 0; light = 1; regular = 2 }
    coating = @{ greasy = 0; greasy_thick = 1; non_greasy = 2 }
    fissure = @{ none = 0; light = 1; severe = 2 }
    toothmark = @{ none = 0; light = 1; severe = 2 }
}

function Get-Crc32([byte[]] $Bytes) {
    return [TongueEvalPackNative]::Crc32($Bytes)
}

function Write-UInt32LE([System.IO.BinaryWriter] $Writer, [uint32] $Value) {
    $Writer.Write([uint32]$Value)
}

function Convert-Label($Head, $Value) {
    if ($null -eq $Value -or [string]::IsNullOrWhiteSpace([string]$Value)) {
        return $null
    }

    $key = ([string]$Value).Trim()
    if (($Head -eq "fissure") -or ($Head -eq "toothmark")) {
        $key = $key.ToLowerInvariant()
    }
    if (-not $LabelMaps[$Head].ContainsKey($key)) {
        return $null
    }

    return [byte]$LabelMaps[$Head][$key]
}

function Convert-ImageToRgb888([string] $Path) {
    return ,[TongueEvalPackNative]::ConvertToRgb888($Path, [int]$ImageW, [int]$ImageH)
}

if (-not (Test-Path -LiteralPath $CropDir)) {
    throw "CropDir not found: $CropDir"
}
if (-not (Test-Path -LiteralPath $LabelFile)) {
    throw "LabelFile not found: $LabelFile"
}

$rows = Import-Csv -Delimiter "`t" -LiteralPath $LabelFile
$samples = New-Object System.Collections.Generic.List[object]

foreach ($row in $rows) {
    $sid = [string]$row.SID
    if ([string]::IsNullOrWhiteSpace($sid)) {
        continue
    }

    $path = Join-Path $CropDir ($sid + ".png")
    if (-not (Test-Path -LiteralPath $path)) {
        continue
    }

    $labels = @(
        (Convert-Label "tai" $row.tai_label),
        (Convert-Label "zhi" $row.zhi_label),
        (Convert-Label "coating" $row.coating_label),
        (Convert-Label "fissure" $row.fissure_label),
        (Convert-Label "toothmark" $row.tooth_mk_label)
    )
    if ($labels -contains $null) {
        continue
    }

    $samples.Add([pscustomobject]@{
        SID = $sid
        Path = $path
        Tai = [byte]$labels[0]
        Zhi = [byte]$labels[1]
        Coating = [byte]$labels[2]
        Fissure = [byte]$labels[3]
        Toothmark = [byte]$labels[4]
        TaiLabel = $row.tai_label
        ZhiLabel = $row.zhi_label
        CoatingLabel = $row.coating_label
        FissureLabel = $row.fissure_label
        ToothmarkLabel = $row.tooth_mk_label
    })
}

$selected = @($samples | Sort-Object SID | Select-Object -First $MaxSamples)
if ($selected.Count -eq 0) {
    throw "No usable samples found."
}

$dataOffset = [uint32]($HeaderBytes + ([uint32]$selected.Count * $RecordBytes))
$payloadBytes = [uint32]([uint32]$selected.Count * $ImageBytes)

$recordStream = [System.IO.MemoryStream]::new()
$recordWriter = [System.IO.BinaryWriter]::new($recordStream)
$payloadStream = [System.IO.MemoryStream]::new()
$payloadWriter = [System.IO.BinaryWriter]::new($payloadStream)
$manifest = New-Object System.Collections.Generic.List[object]

for ($i = 0; $i -lt $selected.Count; $i++) {
    $sample = $selected[$i]
    Write-Progress -Activity "Building tongue eval pack" -Status $sample.SID -PercentComplete (($i * 100) / $selected.Count)
    $rgb = Convert-ImageToRgb888 $sample.Path
    $imageCrc = Get-Crc32 $rgb
    $imageOffset = [uint32]($i * $ImageBytes)

    $idBytes = New-Object byte[] 32
    $encoded = [System.Text.Encoding]::ASCII.GetBytes($sample.SID)
    [Array]::Copy($encoded, 0, $idBytes, 0, [Math]::Min($encoded.Length, $idBytes.Length - 1))
    $recordWriter.Write($idBytes)
    $recordWriter.Write([byte]$sample.Tai)
    $recordWriter.Write([byte]$sample.Zhi)
    $recordWriter.Write([byte]$sample.Coating)
    $recordWriter.Write([byte]$sample.Fissure)
    $recordWriter.Write([byte]$sample.Toothmark)
    $recordWriter.Write([byte]0)
    $recordWriter.Write([uint16]0)
    Write-UInt32LE $recordWriter $imageOffset
    Write-UInt32LE $recordWriter $imageCrc

    $payloadWriter.Write($rgb)
    $manifest.Add([pscustomobject]@{
        index = $i
        sid = $sample.SID
        path = $sample.Path
        tai = $sample.Tai
        zhi = $sample.Zhi
        coating = $sample.Coating
        fissure = $sample.Fissure
        toothmark = $sample.Toothmark
        tai_label = $sample.TaiLabel
        zhi_label = $sample.ZhiLabel
        coating_label = $sample.CoatingLabel
        fissure_label = $sample.FissureLabel
        toothmark_label = $sample.ToothmarkLabel
        image_offset = $imageOffset
        image_crc32 = ("0x{0:X8}" -f $imageCrc)
    })
}
Write-Progress -Activity "Building tongue eval pack" -Completed

$records = $recordStream.ToArray()
$payload = $payloadStream.ToArray()
$crcBytes = New-Object byte[] ($records.Length + $payload.Length)
[Array]::Copy($records, 0, $crcBytes, 0, $records.Length)
[Array]::Copy($payload, 0, $crcBytes, $records.Length, $payload.Length)
$packCrc = Get-Crc32 $crcBytes
$labelsCrc = Get-Crc32 $records

[System.IO.Directory]::CreateDirectory((Split-Path -Parent $OutBin)) | Out-Null
[System.IO.Directory]::CreateDirectory((Split-Path -Parent $OutManifest)) | Out-Null

$outStream = [System.IO.File]::Open($OutBin, [System.IO.FileMode]::Create, [System.IO.FileAccess]::Write)
$writer = [System.IO.BinaryWriter]::new($outStream)
try {
    Write-UInt32LE $writer $Magic
    Write-UInt32LE $writer $Version
    Write-UInt32LE $writer ([uint32]$selected.Count)
    Write-UInt32LE $writer $ImageW
    Write-UInt32LE $writer $ImageH
    Write-UInt32LE $writer $ImageCh
    Write-UInt32LE $writer $ImageBytes
    Write-UInt32LE $writer $RecordBytes
    Write-UInt32LE $writer $dataOffset
    Write-UInt32LE $writer $payloadBytes
    Write-UInt32LE $writer $packCrc
    Write-UInt32LE $writer $labelsCrc
    for ($i = 0; $i -lt 4; $i++) {
        Write-UInt32LE $writer 0
    }
    $writer.Write($records)
    $writer.Write($payload)
}
finally {
    $writer.Dispose()
    $outStream.Dispose()
}

$manifest | Export-Csv -LiteralPath $OutManifest -NoTypeInformation -Encoding UTF8

Write-Host ("wrote: {0} ({1} bytes, samples={2}, crc=0x{3:X8})" -f $OutBin, (Get-Item $OutBin).Length, $selected.Count, $packCrc)
Write-Host "wrote: $OutManifest"
