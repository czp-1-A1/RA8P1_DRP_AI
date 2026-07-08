#include "wangzhen_flow.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"
#include "hal_data.h"
#include "ai_application/conversion_results/src/sub_0000_model_data.h"
#include "camera/image_convert.h"
#include "camera/ov5640.h"
#include "common/app_config.h"
#include "common/framebuffer_utils.h"
#include "display/display_app.h"
#include "power_diag.h"
#include "time_counter.h"
#include "SEGGER_RTT/SEGGER_RTT.h"

#define WANGZHEN_CMD_QUEUE_LENGTH       (4U)
#define WANGZHEN_PREVIEW_BUFFER_COUNT   (3U)
#define WANGZHEN_ROI_MIN_X              (200U)
#define WANGZHEN_ROI_MIN_Y              (210U)
#define WANGZHEN_ROI_MAX_X              (600U)
#define WANGZHEN_ROI_MAX_Y              (500U)
#define WANGZHEN_COUNTDOWN_MS           (3000U)
#define WANGZHEN_LIVE_CAPTURE_TIMEOUT_MS (300U)
#define WANGZHEN_PREVIEW_PUBLISH_MS     (100U)
#define WANGZHEN_SCORE_INTERVAL_MS      (300U)
#define WANGZHEN_PREVIEW_LOOP_DELAY_TICKS (1U)
#define WANGZHEN_SAMPLE_STEP            (4U)
#define WANGZHEN_TONGUE_LOWER_Y_PM      (430U)
#define WANGZHEN_MIN_LOWER_AREA_PM      (80U)
#define WANGZHEN_MIN_LOWER_RATIO_PM     (300U)
#define WANGZHEN_MIN_CENTER_Y_PM        (390U)

typedef enum e_wangzhen_cmd
{
    WANGZHEN_CMD_START = 1,
    WANGZHEN_CMD_STOP,
} wangzhen_cmd_t;

typedef struct st_wangzhen_quality
{
    int32_t score;
    uint32_t area_permille;
    uint32_t center_error_permille;
    uint32_t y_avg;
    uint32_t edge_avg;
} wangzhen_quality_t;

typedef struct st_wangzhen_extract_candidate
{
    int32_t extract_ret;
    int32_t best_score;
    uint32_t mask_pixels;
    uint32_t largest_pixels;
    uint32_t bad_candidate_reason;
    uint32_t roi_min_x;
    uint32_t roi_min_y;
    uint32_t roi_max_x;
    uint32_t roi_max_y;
    uint32_t bbox_min_x;
    uint32_t bbox_min_y;
    uint32_t bbox_max_x;
    uint32_t bbox_max_y;
} wangzhen_extract_candidate_t;

extern int tongue_extract_yuv422(const uint8_t * yuv_src, int src_w, int src_h, uint8_t * tongue_out);
extern int tongue_run_prepared_input(uint8_t results[5]);
extern volatile int g_inference_ret;
extern volatile uint32_t g_inference_cycles;
extern volatile int g_inference_done;
extern volatile uint8_t g_tongue_results[5];
extern volatile uint32_t g_tongue_dwt_cycles;
extern volatile uint8_t g_tongue_raw_outputs[5][3];
extern volatile int g_tongue_extract_ret;
extern volatile int g_tongue_run_ret;
extern volatile uint32_t g_tongue_roi_min_x;
extern volatile uint32_t g_tongue_roi_min_y;
extern volatile uint32_t g_tongue_roi_max_x;
extern volatile uint32_t g_tongue_roi_max_y;
extern volatile uint32_t g_tongue_bbox_min_x;
extern volatile uint32_t g_tongue_bbox_min_y;
extern volatile uint32_t g_tongue_bbox_max_x;
extern volatile uint32_t g_tongue_bbox_max_y;
extern volatile uint32_t g_tongue_mask_pixels;
extern volatile uint32_t g_tongue_largest_pixels;
extern volatile int32_t g_tongue_best_score;
extern volatile uint32_t g_tongue_bad_candidate_reason;
extern volatile uint32_t g_tongue_candidate_count;
extern volatile uint32_t g_tongue_best_area_permille;
extern volatile uint32_t g_tongue_best_bbox_permille;
extern volatile uint32_t g_tongue_best_strong_ratio;
extern volatile uint32_t g_tongue_mouth_found;
extern volatile int32_t g_tongue_mouth_score;
extern volatile uintptr_t g_tongue_model_input_addr;
extern volatile int g_camera_init_ret;
extern volatile int g_camera_capture_ret;
extern volatile int g_camera_warmup_ret;
extern volatile int g_camera_manual_af_ret;
extern volatile uint32_t g_camera_warmup_index;
extern volatile uint32_t g_camera_preview_frame_count;
extern volatile uint32_t g_camera_preview_convert_count;
extern volatile uint32_t g_camera_preview_drop_count;

static StaticQueue_t g_wangzhen_cmd_queue_ctrl;
static uint8_t g_wangzhen_cmd_queue_storage[WANGZHEN_CMD_QUEUE_LENGTH * sizeof(wangzhen_cmd_t)];
static QueueHandle_t g_wangzhen_cmd_queue;
static wangzhen_snapshot_t g_wangzhen_snapshot;
static bool g_camera_ready;
static bool g_model_ready;

static uint16_t g_wangzhen_preview_buffers[WANGZHEN_PREVIEW_BUFFER_COUNT]
                                          [WANGZHEN_PREVIEW_WIDTH * WANGZHEN_PREVIEW_HEIGHT]
    BSP_ALIGN_VARIABLE(64) BSP_PLACE_IN_SECTION(BSP_UNINIT_SECTION_PREFIX ".sdram_noinit");
static uint16_t g_wangzhen_crop_buffer[WANGZHEN_CROP_WIDTH * WANGZHEN_CROP_HEIGHT]
    BSP_ALIGN_VARIABLE(64) BSP_PLACE_IN_SECTION(BSP_UNINIT_SECTION_PREFIX ".sdram_noinit");

