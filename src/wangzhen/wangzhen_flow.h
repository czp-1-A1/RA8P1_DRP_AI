#ifndef WANGZHEN_FLOW_H_
#define WANGZHEN_FLOW_H_

#include <stdint.h>

#define WANGZHEN_PREVIEW_WIDTH       (380U)
#define WANGZHEN_PREVIEW_HEIGHT      (285U)
#define WANGZHEN_CROP_WIDTH          (256U)
#define WANGZHEN_CROP_HEIGHT         (256U)
#define WANGZHEN_CAPTURE_COUNT       (1U)
#define WANGZHEN_QUALITY_THRESHOLD   (500)
#define WANGZHEN_STABLE_FRAMES_REQUIRED (5U)

typedef enum e_wangzhen_state
{
    WANGZHEN_STATE_IDLE = 0,
    WANGZHEN_STATE_INIT_CAMERA,
    WANGZHEN_STATE_LIVE_PREVIEW,
    WANGZHEN_STATE_FOCUSING,
    WANGZHEN_STATE_COUNTDOWN,
    WANGZHEN_STATE_CAPTURE_1,
    WANGZHEN_STATE_CAPTURE_2,
    WANGZHEN_STATE_PROCESSING,
    WANGZHEN_STATE_RESULT,
    WANGZHEN_STATE_ERROR,
} wangzhen_state_t;

typedef struct st_wangzhen_snapshot
{
    wangzhen_state_t state;
    uint32_t sequence;
    uint32_t preview_sequence;
    uint16_t const * p_preview_rgb565;
    uint16_t const * p_crop_rgb565;
    int32_t quality_score;
    int32_t best_quality_score;
    uint32_t stable_count;
    uint32_t countdown_ms;
    uint32_t capture_progress;
    int32_t last_error;
    int32_t capture_ret;
    int32_t inference_ret;
    int32_t extract_ret;
    int32_t run_ret;
    int32_t selected_frame;
    int32_t af_ret;
    uint32_t af_status;
    uint32_t focus_count;
    uint32_t tongue_roi_min_x;
    uint32_t tongue_roi_min_y;
    uint32_t tongue_roi_max_x;
    uint32_t tongue_roi_max_y;
    uint32_t tongue_bbox_min_x;
    uint32_t tongue_bbox_min_y;
    uint32_t tongue_bbox_max_x;
    uint32_t tongue_bbox_max_y;
    uint32_t tongue_mask_pixels;
    uint32_t tongue_largest_pixels;
    int32_t tongue_best_score;
    uint32_t tongue_bad_candidate_reason;
    uint8_t results[5];
    uint8_t raw_outputs[5][3];
} wangzhen_snapshot_t;

int wangzhen_start(void);
int wangzhen_stop(void);
void wangzhen_get_snapshot(wangzhen_snapshot_t * p_snapshot);
void wangzhen_flow_camera_task(void);

extern volatile int32_t g_wangzhen_diag_state;
extern volatile int32_t g_wangzhen_diag_quality_score;
extern volatile int32_t g_wangzhen_diag_best_quality_score;
extern volatile uint32_t g_wangzhen_diag_stable_count;
extern volatile uint32_t g_wangzhen_diag_countdown_ms;
extern volatile uint32_t g_wangzhen_diag_preview_seq;
extern volatile uint32_t g_wangzhen_diag_capture_progress;
extern volatile int32_t g_wangzhen_diag_selected_frame;
extern volatile int32_t g_wangzhen_diag_last_error;
extern volatile int32_t g_wangzhen_diag_af_ret;
extern volatile uint32_t g_wangzhen_diag_af_status;
extern volatile uint32_t g_wangzhen_diag_focus_count;
extern volatile uint32_t g_wangzhen_diag_loop_ms;
extern volatile uint32_t g_wangzhen_diag_loop_max_ms;
extern volatile uint32_t g_wangzhen_diag_capture_ms;
extern volatile uint32_t g_wangzhen_diag_capture_max_ms;
extern volatile uint32_t g_wangzhen_diag_score_ms;
extern volatile uint32_t g_wangzhen_diag_score_max_ms;
extern volatile uint32_t g_wangzhen_diag_convert_ms;
extern volatile uint32_t g_wangzhen_diag_convert_max_ms;
extern volatile uint32_t g_wangzhen_diag_publish_interval_ms;
extern volatile uint32_t g_wangzhen_diag_publish_interval_max_ms;
extern volatile uint32_t g_wangzhen_diag_countdown_loop_count;
extern volatile uint32_t g_wangzhen_diag_countdown_enter_count;
extern volatile uint32_t g_wangzhen_diag_snapshot_publish_interval_ms;
extern volatile uint32_t g_wangzhen_diag_snapshot_publish_interval_max_ms;
extern volatile uint32_t g_wangzhen_diag_cache_copy_ms;
extern volatile uint32_t g_wangzhen_diag_cache_copy_max_ms;
extern volatile uint32_t g_wangzhen_diag_cache_interval_ms;
extern volatile uint32_t g_wangzhen_diag_cache_interval_max_ms;
extern volatile uint32_t g_wangzhen_diag_cache_count;
extern volatile uint32_t g_wangzhen_diag_post_countdown_ms;
extern volatile uint32_t g_wangzhen_diag_post_countdown_max_ms;
extern volatile uint32_t g_wangzhen_diag_live_capture_timeout_count;

#endif /* WANGZHEN_FLOW_H_ */
