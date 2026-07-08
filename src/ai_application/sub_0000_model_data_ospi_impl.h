#ifndef SUB_0000_MODEL_DATA_SIZE
#error "SUB_0000_MODEL_DATA_SIZE must be defined before including this file."
#endif

#ifndef SUB_0000_MODEL_EXPECTED_CRC32
#error "SUB_0000_MODEL_EXPECTED_CRC32 must be defined before including this file."
#endif

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "hal_data.h"

#include "conversion_results/src/sub_0000_model_data.h"

#define SUB_0000_MODEL_OSPI_BASE           (0x80000000UL)
#define SUB_0000_MODEL_EXPECTED_FIRST_WORD (0x0000007FUL)

#define SUB_0000_MODEL_LOAD_OK             (0)
#define SUB_0000_MODEL_ERR_OSPI_OPEN       (-1)
#define SUB_0000_MODEL_ERR_JEDEC_READ      (-2)
#define SUB_0000_MODEL_ERR_JEDEC_ID        (-3)
#define SUB_0000_MODEL_ERR_OSPI_MAGIC      (-4)
#define SUB_0000_MODEL_ERR_OSPI_CRC        (-5)
#define SUB_0000_MODEL_ERR_SDRAM_CRC       (-6)
#define SUB_0000_MODEL_ERR_SDRAM_TEST      (-7)
#define SUB_0000_MODEL_ERR_SDRAM_WRITE     (-8)
#define SUB_0000_MODEL_ERR_SDRAM_ALIAS     (-9)
#define SUB_0000_MODEL_ERR_SDRAM_PROBE     (-10)

const size_t sub_0000_model_data_size = SUB_0000_MODEL_DATA_SIZE;
const uintptr_t sub_0000_model_ospi_addr = SUB_0000_MODEL_OSPI_BASE;
const uint32_t sub_0000_model_expected_crc32 = SUB_0000_MODEL_EXPECTED_CRC32;

__attribute__((aligned(64), section(".sdram_noinit_nocache")))
uint8_t sub_0000_model_data[SUB_0000_MODEL_DATA_SIZE];

volatile int g_ospi_open_ret = -1;
volatile int g_ospi_jedec_ret = -1;
volatile uint32_t g_ospi_jedec_id = 0U;
volatile uint32_t g_ospi_test_word = 0U;
volatile uint32_t g_ospi_ready = 0U;
volatile int g_model_load_ret = -1;
volatile uint32_t g_model_ospi_first_word = 0U;
volatile uint32_t g_model_sdram_first_word = 0U;
volatile uint32_t g_model_ospi_crc32 = 0U;
volatile uint32_t g_model_sdram_crc32 = 0U;
volatile uintptr_t g_model_sdram_addr = 0U;
volatile size_t g_model_sdram_size = 0U;
volatile uint32_t g_model_copy_crc32 = 0U;
volatile uint32_t g_model_copy_mismatch_index = 0xFFFFFFFFUL;
volatile uint32_t g_model_copy_ospi_byte = 0U;
volatile uint32_t g_model_copy_sdram_byte = 0U;
volatile uint32_t g_model_copy_first_word = 0U;
volatile uint32_t g_model_copy_last_word = 0U;
volatile uintptr_t g_sdram_test_addr = 0U;
volatile uint32_t g_sdram_test_pattern = 0U;
volatile uint32_t g_sdram_test_readback = 0U;
volatile uint32_t g_sdram_test_ret = 0U;
volatile uint32_t g_model_write_fail_index = 0xFFFFFFFFUL;
volatile uint32_t g_model_write_expected_byte = 0U;
volatile uint32_t g_model_write_readback_byte = 0U;
volatile uint32_t g_model_alias_fail_offset = 0xFFFFFFFFUL;
volatile uint32_t g_model_alias_byte0 = 0U;
volatile uint32_t g_sdram_alias_probe_ret = 0U;
volatile uintptr_t g_sdram_alias_probe_addr = 0U;
volatile uint32_t g_sdram_alias_probe_offset = 0xFFFFFFFFUL;
volatile uint32_t g_sdram_alias_probe_expected = 0U;
volatile uint32_t g_sdram_alias_probe_readback = 0U;
volatile uint32_t g_sdram_alias_probe_base_readback = 0U;