volatile int32_t g_wangzhen_diag_state = WANGZHEN_STATE_IDLE;
volatile int32_t g_wangzhen_diag_quality_score = -1;
volatile int32_t g_wangzhen_diag_best_quality_score = -1;
volatile uint32_t g_wangzhen_diag_stable_count = 0U;
volatile uint32_t g_wangzhen_diag_countdown_ms = 0U;
volatile uint32_t g_wangzhen_diag_preview_seq = 0U;
volatile uint32_t g_wangzhen_diag_capture_progress = 0U;
volatile int32_t g_wangzhen_diag_selected_frame = -1;
volatile int32_t g_wangzhen_diag_last_error = 0;
volatile int32_t g_wangzhen_diag_af_ret = -1;
volatile uint32_t g_wangzhen_diag_af_status = 0U;
volatile uint32_t g_wangzhen_diag_focus_count = 0U;
volatile uint32_t g_wangzhen_diag_loop_ms = 0U;
volatile uint32_t g_wangzhen_diag_loop_max_ms = 0U;
volatile uint32_t g_wangzhen_diag_capture_ms = 0U;
volatile uint32_t g_wangzhen_diag_capture_max_ms = 0U;
volatile uint32_t g_wangzhen_diag_score_ms = 0U;
volatile uint32_t g_wangzhen_diag_score_max_ms = 0U;
volatile uint32_t g_wangzhen_diag_convert_ms = 0U;
volatile uint32_t g_wangzhen_diag_convert_max_ms = 0U;
volatile uint32_t g_wangzhen_diag_publish_interval_ms = 0U;
volatile uint32_t g_wangzhen_diag_publish_interval_max_ms = 0U;
volatile uint32_t g_wangzhen_diag_countdown_loop_count = 0U;
volatile uint32_t g_wangzhen_diag_countdown_enter_count = 0U;
volatile uint32_t g_wangzhen_diag_snapshot_publish_interval_ms = 0U;
volatile uint32_t g_wangzhen_diag_snapshot_publish_interval_max_ms = 0U;
volatile uint32_t g_wangzhen_diag_cache_copy_ms = 0U;
volatile uint32_t g_wangzhen_diag_cache_copy_max_ms = 0U;
volatile uint32_t g_wangzhen_diag_cache_interval_ms = 0U;
volatile uint32_t g_wangzhen_diag_cache_interval_max_ms = 0U;
volatile uint32_t g_wangzhen_diag_cache_count = 0U;
volatile uint32_t g_wangzhen_diag_post_countdown_ms = 0U;
volatile uint32_t g_wangzhen_diag_post_countdown_max_ms = 0U;
volatile uint32_t g_wangzhen_diag_live_capture_timeout_count = 0U;

/* ── Extraction / inference error counters (persist across sessions) ── */
static volatile uint32_t g_wz_diag_total_sessions;
static volatile uint32_t g_wz_diag_ok_count;
static volatile uint32_t g_wz_diag_fail_extract_no_tongue;   /* -103 */
static volatile uint32_t g_wz_diag_fail_extract_bad_cand;    /* -104 */
static volatile uint32_t g_wz_diag_fail_extract_stack;       /* -102 */
static volatile uint32_t g_wz_diag_fail_extract_args;        /* -101 */
static volatile uint32_t g_wz_diag_fail_reason[7];           /* [1..6] for bad_candidate_reason */
static volatile uint32_t g_wz_diag_fail_npu;                 /* -201 */
static volatile uint32_t g_wz_diag_fail_other;               /* anything else */

static void wangzhen_diag_bump_total(void)
{
    g_wz_diag_total_sessions++;
}

static void wangzhen_diag_record_ok(void)
{
    g_wz_diag_ok_count++;
}

static void wangzhen_diag_record_failure(int32_t extract_ret, uint32_t bad_reason)
{
    if (-103 == extract_ret)
    {
        g_wz_diag_fail_extract_no_tongue++;
    }
    else if (-104 == extract_ret)
    {
        g_wz_diag_fail_extract_bad_cand++;
    }
    else if (-102 == extract_ret)
    {
        g_wz_diag_fail_extract_stack++;
    }
    else if (-101 == extract_ret)
    {
        g_wz_diag_fail_extract_args++;
    }
    else if (-201 == extract_ret)
    {
        g_wz_diag_fail_npu++;
    }
    else
    {
        g_wz_diag_fail_other++;
    }

    if ((bad_reason >= 1U) && (bad_reason <= 6U))
    {
        g_wz_diag_fail_reason[bad_reason]++;
    }
}

static void wangzhen_diag_print_failure(int32_t extract_ret,
                                        uint32_t bad_reason,
                                        int32_t best_candidate_score,
                                        uint32_t mask_pixels,
                                        uint32_t candidate_count,
                                        uint32_t mouth_found,
                                        int32_t quality_score,
                                        uint32_t area_pm,
                                        uint32_t bbox_pm,
                                        uint32_t strong_ratio)
{
    char const * ret_name;
    if (-103 == extract_ret)
    {
        ret_name = "NO_TONGUE";
    }
    else if (-104 == extract_ret)
    {
        ret_name = "BAD_CAND";
    }
    else if (-102 == extract_ret)
    {
        ret_name = "STACK";
    }
    else if (-101 == extract_ret)
    {
        ret_name = "ARGS";
    }
    else if (-201 == extract_ret)
    {
        ret_name = "NPU";
    }
    else
    {
        ret_name = "OTHER";
    }

    SEGGER_RTT_printf(0,
        "[WZ FAIL] ret=%d(%s) reason=%u q=%d mask=%u cand=%u score=%d "
        "area=%u bbox=%u strong=%u m_found=%u\r\n",
        (int) extract_ret, ret_name,
        (unsigned) bad_reason,
        (int) quality_score,
        (unsigned) mask_pixels,
        (unsigned) candidate_count,
        (int) best_candidate_score,
        (unsigned) area_pm,
        (unsigned) bbox_pm,
        (unsigned) strong_ratio,
        (unsigned) mouth_found);
}

static void wangzhen_diag_print_stats(void)
{
    uint32_t total = g_wz_diag_total_sessions;
    uint32_t ok = g_wz_diag_ok_count;
    uint32_t fail = total - ok;

    SEGGER_RTT_printf(0,
        "[WZ STATS] total=%u ok=%u fail=%u "
        "(-103:%u -104:%u -102:%u -101:%u -201:%u other:%u) "
        "reasons={1:%u 2:%u 3:%u 4:%u 5:%u 6:%u}\r\n",
        (unsigned) total,
        (unsigned) ok,
        (unsigned) fail,
        (unsigned) g_wz_diag_fail_extract_no_tongue,
        (unsigned) g_wz_diag_fail_extract_bad_cand,
        (unsigned) g_wz_diag_fail_extract_stack,
        (unsigned) g_wz_diag_fail_extract_args,
        (unsigned) g_wz_diag_fail_npu,
        (unsigned) g_wz_diag_fail_other,
        (unsigned) g_wz_diag_fail_reason[1],
        (unsigned) g_wz_diag_fail_reason[2],
        (unsigned) g_wz_diag_fail_reason[3],
        (unsigned) g_wz_diag_fail_reason[4],
        (unsigned) g_wz_diag_fail_reason[5],
        (unsigned) g_wz_diag_fail_reason[6]);
}

