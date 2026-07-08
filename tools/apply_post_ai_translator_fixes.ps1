param(
    [string] $ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path,
    [string] $ModelBin = ""
)

$ErrorActionPreference = "Stop"

function Read-Text($Path) {
    return Get-Content -LiteralPath $Path -Raw
}

function Write-Text($Path, $Text) {
    $utf8NoBom = New-Object System.Text.UTF8Encoding($false)
    [IO.File]::WriteAllText($Path, $Text, $utf8NoBom)
}

function Replace-Required($Path, $Pattern, $Replacement, $Description) {
    $text = Read-Text $Path
    $updated = [regex]::Replace($text, $Pattern, $Replacement)
    if ($updated -eq $text) {
        Write-Host "ok: $Description"
        return
    }
    Write-Text $Path $updated
    Write-Host "patched: $Description"
}

function Get-Crc32([byte[]] $Bytes) {
    [uint32] $crc = [uint32]::MaxValue
    foreach ($byte in $Bytes) {
        $crc = [uint32]($crc -bxor [uint32]$byte)
        for ($i = 0; $i -lt 8; $i++) {
            if (($crc -band 1) -ne 0) {
                $crc = [uint32](($crc -shr 1) -bxor [uint32]3988292384)
            } else {
                $crc = [uint32]($crc -shr 1)
            }
        }
    }
    return [uint32]($crc -bxor [uint32]::MaxValue)
}

function Get-ModelBytes($ModelDataPath, $FallbackBin) {
    $text = Read-Text $ModelDataPath
    $matches = [regex]::Matches($text, '0x([0-9A-Fa-f]{2})(?![0-9A-Fa-f])')
    if ($matches.Count -gt 0) {
        $bytes = New-Object byte[] $matches.Count
        for ($i = 0; $i -lt $matches.Count; $i++) {
            $bytes[$i] = [Convert]::ToByte($matches[$i].Groups[1].Value, 16)
        }
        return $bytes
    }

    if ((Test-Path -LiteralPath $FallbackBin)) {
        return [IO.File]::ReadAllBytes($FallbackBin)
    }

    throw "No generated model byte array found in $ModelDataPath and no fallback bin exists at $FallbackBin."
}

$aiSrc = Join-Path $ProjectRoot "src\ai_application\conversion_results\src"
$invoke = Join-Path $aiSrc "sub_0000_invoke.c"
$modelC = Join-Path $aiSrc "model.c"
$modelH = Join-Path $aiSrc "model.h"
$modelData = Join-Path $aiSrc "sub_0000_model_data.c"
$modelDataH = Join-Path $aiSrc "sub_0000_model_data.h"
$halData = Join-Path $ProjectRoot "ra_gen\hal_data.c"
$pinData = Join-Path $ProjectRoot "ra_gen\pin_data.c"
$configXml = Join-Path $ProjectRoot "configuration.xml"
$memoryRegions = Join-Path $ProjectRoot "Debug\memory_regions.lld"
$bspMcuFamilyCfg = Join-Path $ProjectRoot "ra_cfg\fsp_cfg\bsp\bsp_mcu_family_cfg.h"

if ([string]::IsNullOrWhiteSpace($ModelBin)) {
    $ModelBin = Join-Path $ProjectRoot "Debug\model_ospi.bin"
}

foreach ($path in @($invoke, $modelC, $modelH, $modelData, $modelDataH, $halData, $pinData, $configXml, $memoryRegions, $bspMcuFamilyCfg)) {
    if (-not (Test-Path -LiteralPath $path)) {
        throw "Missing expected file: $path"
    }
}

$modelBytes = Get-ModelBytes $modelData $ModelBin
[IO.Directory]::CreateDirectory((Split-Path -Parent $ModelBin)) | Out-Null
[IO.File]::WriteAllBytes($ModelBin, $modelBytes)
$modelSize = $modelBytes.Length
$modelCrc = Get-Crc32 $modelBytes
$modelCrcLiteral = "0x{0:X8}UL" -f $modelCrc

Write-Host "wrote: $ModelBin ($modelSize bytes, crc $modelCrcLiteral)"

Replace-Required `
    $invoke `
    '__attribute__\s*\(\(.*?\)\)\s+uint8_t\s+sub_0000_arena\[(\d+)\];' `
    '__attribute__((aligned(64), section(".sdram_noinit"))) uint8_t sub_0000_arena[$1];' `
    "place Ethos-U arena in SDRAM noinit"

$invokeText = Read-Text $invoke
if ($invokeText -notmatch 'sub_0000_model_data_ready') {
    $invokeText = [regex]::Replace(
        $invokeText,
        'int\s+sub_0000_invoke\(bool clean_outputs\)\s*\{',
        "int sub_0000_invoke(bool clean_outputs) {`r`n  if (!sub_0000_model_data_ready()) {`r`n    return -1;`r`n  }`r`n")
    Write-Text $invoke $invokeText
    Write-Host "patched: gate NPU invoke until OSPI model is in SDRAM"
} else {
    Write-Host "ok: NPU invoke already checks model readiness"
}

