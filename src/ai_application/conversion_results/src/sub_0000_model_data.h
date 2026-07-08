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