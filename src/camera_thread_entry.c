#include "camera_thread.h"
#include "hal_data.h"
#include "ai_application/conversion_results/src/model_io_data.h"
#include "ai_application/conversion_results/src/sub_0000_model_data.h"
#include "bsp/board_sdram.h"
#include "camera/image_convert.h"
#include "camera/ov5640.h"
#include "common/app_config.h"
#include "common/framebuffer_utils.h"
#include "display/display_app.h"
#include "power_diag.h"
#include "SEGGER_RTT/SEGGER_RTT.h"
#include "time_counter.h"
#include "wangzhen/wangzhen_flow.h"
#include <stdint.h>

#ifndef TONGUE_USE_SYNTHETIC_RGB_TEST
#define TONGUE_USE_SYNTHETIC_RGB_TEST (0)
#endif

#if TONGUE_USE_SYNTHETIC_RGB_TEST
#define TEST_FRAME_W        ((int) APP_CAMERA_WIDTH)
#define TEST_FRAME_H        ((int) APP_CAMERA_HEIGHT)
#define TEST_FRAME_CHANNELS (3)
#define TEST_FRAME_BYTES    (TEST_FRAME_W * TEST_FRAME_H * TEST_FRAME_CHANNELS)
#endif

#ifndef TONGUE_OSPI_DIAGNOSTIC_ONLY
#define TONGUE_OSPI_DIAGNOSTIC_ONLY (0)
#endif

#ifndef APP_CAMERA_WARMUP_FRAMES
#define APP_CAMERA_WARMUP_FRAMES (5U)
#endif

#ifndef APP_CAMERA_STREAM_SETTLE_MS
#define APP_CAMERA_STREAM_SETTLE_MS (300U)
#endif

extern int tongue_inference_once(const uint8_t *frame, int w, int h, uint8_t results[5]);
extern int tongue_inference_yuv422(const uint8_t *frame, int w, int h, uint8_t results[5]);
extern volatile uint32_t g_tongue_dwt_cycles;
extern volatile uint8_t g_tongue_raw_outputs[5][3];
extern volatile int g_tongue_extract_ret;
extern volatile int g_tongue_run_ret;
extern volatile uint32_t g_tongue_mask_pixels;
extern volatile uint32_t g_tongue_largest_pixels;
extern volatile uint32_t g_tongue_bbox_min_x;
extern volatile uint32_t g_tongue_bbox_min_y;
extern volatile uint32_t g_tongue_bbox_max_x;
extern volatile uint32_t g_tongue_bbox_max_y;
extern volatile uint32_t g_tongue_candidate_count;
extern volatile int32_t g_tongue_best_score;
extern volatile uint32_t g_tongue_best_area_permille;
extern volatile uint32_t g_tongue_best_bbox_permille;
extern volatile uint32_t g_tongue_best_strong_ratio;
extern volatile uint32_t g_tongue_bad_candidate_reason;
extern volatile uint32_t g_tongue_mouth_found;
extern volatile uint32_t g_tongue_mouth_min_x;
extern volatile uint32_t g_tongue_mouth_min_y;
extern volatile uint32_t g_tongue_mouth_max_x;
extern volatile uint32_t g_tongue_mouth_max_y;
extern volatile int32_t g_tongue_mouth_score;
extern volatile uint32_t g_tongue_roi_min_x;
extern volatile uint32_t g_tongue_roi_min_y;
extern volatile uint32_t g_tongue_roi_max_x;
extern volatile uint32_t g_tongue_roi_max_y;
extern volatile uintptr_t g_tongue_mask_addr;
extern volatile uintptr_t g_tongue_debug_raw_mask_addr;
extern volatile uintptr_t g_tongue_model_input_addr;
extern volatile uint8_t g_tongue_frame_first_bytes[16];
extern volatile uint8_t g_tongue_sample_rgb[5][3];