static void wangzhen_diag_print_success(int32_t best_score,
                                        uint32_t mask_pixels,
                                        uint32_t candidate_count,
                                        int32_t quality_score)
{
    SEGGER_RTT_printf(0,
        "[WZ OK] q=%d mask=%u cand=%u best_score=%d\r\n",
        (int) quality_score,
        (unsigned) mask_pixels,
        (unsigned) candidate_count,
        (int) best_score);
}

static QueueHandle_t wangzhen_queue_get(void);
static void wangzhen_snapshot_reset(void);
static void wangzhen_set_state(wangzhen_state_t state);
static void wangzhen_set_error(int32_t error_code);
static bool wangzhen_stop_requested(void);
static fsp_err_t wangzhen_ensure_camera_ready(void);
static int32_t wangzhen_ensure_model_ready(void);
static uint16_t yuv_sample_rgb565(uint8_t const * p_frame, uint32_t x, uint32_t y);
static void rgb565_to_rgb(uint16_t rgb565, uint32_t * p_r, uint32_t * p_g, uint32_t * p_b);
static wangzhen_quality_t wangzhen_score_frame(uint8_t const * p_frame);
static void wangzhen_publish_preview(uint16_t const * p_preview, wangzhen_quality_t quality);
static void wangzhen_capture_extract_candidate(wangzhen_extract_candidate_t * p_candidate, int32_t extract_ret);
static void wangzhen_publish_result(int32_t selected_frame,
                                    int32_t quality_score,
                                    int32_t inference_ret,
                                    wangzhen_extract_candidate_t const * p_candidate,
                                    bool crop_valid);
static void wangzhen_run_session(void);

int wangzhen_start(void)
{
#if APP_POWER_DIAG_DISABLE_CAMERA
    g_power_diag_camera_state = POWER_DIAG_CAMERA_DISABLED;
    return -2;
#else
    QueueHandle_t queue = wangzhen_queue_get();
    wangzhen_cmd_t cmd = WANGZHEN_CMD_START;

    (void) xQueueReset(queue);
    return (pdPASS == xQueueSend(queue, &cmd, 0)) ? 0 : -1;
#endif
}

int wangzhen_stop(void)
{
    QueueHandle_t queue = wangzhen_queue_get();
    wangzhen_cmd_t cmd = WANGZHEN_CMD_STOP;

    if (pdPASS != xQueueSendToFront(queue, &cmd, 0))
    {
        (void) xQueueReset(queue);
        return (pdPASS == xQueueSendToFront(queue, &cmd, 0)) ? 0 : -1;
    }

    return 0;
}

void wangzhen_get_snapshot(wangzhen_snapshot_t * p_snapshot)
{
    if (NULL == p_snapshot)
    {
        return;
    }

    taskENTER_CRITICAL();
    *p_snapshot = g_wangzhen_snapshot;
    taskEXIT_CRITICAL();
}

void wangzhen_flow_camera_task(void)
{
    wangzhen_cmd_t cmd;
    QueueHandle_t queue = wangzhen_queue_get();

    wangzhen_snapshot_reset();

    while (1)
    {
        if (pdTRUE != xQueueReceive(queue, &cmd, portMAX_DELAY))
        {
            continue;
        }

        if (WANGZHEN_CMD_START == cmd)
        {
            wangzhen_run_session();
        }
    }
}

static QueueHandle_t wangzhen_queue_get(void)
{
    if (NULL == g_wangzhen_cmd_queue)
    {
        taskENTER_CRITICAL();
        if (NULL == g_wangzhen_cmd_queue)
        {
            g_wangzhen_cmd_queue = xQueueCreateStatic(WANGZHEN_CMD_QUEUE_LENGTH,
                                                      sizeof(wangzhen_cmd_t),
                                                      g_wangzhen_cmd_queue_storage,
                                                      &g_wangzhen_cmd_queue_ctrl);
        }
        taskEXIT_CRITICAL();
    }

    return g_wangzhen_cmd_queue;
}

static void wangzhen_snapshot_reset(void)
{
    taskENTER_CRITICAL();
    memset(&g_wangzhen_snapshot, 0, sizeof(g_wangzhen_snapshot));
    g_wangzhen_snapshot.state = WANGZHEN_STATE_IDLE;
    g_wangzhen_snapshot.quality_score = -1;
    g_wangzhen_snapshot.best_quality_score = -1;
    g_wangzhen_snapshot.last_error = 0;
    g_wangzhen_snapshot.capture_ret = -1;
    g_wangzhen_snapshot.inference_ret = -1;
    g_wangzhen_snapshot.extract_ret = -1;
    g_wangzhen_snapshot.run_ret = -1;
    g_wangzhen_snapshot.selected_frame = -1;
    g_wangzhen_snapshot.af_ret = -1;
    g_wangzhen_snapshot.af_status = 0U;
    g_wangzhen_snapshot.focus_count = 0U;
    for (uint32_t i = 0U; i < 5U; i++)
    {
        g_wangzhen_snapshot.results[i] = 0xFFU;
    }
    g_wangzhen_snapshot.sequence++;
    taskEXIT_CRITICAL();

    g_wangzhen_diag_state = WANGZHEN_STATE_IDLE;
    g_wangzhen_diag_quality_score = -1;
    g_wangzhen_diag_best_quality_score = -1;
    g_wangzhen_diag_stable_count = 0U;
    g_wangzhen_diag_countdown_ms = 0U;
    g_wangzhen_diag_capture_progress = 0U;
    g_wangzhen_diag_selected_frame = -1;
    g_wangzhen_diag_last_error = 0;
    g_wangzhen_diag_af_ret = -1;
    g_wangzhen_diag_af_status = 0U;
    g_wangzhen_diag_focus_count = 0U;
    g_wangzhen_diag_loop_ms = 0U;
    g_wangzhen_diag_loop_max_ms = 0U;
    g_wangzhen_diag_capture_ms = 0U;
    g_wangzhen_diag_capture_max_ms = 0U;
    g_wangzhen_diag_score_ms = 0U;
    g_wangzhen_diag_score_max_ms = 0U;
    g_wangzhen_diag_convert_ms = 0U;
    g_wangzhen_diag_convert_max_ms = 0U;
    g_wangzhen_diag_publish_interval_ms = 0U;
    g_wangzhen_diag_publish_interval_max_ms = 0U;
    g_wangzhen_diag_countdown_loop_count = 0U;
    g_wangzhen_diag_countdown_enter_count = 0U;
    g_wangzhen_diag_snapshot_publish_interval_ms = 0U;
    g_wangzhen_diag_snapshot_publish_interval_max_ms = 0U;
    g_wangzhen_diag_cache_copy_ms = 0U;
    g_wangzhen_diag_cache_copy_max_ms = 0U;
    g_wangzhen_diag_cache_interval_ms = 0U;
    g_wangzhen_diag_cache_interval_max_ms = 0U;
    g_wangzhen_diag_cache_count = 0U;
    g_wangzhen_diag_post_countdown_ms = 0U;
    g_wangzhen_diag_post_countdown_max_ms = 0U;
    g_wangzhen_diag_live_capture_timeout_count = 0U;
}