Replace-Required `
    $modelC `
    '(?s)(?:void|int)\s+RunModel\(bool clean_outputs\)\s*\{\s*(?:// Buffers for NPU units.*?)*// NPU Unit\s*(?:return\s+)?sub_0000_invoke\(clean_outputs\);\s*\}' `
    "int RunModel(bool clean_outputs) {`r`n  // NPU Unit`r`n  return sub_0000_invoke(clean_outputs);`r`n`r`n}" `
    "return NPU invoke status from RunModel"

Replace-Required `
    $modelH `
    '(?:void|int)\s+RunModel\(bool clean_outputs\);' `
    'int RunModel(bool clean_outputs);' `
    "declare RunModel status return"

$modelDataStub = @"
#include <stdint.h>

#define SUB_0000_MODEL_DATA_SIZE     (${modelSize}U)
#define SUB_0000_MODEL_EXPECTED_CRC32 (${modelCrcLiteral})

#include "ai_application/sub_0000_model_data_ospi_impl.h"
"@
Write-Text $modelData $modelDataStub
Write-Host "patched: replace generated model byte array with OSPI-to-SDRAM loader stub"

$modelDataHeader = @"
#ifndef __SUB_0000_SUB_0000_MODEL_DATA_H__
#define __SUB_0000_SUB_0000_MODEL_DATA_H__

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

extern uint8_t sub_0000_model_data[];
extern const size_t sub_0000_model_data_size;
extern const uintptr_t sub_0000_model_ospi_addr;
extern const uint32_t sub_0000_model_expected_crc32;

extern volatile int g_ospi_open_ret;
extern volatile int g_ospi_jedec_ret;
extern volatile uint32_t g_ospi_jedec_id;
extern volatile uint32_t g_ospi_test_word;
extern volatile uint32_t g_ospi_ready;
extern volatile int g_model_load_ret;
extern volatile uint32_t g_model_ospi_first_word;
extern volatile uint32_t g_model_sdram_first_word;
extern volatile uint32_t g_model_ospi_crc32;
extern volatile uint32_t g_model_sdram_crc32;
extern volatile uintptr_t g_model_sdram_addr;
extern volatile size_t g_model_sdram_size;
extern volatile uint32_t g_model_copy_crc32;
extern volatile uint32_t g_model_copy_mismatch_index;
extern volatile uint32_t g_model_copy_ospi_byte;
extern volatile uint32_t g_model_copy_sdram_byte;
extern volatile uint32_t g_model_copy_first_word;
extern volatile uint32_t g_model_copy_last_word;
extern volatile uintptr_t g_sdram_test_addr;
extern volatile uint32_t g_sdram_test_pattern;
extern volatile uint32_t g_sdram_test_readback;
extern volatile uint32_t g_sdram_test_ret;
extern volatile uint32_t g_model_write_fail_index;
extern volatile uint32_t g_model_write_expected_byte;
extern volatile uint32_t g_model_write_readback_byte;
extern volatile uint32_t g_model_alias_fail_offset;
extern volatile uint32_t g_model_alias_byte0;
extern volatile uint32_t g_sdram_alias_probe_ret;
extern volatile uintptr_t g_sdram_alias_probe_addr;
extern volatile uint32_t g_sdram_alias_probe_offset;
extern volatile uint32_t g_sdram_alias_probe_expected;
extern volatile uint32_t g_sdram_alias_probe_readback;
extern volatile uint32_t g_sdram_alias_probe_base_readback;

int sub_0000_model_load_from_ospi(void);
bool sub_0000_model_data_ready(void);

#endif // __SUB_0000_SUB_0000_MODEL_DATA_H__
"@
Write-Text $modelDataH $modelDataHeader
Write-Host "patched: expose OSPI loader debug variables"

$halText = Read-Text $halData
$halText = $halText -replace '\.protocol = SPI_FLASH_PROTOCOL_1S_4S_4S,', '.protocol = SPI_FLASH_PROTOCOL_1S_1S_1S,'
$halText = $halText -replace '\.channel = \(ospi_b_device_number_t\) 1,', '.channel = (ospi_b_device_number_t) 0,'
$halText = $halText -replace '\.spi_protocol = SPI_FLASH_PROTOCOL_1S_4S_4S,', '.spi_protocol = SPI_FLASH_PROTOCOL_1S_1S_1S,'
$halText = $halText -replace 'VECTOR_NUMBER_GPT0_', 'VECTOR_NUMBER_GPT11_'
$halText = $halText -replace '\.gtiocb =\s*\{\s*\.output_enabled = false, \.stop_level = GPT_PIN_LEVEL_LOW \}', '.gtiocb = { .output_enabled = true, .stop_level = GPT_PIN_LEVEL_LOW }'
$halText = $halText -replace '/\* Actual period: .*? \*/\.period_counts = \(uint32_t\) 0x10000,\s*\.duty_cycle_counts = 0xcccc, \.source_div = \(timer_source_div_t\) 0, \.channel = 0,', '/* Actual period: 4e-8 seconds. Actual duty: 50%. */.period_counts = (uint32_t) 0xc, .duty_cycle_counts = 0x6, .source_div = (timer_source_div_t) 0, .channel = 11,'
Write-Text $halData $halText
Write-Host "patched: generated OSPI config and P710 CAM_MCLK GPT settings"