#if TONGUE_USE_SYNTHETIC_RGB_TEST
static uint8_t g_test_frame[TEST_FRAME_BYTES]
    __attribute__((aligned(64), section(".sdram")));
#endif

volatile int g_inference_ret = -1;
volatile uint8_t g_tongue_results[5] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
volatile uint32_t g_inference_cycles = 0;
volatile int g_inference_done = 0;
volatile int g_camera_init_ret = -1;
volatile int g_camera_capture_ret = -1;
volatile int g_camera_warmup_ret = -1;
volatile int g_camera_manual_af_ret = -1;
volatile uint32_t g_camera_warmup_index = 0U;
volatile uint32_t g_camera_y_min = 0U;
volatile uint32_t g_camera_y_max = 0U;
volatile uint32_t g_camera_y_avg = 0U;
volatile uint32_t g_camera_u_avg = 0U;
volatile uint32_t g_camera_v_avg = 0U;
volatile uint32_t g_camera_preview_frame_count = 0U;
volatile uint32_t g_camera_preview_convert_count = 0U;
volatile int g_camera_preview_submit_ret = -1;
volatile uint32_t g_camera_preview_drop_count = 0U;
volatile uint32_t g_rtt_ready = 0U;

#if APP_CAMERA_PREVIEW_ENABLE || APP_CAMERA_RUN_INFERENCE_ON_BOOT
static void camera_debug_analyze_yuv422(uint8_t const *frame, uint32_t width, uint32_t height)
{
    if ((NULL == frame) || (0U == width) || (0U == height))
    {
        g_camera_y_min = 0U;
        g_camera_y_max = 0U;
        g_camera_y_avg = 0U;
        g_camera_u_avg = 0U;
        g_camera_v_avg = 0U;
        return;
    }

    uint32_t y_min = 255U;
    uint32_t y_max = 0U;
    uint64_t y_sum = 0U;
    uint64_t u_sum = 0U;
    uint64_t v_sum = 0U;
    uint32_t const pairs = (width * height) / 2U;

    for (uint32_t i = 0; i < pairs; i++)
    {
        uint8_t const *pair = &frame[i * 4U];
        uint32_t const v = pair[0];
        uint32_t const y0 = pair[1];
        uint32_t const u = pair[2];
        uint32_t const y1 = pair[3];

        if (y0 < y_min)
        {
            y_min = y0;
        }
        if (y1 < y_min)
        {
            y_min = y1;
        }
        if (y0 > y_max)
        {
            y_max = y0;
        }
        if (y1 > y_max)
        {
            y_max = y1;
        }

        y_sum += y0 + y1;
        u_sum += u;
        v_sum += v;
    }

    g_camera_y_min = y_min;
    g_camera_y_max = y_max;
    g_camera_y_avg = (uint32_t) (y_sum / (uint64_t) (width * height));
    g_camera_u_avg = (uint32_t) (u_sum / pairs);
    g_camera_v_avg = (uint32_t) (v_sum / pairs);
}
#endif

static void rtt_init(void)
{
    SEGGER_RTT_ConfigUpBuffer(0, NULL, NULL, 0, SEGGER_RTT_MODE_NO_BLOCK_SKIP);
    g_rtt_ready = 1U;
    SEGGER_RTT_WriteString(0, "\r\nRA8P1 tongue firmware start\r\n");
}