static void dcache_invalidate_range(void const * addr, size_t len)
{
    uintptr_t const line = 32U;
    uintptr_t start = ((uintptr_t) addr) & ~(line - 1U);
    uintptr_t end = (((uintptr_t) addr) + len + (line - 1U)) & ~(line - 1U);

    SCB_InvalidateDCache_by_Addr((void *) start, (int32_t) (end - start));
}

static void dcache_clean_range(void const * addr, size_t len)
{
    uintptr_t const line = 32U;
    uintptr_t start = ((uintptr_t) addr) & ~(line - 1U);
    uintptr_t end = (((uintptr_t) addr) + len + (line - 1U)) & ~(line - 1U);

    SCB_CleanDCache_by_Addr((void *) start, (int32_t) (end - start));
}

static uint32_t crc32_update(uint32_t crc, uint8_t data)
{
    crc ^= data;
    for (uint32_t bit = 0U; bit < 8U; bit++)
    {
        uint32_t mask = 0U - (crc & 1U);
        crc = (crc >> 1U) ^ (0xEDB88320UL & mask);
    }

    return crc;
}

static uint32_t crc32_compute(void const * data, size_t size)
{
    uint8_t const * bytes = (uint8_t const *) data;
    uint32_t crc = 0xFFFFFFFFUL;

    for (size_t i = 0U; i < size; i++)
    {
        crc = crc32_update(crc, bytes[i]);
    }

    return crc ^ 0xFFFFFFFFUL;
}

static bool sdram_model_buffer_self_test(void)
{
    volatile uint32_t * first = (volatile uint32_t *) sub_0000_model_data;
    volatile uint32_t * last =
        (volatile uint32_t *) (sub_0000_model_data + SUB_0000_MODEL_DATA_SIZE - sizeof(uint32_t));

    g_sdram_test_addr = (uintptr_t) first;

    *first = 0xA5A55A5AUL;
    __DSB();
    g_sdram_test_pattern = 0xA5A55A5AUL;
    g_sdram_test_readback = *first;
    if (g_sdram_test_readback != g_sdram_test_pattern)
    {
        g_sdram_test_ret = 1U;
        return false;
    }

    *last = 0x5A5AA5A5UL;
    __DSB();
    g_sdram_test_pattern = 0x5A5AA5A5UL;
    g_sdram_test_readback = *last;
    if (g_sdram_test_readback != g_sdram_test_pattern)
    {
        g_sdram_test_addr = (uintptr_t) last;
        g_sdram_test_ret = 2U;
        return false;
    }

    g_sdram_test_ret = 0U;
    return true;
}