static void wangzhen_set_state(wangzhen_state_t state)
{
    taskENTER_CRITICAL();
    if (g_wangzhen_snapshot.state != state)
    {
        g_wangzhen_snapshot.state = state;
        g_wangzhen_snapshot.sequence++;
    }
    taskEXIT_CRITICAL();

    g_wangzhen_diag_state = (int32_t) state;
}

static void wangzhen_set_error(int32_t error_code)
{
    taskENTER_CRITICAL();
    g_wangzhen_snapshot.state = WANGZHEN_STATE_ERROR;
    g_wangzhen_snapshot.last_error = error_code;
    g_wangzhen_snapshot.sequence++;
    taskEXIT_CRITICAL();

    g_wangzhen_diag_state = WANGZHEN_STATE_ERROR;
    g_wangzhen_diag_last_error = error_code;
}

static bool wangzhen_stop_requested(void)
{
    wangzhen_cmd_t cmd;
    QueueHandle_t queue = wangzhen_queue_get();

    while (pdTRUE == xQueueReceive(queue, &cmd, 0))
    {
        if (WANGZHEN_CMD_STOP == cmd)
        {
            wangzhen_set_state(WANGZHEN_STATE_IDLE);
            return true;
        }
    }

    return false;
}

static fsp_err_t wangzhen_ensure_camera_ready(void)
{
    if (g_camera_ready)
    {
        return FSP_SUCCESS;
    }

    fsp_err_t camera_init_status = ov5640_init_dvp_800x600_yuv422();
    g_camera_init_ret = (int) camera_init_status;
    if (FSP_SUCCESS != camera_init_status)
    {
        g_power_diag_camera_state = POWER_DIAG_CAMERA_ERROR;
        g_power_diag_last_error = (int32_t) camera_init_status;
        return camera_init_status;
    }

    uint8_t * p_camera_frame = camera_get_yuv422_buffer();
    vTaskDelay(pdMS_TO_TICKS(300));
    for (uint32_t i = 0U; i < 5U; i++)
    {
        g_camera_warmup_index = i;
        fsp_err_t warmup_status = camera_capture_frame(p_camera_frame, APP_CAMERA_YUV422_BYTES);
        g_camera_warmup_ret = (int) warmup_status;
        if (FSP_SUCCESS != warmup_status)
        {
            g_power_diag_camera_state = POWER_DIAG_CAMERA_ERROR;
            g_power_diag_last_error = (int32_t) warmup_status;
            return warmup_status;
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }

    g_camera_manual_af_ret = -1;

    g_camera_ready = true;
    return FSP_SUCCESS;
}

static int32_t wangzhen_ensure_model_ready(void)
{
    if (g_model_ready)
    {
        return 0;
    }

    g_power_diag_model_state = POWER_DIAG_MODEL_LOADING;
    int32_t model_load_ret = sub_0000_model_load_from_ospi();
    if (0 != model_load_ret)
    {
        g_power_diag_model_state = POWER_DIAG_MODEL_ERROR;
        g_power_diag_last_error = model_load_ret;
        return model_load_ret;
    }
    g_power_diag_model_state = POWER_DIAG_MODEL_READY;

    g_power_diag_npu_state = POWER_DIAG_NPU_OPENING;
    fsp_err_t status = RM_ETHOSU_Open(&g_rm_ethosu0_ctrl, &g_rm_ethosu0_cfg);
    if ((FSP_SUCCESS != status) && (FSP_ERR_ALREADY_OPEN != status))
    {
        g_power_diag_npu_state = POWER_DIAG_NPU_ERROR;
        g_power_diag_last_error = (int32_t) status;
        return -20;
    }
    g_power_diag_npu_state = POWER_DIAG_NPU_READY;

    TimeCounter_Init();
    g_model_ready = true;
    return 0;
}

static uint16_t yuv_sample_rgb565(uint8_t const * p_frame, uint32_t x, uint32_t y)
{
    uint32_t const pair_x = x & ~1UL;
    uint8_t const * p_src = &p_frame[((y * APP_CAMERA_WIDTH) + pair_x) * 2U];
    uint8_t const cr = p_src[0];
    uint8_t const y0 = p_src[1];
    uint8_t const cb = p_src[2];
    uint8_t const y1 = p_src[3];
    uint8_t const sample_y = (0U == (x & 1U)) ? y0 : y1;

    int32_t c = (int32_t) sample_y - 16;
    int32_t d = (int32_t) cb - 128;
    int32_t e = (int32_t) cr - 128;

    if (c < 0)
    {
        c = 0;
    }

    int32_t r32 = (298 * c + 409 * e + 128) >> 8;
    int32_t g32 = (298 * c - 100 * d - 208 * e + 128) >> 8;
    int32_t b32 = (298 * c + 516 * d + 128) >> 8;
    uint32_t r = (uint32_t) ((r32 < 0) ? 0 : ((r32 > 255) ? 255 : r32));
    uint32_t g = (uint32_t) ((g32 < 0) ? 0 : ((g32 > 255) ? 255 : g32));
    uint32_t b = (uint32_t) ((b32 < 0) ? 0 : ((b32 > 255) ? 255 : b32));

    return (uint16_t) (((r & 0xF8U) << 8) | ((g & 0xFCU) << 3) | (b >> 3));
}

static void rgb565_to_rgb(uint16_t rgb565, uint32_t * p_r, uint32_t * p_g, uint32_t * p_b)
{
    *p_r = ((uint32_t) ((rgb565 >> 11) & 0x1FU) * 255U) / 31U;
    *p_g = ((uint32_t) ((rgb565 >> 5) & 0x3FU) * 255U) / 63U;
    *p_b = ((uint32_t) (rgb565 & 0x1FU) * 255U) / 31U;
}

static wangzhen_quality_t wangzhen_score_frame(uint8_t const * p_frame)
{
    wangzhen_quality_t quality = {-1, 0U, 1000U, 0U, 0U};
    uint32_t samples = 0U;
    uint32_t candidate_count = 0U;
    uint32_t lower_candidate_count = 0U;
    uint64_t candidate_x_sum = 0U;
    uint64_t candidate_y_sum = 0U;
    uint64_t y_sum = 0U;
    uint64_t edge_sum = 0U;
    uint32_t const roi_h = WANGZHEN_ROI_MAX_Y - WANGZHEN_ROI_MIN_Y;
    uint32_t const lower_y =
        WANGZHEN_ROI_MIN_Y + ((roi_h * WANGZHEN_TONGUE_LOWER_Y_PM) / 1000U);

    if (NULL == p_frame)
    {
        return quality;
    }

    for (uint32_t y = WANGZHEN_ROI_MIN_Y; y < WANGZHEN_ROI_MAX_Y; y += WANGZHEN_SAMPLE_STEP)
    {
        for (uint32_t x = WANGZHEN_ROI_MIN_X; x < WANGZHEN_ROI_MAX_X; x += WANGZHEN_SAMPLE_STEP)
        {
            uint32_t r;
            uint32_t g;
            uint32_t b;
            uint16_t const rgb565 = yuv_sample_rgb565(p_frame, x, y);
            rgb565_to_rgb(rgb565, &r, &g, &b);

            uint32_t const luma = ((r * 30U) + (g * 59U) + (b * 11U)) / 100U;
            bool const tongue_like = (r > 95U) && (r > (g + 18U)) && (r > (b + 8U)) &&
                                     (g > 35U) && (b > 30U) && (luma > 45U) && (luma < 225U);

            if (tongue_like)
            {
                candidate_count++;
                candidate_x_sum += x;
                candidate_y_sum += y;
                if (y >= lower_y)
                {
                    lower_candidate_count++;
                }
            }

            if ((y + WANGZHEN_SAMPLE_STEP) < WANGZHEN_ROI_MAX_Y)
            {
                uint32_t r2;
                uint32_t g2;
                uint32_t b2;
                uint16_t const rgb565_below = yuv_sample_rgb565(p_frame, x, y + WANGZHEN_SAMPLE_STEP);
                rgb565_to_rgb(rgb565_below, &r2, &g2, &b2);
                uint32_t const luma2 = ((r2 * 30U) + (g2 * 59U) + (b2 * 11U)) / 100U;
                edge_sum += (luma > luma2) ? (luma - luma2) : (luma2 - luma);
            }

            y_sum += luma;
            samples++;
        }
    }

    if (0U == samples)
    {
        return quality;
    }

    uint32_t const area_permille = (candidate_count * 1000U) / samples;
    uint32_t const lower_area_permille = (lower_candidate_count * 1000U) / samples;
    uint32_t const lower_ratio_permille =
        (candidate_count > 0U) ? ((lower_candidate_count * 1000U) / candidate_count) : 0U;
    uint32_t center_error_permille = 1000U;
    uint32_t center_y_permille = 0U;
    if (candidate_count > 0U)
    {
        uint32_t const center_x = (uint32_t) (candidate_x_sum / candidate_count);
        uint32_t const center_y = (uint32_t) (candidate_y_sum / candidate_count);
        uint32_t const target_x = (WANGZHEN_ROI_MIN_X + WANGZHEN_ROI_MAX_X) / 2U;
        uint32_t const target_y = (WANGZHEN_ROI_MIN_Y + WANGZHEN_ROI_MAX_Y) / 2U;
        uint32_t const dx = (center_x > target_x) ? (center_x - target_x) : (target_x - center_x);
        uint32_t const dy = (center_y > target_y) ? (center_y - target_y) : (target_y - center_y);
        center_error_permille = (((dx * 1000U) / (WANGZHEN_ROI_MAX_X - WANGZHEN_ROI_MIN_X)) +
                                 ((dy * 1000U) / (WANGZHEN_ROI_MAX_Y - WANGZHEN_ROI_MIN_Y))) /
                                2U;
        center_y_permille = ((center_y - WANGZHEN_ROI_MIN_Y) * 1000U) / roi_h;
    }

    uint32_t const y_avg = (uint32_t) (y_sum / samples);
    uint32_t const edge_avg = (uint32_t) (edge_sum / samples);
    int32_t score = (int32_t) area_permille;
    score += (int32_t) lower_area_permille;
    score += (int32_t) ((center_error_permille > 450U) ? 0U : (450U - center_error_permille));
    score += (int32_t) ((y_avg >= 60U && y_avg <= 205U) ? 170U : 0U);
    score += (int32_t) ((edge_avg > 40U) ? 120U : (edge_avg * 3U));
    if (area_permille < 90U)
    {
        score -= 250;
    }
    if (center_error_permille > 300U)
    {
        score -= 150;
    }
    if (lower_area_permille < WANGZHEN_MIN_LOWER_AREA_PM)
    {
        score -= 260;
    }
    if (lower_ratio_permille < WANGZHEN_MIN_LOWER_RATIO_PM)
    {
        score -= 180;
    }
    if (center_y_permille < WANGZHEN_MIN_CENTER_Y_PM)
    {
        score -= 220;
    }

    quality.score = score;
    quality.area_permille = area_permille;
    quality.center_error_permille = center_error_permille;
    quality.y_avg = y_avg;
    quality.edge_avg = edge_avg;
    return quality;
}

static void wangzhen_publish_preview(uint16_t const * p_preview, wangzhen_quality_t quality)
{
    taskENTER_CRITICAL();
    g_wangzhen_snapshot.p_preview_rgb565 = p_preview;
    g_wangzhen_snapshot.quality_score = quality.score;
    g_wangzhen_snapshot.preview_sequence++;
    g_wangzhen_snapshot.sequence++;
    taskEXIT_CRITICAL();

    g_wangzhen_diag_quality_score = quality.score;
    g_wangzhen_diag_preview_seq++;
}

static void wangzhen_capture_extract_candidate(wangzhen_extract_candidate_t * p_candidate, int32_t extract_ret)
{
    if (NULL == p_candidate)
    {
        return;
    }

    p_candidate->extract_ret = extract_ret;
    p_candidate->best_score = g_tongue_best_score;
    p_candidate->mask_pixels = g_tongue_mask_pixels;
    p_candidate->largest_pixels = g_tongue_largest_pixels;
    p_candidate->bad_candidate_reason = g_tongue_bad_candidate_reason;
    p_candidate->roi_min_x = g_tongue_roi_min_x;
    p_candidate->roi_min_y = g_tongue_roi_min_y;
    p_candidate->roi_max_x = g_tongue_roi_max_x;
    p_candidate->roi_max_y = g_tongue_roi_max_y;
    p_candidate->bbox_min_x = g_tongue_bbox_min_x;
    p_candidate->bbox_min_y = g_tongue_bbox_min_y;
    p_candidate->bbox_max_x = g_tongue_bbox_max_x;
    p_candidate->bbox_max_y = g_tongue_bbox_max_y;
}

static void wangzhen_publish_result(int32_t selected_frame,
                                    int32_t quality_score,
                                    int32_t inference_ret,
                                    wangzhen_extract_candidate_t const * p_candidate,
                                    bool crop_valid)
{
    uint16_t const * p_crop = NULL;

    if (crop_valid)
    {
        rgb888_to_rgb565((uint8_t const *) (uintptr_t) g_tongue_model_input_addr,
                         g_wangzhen_crop_buffer,
                         WANGZHEN_CROP_WIDTH * WANGZHEN_CROP_HEIGHT);
        framebuffer_cache_sync(g_wangzhen_crop_buffer, sizeof(g_wangzhen_crop_buffer));
        p_crop = g_wangzhen_crop_buffer;
    }

    taskENTER_CRITICAL();
    g_wangzhen_snapshot.state = (0 == inference_ret) ? WANGZHEN_STATE_RESULT : WANGZHEN_STATE_ERROR;
    g_wangzhen_snapshot.p_crop_rgb565 = p_crop;
    g_wangzhen_snapshot.best_quality_score = quality_score;
    g_wangzhen_snapshot.selected_frame = selected_frame;
    g_wangzhen_snapshot.inference_ret = inference_ret;
    g_wangzhen_snapshot.extract_ret = (NULL != p_candidate) ? p_candidate->extract_ret : g_tongue_extract_ret;
    g_wangzhen_snapshot.run_ret = crop_valid ? g_tongue_run_ret : -1;
    g_wangzhen_snapshot.tongue_roi_min_x = (NULL != p_candidate) ? p_candidate->roi_min_x : g_tongue_roi_min_x;
    g_wangzhen_snapshot.tongue_roi_min_y = (NULL != p_candidate) ? p_candidate->roi_min_y : g_tongue_roi_min_y;
    g_wangzhen_snapshot.tongue_roi_max_x = (NULL != p_candidate) ? p_candidate->roi_max_x : g_tongue_roi_max_x;
    g_wangzhen_snapshot.tongue_roi_max_y = (NULL != p_candidate) ? p_candidate->roi_max_y : g_tongue_roi_max_y;
    g_wangzhen_snapshot.tongue_bbox_min_x = (NULL != p_candidate) ? p_candidate->bbox_min_x : g_tongue_bbox_min_x;
    g_wangzhen_snapshot.tongue_bbox_min_y = (NULL != p_candidate) ? p_candidate->bbox_min_y : g_tongue_bbox_min_y;
    g_wangzhen_snapshot.tongue_bbox_max_x = (NULL != p_candidate) ? p_candidate->bbox_max_x : g_tongue_bbox_max_x;
    g_wangzhen_snapshot.tongue_bbox_max_y = (NULL != p_candidate) ? p_candidate->bbox_max_y : g_tongue_bbox_max_y;
    g_wangzhen_snapshot.tongue_mask_pixels = (NULL != p_candidate) ? p_candidate->mask_pixels : g_tongue_mask_pixels;
    g_wangzhen_snapshot.tongue_largest_pixels = (NULL != p_candidate) ? p_candidate->largest_pixels : g_tongue_largest_pixels;
    g_wangzhen_snapshot.tongue_best_score = (NULL != p_candidate) ? p_candidate->best_score : g_tongue_best_score;
    g_wangzhen_snapshot.tongue_bad_candidate_reason =
        (NULL != p_candidate) ? p_candidate->bad_candidate_reason : g_tongue_bad_candidate_reason;
    g_wangzhen_snapshot.last_error = (0 == inference_ret) ? 0 : inference_ret;
    for (uint32_t i = 0U; i < 5U; i++)
    {
        g_wangzhen_snapshot.results[i] = g_tongue_results[i];
        for (uint32_t j = 0U; j < 3U; j++)
        {
            g_wangzhen_snapshot.raw_outputs[i][j] = g_tongue_raw_outputs[i][j];
        }
    }
    g_wangzhen_snapshot.sequence++;
    taskEXIT_CRITICAL();

    g_wangzhen_diag_state = (0 == inference_ret) ? WANGZHEN_STATE_RESULT : WANGZHEN_STATE_ERROR;
    g_wangzhen_diag_best_quality_score = quality_score;
    g_wangzhen_diag_selected_frame = selected_frame;
    g_wangzhen_diag_last_error = (0 == inference_ret) ? 0 : inference_ret;
}

static void wangzhen_run_session(void)
{
    uint32_t preview_index = 0U;
    uint32_t stable_count = 0U;
    TickType_t countdown_start_tick = 0U;
    TickType_t last_preview_publish_tick = 0U;
    TickType_t last_snapshot_publish_tick = 0U;
    TickType_t last_score_tick = 0U;
    TickType_t countdown_done_tick = 0U;
    wangzhen_quality_t last_quality = {-1, 0U, 1000U, 0U, 0U};
    bool countdown_active = false;
    bool stopped = false;

    wangzhen_snapshot_reset();
    wangzhen_diag_bump_total();
    wangzhen_set_state(WANGZHEN_STATE_INIT_CAMERA);
    g_power_diag_camera_state = POWER_DIAG_CAMERA_INIT;

    fsp_err_t camera_status = wangzhen_ensure_camera_ready();
    if (FSP_SUCCESS != camera_status)
    {
        wangzhen_set_error(-40);
        return;
    }

    uint8_t * p_camera_frame = camera_get_yuv422_buffer();
    wangzhen_set_state(WANGZHEN_STATE_LIVE_PREVIEW);
    g_power_diag_camera_state = POWER_DIAG_CAMERA_LIVE;

    while (1)
    {
        TickType_t const loop_start_tick = xTaskGetTickCount();
        if (wangzhen_stop_requested())
        {
            stopped = true;
            break;
        }

        TickType_t const capture_start_tick = loop_start_tick;
        fsp_err_t capture_status = camera_capture_frame_timeout(p_camera_frame,
                                                                APP_CAMERA_YUV422_BYTES,
                                                                WANGZHEN_LIVE_CAPTURE_TIMEOUT_MS,
                                                                1U);
        TickType_t const capture_end_tick = xTaskGetTickCount();
        uint32_t const capture_ms = (uint32_t) ((capture_end_tick - capture_start_tick) * portTICK_PERIOD_MS);
        g_wangzhen_diag_capture_ms = capture_ms;
        if (capture_ms > g_wangzhen_diag_capture_max_ms)
        {
            g_wangzhen_diag_capture_max_ms = capture_ms;
        }
        g_camera_capture_ret = (int) capture_status;
        if (FSP_SUCCESS != capture_status)
        {
            if (FSP_ERR_TIMEOUT == capture_status)
            {
                g_wangzhen_diag_live_capture_timeout_count++;
            }
            g_camera_preview_drop_count++;
            TickType_t const loop_end_tick = xTaskGetTickCount();
            uint32_t const loop_ms = (uint32_t) ((loop_end_tick - loop_start_tick) * portTICK_PERIOD_MS);
            g_wangzhen_diag_loop_ms = loop_ms;
            if (loop_ms > g_wangzhen_diag_loop_max_ms)
            {
                g_wangzhen_diag_loop_max_ms = loop_ms;
            }
            vTaskDelay(WANGZHEN_PREVIEW_LOOP_DELAY_TICKS);
            continue;
        }

        TickType_t const now = xTaskGetTickCount();
        wangzhen_quality_t quality = last_quality;
        bool quality_updated = false;
        if (!countdown_active)
        {
            bool const score_due = (0U == last_score_tick) ||
                                   (((uint32_t) ((now - last_score_tick) * portTICK_PERIOD_MS)) >=
                                    WANGZHEN_SCORE_INTERVAL_MS);
            if (score_due)
            {
                TickType_t const score_start_tick = xTaskGetTickCount();
                quality = wangzhen_score_frame(p_camera_frame);
                TickType_t const score_end_tick = xTaskGetTickCount();
                uint32_t const score_ms = (uint32_t) ((score_end_tick - score_start_tick) * portTICK_PERIOD_MS);
                g_wangzhen_diag_score_ms = score_ms;
                if (score_ms > g_wangzhen_diag_score_max_ms)
                {
                    g_wangzhen_diag_score_max_ms = score_ms;
                }
                last_score_tick = score_end_tick;
                last_quality = quality;
                quality_updated = true;
            }
        }
        g_camera_preview_frame_count++;

        bool const publish_preview = (0U == last_preview_publish_tick) ||
                                     (((uint32_t) ((now - last_preview_publish_tick) * portTICK_PERIOD_MS)) >=
                                      WANGZHEN_PREVIEW_PUBLISH_MS);
        if (publish_preview)
        {
            if (0U != last_preview_publish_tick)
            {
                uint32_t const publish_interval_ms =
                    (uint32_t) ((now - last_preview_publish_tick) * portTICK_PERIOD_MS);
                g_wangzhen_diag_publish_interval_ms = publish_interval_ms;
                if (publish_interval_ms > g_wangzhen_diag_publish_interval_max_ms)
                {
                    g_wangzhen_diag_publish_interval_max_ms = publish_interval_ms;
                }
            }

            TickType_t const convert_start_tick = xTaskGetTickCount();
            uint16_t * p_preview = NULL;
            uint16_t * p_layer_preview = display_preview_layer_acquire();
            bool layer_preview_submitted = false;
            if (NULL != p_layer_preview)
            {
                yuv422_to_rgb565_scaled_stride(p_camera_frame,
                                               APP_CAMERA_WIDTH,
                                               APP_CAMERA_HEIGHT,
                                               p_layer_preview,
                                               DISPLAY_HSIZE_INPUT1,
                                               DISPLAY_VSIZE_INPUT1,
                                               DISPLAY_BUFFER_STRIDE_PIXELS_INPUT1);
                layer_preview_submitted = (FSP_SUCCESS == display_preview_layer_submit(p_layer_preview));
            }

            if (!layer_preview_submitted)
            {
                p_preview = g_wangzhen_preview_buffers[preview_index];
                yuv422_to_rgb565_scaled(p_camera_frame,
                                        APP_CAMERA_WIDTH,
                                        APP_CAMERA_HEIGHT,
                                        p_preview,
                                        WANGZHEN_PREVIEW_WIDTH,
                                        WANGZHEN_PREVIEW_HEIGHT);
                framebuffer_cache_sync(p_preview, sizeof(g_wangzhen_preview_buffers[0]));
                preview_index = (preview_index + 1U) % WANGZHEN_PREVIEW_BUFFER_COUNT;
            }
            TickType_t const convert_end_tick = xTaskGetTickCount();
            uint32_t const convert_ms = (uint32_t) ((convert_end_tick - convert_start_tick) * portTICK_PERIOD_MS);
            g_wangzhen_diag_convert_ms = convert_ms;
            if (convert_ms > g_wangzhen_diag_convert_max_ms)
            {
                g_wangzhen_diag_convert_max_ms = convert_ms;
            }
            last_preview_publish_tick = now;
            g_camera_preview_convert_count++;
            wangzhen_publish_preview(p_preview, quality);
        }

        if ((!countdown_active) && quality_updated)
        {
            bool const quality_ok = (quality.score >= WANGZHEN_QUALITY_THRESHOLD);
            if (quality_ok)
            {
                if (stable_count < WANGZHEN_STABLE_FRAMES_REQUIRED)
                {
                    stable_count++;
                }

                if (stable_count >= WANGZHEN_STABLE_FRAMES_REQUIRED)
                {
                    countdown_active = true;
                    countdown_start_tick = now;
                    g_wangzhen_diag_countdown_enter_count++;
                    wangzhen_set_state(WANGZHEN_STATE_COUNTDOWN);
                }
            }
            else
            {
                stable_count = 0U;
                countdown_start_tick = 0U;
                wangzhen_set_state(WANGZHEN_STATE_LIVE_PREVIEW);
            }
        }

        uint32_t countdown_ms = 0U;
        if (countdown_active)
        {
            g_wangzhen_diag_countdown_loop_count++;
            uint32_t const elapsed_ms = (uint32_t) ((now - countdown_start_tick) * portTICK_PERIOD_MS);
            countdown_ms = (elapsed_ms >= WANGZHEN_COUNTDOWN_MS) ? 0U : (WANGZHEN_COUNTDOWN_MS - elapsed_ms);
        }

        taskENTER_CRITICAL();
        g_wangzhen_snapshot.stable_count = stable_count;
        g_wangzhen_snapshot.countdown_ms = countdown_ms;
        g_wangzhen_snapshot.sequence++;
        taskEXIT_CRITICAL();

        if (0U != last_snapshot_publish_tick)
        {
            uint32_t const snapshot_interval_ms =
                (uint32_t) ((now - last_snapshot_publish_tick) * portTICK_PERIOD_MS);
            g_wangzhen_diag_snapshot_publish_interval_ms = snapshot_interval_ms;
            if (snapshot_interval_ms > g_wangzhen_diag_snapshot_publish_interval_max_ms)
            {
                g_wangzhen_diag_snapshot_publish_interval_max_ms = snapshot_interval_ms;
            }
        }
        last_snapshot_publish_tick = now;

        g_wangzhen_diag_stable_count = stable_count;
        g_wangzhen_diag_countdown_ms = countdown_ms;

        if (countdown_active && (0U == countdown_ms))
        {
            countdown_done_tick = xTaskGetTickCount();
            break;
        }

        TickType_t const loop_end_tick = xTaskGetTickCount();
        uint32_t const loop_ms = (uint32_t) ((loop_end_tick - loop_start_tick) * portTICK_PERIOD_MS);
        g_wangzhen_diag_loop_ms = loop_ms;
        if (loop_ms > g_wangzhen_diag_loop_max_ms)
        {
            g_wangzhen_diag_loop_max_ms = loop_ms;
        }
        vTaskDelay(WANGZHEN_PREVIEW_LOOP_DELAY_TICKS);
    }

    if (stopped)
    {
        return;
    }

    if (0U != countdown_done_tick)
    {
        uint32_t const post_countdown_ms =
            (uint32_t) ((xTaskGetTickCount() - countdown_done_tick) * portTICK_PERIOD_MS);
        g_wangzhen_diag_post_countdown_ms = post_countdown_ms;
        if (post_countdown_ms > g_wangzhen_diag_post_countdown_max_ms)
        {
            g_wangzhen_diag_post_countdown_max_ms = post_countdown_ms;
        }
    }

    /*
     * Keep the last layer2 preview frame on screen while capture/extract/inference
     * runs. Publishing PROCESSING/progress here makes LVGL redraw exactly when
     * CEU, CPU conversion/extraction, and GLCDC are all competing for SDRAM.
     */
    g_wangzhen_diag_state = WANGZHEN_STATE_PROCESSING;
    g_power_diag_camera_state = POWER_DIAG_CAMERA_PROCESSING;
    if (wangzhen_stop_requested())
    {
        return;
    }

    int32_t selected_frame = -1;
    wangzhen_quality_t selected_quality = {-1, 0U, 1000U, 0U, 0U};
    wangzhen_extract_candidate_t best_candidate;
    memset(&best_candidate, 0, sizeof(best_candidate));
    best_candidate.extract_ret = -1;
    best_candidate.best_score = -100000;
    bool best_valid = false;
    uint8_t const * p_selected_frame = p_camera_frame;

    g_wangzhen_diag_capture_progress = 1U;
    int32_t const extract_ret = tongue_extract_yuv422(p_selected_frame,
                                                      (int) APP_CAMERA_WIDTH,
                                                      (int) APP_CAMERA_HEIGHT,
                                                      (uint8_t *) (uintptr_t) g_tongue_model_input_addr);
    wangzhen_capture_extract_candidate(&best_candidate, extract_ret);
    best_valid = true;
    selected_frame = 0;
    selected_quality = wangzhen_score_frame(p_selected_frame);

    if (wangzhen_stop_requested())
    {
        return;
    }

    if ((!best_valid) || (selected_frame < 0) || (0 != best_candidate.extract_ret))
    {
        int32_t const error_ret = best_valid ? best_candidate.extract_ret : -30;
        g_inference_ret = error_ret;
        g_inference_done = 0;
        wangzhen_publish_result(selected_frame, selected_quality.score, error_ret, best_valid ? &best_candidate : NULL, false);
        wangzhen_diag_record_failure(error_ret, best_valid ? best_candidate.bad_candidate_reason : 0U);
        wangzhen_diag_print_failure(error_ret,
                                     best_valid ? best_candidate.bad_candidate_reason : 0U,
                                     best_valid ? best_candidate.best_score : -1,
                                     g_tongue_mask_pixels,
                                     g_tongue_candidate_count,
                                     g_tongue_mouth_found,
                                     selected_quality.score,
                                     g_tongue_best_area_permille,
                                     g_tongue_best_bbox_permille,
                                     g_tongue_best_strong_ratio);
        wangzhen_diag_print_stats();
        return;
    }

    int32_t model_status = wangzhen_ensure_model_ready();
    if (0 != model_status)
    {
        wangzhen_set_error(model_status);
        return;
    }

    int32_t inference_ret = tongue_run_prepared_input((uint8_t *) g_tongue_results);

    g_inference_ret = inference_ret;
    g_inference_cycles = g_tongue_dwt_cycles;
    g_inference_done = 1;

    wangzhen_capture_extract_candidate(&best_candidate, g_tongue_extract_ret);

    yuv422_to_rgb565_scaled(p_selected_frame,
                            APP_CAMERA_WIDTH,
                            APP_CAMERA_HEIGHT,
                            g_wangzhen_preview_buffers[preview_index],
                            WANGZHEN_PREVIEW_WIDTH,
                            WANGZHEN_PREVIEW_HEIGHT);
    framebuffer_cache_sync(g_wangzhen_preview_buffers[preview_index], sizeof(g_wangzhen_preview_buffers[0]));

    taskENTER_CRITICAL();
    g_wangzhen_snapshot.p_preview_rgb565 = g_wangzhen_preview_buffers[preview_index];
    g_wangzhen_snapshot.preview_sequence++;
    taskEXIT_CRITICAL();

    wangzhen_publish_result(selected_frame,
                            selected_quality.score,
                            inference_ret,
                            &best_candidate,
                            0 == best_candidate.extract_ret);

    if (0 == inference_ret)
    {
        wangzhen_diag_record_ok();
        wangzhen_diag_print_success(best_candidate.best_score,
                                     g_tongue_mask_pixels,
                                     g_tongue_candidate_count,
                                     selected_quality.score);
    }
    else
    {
        wangzhen_diag_record_failure(inference_ret, best_candidate.bad_candidate_reason);
        wangzhen_diag_print_failure(inference_ret,
                                     best_candidate.bad_candidate_reason,
                                     best_candidate.best_score,
                                     g_tongue_mask_pixels,
                                     g_tongue_candidate_count,
                                     g_tongue_mouth_found,
                                     selected_quality.score,
                                     g_tongue_best_area_permille,
                                     g_tongue_best_bbox_permille,
                                     g_tongue_best_strong_ratio);
        wangzhen_diag_print_stats();
    }

    g_power_diag_camera_state = (0 == inference_ret) ? POWER_DIAG_CAMERA_DONE : POWER_DIAG_CAMERA_ERROR;
    if (0 != inference_ret)
    {
        g_power_diag_last_error = inference_ret;
    }
}