#if APP_CAMERA_RUN_INFERENCE_ON_BOOT
static void rtt_print_results(void)
{
    SEGGER_RTT_printf(0, "inference_ret=%d cycles=%u\r\n",
                      g_inference_ret,
                      (unsigned) g_inference_cycles);
    SEGGER_RTT_printf(0,
                      "extract=%d run=%d mask=%u largest=%u bbox=%u,%u-%u,%u\r\n",
                      g_tongue_extract_ret,
                      g_tongue_run_ret,
                      (unsigned) g_tongue_mask_pixels,
                      (unsigned) g_tongue_largest_pixels,
                      (unsigned) g_tongue_bbox_min_x,
                      (unsigned) g_tongue_bbox_min_y,
                      (unsigned) g_tongue_bbox_max_x,
                      (unsigned) g_tongue_bbox_max_y);
    SEGGER_RTT_printf(0,
                      "candidate count=%u score=%d area_pm=%u bbox_pm=%u strong=%u reject=%u\r\n",
                      (unsigned) g_tongue_candidate_count,
                      (int) g_tongue_best_score,
                      (unsigned) g_tongue_best_area_permille,
                      (unsigned) g_tongue_best_bbox_permille,
                      (unsigned) g_tongue_best_strong_ratio,
                      (unsigned) g_tongue_bad_candidate_reason);
    SEGGER_RTT_printf(0,
                      "mouth found=%u score=%d bbox=%u,%u-%u,%u roi=%u,%u-%u,%u\r\n",
                      (unsigned) g_tongue_mouth_found,
                      (int) g_tongue_mouth_score,
                      (unsigned) g_tongue_mouth_min_x,
                      (unsigned) g_tongue_mouth_min_y,
                      (unsigned) g_tongue_mouth_max_x,
                      (unsigned) g_tongue_mouth_max_y,
                      (unsigned) g_tongue_roi_min_x,
                      (unsigned) g_tongue_roi_min_y,
                      (unsigned) g_tongue_roi_max_x,
                      (unsigned) g_tongue_roi_max_y);
    SEGGER_RTT_printf(0,
                      "debug_buf raw_mask=0x%08X mask=0x%08X model_input=0x%08X mask_bytes=%u model_bytes=%u\r\n",
                      (unsigned) g_tongue_debug_raw_mask_addr,
                      (unsigned) g_tongue_mask_addr,
                      (unsigned) g_tongue_model_input_addr,
                      (unsigned) (APP_CAMERA_WIDTH * APP_CAMERA_HEIGHT),
                      (unsigned) model_serving_default_image_0_SIZE);
    SEGGER_RTT_printf(0,
                      "frame0=%02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X\r\n",
                      (unsigned) g_tongue_frame_first_bytes[0],
                      (unsigned) g_tongue_frame_first_bytes[1],
                      (unsigned) g_tongue_frame_first_bytes[2],
                      (unsigned) g_tongue_frame_first_bytes[3],
                      (unsigned) g_tongue_frame_first_bytes[4],
                      (unsigned) g_tongue_frame_first_bytes[5],
                      (unsigned) g_tongue_frame_first_bytes[6],
                      (unsigned) g_tongue_frame_first_bytes[7],
                      (unsigned) g_tongue_frame_first_bytes[8],
                      (unsigned) g_tongue_frame_first_bytes[9],
                      (unsigned) g_tongue_frame_first_bytes[10],
                      (unsigned) g_tongue_frame_first_bytes[11],
                      (unsigned) g_tongue_frame_first_bytes[12],
                      (unsigned) g_tongue_frame_first_bytes[13],
                      (unsigned) g_tongue_frame_first_bytes[14],
                      (unsigned) g_tongue_frame_first_bytes[15]);
    for (int i = 0; i < 5; i++)
    {
        SEGGER_RTT_printf(0,
                          "sample_rgb[%d]=%u,%u,%u\r\n",
                          i,
                          (unsigned) g_tongue_sample_rgb[i][0],
                          (unsigned) g_tongue_sample_rgb[i][1],
                          (unsigned) g_tongue_sample_rgb[i][2]);
    }
    for (int i = 0; i < 5; i++)
    {
        SEGGER_RTT_printf(0,
                          "head[%d] result=%u raw=%u,%u,%u\r\n",
                          i,
                          (unsigned) g_tongue_results[i],
                          (unsigned) g_tongue_raw_outputs[i][0],
                          (unsigned) g_tongue_raw_outputs[i][1],
                          (unsigned) g_tongue_raw_outputs[i][2]);
    }
}
#endif