$pinText = Read-Text $pinData
$pinText = $pinText -replace '\{\s*\.pin = BSP_IO_PORT_07_PIN_10, \.pin_cfg = \(\(uint32_t\) IOPORT_CFG_DRIVE_HIGH\s*\|\s*\(uint32_t\) IOPORT_CFG_PORT_DIRECTION_OUTPUT \| \(uint32_t\) IOPORT_CFG_PORT_OUTPUT_HIGH\) \}', '{ .pin = BSP_IO_PORT_07_PIN_10, .pin_cfg = ((uint32_t) IOPORT_CFG_DRIVE_HS_HIGH | (uint32_t) IOPORT_CFG_PERIPHERAL_PIN | (uint32_t) IOPORT_PERIPHERAL_GPT1) }'
Write-Text $pinData $pinText
Write-Host "patched: generated P710 pin config outputs CAM_MCLK"

$configText = Read-Text $configXml
$configText = $configText -replace 'module\.driver\.ospi_b\.channel\.1', 'module.driver.ospi_b.channel.0'
$configText = $configText -replace 'module\.driver\.ospi_b\.protocol_mode\.protocol_1S_4S_4S', 'module.driver.ospi_b.protocol_mode.protocol_1S_1S_1S'
$configText = $configText -replace 'config\.bsp\.fsp\.sdram\.addr_shift\.9', 'config.bsp.fsp.sdram.addr_shift.8'
$configText = $configText -replace 'config\.bsp\.fsp\.sdram\.addr_shift\.10', 'config.bsp.fsp.sdram.addr_shift.8'
$configText = $configText -replace '(<property id="module\.driver\.timer\.channel" value=")0("/>)', '${1}11${2}'
$configText = $configText -replace '(<property id="module\.driver\.timer\.period" value=")0x10000("/>)', '${1}24000${2}'
$configText = $configText -replace '(<property id="module\.driver\.timer\.unit" value=")module\.driver\.timer\.unit\.unit_period_raw_counts("/>)', '${1}module.driver.timer.unit.unit_frequency_khz${2}'
$configText = $configText -replace '(<property id="module\.driver\.timer\.duty_cycle" value=")80("/>)', '${1}50${2}'
$configText = $configText -replace '(<property id="module\.driver\.timer\.gtiocb_output_enabled" value=")module\.driver\.timer\.gtiocb_output_enabled\.false("/>)', '${1}module.driver.timer.gtiocb_output_enabled.true${2}'
$configText = $configText -replace '<configSetting altId="p710\.output\.high" configurationId="p710"/>\s*<configSetting altId="p710\.gpio_speed\.gpio_speed_h" configurationId="p710\.gpio_drivecapacity"/>\s*<configSetting altId="p710\.gpio_mode\.gpio_mode_out\.high" configurationId="p710\.gpio_mode"/>', "<configSetting altId=`"p710.gpt11.gtioc11b`" configurationId=`"p710`"/>`r`n      <configSetting altId=`"p710.gpio_speed.gpio_speed_hh`" configurationId=`"p710.gpio_drivecapacity`"/>`r`n      <configSetting altId=`"p710.gpio_mode.gpio_mode_peripheral`" configurationId=`"p710.gpio_mode`"/>"
if ($configText -notmatch 'configurationId="gpt11\.gtioc11b"') {
    $configText = [regex]::Replace(
        $configText,
        '(<pincfg active="true" name="RA8P1_CPKHMI\.pincfg"[\s\S]*?<configSetting altId="cgc\.xtal\.p213" configurationId="cgc\.xtal"/>)',
        "`$1`r`n      <configSetting altId=`"gpt11.gtioc11b.p710`" configurationId=`"gpt11.gtioc11b`"/>`r`n      <configSetting altId=`"gpt11.mode.gtiocaorgtiocb.free`" configurationId=`"gpt11.mode`"/>",
        1)
}
Write-Text $configXml $configText
Write-Host "patched: persistent OSPI, SDRAM, and P710 CAM_MCLK FSP properties"

$bspText = Read-Text $bspMcuFamilyCfg
$bspText = $bspText -replace '#define BSP_CFG_SDRAM_MULTIPLEX_ADDR_SHIFT\s+\([0-9]+\)', '#define BSP_CFG_SDRAM_MULTIPLEX_ADDR_SHIFT  (0)'
Write-Text $bspMcuFamilyCfg $bspText
Write-Host "patched: generated BSP SDRAM address multiplex shift uses 8-bit setting"

$memText = Read-Text $memoryRegions
$memUpdated = $memText -replace 'SDRAM_LENGTH\s*=\s*0x[0-9A-Fa-f]+;', 'SDRAM_LENGTH = 0x01000000;'
if ($memUpdated -ne $memText) {
    Write-Text $memoryRegions $memUpdated
    Write-Host "patched: SDRAM length set to physical 16 MB"
} else {
    Write-Host "ok: SDRAM length already 16 MB"
}

Write-Host "post AI Translator OSPI fixes complete"