static bool sdram_model_buffer_alias_probe(void)
{
    static uint32_t const probe_offsets[] =
    {
        0U,
        4U,
        8U,
        12U,
        1020U,
        1024U,
        1028U,
        1032U,
        2048U,
        4096U,
        65536U,
        SUB_0000_MODEL_DATA_SIZE - sizeof(uint32_t),
    };

    volatile uint32_t * base = (volatile uint32_t *) sub_0000_model_data;
    uint32_t const base_pattern = 0x13579BDFUL;

    g_sdram_alias_probe_ret = 0U;
    g_sdram_alias_probe_addr = (uintptr_t) base;
    g_sdram_alias_probe_offset = 0xFFFFFFFFUL;
    g_sdram_alias_probe_expected = 0U;
    g_sdram_alias_probe_readback = 0U;
    g_sdram_alias_probe_base_readback = 0U;

    *base = base_pattern;
    __DSB();
    if (*base != base_pattern)
    {
        g_sdram_alias_probe_ret = 1U;
        g_sdram_alias_probe_offset = 0U;
        g_sdram_alias_probe_expected = base_pattern;
        g_sdram_alias_probe_readback = *base;
        g_sdram_alias_probe_base_readback = *base;
        return false;
    }

    for (size_t i = 1U; i < (sizeof(probe_offsets) / sizeof(probe_offsets[0])); i++)
    {
        uint32_t const offset = probe_offsets[i];
        uint32_t const pattern = 0xA5000000UL ^ offset ^ ((uint32_t) i << 16U);
        volatile uint32_t * probe = (volatile uint32_t *) (sub_0000_model_data + offset);

        *probe = pattern;
        __DSB();
        if (*probe != pattern)
        {
            g_sdram_alias_probe_ret = 2U;
            g_sdram_alias_probe_addr = (uintptr_t) probe;
            g_sdram_alias_probe_offset = offset;
            g_sdram_alias_probe_expected = pattern;
            g_sdram_alias_probe_readback = *probe;
            g_sdram_alias_probe_base_readback = *base;
            return false;
        }

        if (*base != base_pattern)
        {
            g_sdram_alias_probe_ret = 3U;
            g_sdram_alias_probe_addr = (uintptr_t) probe;
            g_sdram_alias_probe_offset = offset;
            g_sdram_alias_probe_expected = base_pattern;
            g_sdram_alias_probe_readback = pattern;
            g_sdram_alias_probe_base_readback = *base;
            return false;
        }
    }

    for (size_t i = 1U; i < (sizeof(probe_offsets) / sizeof(probe_offsets[0])); i++)
    {
        uint32_t const offset = probe_offsets[i];
        uint32_t const pattern = 0xA5000000UL ^ offset ^ ((uint32_t) i << 16U);
        volatile uint32_t * probe = (volatile uint32_t *) (sub_0000_model_data + offset);

        if (*probe != pattern)
        {
            g_sdram_alias_probe_ret = 4U;
            g_sdram_alias_probe_addr = (uintptr_t) probe;
            g_sdram_alias_probe_offset = offset;
            g_sdram_alias_probe_expected = pattern;
            g_sdram_alias_probe_readback = *probe;
            g_sdram_alias_probe_base_readback = *base;
            return false;
        }
    }

    g_sdram_alias_probe_base_readback = *base;
    return true;
}

static uint32_t copy_model_from_ospi_to_sdram(uint8_t * dst, uintptr_t src_addr, size_t size)
{
    volatile uint32_t const * src_words = (volatile uint32_t const *) src_addr;
    volatile uint32_t * dst_words = (volatile uint32_t *) dst;
    volatile uint8_t const * src_bytes = (volatile uint8_t const *) src_addr;
    volatile uint8_t * dst_bytes = (volatile uint8_t *) dst;
    uint32_t crc = 0xFFFFFFFFUL;
    uint32_t first_word = 0U;
    size_t const word_count = size / sizeof(uint32_t);

    for (size_t i = 0U; i < word_count; i++)
    {
        uint32_t const word = src_words[i];
        dst_words[i] = word;
        if (dst_words[i] != word)
        {
            g_model_write_fail_index = (uint32_t) (i * sizeof(uint32_t));
            g_model_write_expected_byte = (uint8_t) (word & 0xFFU);
            g_model_write_readback_byte = (uint8_t) (dst_words[i] & 0xFFU);
            return 0U;
        }

        if (0U == i)
        {
            first_word = word;
        }
        else if (dst_words[0] != first_word)
        {
            g_model_alias_fail_offset = (uint32_t) (i * sizeof(uint32_t));
            g_model_alias_byte0 = (uint8_t) (dst_words[0] & 0xFFU);
            return 0U;
        }

        crc = crc32_update(crc, (uint8_t) (word & 0xFFU));
        crc = crc32_update(crc, (uint8_t) ((word >> 8U) & 0xFFU));
        crc = crc32_update(crc, (uint8_t) ((word >> 16U) & 0xFFU));
        crc = crc32_update(crc, (uint8_t) ((word >> 24U) & 0xFFU));
    }

    for (size_t i = word_count * sizeof(uint32_t); i < size; i++)
    {
        uint8_t const byte = src_bytes[i];
        dst_bytes[i] = byte;
        if (dst_bytes[i] != byte)
        {
            g_model_write_fail_index = (uint32_t) i;
            g_model_write_expected_byte = byte;
            g_model_write_readback_byte = dst_bytes[i];
            return 0U;
        }

        crc = crc32_update(crc, byte);
    }

    g_model_write_fail_index = 0xFFFFFFFFUL;
    g_model_write_expected_byte = 0U;
    g_model_write_readback_byte = 0U;
    g_model_alias_fail_offset = 0xFFFFFFFFUL;
    g_model_alias_byte0 = 0U;
    __DSB();
    return crc ^ 0xFFFFFFFFUL;
}