static void camera_thread_stop_with_result(int result)
{
    g_inference_ret = result;
    g_inference_done = 1;
    SEGGER_RTT_printf(0, "stop result=%d\r\n", result);

    while (1)
    {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

#if TONGUE_USE_SYNTHETIC_RGB_TEST
static void fill_synthetic_rgb_test_frame(void)
{
    for (int y = 0; y < TEST_FRAME_H; y++)
    {
        for (int x = 0; x < TEST_FRAME_W; x++)
        {
            uint8_t *p = &g_test_frame[((y * TEST_FRAME_W) + x) * TEST_FRAME_CHANNELS];
            p[0] = 20U;
            p[1] = 20U;
            p[2] = 20U;
        }
    }

    int const tongue_min_x = TEST_FRAME_W / 4;
    int const tongue_max_x = (TEST_FRAME_W * 3) / 4;
    int const tongue_min_y = TEST_FRAME_H / 4;
    int const tongue_max_y = (TEST_FRAME_H * 3) / 4;

    for (int y = tongue_min_y; y < tongue_max_y; y++)
    {
        for (int x = tongue_min_x; x < tongue_max_x; x++)
        {
            uint8_t *p = &g_test_frame[((y * TEST_FRAME_W) + x) * TEST_FRAME_CHANNELS];
            p[0] = 200U;
            p[1] = 100U;
            p[2] = 100U;
        }
    }
}
#endif

void camera_thread_entry(void *pvParameters)
{
    FSP_PARAMETER_NOT_USED(pvParameters);

    rtt_init();

    fsp_err_t sdram_status = board_sdram_init();
    SEGGER_RTT_printf(0, "sdram=%d\r\n", (int) sdram_status);
    if (FSP_SUCCESS != sdram_status)
    {
        camera_thread_stop_with_result(-30);
    }

#if APP_POWER_DIAG_DISABLE_CAMERA
    g_power_diag_camera_state = POWER_DIAG_CAMERA_DISABLED;
    SEGGER_RTT_WriteString(0, "camera_disabled_by_power_diag\r\n");
    while (1)
    {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
#endif

#if (!APP_CAMERA_PREVIEW_ENABLE) && (!APP_CAMERA_RUN_INFERENCE_ON_BOOT)
    g_power_diag_camera_state = POWER_DIAG_CAMERA_WAITING;
    SEGGER_RTT_WriteString(0, "camera_thread_wait_wangzhen\r\n");
    wangzhen_flow_camera_task();
#else
#if APP_CAMERA_RUN_INFERENCE_ON_BOOT
    g_power_diag_model_state = POWER_DIAG_MODEL_LOADING;
    int model_load_ret = sub_0000_model_load_from_ospi();
    SEGGER_RTT_printf(0,
                      "model_load=%d ospi_ready=%u ospi_crc=0x%08X sdram_crc=0x%08X\r\n",
                      model_load_ret,
                      (unsigned) g_ospi_ready,
                      (unsigned) g_model_ospi_crc32,
                      (unsigned) g_model_sdram_crc32);
    if (0 != model_load_ret)
    {
        g_power_diag_model_state = POWER_DIAG_MODEL_ERROR;
        g_power_diag_last_error = model_load_ret;
        camera_thread_stop_with_result(model_load_ret);
    }
    g_power_diag_model_state = POWER_DIAG_MODEL_READY;

#if TONGUE_OSPI_DIAGNOSTIC_ONLY
    camera_thread_stop_with_result(0);
#endif

    g_power_diag_npu_state = POWER_DIAG_NPU_OPENING;
    fsp_err_t status = RM_ETHOSU_Open(&g_rm_ethosu0_ctrl, &g_rm_ethosu0_cfg);
    SEGGER_RTT_printf(0, "ethosu_open=%d\r\n", (int) status);
    if (FSP_SUCCESS != status)
    {
        g_power_diag_npu_state = POWER_DIAG_NPU_ERROR;
        g_power_diag_last_error = (int32_t) status;
        camera_thread_stop_with_result(-20);
    }
    g_power_diag_npu_state = POWER_DIAG_NPU_READY;

    TimeCounter_Init();
#endif

#if APP_CAMERA_RUN_INFERENCE_ON_BOOT && TONGUE_USE_SYNTHETIC_RGB_TEST
    fill_synthetic_rgb_test_frame();
    g_inference_ret = tongue_inference_once(g_test_frame, TEST_FRAME_W, TEST_FRAME_H,
                                            (uint8_t *) g_tongue_results);
#else
    g_power_diag_camera_state = POWER_DIAG_CAMERA_INIT;
    fsp_err_t camera_init_status = ov5640_init_dvp_800x600_yuv422();
    g_camera_init_ret = (int) camera_init_status;
    SEGGER_RTT_printf(0,
                      "camera_init=%d xclk_open=%d xclk_start=%d i2c_open=%d clk_sel=%d id_ret=%d id=0x%04X i2c_event=%u test_pattern=%u\r\n",
                      g_camera_init_ret,
                      g_ov5640_xclk_open_ret,
                      g_ov5640_xclk_start_ret,
                      g_ov5640_i2c_open_ret,
                      g_ov5640_clock_select_ret,
                      g_ov5640_id_read_ret,
                      (unsigned) g_ov5640_id,
                      (unsigned) g_ov5640_i2c_last_event,
                      (unsigned) g_ov5640_test_pattern_enabled);
    SEGGER_RTT_printf(0,
                      "camera_orientation vflip=%u hmirror=%u\r\n",
                      (unsigned) g_ov5640_vflip_enabled,
                      (unsigned) g_ov5640_hmirror_enabled);
    SEGGER_RTT_printf(0,
                      "camera_af diag=%u ret=%d load=%u load_ret=%d size=%u load_polls=%u trigger=%u trigger_ret=%d fw=0x%02X cmd=0x%02X ack=0x%02X sys=0x%02X clk=0x%02X polls=%u\r\n",
                      (unsigned) g_ov5640_af_diagnostic_enabled,
                      g_ov5640_af_diag_ret,
                      (unsigned) g_ov5640_af_load_enabled,
                      g_ov5640_af_load_ret,
                      (unsigned) g_ov5640_af_firmware_size,
                      (unsigned) g_ov5640_af_load_poll_count,
                      (unsigned) g_ov5640_af_trigger_enabled,
                      g_ov5640_af_trigger_ret,
                      (unsigned) g_ov5640_af_fw_status,
                      (unsigned) g_ov5640_af_cmd,
                      (unsigned) g_ov5640_af_cmd_ack,
                      (unsigned) g_ov5640_af_sys_ctrl0,
                      (unsigned) g_ov5640_af_clk_enable1,
                      (unsigned) g_ov5640_af_poll_count);
    if (FSP_SUCCESS != camera_init_status)
    {
        g_power_diag_camera_state = POWER_DIAG_CAMERA_ERROR;
        g_power_diag_last_error = (int32_t) camera_init_status;
        camera_thread_stop_with_result(-40);
    }

    uint8_t *camera_frame = camera_get_yuv422_buffer();
    vTaskDelay(pdMS_TO_TICKS(APP_CAMERA_STREAM_SETTLE_MS));
    for (uint32_t i = 0U; i < APP_CAMERA_WARMUP_FRAMES; i++)
    {
        g_camera_warmup_index = i;
        fsp_err_t warmup_status = camera_capture_frame(camera_frame, APP_CAMERA_YUV422_BYTES);
        g_camera_warmup_ret = (int) warmup_status;
        if (FSP_SUCCESS != warmup_status)
        {
            SEGGER_RTT_printf(0,
                              "camera_warmup_fail index=%u ret=%d\r\n",
                              (unsigned) g_camera_warmup_index,
                              g_camera_warmup_ret);
            camera_thread_stop_with_result(-41);
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }

    vTaskDelay(pdMS_TO_TICKS(300));
    fsp_err_t manual_af_status = ov5640_trigger_autofocus();
    g_camera_manual_af_ret = (int) manual_af_status;
    SEGGER_RTT_printf(0,
                      "manual_af=%d fw=0x%02X polls=%u\r\n",
                      g_camera_manual_af_ret,
                      (unsigned) g_ov5640_af_fw_status,
                      (unsigned) g_ov5640_af_poll_count);
    vTaskDelay(pdMS_TO_TICKS(200));

#if APP_CAMERA_RUN_INFERENCE_ON_BOOT
    fsp_err_t inference_capture_status = camera_capture_frame(camera_frame, APP_CAMERA_YUV422_BYTES);
    g_camera_capture_ret = (int) inference_capture_status;
    camera_debug_analyze_yuv422(camera_frame, APP_CAMERA_WIDTH, APP_CAMERA_HEIGHT);
    SEGGER_RTT_printf(0, "camera_capture=%d warmup=%d frame=0x%08X bytes=%u y=%u/%u/%u uv=%u/%u ceu_timeout=%u ceu_retry=%u ceu_err=%d\r\n",
                      g_camera_capture_ret,
                      g_camera_warmup_ret,
                      (unsigned) (uintptr_t) camera_frame,
                      (unsigned) APP_CAMERA_YUV422_BYTES,
                      (unsigned) g_camera_y_min,
                      (unsigned) g_camera_y_avg,
                      (unsigned) g_camera_y_max,
                      (unsigned) g_camera_u_avg,
                      (unsigned) g_camera_v_avg,
                      (unsigned) g_ceu_capture_timeout_count,
                      (unsigned) g_ceu_capture_retry_count,
                      g_ceu_capture_last_error);
    if (FSP_SUCCESS != inference_capture_status)
    {
        SEGGER_RTT_printf(0, "camera_capture_fail ret=%d\r\n", g_camera_capture_ret);
        camera_thread_stop_with_result(-41);
    }

    g_inference_ret = tongue_inference_yuv422(camera_frame,
                                              (int) APP_CAMERA_WIDTH,
                                              (int) APP_CAMERA_HEIGHT,
                                              (uint8_t *) g_tongue_results);
    g_inference_cycles = g_tongue_dwt_cycles;
    g_inference_done = 1;
    rtt_print_results();
#endif

    SEGGER_RTT_WriteString(0, "camera_preview_start\r\n");
    g_power_diag_camera_state = POWER_DIAG_CAMERA_LIVE;

    while (1)
    {
        uint16_t * p_back_buffer = display_acquire_back_buffer(portMAX_DELAY);
        if (NULL == p_back_buffer)
        {
            g_camera_preview_drop_count++;
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }

        fsp_err_t capture_status = camera_capture_frame(camera_frame, APP_CAMERA_YUV422_BYTES);
        g_camera_capture_ret = (int) capture_status;
        if (FSP_SUCCESS != capture_status)
        {
            g_camera_preview_drop_count++;
            display_release_back_buffer(p_back_buffer);
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }

        if (0U == (g_camera_preview_frame_count & 0x1FU))
        {
            camera_debug_analyze_yuv422(camera_frame, APP_CAMERA_WIDTH, APP_CAMERA_HEIGHT);
        }

        yuv422_to_rgb565_centered_display(camera_frame, p_back_buffer);
        g_camera_preview_convert_count++;
        framebuffer_cache_sync(p_back_buffer, APP_DISPLAY_RGB565_BYTES);

        fsp_err_t submit_status = display_submit_frame(p_back_buffer);
        g_camera_preview_submit_ret = (int) submit_status;
        if (FSP_SUCCESS != submit_status)
        {
            g_camera_preview_drop_count++;
            display_release_back_buffer(p_back_buffer);
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }

        g_camera_preview_frame_count++;
    }
#endif
#endif
}
