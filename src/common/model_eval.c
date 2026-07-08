#include "common/model_eval.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "hal_data.h"
#include "SEGGER_RTT/SEGGER_RTT.h"
#include "ai_application/conversion_results/src/sub_0000_model_data.h"
#include "common/app_config.h"
#include "power_diag.h"
#include "time_counter.h"

#define MODEL_EVAL_MAGIC          (0x56454754UL) /* "TGEV" little endian. */
#define MODEL_EVAL_VERSION        (1UL)
#define MODEL_EVAL_HEAD_COUNT     (5U)
#define MODEL_EVAL_CLASS_COUNT    (3U)
#define MODEL_EVAL_ID_BYTES       (32U)
#define MODEL_EVAL_IMAGE_W        (256U)
#define MODEL_EVAL_IMAGE_H        (256U)
#define MODEL_EVAL_IMAGE_CH       (3U)
#define MODEL_EVAL_IMAGE_BYTES    (MODEL_EVAL_IMAGE_W * MODEL_EVAL_IMAGE_H * MODEL_EVAL_IMAGE_CH)
#define MODEL_EVAL_HEADER_BYTES   (64U)
#define MODEL_EVAL_RECORD_BYTES   (48U)
#define MODEL_EVAL_ERR_HEADER     (-301)
#define MODEL_EVAL_ERR_CRC        (-302)
#define MODEL_EVAL_ERR_MODEL      (-303)
#define MODEL_EVAL_ERR_NPU        (-304)

typedef struct st_model_eval_header
{
    uint32_t magic;
    uint32_t version;
    uint32_t sample_count;
    uint32_t image_w;
    uint32_t image_h;
    uint32_t image_ch;
    uint32_t image_bytes;
    uint32_t record_size;
    uint32_t data_offset;
    uint32_t payload_bytes;
    uint32_t pack_crc32;
    uint32_t labels_crc32;
    uint32_t reserved[4];
} model_eval_header_t;

typedef struct st_model_eval_record
{
    char id[MODEL_EVAL_ID_BYTES];
    uint8_t labels[MODEL_EVAL_HEAD_COUNT];
    uint8_t flags;
    uint16_t reserved;
    uint32_t image_offset;
    uint32_t image_crc32;
} model_eval_record_t;

extern int tongue_run_prepared_input(uint8_t results[MODEL_EVAL_HEAD_COUNT]);
extern volatile uintptr_t g_tongue_model_input_addr;
extern volatile uint32_t g_tongue_dwt_cycles;
extern volatile uint8_t g_tongue_raw_outputs[MODEL_EVAL_HEAD_COUNT][MODEL_EVAL_CLASS_COUNT];
extern volatile int g_tongue_run_ret;