static bool model_copy_matches_ospi(uint8_t const * dst, uintptr_t src_addr, size_t size)
{
    volatile uint8_t const * src = (volatile uint8_t const *) src_addr;

    for (size_t i = 0U; i < size; i++)
    {
        uint8_t const ospi_byte = src[i];
        uint8_t const sdram_byte = dst[i];
        if (ospi_byte != sdram_byte)
        {
            g_model_copy_mismatch_index = (uint32_t) i;
            g_model_copy_ospi_byte = ospi_byte;
            g_model_copy_sdram_byte = sdram_byte;
            return false;
        }
    }

    g_model_copy_mismatch_index = 0xFFFFFFFFUL;
    g_model_copy_ospi_byte = 0U;
    g_model_copy_sdram_byte = 0U;
    return true;
}

static bool w25q_jedec_id_ok(uint32_t jedec_id)
{
    uint8_t const b0 = (uint8_t) (jedec_id & 0xFFU);
    uint8_t const b1 = (uint8_t) ((jedec_id >> 8U) & 0xFFU);
    uint8_t const b2 = (uint8_t) ((jedec_id >> 16U) & 0xFFU);

    bool const has_winbond = (0xEFU == b0) || (0xEFU == b1) || (0xEFU == b2);
    bool const has_256mbit = (0x19U == b0) || (0x19U == b1) || (0x19U == b2);

    return has_winbond && has_256mbit;
}

static int ospi_read_jedec_id(uint32_t * jedec_id)
{
    spi_flash_direct_transfer_t transfer =
    {
        .data_u64 = 0U,
        .address = 0U,
        .command = 0x9FU,
        .dummy_cycles = 0U,
        .command_length = 1U,
        .address_length = 0U,
        .data_length = 3U,
    };

    fsp_err_t err = R_OSPI_B_DirectTransfer(&g_ospi1_ctrl,
                                            &transfer,
                                            SPI_FLASH_DIRECT_TRANSFER_DIR_READ);
    g_ospi_jedec_ret = (int) err;
    if (FSP_SUCCESS != err)
    {
        return SUB_0000_MODEL_ERR_JEDEC_READ;
    }

    *jedec_id = (uint32_t) (transfer.data_u64 & 0x00FFFFFFUL);

    return SUB_0000_MODEL_LOAD_OK;
}

int sub_0000_model_load_from_ospi(void)
{
    if (0U != g_ospi_ready)
    {
        return SUB_0000_MODEL_LOAD_OK;
    }

    if (!sdram_model_buffer_self_test())
    {
        g_model_load_ret = SUB_0000_MODEL_ERR_SDRAM_TEST;
        return g_model_load_ret;
    }

    if (!sdram_model_buffer_alias_probe())
    {
        g_model_load_ret = SUB_0000_MODEL_ERR_SDRAM_PROBE;
        return g_model_load_ret;
    }

    fsp_err_t err = R_OSPI_B_Open(&g_ospi1_ctrl, &g_ospi1_cfg);
    g_ospi_open_ret = (int) err;
    if ((FSP_SUCCESS != err) && (FSP_ERR_ALREADY_OPEN != err))
    {
        g_model_load_ret = SUB_0000_MODEL_ERR_OSPI_OPEN;
        return g_model_load_ret;
    }

    uint32_t jedec_id = 0U;
    int ret = ospi_read_jedec_id(&jedec_id);
    g_ospi_jedec_id = jedec_id;
    if (SUB_0000_MODEL_LOAD_OK != ret)
    {
        g_model_load_ret = ret;
        return ret;
    }

    if (!w25q_jedec_id_ok(jedec_id))
    {
        g_model_load_ret = SUB_0000_MODEL_ERR_JEDEC_ID;
        return g_model_load_ret;
    }

    uint8_t const * ospi_model = (uint8_t const *) SUB_0000_MODEL_OSPI_BASE;
    dcache_invalidate_range(ospi_model, sub_0000_model_data_size);

    g_ospi_test_word = *((volatile uint32_t const *) SUB_0000_MODEL_OSPI_BASE);
    g_model_ospi_first_word = g_ospi_test_word;
    if (SUB_0000_MODEL_EXPECTED_FIRST_WORD != g_model_ospi_first_word)
    {
        g_model_load_ret = SUB_0000_MODEL_ERR_OSPI_MAGIC;
        return g_model_load_ret;
    }

    g_model_ospi_crc32 = crc32_compute(ospi_model, sub_0000_model_data_size);
    if ((0U != SUB_0000_MODEL_EXPECTED_CRC32) &&
        (SUB_0000_MODEL_EXPECTED_CRC32 != g_model_ospi_crc32))
    {
        g_model_load_ret = SUB_0000_MODEL_ERR_OSPI_CRC;
        return g_model_load_ret;
    }

    g_model_sdram_addr = (uintptr_t) sub_0000_model_data;
    g_model_sdram_size = sub_0000_model_data_size;

    g_model_copy_crc32 = copy_model_from_ospi_to_sdram(sub_0000_model_data,
                                                       SUB_0000_MODEL_OSPI_BASE,
                                                       sub_0000_model_data_size);
    if (0xFFFFFFFFUL != g_model_write_fail_index)
    {
        g_model_load_ret = SUB_0000_MODEL_ERR_SDRAM_WRITE;
        return g_model_load_ret;
    }

    if (0xFFFFFFFFUL != g_model_alias_fail_offset)
    {
        g_model_load_ret = SUB_0000_MODEL_ERR_SDRAM_ALIAS;
        return g_model_load_ret;
    }

    g_model_copy_first_word = *((uint32_t const *) sub_0000_model_data);
    g_model_copy_last_word = *((uint32_t const *) (sub_0000_model_data + sub_0000_model_data_size - sizeof(uint32_t)));

    g_model_sdram_first_word = *((uint32_t const *) sub_0000_model_data);
    g_model_sdram_crc32 = crc32_compute(sub_0000_model_data, sub_0000_model_data_size);
    bool const copy_matches = model_copy_matches_ospi(sub_0000_model_data,
                                                      SUB_0000_MODEL_OSPI_BASE,
                                                      sub_0000_model_data_size);
    if ((g_model_ospi_crc32 != g_model_copy_crc32) ||
        (g_model_ospi_crc32 != g_model_sdram_crc32) ||
        (!copy_matches))
    {
        g_model_load_ret = SUB_0000_MODEL_ERR_SDRAM_CRC;
        return g_model_load_ret;
    }

    dcache_clean_range(sub_0000_model_data, sub_0000_model_data_size);

    g_ospi_ready = 1U;
    g_model_load_ret = SUB_0000_MODEL_LOAD_OK;

    return SUB_0000_MODEL_LOAD_OK;
}

bool sub_0000_model_data_ready(void)
{
    return 0U != g_ospi_ready;
}