static uint32_t crc32_update(uint32_t crc, uint8_t data)
{
    crc ^= data;
    for (uint32_t bit = 0U; bit < 8U; bit++)
    {
        uint32_t const mask = 0U - (crc & 1U);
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

static void dcache_invalidate_range(void const * addr, size_t len)
{
    uintptr_t const line = 32U;
    uintptr_t start = ((uintptr_t) addr) & ~(line - 1U);
    uintptr_t end = (((uintptr_t) addr) + len + (line - 1U)) & ~(line - 1U);

    SCB_InvalidateDCache_by_Addr((void *) start, (int32_t) (end - start));
}

static bool model_eval_header_valid(model_eval_header_t const * header)
{
    uint32_t records_bytes = 0U;
    uint32_t expected_data_offset = 0U;

    if (NULL == header)
    {
        return false;
    }

    if ((MODEL_EVAL_MAGIC != header->magic) ||
        (MODEL_EVAL_VERSION != header->version) ||
        (MODEL_EVAL_IMAGE_W != header->image_w) ||
        (MODEL_EVAL_IMAGE_H != header->image_h) ||
        (MODEL_EVAL_IMAGE_CH != header->image_ch) ||
        (MODEL_EVAL_IMAGE_BYTES != header->image_bytes) ||
        (MODEL_EVAL_RECORD_BYTES != header->record_size))
    {
        return false;
    }

    if ((0U == header->sample_count) || (header->sample_count > APP_MODEL_EVAL_MAX_SAMPLES))
    {
        return false;
    }

    records_bytes = header->sample_count * header->record_size;
    expected_data_offset = MODEL_EVAL_HEADER_BYTES + records_bytes;
    if (header->data_offset != expected_data_offset)
    {
        return false;
    }

    if (header->payload_bytes != (header->sample_count * MODEL_EVAL_IMAGE_BYTES))
    {
        return false;
    }

    return true;
}

static int model_eval_ensure_model_ready(void)
{
    g_power_diag_model_state = POWER_DIAG_MODEL_LOADING;
    int const model_ret = sub_0000_model_load_from_ospi();
    SEGGER_RTT_printf(0,
                      "MODEL_EVAL_MODEL,ret=%d,ready=%u,ospi_crc=0x%08X,sdram_crc=0x%08X\r\n",
                      model_ret,
                      (unsigned) g_ospi_ready,
                      (unsigned) g_model_ospi_crc32,
                      (unsigned) g_model_sdram_crc32);
    if (0 != model_ret)
    {
        g_power_diag_model_state = POWER_DIAG_MODEL_ERROR;
        g_power_diag_last_error = model_ret;
        return MODEL_EVAL_ERR_MODEL;
    }
    g_power_diag_model_state = POWER_DIAG_MODEL_READY;

    g_power_diag_npu_state = POWER_DIAG_NPU_OPENING;
    fsp_err_t const status = RM_ETHOSU_Open(&g_rm_ethosu0_ctrl, &g_rm_ethosu0_cfg);
    SEGGER_RTT_printf(0, "MODEL_EVAL_ETHOSU_OPEN,ret=%d\r\n", (int) status);
    if ((FSP_SUCCESS != status) && (FSP_ERR_ALREADY_OPEN != status))
    {
        g_power_diag_npu_state = POWER_DIAG_NPU_ERROR;
        g_power_diag_last_error = (int32_t) status;
        return MODEL_EVAL_ERR_NPU;
    }

    g_power_diag_npu_state = POWER_DIAG_NPU_READY;
    TimeCounter_Init();
    return 0;
}

static void model_eval_copy_id(char * dst, size_t dst_size, char const * src)
{
    size_t i = 0U;

    if ((NULL == dst) || (0U == dst_size))
    {
        return;
    }

    if (NULL != src)
    {
        for (; (i + 1U) < dst_size; i++)
        {
            char const ch = src[i];
            if ('\0' == ch)
            {
                break;
            }
            dst[i] = ch;
        }
    }

    dst[i] = '\0';
}

int model_eval_run_from_ospi(void)
{
    uintptr_t const base = (uintptr_t) APP_MODEL_EVAL_OSPI_BASE;
    model_eval_header_t const * header = (model_eval_header_t const *) base;

    dcache_invalidate_range((void const *) base, MODEL_EVAL_HEADER_BYTES);
    SEGGER_RTT_printf(0,
                      "MODEL_EVAL_BEGIN,base=0x%08X,max=%u\r\n",
                      (unsigned) base,
                      (unsigned) APP_MODEL_EVAL_MAX_SAMPLES);

    if (!model_eval_header_valid(header))
    {
        SEGGER_RTT_printf(0,
                          "MODEL_EVAL_ERROR,stage=header,magic=0x%08X,version=%u,count=%u,image=%ux%ux%u,bytes=%u,record=%u,data_offset=%u,payload=%u\r\n",
                          (unsigned) header->magic,
                          (unsigned) header->version,
                          (unsigned) header->sample_count,
                          (unsigned) header->image_w,
                          (unsigned) header->image_h,
                          (unsigned) header->image_ch,
                          (unsigned) header->image_bytes,
                          (unsigned) header->record_size,
                          (unsigned) header->data_offset,
                          (unsigned) header->payload_bytes);
        return MODEL_EVAL_ERR_HEADER;
    }

    size_t const records_bytes = (size_t) header->sample_count * (size_t) header->record_size;
    size_t const crc_bytes = records_bytes + (size_t) header->payload_bytes;
    uint8_t const * crc_start = (uint8_t const *) (base + MODEL_EVAL_HEADER_BYTES);
    dcache_invalidate_range(crc_start, crc_bytes);

#if APP_MODEL_EVAL_VALIDATE_FULL_CRC
    uint32_t const actual_pack_crc = crc32_compute(crc_start, crc_bytes);
    if (actual_pack_crc != header->pack_crc32)
    {
        SEGGER_RTT_printf(0,
                          "MODEL_EVAL_ERROR,stage=pack_crc,expected=0x%08X,actual=0x%08X\r\n",
                          (unsigned) header->pack_crc32,
                          (unsigned) actual_pack_crc);
        return MODEL_EVAL_ERR_CRC;
    }
#endif

    int const ready_ret = model_eval_ensure_model_ready();
    if (0 != ready_ret)
    {
        return ready_ret;
    }

    model_eval_record_t const * records =
        (model_eval_record_t const *) (base + MODEL_EVAL_HEADER_BYTES);
    uint8_t const * payload = (uint8_t const *) (base + header->data_offset);
    uint8_t * model_input = (uint8_t *) (uintptr_t) g_tongue_model_input_addr;
    uint32_t correct[MODEL_EVAL_HEAD_COUNT] = {0U, 0U, 0U, 0U, 0U};
    uint32_t exact_correct = 0U;
    uint32_t run_errors = 0U;

    SEGGER_RTT_printf(0,
                      "MODEL_EVAL_PACK,count=%u,image_bytes=%u,payload=%u,crc=0x%08X\r\n",
                      (unsigned) header->sample_count,
                      (unsigned) header->image_bytes,
                      (unsigned) header->payload_bytes,
                      (unsigned) header->pack_crc32);
    SEGGER_RTT_WriteString(0,
                           "MODEL_EVAL_HEADER,idx,id,exp_tai,exp_zhi,exp_coating,exp_fissure,exp_toothmark,pred_tai,pred_zhi,pred_coating,pred_fissure,pred_toothmark,raw_tai_white,raw_tai_light_yellow,raw_tai_yellow,raw_zhi_dark,raw_zhi_light,raw_zhi_regular,raw_coating_greasy,raw_coating_non_greasy,raw_coating_unused,raw_fissure_none,raw_fissure_has,raw_fissure_unused,raw_toothmark_none,raw_toothmark_has,raw_toothmark_unused,ret,cycles,match_mask,exact_match\r\n");

    for (uint32_t i = 0U; i < header->sample_count; i++)
    {
        model_eval_record_t const * rec = &records[i];
        uint8_t const * image = payload + rec->image_offset;
        uint8_t results[MODEL_EVAL_HEAD_COUNT] = {0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU};
        char id[MODEL_EVAL_ID_BYTES + 1U];

        dcache_invalidate_range(image, MODEL_EVAL_IMAGE_BYTES);
        if (crc32_compute(image, MODEL_EVAL_IMAGE_BYTES) != rec->image_crc32)
        {
            run_errors++;
            model_eval_copy_id(id, sizeof(id), rec->id);
            SEGGER_RTT_printf(0,
                              "MODEL_EVAL_ROW,%u,%s,%u,%u,%u,%u,%u,255,255,255,255,255,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,%d,0,0,0\r\n",
                              (unsigned) i,
                              id,
                              (unsigned) rec->labels[0],
                              (unsigned) rec->labels[1],
                              (unsigned) rec->labels[2],
                              (unsigned) rec->labels[3],
                              (unsigned) rec->labels[4],
                              MODEL_EVAL_ERR_CRC);
            continue;
        }

        memcpy(model_input, image, MODEL_EVAL_IMAGE_BYTES);
        int const ret = tongue_run_prepared_input(results);
        uint32_t match_mask = 0U;
        uint32_t exact_match = 0U;

        if (0 == ret)
        {
            for (uint32_t h = 0U; h < MODEL_EVAL_HEAD_COUNT; h++)
            {
                if (results[h] == rec->labels[h])
                {
                    correct[h]++;
                    match_mask |= (1UL << h);
                }
            }

            if (((1UL << MODEL_EVAL_HEAD_COUNT) - 1UL) == match_mask)
            {
                exact_match = 1U;
                exact_correct++;
            }
        }
        else
        {
            run_errors++;
        }

        model_eval_copy_id(id, sizeof(id), rec->id);
        SEGGER_RTT_printf(0,
                          "MODEL_EVAL_ROW,%u,%s,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%d,%u,%u,%u\r\n",
                          (unsigned) i,
                          id,
                          (unsigned) rec->labels[0],
                          (unsigned) rec->labels[1],
                          (unsigned) rec->labels[2],
                          (unsigned) rec->labels[3],
                          (unsigned) rec->labels[4],
                          (unsigned) results[0],
                          (unsigned) results[1],
                          (unsigned) results[2],
                          (unsigned) results[3],
                          (unsigned) results[4],
                          (unsigned) g_tongue_raw_outputs[0][0],
                          (unsigned) g_tongue_raw_outputs[0][1],
                          (unsigned) g_tongue_raw_outputs[0][2],
                          (unsigned) g_tongue_raw_outputs[1][0],
                          (unsigned) g_tongue_raw_outputs[1][1],
                          (unsigned) g_tongue_raw_outputs[1][2],
                          (unsigned) g_tongue_raw_outputs[2][0],
                          (unsigned) g_tongue_raw_outputs[2][1],
                          (unsigned) g_tongue_raw_outputs[2][2],
                          (unsigned) g_tongue_raw_outputs[3][0],
                          (unsigned) g_tongue_raw_outputs[3][1],
                          (unsigned) g_tongue_raw_outputs[3][2],
                          (unsigned) g_tongue_raw_outputs[4][0],
                          (unsigned) g_tongue_raw_outputs[4][1],
                          (unsigned) g_tongue_raw_outputs[4][2],
                          ret,
                          (unsigned) g_tongue_dwt_cycles,
                          (unsigned) match_mask,
                          (unsigned) exact_match);
    }

    SEGGER_RTT_printf(0,
                      "MODEL_EVAL_SUMMARY,count=%u,exact=%u,tai=%u,zhi=%u,coating=%u,fissure=%u,toothmark=%u,run_errors=%u,run_ret=%d\r\n",
                      (unsigned) header->sample_count,
                      (unsigned) exact_correct,
                      (unsigned) correct[0],
                      (unsigned) correct[1],
                      (unsigned) correct[2],
                      (unsigned) correct[3],
                      (unsigned) correct[4],
                      (unsigned) run_errors,
                      g_tongue_run_ret);
    SEGGER_RTT_WriteString(0, "MODEL_EVAL_DONE\r\n");

    return 0;
}
