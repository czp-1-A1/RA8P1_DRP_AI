#include "shizhen_ui.h"

#include <stdbool.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "collect/pulse_collect.h"
#include "collect/smell_collect.h"
#include "common/app_config.h"
#include "common/cloud_sync.h"
#include "common/framebuffer_utils.h"
#include "common/shizhen_assessment.h"
#include "display/display_app.h"
#include "hal_data.h"
#include "lvgl/lvgl.h"
#include "lvgl/src/misc/cache/lv_image_cache.h"
#include "SEGGER_RTT/SEGGER_RTT.h"
#include "touch/gt911_touch.h"
#include "ui/lvgl_port.h"
#include "wangzhen/wangzhen_flow.h"

LV_FONT_DECLARE(ui_font_zh_36);
LV_FONT_DECLARE(ui_font_zh_24);

#define WANGZHEN_PREVIEW_X       (20)
#define WANGZHEN_PREVIEW_Y       (15)
#define WANGZHEN_PREVIEW_DISPLAY_WIDTH  (760U)
#define WANGZHEN_PREVIEW_DISPLAY_HEIGHT (570U)
#define WANGZHEN_PREVIEW_IMAGE_SCALE    (512U)
#define WANGZHEN_SIDE_X          (786)
#define WANGZHEN_SIDE_W          (226)
#define WANGZHEN_SIDE_HIT_X      (720)
#define WANGZHEN_SIDE_HIT_W      (304)
#define WANGZHEN_BUTTON_HIT_Y_PAD (4)
#define WANGZHEN_BUTTON_HIT_H    (80)
#define WANGZHEN_STATUS_Y        (16)
#define WANGZHEN_STATUS_H        (196)
#define WANGZHEN_PROGRESS_Y      (220)
#define WANGZHEN_PROGRESS_H      (116)
#define WANGZHEN_RESULT_X        (328)
#define WANGZHEN_RESULT_Y        (16)
#define WANGZHEN_RESULT_W        (430)
#define WANGZHEN_RESULT_H        (386)
#define WANGZHEN_CROP_THUMB_WIDTH  (224U)
#define WANGZHEN_CROP_THUMB_HEIGHT (224U)
#define WANGZHEN_CROP_X          (64)
#define WANGZHEN_CROP_Y          (104)
#define WANGZHEN_RETRY_Y         (418)
#define WANGZHEN_BACK_Y          (508)
#define WANGZHEN_ROI_MIN_X       (200U)
#define WANGZHEN_ROI_MIN_Y       (210U)
#define WANGZHEN_ROI_MAX_X       (600U)
#define WANGZHEN_ROI_MAX_Y       (500U)
#define WANGZHEN_GUIDE_MIN_X     (280U)
#define WANGZHEN_GUIDE_MIN_Y     (250U)
#define WANGZHEN_GUIDE_MAX_X     (520U)
#define WANGZHEN_GUIDE_MAX_Y     (450U)
#define WANGZHEN_TIMER_MS        (100U)
#define WANGZHEN_PREVIEW_REFRESH_MS (100U)
#define WANGZHEN_COUNTDOWN_REFRESH_MS (200U)
#define WANGZHEN_TEXT_REFRESH_MS (500U)

#define SHIZHEN_SMELL_UI_REFRESH_MS       (500U)
#define SHIZHEN_SMELL_BASELINE_MS         (3000U)
#define SHIZHEN_SMELL_BREATH_MS           (5000U)
#define SHIZHEN_SMELL_BASELINE_MIN_SAMPLES (4U)
#define SHIZHEN_SMELL_BREATH_MIN_SAMPLES  (8U)
#define SHIZHEN_SMELL_DELTA_RAW_THRESHOLD (250U)
#define SHIZHEN_SMELL_DELTA_PERCENT       (12U)
#define SHIZHEN_SMELL_DELTA_MIN_RELATIVE_RAW (80U)
#define SHIZHEN_SMELL_BAR_WIDTH           (862)
#define SHIZHEN_QIEZHEN_PROCESS_MS        (20U)   /* 50Hz state-machine tick, drives pulse_collect_process */
#define SHIZHEN_QIEZHEN_UI_REFRESH_MS     (200U)  /* UI refresh every 5 process ticks to reduce flicker */
#ifndef SHIZHEN_QIEZHEN_DEMO_MODE
#define SHIZHEN_QIEZHEN_DEMO_MODE         (1U)
#endif
#define SHIZHEN_QIEZHEN_DEMO_CAPTURE_MS   (5200U)
#define SHIZHEN_QIEZHEN_DEMO_SAMPLE_RATE_HZ (500U)
#define SHIZHEN_QIEZHEN_DEMO_SECONDS      (5U)
#define SHIZHEN_QIEZHEN_DEMO_SAMPLES_PER_LEVEL \
    (SHIZHEN_QIEZHEN_DEMO_SAMPLE_RATE_HZ * SHIZHEN_QIEZHEN_DEMO_SECONDS)
#define SHIZHEN_QIEZHEN_DEMO_TOTAL_SAMPLES \
    (SHIZHEN_QIEZHEN_DEMO_SAMPLES_PER_LEVEL * PULSE_COLLECT_LEVEL_COUNT)

#define SHIZHEN_PREVIEW_MODE_LIVE         (0U)
#define SHIZHEN_PREVIEW_MODE_TEST_PATTERN (1U)
#define SHIZHEN_PREVIEW_MODE_SOLID_RED    (2U)
#define SHIZHEN_PREVIEW_MODE_SOLID_GREEN  (3U)
#define SHIZHEN_PREVIEW_MODE_SOLID_BLUE   (4U)
#define SHIZHEN_PREVIEW_MODE_SOLID_WHITE  (5U)
#define SHIZHEN_PREVIEW_MODE_SOLID_BLACK  (6U)

#define SHIZHEN_OVERLAY_BOX_FIXED_ROI      (0U)
#define SHIZHEN_OVERLAY_BOX_MOUTH_ROI      (1U)
#define SHIZHEN_OVERLAY_BOX_BBOX           (2U)
#define SHIZHEN_OVERLAY_BOX_CENTER_GUIDE   (3U)

#define WENZHEN_KEYBOARD_H      (280)
#define WENZHEN_AGE_MAX_CHARS   (3U)
#define WENZHEN_PHONE_MAX_CHARS (11U)

#define SHIZHEN_UI_ASSET_MAGIC             (0x31414955UL) /* "UIA1" little-endian */
#define SHIZHEN_UI_ASSET_VERSION           (1U)
#define SHIZHEN_UI_ASSET_FORMAT_RGB565     (1U)
#define SHIZHEN_UI_ASSET_FULL_BG_BYTES     (APP_DISPLAY_WIDTH * APP_DISPLAY_HEIGHT * 2U)
#define SHIZHEN_UI_ASSET_QR_WIDTH          (260U)
#define SHIZHEN_UI_ASSET_QR_HEIGHT         (260U)
#define SHIZHEN_UI_ASSET_QR_BYTES          (SHIZHEN_UI_ASSET_QR_WIDTH * SHIZHEN_UI_ASSET_QR_HEIGHT * 2U)
#define SHIZHEN_UI_ASSET_LOAD_OK           (0U)
#define SHIZHEN_UI_ASSET_ERR_OSPI_OPEN     (1U)
#define SHIZHEN_UI_ASSET_ERR_MAGIC         (2U)
#define SHIZHEN_UI_ASSET_ERR_VERSION       (3U)
#define SHIZHEN_UI_ASSET_ERR_NOT_FOUND     (4U)
#define SHIZHEN_UI_ASSET_ERR_FORMAT        (5U)
#define SHIZHEN_UI_ASSET_ERR_BOUNDS        (6U)
#define SHIZHEN_UI_ASSET_ERR_CRC           (7U)

#define SHIZHEN_ASSESSMENT_CONTENT_X       (36)
#define SHIZHEN_ASSESSMENT_CONTENT_Y       (164)
#define SHIZHEN_ASSESSMENT_CONTENT_W       (952)
#define SHIZHEN_ASSESSMENT_CONTENT_H       (354)
#define SHIZHEN_ASSESSMENT_CARD_GAP        (20)
#define SHIZHEN_ASSESSMENT_CARD_W_HALF     (456)
#define SHIZHEN_ASSESSMENT_CARD_W_FULL     (932)
#define SHIZHEN_ASSESSMENT_WAVE_POINT_COUNT (96U)
#define SHIZHEN_ASSESSMENT_WAVE_X          (82)
#define SHIZHEN_ASSESSMENT_WAVE_W          (800)
#define SHIZHEN_ASSESSMENT_WAVE_H          (52)
#define SHIZHEN_ASSESSMENT_WAVE_TOP_PAD    (4)
#define SHIZHEN_ASSESSMENT_WAVE_FLAT_SPAN  (4U)
#define SHIZHEN_CLOUD_RECORD_JSON_BYTES    (8192U)
#define SHIZHEN_CLOUD_UI_REFRESH_MS        (1000U)

#ifndef SHIZHEN_UI_DEBUG_PANEL_ENABLE
#define SHIZHEN_UI_DEBUG_PANEL_ENABLE (0U)
#endif

#ifndef SHIZHEN_WENZHEN_PURE_LVGL_TEST
#define SHIZHEN_WENZHEN_PURE_LVGL_TEST (1U)
#endif

#ifndef SHIZHEN_SMELL_PURE_LVGL_TEST
#define SHIZHEN_SMELL_PURE_LVGL_TEST (1U)
#endif

#ifndef SHIZHEN_WANG_PURE_LVGL_TEST
#define SHIZHEN_WANG_PURE_LVGL_TEST (1U)
#endif

typedef enum e_shizhen_page
{
    SHIZHEN_PAGE_WANG = 0,
    SHIZHEN_PAGE_QIE,
    SHIZHEN_PAGE_WEN_SMELL,
    SHIZHEN_PAGE_WEN_ASK,
    SHIZHEN_PAGE_REPORT,
} shizhen_page_t;

typedef enum e_shizhen_assessment_tab
{
    SHIZHEN_ASSESSMENT_TAB_CONCLUSION = 0,
    SHIZHEN_ASSESSMENT_TAB_EVIDENCE,
    SHIZHEN_ASSESSMENT_TAB_ADVICE,
    SHIZHEN_ASSESSMENT_TAB_QR,
    SHIZHEN_ASSESSMENT_TAB_CLOUD_COMPARE,
    SHIZHEN_ASSESSMENT_TAB_CLOUD_COMPARE_DETAIL,
    SHIZHEN_ASSESSMENT_TAB_TONGUE_DETAIL,
    SHIZHEN_ASSESSMENT_TAB_ASK_DETAIL,
    SHIZHEN_ASSESSMENT_TAB_PULSE_DETAIL,
    SHIZHEN_ASSESSMENT_TAB_COUNT,
} shizhen_assessment_tab_t;

typedef enum e_wangzhen_ui_layout
{
    WANGZHEN_UI_LAYOUT_CAPTURE = 0,
    WANGZHEN_UI_LAYOUT_WAIT,
    WANGZHEN_UI_LAYOUT_RESULT,
} wangzhen_ui_layout_t;

typedef enum e_wenzhen_input_field
{
    WENZHEN_INPUT_NONE = 0,
    WENZHEN_INPUT_AGE,
    WENZHEN_INPUT_PHONE,
} wenzhen_input_field_t;

typedef enum e_shizhen_smell_phase
{
    SHIZHEN_SMELL_PHASE_INIT = 0,
    SHIZHEN_SMELL_PHASE_BASELINE,
    SHIZHEN_SMELL_PHASE_BREATH,
    SHIZHEN_SMELL_PHASE_DONE,
    SHIZHEN_SMELL_PHASE_FAILED,
} shizhen_smell_phase_t;

typedef struct st_shizhen_smell_debug
{
    uint32_t phase;
    uint32_t sample_count;
    uint16_t baseline_raw;
    uint16_t final_raw;
    uint16_t delta_raw;
    uint16_t breath_average_raw;
    uint16_t breath_peak_raw;
    uint16_t relative_threshold_raw;
    uint16_t effective_threshold_raw;
    uint16_t baseline_count;
    uint16_t breath_count;
    bool session_completed;
    bool session_valid;
    bool bad_breath;
} shizhen_smell_debug_t;

typedef enum e_shizhen_flow_step
{
    SHIZHEN_FLOW_MAIN = 0,
    SHIZHEN_FLOW_PROFILE,
    SHIZHEN_FLOW_WANG,
    SHIZHEN_FLOW_SMELL,
    SHIZHEN_FLOW_ASK,
    SHIZHEN_FLOW_QIE,
    SHIZHEN_FLOW_REPORT,
} shizhen_flow_step_t;

typedef enum e_shizhen_ui_asset_id
{
    SHIZHEN_UI_ASSET_MAIN_BG = 1,
    SHIZHEN_UI_ASSET_SMELL_BG = 2,
    SHIZHEN_UI_ASSET_WANG_ASK_BG = 3,
    SHIZHEN_UI_ASSET_QR = 4,
} shizhen_ui_asset_id_t;

typedef struct st_shizhen_ui_asset_pack_header
{
    uint32_t magic;
    uint32_t version;
    uint32_t header_size;
    uint32_t entry_size;
    uint32_t entry_count;
    uint32_t total_size;
    uint32_t package_crc32;
    uint32_t reserved;
} shizhen_ui_asset_pack_header_t;

typedef struct st_shizhen_ui_asset_entry
{
    uint32_t id;
    uint32_t offset;
    uint32_t width;
    uint32_t height;
    uint32_t stride;
    uint32_t format;
    uint32_t data_size;
    uint32_t crc32;
} shizhen_ui_asset_entry_t;

typedef struct st_shizhen_json_writer
{
    char * p_buf;
    size_t size;
    size_t used;
    bool truncated;
} shizhen_json_writer_t;

static lv_style_t g_style_screen;
static lv_style_t g_style_title;
static lv_style_t g_style_button;
static lv_style_t g_style_button_pressed;
static lv_style_t g_style_button_label;
static lv_style_t g_style_status;
static lv_style_t g_style_side;
static lv_style_t g_style_wenzhen_keyboard;
static lv_style_t g_style_wenzhen_key;
static lv_style_t g_style_wenzhen_key_pressed;
static lv_style_t g_style_preview;
static lv_style_t g_style_roi;
static lv_style_t g_style_mouth_roi;
static lv_style_t g_style_bbox;
static lv_style_t g_style_countdown;
static lv_style_t g_style_preview_hint;
static bool g_styles_ready;

static lv_timer_t * gp_wangzhen_timer;
static lv_obj_t * gp_preview_bg;
static lv_obj_t * gp_preview_image;
static lv_obj_t * gp_fixed_roi_box;
static lv_obj_t * gp_init_label;
static lv_obj_t * gp_preview_hint_label;
static lv_obj_t * gp_crop_image;
static lv_obj_t * gp_status_label;
static lv_obj_t * gp_countdown_label;
static lv_obj_t * gp_progress_label;
static lv_obj_t * gp_result_label;
static lv_obj_t * gp_debug_label;
static lv_obj_t * gp_mouth_roi_box;
static lv_obj_t * gp_bbox_box;
static lv_obj_t * gp_retry_button;
static lv_obj_t * gp_back_button;
static lv_image_dsc_t g_preview_dsc;
static lv_image_dsc_t g_crop_dsc;
static lv_image_dsc_t g_ui_background_dsc;
static lv_image_dsc_t g_ui_qr_dsc;
static uint16_t g_ui_preview_buffer[WANGZHEN_PREVIEW_WIDTH * WANGZHEN_PREVIEW_HEIGHT]
    BSP_ALIGN_VARIABLE(64) BSP_PLACE_IN_SECTION(BSP_UNINIT_SECTION_PREFIX ".sdram_noinit");
static uint16_t g_ui_crop_thumb_buffer[WANGZHEN_CROP_THUMB_WIDTH * WANGZHEN_CROP_THUMB_HEIGHT]
    BSP_ALIGN_VARIABLE(64) BSP_PLACE_IN_SECTION(BSP_UNINIT_SECTION_PREFIX ".sdram_noinit");
static uint16_t g_ui_background_buffer[APP_DISPLAY_WIDTH * APP_DISPLAY_HEIGHT]
    BSP_ALIGN_VARIABLE(64) BSP_PLACE_IN_SECTION(BSP_UNINIT_SECTION_PREFIX ".sdram_noinit");
static uint16_t g_ui_qr_buffer[SHIZHEN_UI_ASSET_QR_WIDTH * SHIZHEN_UI_ASSET_QR_HEIGHT]
    BSP_ALIGN_VARIABLE(64) BSP_PLACE_IN_SECTION(BSP_UNINIT_SECTION_PREFIX ".sdram_noinit");
static shizhen_ui_asset_id_t g_ui_background_loaded_id;
static bool g_ui_background_loaded;
static bool g_ui_qr_loaded;
static uint32_t g_last_preview_sequence;
static uint32_t g_last_snapshot_sequence;
static uint32_t g_last_result_sequence;
static uint32_t g_last_result_preview_sequence;
static uint32_t g_last_preview_update_tick;
static uint32_t g_last_debug_update_tick;
static uint32_t g_last_text_update_tick;
static uint32_t g_last_diag_preview_mode;
static wangzhen_ui_layout_t g_wangzhen_ui_layout;
static uint32_t g_countdown_display_base_tick;
static uint32_t g_countdown_display_base_ms;
static uint32_t g_countdown_display_last_snapshot_ms;
static bool g_countdown_display_active;
static bool g_wangzhen_back_handled;
static bool g_wangzhen_retry_handled;
static bool g_wangzhen_touch_was_pressed;
static bool g_wangzhen_back_touch_latched;
static bool g_wangzhen_retry_touch_latched;
static char g_status_text_cache[192];
static char g_progress_text_cache[160];
static char g_countdown_text_cache[16];
static char g_result_text_cache[512];
static char g_preview_hint_text_cache[96];
static wangzhen_snapshot_t g_assessment_wang_snapshot;
static bool g_assessment_wang_valid;
static shizhen_assessment_input_t g_assessment_input_cache;
static shizhen_assessment_report_t g_assessment_report;
static lv_point_precise_t g_assessment_wave_points[3][SHIZHEN_ASSESSMENT_WAVE_POINT_COUNT];
static char g_shizhen_cloud_record_json[SHIZHEN_CLOUD_RECORD_JSON_BYTES];
static lv_timer_t * gp_shizhen_cloud_timer;
static lv_obj_t * gp_shizhen_cloud_status_label;
static lv_obj_t * gp_shizhen_cloud_compare_label;
static lv_obj_t * gp_shizhen_cloud_current_label;
static lv_obj_t * gp_shizhen_cloud_previous_label;
static lv_obj_t * gp_shizhen_cloud_items_label;
static lv_obj_t * gp_shizhen_cloud_advice_button;
static lv_obj_t * gp_shizhen_cloud_url_label;
static char g_shizhen_cloud_status_cache[256];
static char g_shizhen_cloud_compare_cache[1024];
static char g_shizhen_cloud_current_cache[512];
static char g_shizhen_cloud_previous_cache[512];
static char g_shizhen_cloud_items_cache[512];
static char g_shizhen_cloud_url_cache[256];
static cloud_sync_snapshot_t g_shizhen_cloud_snapshot_work;
static char g_shizhen_cloud_status_work[256];
static char g_shizhen_cloud_compare_work[1024];
static char g_shizhen_cloud_current_work[512];
static char g_shizhen_cloud_previous_work[512];
static char g_shizhen_cloud_items_work[512];
static char g_shizhen_cloud_url_work[256];
static uint32_t g_shizhen_cloud_record_hash;
static shizhen_assessment_tab_t g_assessment_tab_index;
static shizhen_flow_step_t g_shizhen_flow_step;
static bool g_shizhen_flow_debug_mode;

volatile uint32_t g_shizhen_assessment_diag_missing_flags;
volatile uint32_t g_shizhen_assessment_diag_primary;
volatile uint32_t g_shizhen_assessment_diag_evidence_level;
volatile uint32_t g_shizhen_assessment_diag_companion_count;
volatile uint32_t g_shizhen_assessment_diag_finding_count;
volatile uint32_t g_shizhen_assessment_diag_pulse_tags_override;
volatile shizhen_smell_debug_t g_shizhen_smell_debug;
volatile uint32_t g_shizhen_ui_asset_diag_last_id;
volatile uint32_t g_shizhen_ui_asset_diag_last_result;
volatile uint32_t g_shizhen_ui_asset_diag_magic;
volatile uint32_t g_shizhen_ui_asset_diag_count;
volatile uint32_t g_shizhen_ui_asset_diag_crc32;
volatile uintptr_t g_shizhen_ui_asset_diag_source_addr;
volatile uintptr_t g_shizhen_ui_asset_diag_buffer_addr;

static char const * const g_wangzhen_tai_labels[3] = {"白苔", "淡黄苔", "黄苔"};
static char const * const g_wangzhen_zhi_labels[3] = {"暗舌", "淡舌", "正常舌"};
static char const * const g_wangzhen_coating_labels[3] = {"腻苔", "不腻", NULL};
static char const * const g_wangzhen_fissure_labels[3] = {"无裂纹", "有裂纹", NULL};
static char const * const g_wangzhen_toothmark_labels[3] = {"无齿痕", "有齿痕", NULL};

static char const g_shizhen_assessment_font_keepalive[] __attribute__((unused)) =
    "综合报告请先完成望闻问切综合结论四诊内容调养科普扫码获取问诊详情寸关尺波形脉搏波工程特征主倾向证据不足一般较充分混杂伴随单项建议"
    "湿热痰食滞寒偏气虚阴血瘀表外感复合分散未见明显"
    "口气偏重原始值样本平均波幅少辛辣油腻观察口二便甜夜宵规律进保暖生冷避免过劳睡眠补水"
    "活动胸痛症状就医健康参考岁男女扫码获取扫描二维码即可获得你的四诊信息资源未烧录"
    "扫描二维码进入中医四诊APP登录后查看四诊记录和前后对比"
    "倾向强弱参考关键依据通俗解释系统用于判断的采集依据最终结论以综合结论为准"
    "查看四诊内容查看全部回答查看寸关尺波形返回四诊内容证据等级伴随倾向核心依据需关注轻度偏重心率节律稳定波幅中等最佳取脉压力演示参考倾向强度轻微明显非健康分线索集中度";

/* 闻诊页 UI 对象 */
static char const g_shizhen_cloud_font_keepalive[] __attribute__((unused)) =
    "前后对比对比详情详细内容查看详情中医四诊APP已上传至扫码获取上传未完成正在上传等待上传"
    "过往记录变化保存形成进入查看本次报告手机号首条记录建立基线随访综合倾向湿热"
    "核心差异本次上次望诊结果闻诊结果切诊样本波幅证据等级调理建议"
    "线索增强减轻持续新增转向趋于平和稳定平稳观察保持规律作息清淡饮食适度活动"
    "表示本次结果还是偏向需要继续注意转为较前仍更偏向表现建议少食观察"
    "辛辣油腻饮酒熬夜口苦口干口气大便黏滞小便偏黄夜宵甜腻厚味腹胀困倦食欲"
    "寒凉寒湿偏寒保暖久坐受凉生冷便溏肢体沉重过劳睡眠乏力自汗气短夜汗固定疼痛胸胁胀闷"
    "怕冷发热头痛咽部不适调养科普优先处理最明显不适生活诱因"
    "当前未见单一维持现有节律发生方式不再集中方向结合结果控制饭后重点腹部冷感保证进食"
    "减少燥热补充水分情绪舒展咽喉状态暂明确补齐由并或应近期该判断趋势式方式";

static lv_timer_t * gp_smell_timer;
static lv_obj_t * gp_smell_strength_card;
static lv_obj_t * gp_smell_strength_bar;
static lv_obj_t * gp_smell_strength_label;
static lv_obj_t * gp_smell_env_card;
static lv_obj_t * gp_smell_env_body;
static lv_obj_t * gp_smell_state_card;
static lv_obj_t * gp_smell_state_body;
static lv_obj_t * gp_smell_flow_button;
static lv_obj_t * gp_smell_flow_label;
static lv_obj_t * gp_smell_row_status_label;
static lv_obj_t * gp_smell_row_strength_label;
static lv_obj_t * gp_smell_row_progress_label;
static lv_obj_t * gp_smell_row_remaining_label;
static bool g_smell_background_active;

/* 闻诊缓存 —— 避免闪烁 */
static char g_smell_strength_cache[128];
static char g_smell_env_cache[128];
static char g_smell_state_cache[192];
static char g_smell_flow_button_cache[32];
static char g_smell_row_status_cache[48];
static char g_smell_row_strength_cache[48];
static char g_smell_row_progress_cache[48];
static char g_smell_row_remaining_cache[48];
static int32_t g_smell_last_strength_pct = -1;
static uint32_t g_smell_last_result_state = 99U;
static uint32_t g_smell_entry_tick_ms;
static shizhen_smell_phase_t g_smell_phase = SHIZHEN_SMELL_PHASE_INIT;
static uint32_t g_smell_phase_start_tick_ms;
static uint32_t g_smell_last_sample_count;
static uint32_t g_smell_baseline_sum;
static uint32_t g_smell_breath_sum;
static uint16_t g_smell_baseline_count;
static uint16_t g_smell_breath_count;

static char const * const g_wenzhen_keyboard_num_map[] =
{
    "1", "2", "3", LV_SYMBOL_BACKSPACE, "\n",
    "4", "5", "6", LV_SYMBOL_OK, "\n",
    "7", "8", "9", LV_SYMBOL_KEYBOARD, "\n",
    "+/-", "0", ".", LV_SYMBOL_LEFT, LV_SYMBOL_RIGHT, ""
};

static lv_buttonmatrix_ctrl_t const g_wenzhen_keyboard_num_ctrl_map[] =
{
    1, 1, 1, 2,
    1, 1, 1, LV_KEYBOARD_CTRL_BUTTON_FLAGS | 2,
    1, 1, 1, LV_KEYBOARD_CTRL_BUTTON_FLAGS | 2,
    1, 1, 1, 1, 1
};
static uint16_t g_smell_breath_peak_raw;
static bool g_smell_session_completed;
static bool g_smell_session_valid;
static bool g_smell_session_bad_breath;
static uint16_t g_smell_session_baseline_raw;
static uint16_t g_smell_session_final_raw;
static uint16_t g_smell_session_delta_raw;

/* 切诊页 */
static lv_timer_t * gp_qiezhen_timer;
static lv_obj_t * gp_qiezhen_state_card;
static lv_obj_t * gp_qiezhen_data_card;
static lv_obj_t * gp_qiezhen_hint_label;
static lv_obj_t * gp_qiezhen_start_button;
static lv_obj_t * gp_qiezhen_start_label;
static lv_obj_t * gp_qiezhen_zero_button;
static lv_obj_t * gp_qiezhen_zero_label;
static lv_obj_t * gp_qiezhen_vent_button;
static lv_obj_t * gp_qiezhen_flow_button;
static lv_obj_t * gp_qiezhen_flow_label;
static lv_obj_t * gp_qiezhen_demo_progress_bar;
static lv_obj_t * gp_qiezhen_demo_progress_label;
static char g_qiezhen_state_cache[256];
static char g_qiezhen_data_cache[768];
static char g_qiezhen_button_cache[32];
static char g_qiezhen_zero_button_cache[32];
static char g_qiezhen_flow_button_cache[32];
static char g_qiezhen_demo_progress_cache[64];
static uint32_t g_qiezhen_demo_start_ms;
static bool g_qiezhen_demo_running;
static bool g_qiezhen_demo_done;
static bool g_qiezhen_pulse_inited;
static bool g_qiezhen_board_inited;

static char const * const g_wenzhen_questions[SHIZHEN_WENZHEN_QUESTION_COUNT] =
{
    "最近会不会觉得怕冷，想多穿衣服？",
    "最近有没有发热，或感觉身上发烫？",
    "有没有一阵冷一阵热的情况？",
    "最近出汗比平时明显增多吗？",
    "不活动、也不热的时候，会自己出汗吗？",
    "晚上睡觉时会不会出汗，甚至汗湿衣服或被子？",
    "汗主要出在头上吗？",
    "手心或脚心容易出汗吗？",
    "最近有没有头痛？",
    "最近有没有胸口痛或胸闷痛？",
    "两侧肋部或胸旁会不会胀痛？",
    "胃部或肚子有没有疼痛不适？",
    "最近有没有腰痛？",
    "身上多处有没有酸痛或疼痛？",
    "最近胃口有没有变差？",
    "会不会口渴，喝水明显变多？",
    "嘴里会不会发苦？",
    "嘴里会不会没味道，或有怪味？",
    "最近睡觉困难、容易醒，或睡不踏实吗？",
    "白天会不会特别困、总想睡？",
    "小便颜色是不是偏黄，而且量少？",
    "小便颜色很淡，而且次数或尿量偏多吗？",
    "最近有没有大便干、排便困难？",
    "最近有没有大便稀、不成形或腹泻？",
};

static shizhen_wenzhen_result_t g_wenzhen_result;
static uint32_t g_wenzhen_question_index;
static bool g_wenzhen_answer_valid[SHIZHEN_WENZHEN_QUESTION_COUNT];
static wenzhen_input_field_t g_wenzhen_active_field;
static lv_obj_t * gp_wenzhen_age_ta;
static lv_obj_t * gp_wenzhen_phone_ta;
static lv_obj_t * gp_wenzhen_error_label;
static lv_obj_t * gp_wenzhen_keyboard;
static lv_obj_t * gp_wenzhen_male_button;
static lv_obj_t * gp_wenzhen_female_button;
static lv_obj_t * gp_wenzhen_progress_label;
static lv_obj_t * gp_wenzhen_progress_bar;
static lv_obj_t * gp_wenzhen_question_label;
static lv_obj_t * gp_wenzhen_yes_button;
static lv_obj_t * gp_wenzhen_no_button;
static lv_obj_t * gp_wenzhen_unknown_button;
static lv_obj_t * gp_wenzhen_prev_button;

volatile uint32_t g_shizhen_diag_preview_mode = SHIZHEN_PREVIEW_MODE_LIVE;
volatile uint32_t g_shizhen_diag_ui_fill_count;
volatile uint32_t g_shizhen_diag_ui_copy_count;
volatile uint32_t g_shizhen_diag_ui_invalidate_count;
volatile uint32_t g_shizhen_diag_ui_last_preview_sequence;
volatile uint32_t g_shizhen_diag_back_pressed_count;
volatile uint32_t g_shizhen_diag_retry_pressed_count;
volatile uint32_t g_shizhen_diag_back_clicked_count;
volatile uint32_t g_shizhen_diag_retry_clicked_count;
volatile uint32_t g_shizhen_diag_back_hotzone_count;
volatile uint32_t g_shizhen_diag_retry_hotzone_count;
volatile int32_t g_shizhen_diag_touch_x;
volatile int32_t g_shizhen_diag_touch_y;
volatile uint32_t g_shizhen_diag_touch_pressed;
volatile uint32_t g_shizhen_diag_preview_byte_swap;
volatile uintptr_t g_shizhen_diag_preview_src_addr;
volatile uint32_t g_shizhen_diag_preview_src_pixel_first;
volatile uint32_t g_shizhen_diag_preview_src_pixel_center;
volatile uint32_t g_shizhen_diag_preview_src_pixel_last;
volatile uintptr_t g_shizhen_diag_ui_buffer_addr;
volatile uintptr_t g_shizhen_diag_preview_dsc_addr;
volatile uint32_t g_shizhen_diag_preview_dsc_cf;
volatile uint32_t g_shizhen_diag_preview_dsc_w;
volatile uint32_t g_shizhen_diag_preview_dsc_h;
volatile uint32_t g_shizhen_diag_preview_dsc_stride;
volatile uint32_t g_shizhen_diag_preview_dsc_data_size;
volatile uint32_t g_shizhen_diag_preview_pixel_first;
volatile uint32_t g_shizhen_diag_preview_pixel_center;
volatile uint32_t g_shizhen_diag_preview_pixel_last;
volatile uint32_t g_shizhen_diag_panel_mode = 0U;
volatile uint32_t g_shizhen_diag_timer_count;
volatile uint32_t g_shizhen_diag_snapshot_sequence;
volatile uint32_t g_shizhen_diag_snapshot_preview_sequence;
volatile uint32_t g_shizhen_diag_snapshot_has_preview;
volatile uint32_t g_shizhen_diag_overlay_enable = 1U;
volatile uint32_t g_shizhen_diag_live_overlay_enable = 1U;
volatile uint32_t g_shizhen_diag_force_direct_overlay = 0U;
volatile uint32_t g_shizhen_diag_direct_overlay_count;
volatile uint32_t g_shizhen_diag_touch_poll_enable = 0U;
volatile uint32_t g_shizhen_diag_touch_hard_back_count;
volatile uint32_t g_shizhen_diag_touch_hard_retry_count;
volatile uint32_t g_shizhen_diag_back_rescue_hit_count;
volatile uint32_t g_shizhen_diag_timer_interval_ms;
volatile uint32_t g_shizhen_diag_timer_interval_max_ms;
volatile uint32_t g_shizhen_diag_timer_runtime_ms;
volatile uint32_t g_shizhen_diag_timer_runtime_max_ms;
volatile uint32_t g_shizhen_diag_ui_copy_ms;
volatile uint32_t g_shizhen_diag_ui_copy_max_ms;
volatile uint32_t g_shizhen_diag_ui_preview_gap_ms;
volatile uint32_t g_shizhen_diag_ui_preview_gap_max_ms;
volatile uint32_t g_shizhen_diag_countdown_label_count;
volatile uint32_t g_shizhen_diag_countdown_label_ms;
volatile uint32_t g_shizhen_diag_countdown_label_skip_count;

extern volatile int g_camera_init_ret;
extern volatile int g_camera_capture_ret;
extern volatile int g_camera_warmup_ret;
extern volatile uint32_t g_camera_warmup_index;
extern volatile uint32_t g_camera_preview_frame_count;
extern volatile uint32_t g_camera_preview_convert_count;
extern volatile uint32_t g_camera_preview_drop_count;
extern volatile int g_ceu_capture_last_error;
extern volatile int g_ov5640_xclk_open_ret;
extern volatile int g_ov5640_xclk_start_ret;
extern volatile int g_ov5640_i2c_open_ret;
extern volatile int g_ov5640_id_read_ret;
extern volatile uint32_t g_ov5640_id;
extern volatile uint32_t g_ov5640_i2c_last_event;
extern volatile uint32_t g_ov5640_i2c_lock_count;
extern volatile uint32_t g_gt911_diag_i2c_lock_count;
extern volatile uint32_t g_shared_i2c_diag_lock_count;
extern volatile uint32_t g_shared_i2c_diag_timeout_count;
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
extern volatile uint32_t g_display_diag_lvgl_flush_ms;
extern volatile uint32_t g_display_diag_lvgl_flush_max_ms;
extern volatile uint32_t g_display_diag_lvgl_flush_count;
extern volatile uint32_t g_display_diag_buffer_change_ms;
extern volatile uint32_t g_display_diag_buffer_change_max_ms;
extern volatile uint32_t g_display_diag_overlay_refresh_ms;
extern volatile uint32_t g_display_diag_overlay_refresh_max_ms;
extern volatile uint32_t g_display_diag_overlay_apply_ms;
extern volatile uint32_t g_display_diag_overlay_apply_max_ms;
extern volatile uint32_t g_display_diag_overlay_sync_ms;
extern volatile uint32_t g_display_diag_overlay_sync_max_ms;
extern volatile int32_t g_display_diag_overlay_refresh_ret;

static void shizhen_styles_init(void);
static void shizhen_show_main(void);
static void shizhen_show_home(void);
static void shizhen_show_detail(shizhen_page_t page);
static void shizhen_show_wangzhen(void);
static void shizhen_show_wenzhen(void);
static void shizhen_show_assessment(void);
static void shizhen_wenzhen_show_profile(void);
static void shizhen_wenzhen_show_question(void);
static void shizhen_flow_start_new_session(void);
static void shizhen_flow_go_next(void);
static void shizhen_flow_go_back(void);
static void shizhen_flow_show_current_step(void);
static void shizhen_main_start_event_cb(lv_event_t * p_event);
static void shizhen_entry_event_cb(lv_event_t * p_event);
static void shizhen_back_event_cb(lv_event_t * p_event);
static void shizhen_debug_home_event_cb(lv_event_t * p_event);
static void shizhen_flow_restart_event_cb(lv_event_t * p_event);
static void shizhen_smell_flow_event_cb(lv_event_t * p_event);
static void shizhen_qiezhen_flow_event_cb(lv_event_t * p_event);
static void shizhen_wenzhen_input_event_cb(lv_event_t * p_event);
static void shizhen_wenzhen_sex_event_cb(lv_event_t * p_event);
static void shizhen_wenzhen_profile_next_event_cb(lv_event_t * p_event);
static void shizhen_wenzhen_answer_event_cb(lv_event_t * p_event);
static void shizhen_wenzhen_prev_event_cb(lv_event_t * p_event);
static void shizhen_wangzhen_back_event_cb(lv_event_t * p_event);
static void shizhen_wangzhen_retry_event_cb(lv_event_t * p_event);
static void shizhen_wangzhen_timer_cb(lv_timer_t * p_timer);
static lv_obj_t * shizhen_create_button(lv_obj_t * p_parent,
                                        char const * p_text,
                                        int32_t x,
                                        int32_t y,
                                        int32_t w,
                                        int32_t h);
static lv_obj_t * shizhen_create_side_label(lv_obj_t * p_parent, int32_t y, int32_t h);
static lv_obj_t * shizhen_create_wenzhen_textarea(lv_obj_t * p_parent,
                                                  char const * p_placeholder,
                                                  int32_t x,
                                                  int32_t y,
                                                  int32_t w,
                                                  int32_t h,
                                                  uint32_t max_len,
                                                  bool one_line);
static lv_obj_t * shizhen_create_wenzhen_label(lv_obj_t * p_parent, char const * p_text, int32_t x, int32_t y);
static lv_font_t const * shizhen_wenzhen_input_font(void);
static void shizhen_cleanup_wangzhen_timer(void);
static void shizhen_wenzhen_reset_result(void);
static void shizhen_wenzhen_copy_text(char * p_dst, size_t dst_size, char const * p_src);
static bool shizhen_wenzhen_parse_age(char const * p_text, uint16_t * p_age);
static bool shizhen_wenzhen_validate_profile(void);
static void shizhen_wenzhen_create_keyboard(lv_obj_t * p_screen);
static void shizhen_wenzhen_bind_keyboard(lv_obj_t * p_textarea, wenzhen_input_field_t field);
static void shizhen_wenzhen_hide_keyboard(void);
static void shizhen_wenzhen_advance_question(void);
static void shizhen_wenzhen_update_sex_buttons(void);
static void shizhen_wenzhen_update_answer_buttons(void);
static void shizhen_wenzhen_update_question_content(void);
static void shizhen_wenzhen_set_button_selected(lv_obj_t * p_button, bool selected);
static void shizhen_assessment_build_input(shizhen_assessment_input_t * p_input);
static void shizhen_assessment_fill_pulse_features(shizhen_assessment_pulse_features_t * p_pulse);
static bool shizhen_assessment_pulse_level_score(uint8_t level,
                                                 uint32_t * p_score,
                                                 uint16_t * p_count,
                                                 pulse_collect_segment_info_t * p_info);
static void shizhen_json_writer_init(shizhen_json_writer_t * p_writer, char * p_buf, size_t size);
static void shizhen_json_append(shizhen_json_writer_t * p_writer, char const * p_format, ...);
static void shizhen_json_append_char(shizhen_json_writer_t * p_writer, char value);
static void shizhen_json_append_string(shizhen_json_writer_t * p_writer, char const * p_text);
static char const * shizhen_cloud_gender_code(char const * p_sex);
static char const * shizhen_cloud_gender_text(char const * p_sex);
static bool shizhen_cloud_build_record_json(char * p_dst,
                                            size_t dst_size,
                                            shizhen_assessment_input_t const * p_input,
                                            shizhen_assessment_report_t const * p_report);
static void shizhen_cloud_log_record_json(void);
static uint32_t shizhen_cloud_hash(char const * p_text);
static void shizhen_cloud_submit_current_record(bool json_ok);
static void shizhen_cloud_timer_cb(lv_timer_t * p_timer);
static void shizhen_cloud_update_labels(void);
static void shizhen_cloud_compact_pulse_text(char const * p_src, char * p_dst, size_t dst_size);
static void shizhen_cloud_cleanup_timer(void);
static void shizhen_cloud_reset_labels(void);
static void shizhen_cloud_reset_session_ui(void);
static bool shizhen_preview_diag_mode_enabled(void);
static bool shizhen_live_overlay_enabled(void);
static bool shizhen_live_preview_update_allowed(wangzhen_state_t state);
static bool shizhen_touch_in_rect(int32_t x, int32_t y, int32_t rx, int32_t ry, int32_t rw, int32_t rh);
static bool shizhen_touch_in_right_button(int32_t x, int32_t y, int32_t button_y);
static bool shizhen_handle_touch_hotzones(void);
static void shizhen_refresh_preview_image(void);
static void shizhen_copy_preview_frame(uint16_t const * p_src);
static fsp_err_t shizhen_submit_preview_layer_frame(uint16_t const * p_src);
static void shizhen_capture_preview_src_diag(uint16_t const * p_src);
static void shizhen_make_crop_thumbnail(uint16_t const * p_src);
static void shizhen_handle_wangzhen_back(void);
static void shizhen_handle_wangzhen_retry(void);
static void shizhen_set_wangzhen_layout(wangzhen_ui_layout_t layout);
static void shizhen_set_result_label_bounds(void);
static void shizhen_fill_preview_diag_mode(void);
static void shizhen_set_capture_overlay_boxes(bool enabled);
static void shizhen_update_preview_hint(wangzhen_snapshot_t const * p_snapshot);
static void shizhen_image_dsc_set(lv_image_dsc_t * p_dsc,
                                  uint32_t w,
                                  uint32_t h,
                                  uint16_t const * p_data);
static bool shizhen_ui_asset_load_background(shizhen_ui_asset_id_t asset_id);
static bool shizhen_ui_asset_load_qr(void);
static bool shizhen_ui_add_ospi_background(lv_obj_t * p_screen, shizhen_ui_asset_id_t asset_id);
static lv_obj_t * shizhen_create_hit_area(lv_obj_t * p_parent,
                                          int32_t x,
                                          int32_t y,
                                          int32_t w,
                                          int32_t h);
static lv_obj_t * shizhen_wenzhen_create_pure_card(lv_obj_t * p_parent,
                                                   int32_t x,
                                                   int32_t y,
                                                   int32_t w,
                                                   int32_t h);
static void shizhen_wenzhen_apply_pure_lvgl_background(lv_obj_t * p_screen, bool profile_page);
static void shizhen_wenzhen_style_pure_button(lv_obj_t * p_button, bool primary);
static void shizhen_smell_apply_pure_lvgl_background(lv_obj_t * p_screen);
static void shizhen_wangzhen_apply_pure_lvgl_background(lv_obj_t * p_screen);
static void shizhen_update_preview_diag(lv_image_dsc_t const * p_dsc);
static void shizhen_update_box_from_camera(lv_obj_t * p_box,
                                           uint32_t min_x,
                                           uint32_t min_y,
                                           uint32_t max_x,
                                           uint32_t max_y);
static void shizhen_set_overlay_box_from_camera(uint32_t index,
                                                bool enabled,
                                                uint32_t min_x,
                                                uint32_t min_y,
                                                uint32_t max_x,
                                                uint32_t max_y,
                                                uint16_t color,
                                                uint32_t border_width);
static char const * shizhen_state_text(wangzhen_state_t state);
static char const * shizhen_quality_text(int32_t score);
static char const * shizhen_result_text(char const * const labels[3], uint8_t value);
static void shizhen_keep_buttons_front(void);
static void shizhen_label_set_text_if_changed(lv_obj_t * p_label, char * p_cache, size_t cache_size, char const * p_text);
static void shizhen_update_debug_label(wangzhen_snapshot_t const * p_snapshot);

/* 闻诊页 */
static void shizhen_show_smell_panel(void);
static void shizhen_smell_timer_cb(lv_timer_t * p_timer);
static void shizhen_smell_update_panel(void);
static void shizhen_smell_debug_update(uint32_t sample_count);
static void shizhen_cleanup_smell_timer(void);
static void shizhen_format_fixed_1(float value, char * p_buf, size_t buf_size);
static void shizhen_smell_reset_measurement(void);

/* 切诊页 */
static void shizhen_show_qiezhen_panel(void);
static bool shizhen_qiezhen_demo_enabled(void);
static float shizhen_qiezhen_demo_pressure_kpa(uint8_t level);
static uint16_t shizhen_qiezhen_demo_raw(uint8_t level, uint8_t channel, uint16_t index);
static void shizhen_show_qiezhen_demo_panel(void);
static void shizhen_qiezhen_demo_timer_cb(lv_timer_t * p_timer);
static void shizhen_qiezhen_demo_update_panel(void);
static void shizhen_qiezhen_demo_start_event_cb(lv_event_t * p_event);
static void shizhen_qiezhen_timer_cb(lv_timer_t * p_timer);
static void shizhen_qiezhen_update_panel(void);
static void shizhen_cleanup_qiezhen_timer(void);
static void shizhen_qiezhen_start_event_cb(lv_event_t * p_event);
static void shizhen_qiezhen_zero_event_cb(lv_event_t * p_event);
static void shizhen_qiezhen_vent_event_cb(lv_event_t * p_event);
static void shizhen_qiezhen_pump_on_event_cb(lv_event_t * p_event);
static void shizhen_qiezhen_pump_off_event_cb(lv_event_t * p_event);
static void shizhen_qiezhen_valve_on_event_cb(lv_event_t * p_event);
static void shizhen_qiezhen_valve_off_event_cb(lv_event_t * p_event);

void shizhen_ui_init(void)
{
    shizhen_styles_init();
    cloud_sync_init();
    shizhen_wenzhen_reset_result();
    smell_collect_start();
    shizhen_flow_start_new_session();
}

void shizhen_wenzhen_get_result(shizhen_wenzhen_result_t * p_result)
{
    if (NULL == p_result)
    {
        return;
    }

    *p_result = g_wenzhen_result;
}

static void shizhen_styles_init(void)
{
    if (g_styles_ready)
    {
        return;
    }

    lv_style_init(&g_style_screen);
    lv_style_set_bg_color(&g_style_screen, lv_color_hex(0xF3F7F2));
    lv_style_set_bg_opa(&g_style_screen, LV_OPA_COVER);

    lv_style_init(&g_style_title);
    lv_style_set_text_font(&g_style_title, &ui_font_zh_24);
    lv_style_set_text_color(&g_style_title, lv_color_hex(0x1D2B24));
    lv_style_set_text_align(&g_style_title, LV_TEXT_ALIGN_CENTER);

    lv_style_init(&g_style_button);
    lv_style_set_radius(&g_style_button, 8);
    lv_style_set_bg_opa(&g_style_button, LV_OPA_COVER);
    lv_style_set_bg_color(&g_style_button, lv_color_hex(0xFFFFFF));
    lv_style_set_border_width(&g_style_button, 2);
    lv_style_set_border_color(&g_style_button, lv_color_hex(0xAFC3B4));
    lv_style_set_shadow_width(&g_style_button, 8);
    lv_style_set_shadow_opa(&g_style_button, LV_OPA_20);
    lv_style_set_shadow_ofs_y(&g_style_button, 4);

    lv_style_init(&g_style_button_pressed);
    lv_style_set_bg_color(&g_style_button_pressed, lv_color_hex(0xDCEBDD));
    lv_style_set_translate_y(&g_style_button_pressed, 2);

    lv_style_init(&g_style_button_label);
    lv_style_set_text_font(&g_style_button_label, &ui_font_zh_24);
    lv_style_set_text_color(&g_style_button_label, lv_color_hex(0x21352B));

    lv_style_init(&g_style_status);
    lv_style_set_text_font(&g_style_status, &ui_font_zh_24);
    lv_style_set_text_color(&g_style_status, lv_color_hex(0x53645A));
    lv_style_set_text_align(&g_style_status, LV_TEXT_ALIGN_CENTER);

    lv_style_init(&g_style_side);
    lv_style_set_text_font(&g_style_side, &ui_font_zh_24);
    lv_style_set_text_color(&g_style_side, lv_color_hex(0x27332C));
    lv_style_set_text_align(&g_style_side, LV_TEXT_ALIGN_LEFT);

    lv_style_init(&g_style_wenzhen_keyboard);
    lv_style_set_bg_color(&g_style_wenzhen_keyboard, lv_color_hex(0xE8EFEA));
    lv_style_set_bg_opa(&g_style_wenzhen_keyboard, LV_OPA_COVER);
    lv_style_set_border_width(&g_style_wenzhen_keyboard, 0);
    lv_style_set_shadow_width(&g_style_wenzhen_keyboard, 0);

    lv_style_init(&g_style_wenzhen_key);
    lv_style_set_radius(&g_style_wenzhen_key, 6);
    lv_style_set_bg_color(&g_style_wenzhen_key, lv_color_hex(0xFFFFFF));
    lv_style_set_bg_opa(&g_style_wenzhen_key, LV_OPA_COVER);
    lv_style_set_border_width(&g_style_wenzhen_key, 1);
    lv_style_set_border_color(&g_style_wenzhen_key, lv_color_hex(0xCBD8D0));
    lv_style_set_shadow_width(&g_style_wenzhen_key, 0);
    lv_style_set_text_color(&g_style_wenzhen_key, lv_color_hex(0x21352B));
    lv_style_set_text_font(&g_style_wenzhen_key, LV_FONT_DEFAULT);

    lv_style_init(&g_style_wenzhen_key_pressed);
    lv_style_set_bg_color(&g_style_wenzhen_key_pressed, lv_color_hex(0xFFFFFF));
    lv_style_set_bg_opa(&g_style_wenzhen_key_pressed, LV_OPA_COVER);
    lv_style_set_border_width(&g_style_wenzhen_key_pressed, 1);
    lv_style_set_border_color(&g_style_wenzhen_key_pressed, lv_color_hex(0xCBD8D0));
    lv_style_set_shadow_width(&g_style_wenzhen_key_pressed, 0);
    lv_style_set_translate_y(&g_style_wenzhen_key_pressed, 0);
    lv_style_set_transform_width(&g_style_wenzhen_key_pressed, 0);
    lv_style_set_transform_height(&g_style_wenzhen_key_pressed, 0);
    lv_style_set_color_filter_opa(&g_style_wenzhen_key_pressed, LV_OPA_TRANSP);
    lv_style_set_text_color(&g_style_wenzhen_key_pressed, lv_color_hex(0x21352B));
    lv_style_set_text_font(&g_style_wenzhen_key_pressed, LV_FONT_DEFAULT);

    lv_style_init(&g_style_preview);
    lv_style_set_radius(&g_style_preview, 0);
    lv_style_set_bg_opa(&g_style_preview, LV_OPA_COVER);
    lv_style_set_bg_color(&g_style_preview, lv_color_hex(0x0A0D0B));
    lv_style_set_border_width(&g_style_preview, 2);
    lv_style_set_border_color(&g_style_preview, lv_color_hex(0x25352D));

    lv_style_init(&g_style_roi);
    lv_style_set_bg_opa(&g_style_roi, LV_OPA_TRANSP);
    lv_style_set_border_width(&g_style_roi, 3);
    lv_style_set_border_color(&g_style_roi, lv_color_hex(0xF1C84B));

    lv_style_init(&g_style_mouth_roi);
    lv_style_set_bg_opa(&g_style_mouth_roi, LV_OPA_TRANSP);
    lv_style_set_border_width(&g_style_mouth_roi, 2);
    lv_style_set_border_color(&g_style_mouth_roi, lv_color_hex(0x2C89FF));

    lv_style_init(&g_style_bbox);
    lv_style_set_bg_opa(&g_style_bbox, LV_OPA_TRANSP);
    lv_style_set_border_width(&g_style_bbox, 3);
    lv_style_set_border_color(&g_style_bbox, lv_color_hex(0x36D16D));

    lv_style_init(&g_style_countdown);
    lv_style_set_text_font(&g_style_countdown, &ui_font_zh_36);
    lv_style_set_text_color(&g_style_countdown, lv_color_hex(0xF6D75B));
    lv_style_set_text_align(&g_style_countdown, LV_TEXT_ALIGN_CENTER);

    lv_style_init(&g_style_preview_hint);
    lv_style_set_text_font(&g_style_preview_hint, &ui_font_zh_24);
    lv_style_set_text_color(&g_style_preview_hint, lv_color_hex(0xFFFFFF));
    lv_style_set_text_align(&g_style_preview_hint, LV_TEXT_ALIGN_CENTER);
    lv_style_set_bg_opa(&g_style_preview_hint, LV_OPA_70);
    lv_style_set_bg_color(&g_style_preview_hint, lv_color_hex(0x101512));
    lv_style_set_radius(&g_style_preview_hint, 6);
    lv_style_set_pad_left(&g_style_preview_hint, 10);
    lv_style_set_pad_right(&g_style_preview_hint, 10);
    lv_style_set_pad_top(&g_style_preview_hint, 6);
    lv_style_set_pad_bottom(&g_style_preview_hint, 6);

    g_styles_ready = true;
}

static uint32_t shizhen_crc32_update(uint32_t crc, uint8_t data)
{
    crc ^= data;
    for (uint32_t bit = 0U; bit < 8U; bit++)
    {
        uint32_t const mask = 0U - (crc & 1U);
        crc = (crc >> 1U) ^ (0xEDB88320UL & mask);
    }

    return crc;
}

static uint32_t shizhen_crc32_compute(void const * p_data, size_t size)
{
    uint8_t const * p_bytes = (uint8_t const *) p_data;
    uint32_t crc = 0xFFFFFFFFUL;

    for (size_t i = 0U; i < size; i++)
    {
        crc = shizhen_crc32_update(crc, p_bytes[i]);
    }

    return crc ^ 0xFFFFFFFFUL;
}

static bool shizhen_ui_asset_ospi_open(void)
{
    fsp_err_t const err = R_OSPI_B_Open(&g_ospi1_ctrl, &g_ospi1_cfg);
    if ((FSP_SUCCESS != err) && (FSP_ERR_ALREADY_OPEN != err))
    {
        g_shizhen_ui_asset_diag_last_result = SHIZHEN_UI_ASSET_ERR_OSPI_OPEN;
        return false;
    }

    return true;
}

static bool shizhen_ui_asset_load_background(shizhen_ui_asset_id_t asset_id)
{
    uintptr_t const base = (uintptr_t) APP_UI_ASSET_OSPI_BASE;
    shizhen_ui_asset_pack_header_t const * p_header =
        (shizhen_ui_asset_pack_header_t const *) base;
    shizhen_ui_asset_entry_t const * p_entries =
        (shizhen_ui_asset_entry_t const *) (base + sizeof(shizhen_ui_asset_pack_header_t));
    shizhen_ui_asset_entry_t const * p_match = NULL;

    g_shizhen_ui_asset_diag_last_id = (uint32_t) asset_id;
    g_shizhen_ui_asset_diag_last_result = SHIZHEN_UI_ASSET_LOAD_OK;
    g_shizhen_ui_asset_diag_magic = 0U;
    g_shizhen_ui_asset_diag_count = 0U;
    g_shizhen_ui_asset_diag_crc32 = 0U;
    g_shizhen_ui_asset_diag_source_addr = 0U;
    g_shizhen_ui_asset_diag_buffer_addr = (uintptr_t) g_ui_background_buffer;

    if (g_ui_background_loaded && (asset_id == g_ui_background_loaded_id))
    {
        g_shizhen_ui_asset_diag_last_result = SHIZHEN_UI_ASSET_LOAD_OK;
        return true;
    }

    if (!shizhen_ui_asset_ospi_open())
    {
        return false;
    }

    framebuffer_cache_invalidate((void *) base, sizeof(shizhen_ui_asset_pack_header_t));
    g_shizhen_ui_asset_diag_magic = p_header->magic;
    g_shizhen_ui_asset_diag_count = p_header->entry_count;

    if (SHIZHEN_UI_ASSET_MAGIC != p_header->magic)
    {
        g_shizhen_ui_asset_diag_last_result = SHIZHEN_UI_ASSET_ERR_MAGIC;
        return false;
    }

    if ((SHIZHEN_UI_ASSET_VERSION != p_header->version) ||
        (sizeof(shizhen_ui_asset_pack_header_t) != p_header->header_size) ||
        (sizeof(shizhen_ui_asset_entry_t) != p_header->entry_size))
    {
        g_shizhen_ui_asset_diag_last_result = SHIZHEN_UI_ASSET_ERR_VERSION;
        return false;
    }

    if ((0U == p_header->entry_count) || (p_header->entry_count > 16U))
    {
        g_shizhen_ui_asset_diag_last_result = SHIZHEN_UI_ASSET_ERR_BOUNDS;
        return false;
    }

    framebuffer_cache_invalidate((void *) p_entries,
                                 p_header->entry_count * sizeof(shizhen_ui_asset_entry_t));
    for (uint32_t i = 0U; i < p_header->entry_count; i++)
    {
        if ((uint32_t) asset_id == p_entries[i].id)
        {
            p_match = &p_entries[i];
            break;
        }
    }

    if (NULL == p_match)
    {
        g_shizhen_ui_asset_diag_last_result = SHIZHEN_UI_ASSET_ERR_NOT_FOUND;
        return false;
    }

    if ((SHIZHEN_UI_ASSET_FORMAT_RGB565 != p_match->format) ||
        (0U == p_match->width) ||
        (0U == p_match->height) ||
        (APP_DISPLAY_WIDTH < p_match->width) ||
        (APP_DISPLAY_HEIGHT < p_match->height) ||
        ((p_match->width * 2U) != p_match->stride) ||
        ((p_match->stride * p_match->height) != p_match->data_size) ||
        (SHIZHEN_UI_ASSET_FULL_BG_BYTES < p_match->data_size))
    {
        g_shizhen_ui_asset_diag_last_result = SHIZHEN_UI_ASSET_ERR_FORMAT;
        return false;
    }

    if ((p_match->offset < p_header->header_size) ||
        ((uint64_t) p_match->offset + (uint64_t) p_match->data_size > (uint64_t) p_header->total_size) ||
        (p_header->total_size > APP_UI_ASSET_OSPI_WINDOW_BYTES))
    {
        g_shizhen_ui_asset_diag_last_result = SHIZHEN_UI_ASSET_ERR_BOUNDS;
        return false;
    }

    uint8_t const * p_src = (uint8_t const *) (base + p_match->offset);
    g_shizhen_ui_asset_diag_source_addr = (uintptr_t) p_src;
    framebuffer_cache_invalidate((void *) p_src, p_match->data_size);
    memcpy(g_ui_background_buffer, p_src, p_match->data_size);
    framebuffer_cache_sync(g_ui_background_buffer, p_match->data_size);

    uint32_t const crc = shizhen_crc32_compute(g_ui_background_buffer, p_match->data_size);
    g_shizhen_ui_asset_diag_crc32 = crc;
    if ((0U != p_match->crc32) && (crc != p_match->crc32))
    {
        g_shizhen_ui_asset_diag_last_result = SHIZHEN_UI_ASSET_ERR_CRC;
        return false;
    }

    lv_image_cache_drop(&g_ui_background_dsc);
    shizhen_image_dsc_set(&g_ui_background_dsc,
                          p_match->width,
                          p_match->height,
                          g_ui_background_buffer);
    g_ui_background_loaded = true;
    g_ui_background_loaded_id = asset_id;
    g_shizhen_ui_asset_diag_last_result = SHIZHEN_UI_ASSET_LOAD_OK;
    return true;
}

static bool shizhen_ui_asset_load_qr(void)
{
    uintptr_t const base = (uintptr_t) APP_UI_ASSET_OSPI_BASE;
    shizhen_ui_asset_pack_header_t const * p_header =
        (shizhen_ui_asset_pack_header_t const *) base;
    shizhen_ui_asset_entry_t const * p_entries =
        (shizhen_ui_asset_entry_t const *) (base + sizeof(shizhen_ui_asset_pack_header_t));
    shizhen_ui_asset_entry_t const * p_match = NULL;

    g_shizhen_ui_asset_diag_last_id = (uint32_t) SHIZHEN_UI_ASSET_QR;
    g_shizhen_ui_asset_diag_last_result = SHIZHEN_UI_ASSET_LOAD_OK;
    g_shizhen_ui_asset_diag_magic = 0U;
    g_shizhen_ui_asset_diag_count = 0U;
    g_shizhen_ui_asset_diag_crc32 = 0U;
    g_shizhen_ui_asset_diag_source_addr = 0U;
    g_shizhen_ui_asset_diag_buffer_addr = (uintptr_t) g_ui_qr_buffer;

    if (g_ui_qr_loaded)
    {
        g_shizhen_ui_asset_diag_last_result = SHIZHEN_UI_ASSET_LOAD_OK;
        return true;
    }

    if (!shizhen_ui_asset_ospi_open())
    {
        return false;
    }

    framebuffer_cache_invalidate((void *) base, sizeof(shizhen_ui_asset_pack_header_t));
    g_shizhen_ui_asset_diag_magic = p_header->magic;
    g_shizhen_ui_asset_diag_count = p_header->entry_count;

    if (SHIZHEN_UI_ASSET_MAGIC != p_header->magic)
    {
        g_shizhen_ui_asset_diag_last_result = SHIZHEN_UI_ASSET_ERR_MAGIC;
        return false;
    }

    if ((SHIZHEN_UI_ASSET_VERSION != p_header->version) ||
        (sizeof(shizhen_ui_asset_pack_header_t) != p_header->header_size) ||
        (sizeof(shizhen_ui_asset_entry_t) != p_header->entry_size))
    {
        g_shizhen_ui_asset_diag_last_result = SHIZHEN_UI_ASSET_ERR_VERSION;
        return false;
    }

    if ((0U == p_header->entry_count) || (p_header->entry_count > 16U))
    {
        g_shizhen_ui_asset_diag_last_result = SHIZHEN_UI_ASSET_ERR_BOUNDS;
        return false;
    }

    framebuffer_cache_invalidate((void *) p_entries,
                                 p_header->entry_count * sizeof(shizhen_ui_asset_entry_t));
    for (uint32_t i = 0U; i < p_header->entry_count; i++)
    {
        if ((uint32_t) SHIZHEN_UI_ASSET_QR == p_entries[i].id)
        {
            p_match = &p_entries[i];
            break;
        }
    }

    if (NULL == p_match)
    {
        g_shizhen_ui_asset_diag_last_result = SHIZHEN_UI_ASSET_ERR_NOT_FOUND;
        return false;
    }

    if ((SHIZHEN_UI_ASSET_FORMAT_RGB565 != p_match->format) ||
        (SHIZHEN_UI_ASSET_QR_WIDTH != p_match->width) ||
        (SHIZHEN_UI_ASSET_QR_HEIGHT != p_match->height) ||
        ((p_match->width * 2U) != p_match->stride) ||
        (SHIZHEN_UI_ASSET_QR_BYTES != p_match->data_size))
    {
        g_shizhen_ui_asset_diag_last_result = SHIZHEN_UI_ASSET_ERR_FORMAT;
        return false;
    }

    if ((p_match->offset < p_header->header_size) ||
        ((uint64_t) p_match->offset + (uint64_t) p_match->data_size > (uint64_t) p_header->total_size) ||
        (p_header->total_size > APP_UI_ASSET_OSPI_WINDOW_BYTES))
    {
        g_shizhen_ui_asset_diag_last_result = SHIZHEN_UI_ASSET_ERR_BOUNDS;
        return false;
    }

    uint8_t const * p_src = (uint8_t const *) (base + p_match->offset);
    g_shizhen_ui_asset_diag_source_addr = (uintptr_t) p_src;
    framebuffer_cache_invalidate((void *) p_src, p_match->data_size);
    memcpy(g_ui_qr_buffer, p_src, p_match->data_size);
    framebuffer_cache_sync(g_ui_qr_buffer, p_match->data_size);

    uint32_t const crc = shizhen_crc32_compute(g_ui_qr_buffer, p_match->data_size);
    g_shizhen_ui_asset_diag_crc32 = crc;
    if ((0U != p_match->crc32) && (crc != p_match->crc32))
    {
        g_shizhen_ui_asset_diag_last_result = SHIZHEN_UI_ASSET_ERR_CRC;
        return false;
    }

    lv_image_cache_drop(&g_ui_qr_dsc);
    shizhen_image_dsc_set(&g_ui_qr_dsc,
                          SHIZHEN_UI_ASSET_QR_WIDTH,
                          SHIZHEN_UI_ASSET_QR_HEIGHT,
                          g_ui_qr_buffer);
    g_ui_qr_loaded = true;
    g_shizhen_ui_asset_diag_last_result = SHIZHEN_UI_ASSET_LOAD_OK;
    return true;
}

static bool shizhen_ui_add_ospi_background(lv_obj_t * p_screen, shizhen_ui_asset_id_t asset_id)
{
    if (!shizhen_ui_asset_load_background(asset_id))
    {
        return false;
    }

    lv_obj_t * p_bg = lv_image_create(p_screen);
    lv_image_set_src(p_bg, &g_ui_background_dsc);
    lv_obj_set_pos(p_bg, 0, 0);
    lv_obj_clear_flag(p_bg, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(p_bg, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_move_background(p_bg);
    return true;
}

static lv_obj_t * shizhen_create_hit_area(lv_obj_t * p_parent,
                                          int32_t x,
                                          int32_t y,
                                          int32_t w,
                                          int32_t h)
{
    lv_obj_t * p_obj = lv_obj_create(p_parent);
    lv_obj_remove_style_all(p_obj);
    lv_obj_set_pos(p_obj, x, y);
    lv_obj_set_size(p_obj, w, h);
    lv_obj_set_style_bg_opa(p_obj, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(p_obj, 0, 0);
    lv_obj_add_flag(p_obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(p_obj, LV_OBJ_FLAG_SCROLLABLE);
    return p_obj;
}

static lv_obj_t * shizhen_wenzhen_create_pure_card(lv_obj_t * p_parent,
                                                   int32_t x,
                                                   int32_t y,
                                                   int32_t w,
                                                   int32_t h)
{
    lv_obj_t * p_card = lv_obj_create(p_parent);
    lv_obj_remove_style_all(p_card);
    lv_obj_set_pos(p_card, x, y);
    lv_obj_set_size(p_card, w, h);
    lv_obj_set_style_radius(p_card, 8, 0);
    lv_obj_set_style_bg_color(p_card, lv_color_hex(0xFFFCF4), 0);
    lv_obj_set_style_bg_opa(p_card, LV_OPA_90, 0);
    lv_obj_set_style_border_width(p_card, 1, 0);
    lv_obj_set_style_border_color(p_card, lv_color_hex(0xD8C7A8), 0);
    lv_obj_set_style_shadow_width(p_card, 8, 0);
    lv_obj_set_style_shadow_color(p_card, lv_color_hex(0xC7B99A), 0);
    lv_obj_set_style_shadow_opa(p_card, LV_OPA_20, 0);
    lv_obj_clear_flag(p_card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(p_card, LV_OBJ_FLAG_SCROLLABLE);
    return p_card;
}

static void shizhen_wenzhen_apply_pure_lvgl_background(lv_obj_t * p_screen, bool profile_page)
{
    lv_obj_set_style_bg_color(p_screen, lv_color_hex(0xF7F1E6), 0);
    lv_obj_set_style_bg_opa(p_screen, LV_OPA_COVER, 0);

    lv_obj_t * p_top = shizhen_wenzhen_create_pure_card(p_screen, 34, 24, 956, 104);
    lv_obj_set_style_bg_color(p_top, lv_color_hex(0xFCF7EC), 0);

    lv_obj_t * p_line = lv_obj_create(p_screen);
    lv_obj_remove_style_all(p_line);
    lv_obj_set_pos(p_line, 226, 98);
    lv_obj_set_size(p_line, 572, 2);
    lv_obj_set_style_bg_color(p_line, lv_color_hex(0xC7A56A), 0);
    lv_obj_set_style_bg_opa(p_line, LV_OPA_70, 0);
    lv_obj_clear_flag(p_line, LV_OBJ_FLAG_SCROLLABLE);

    if (profile_page)
    {
        (void) shizhen_wenzhen_create_pure_card(p_screen, 82, 142, 860, 246);
        lv_obj_t * p_flow = shizhen_wenzhen_create_pure_card(p_screen, 82, 420, 860, 104);
        lv_obj_set_style_bg_color(p_flow, lv_color_hex(0xF3E9D8), 0);
    }
    else
    {
        lv_obj_t * p_question = shizhen_wenzhen_create_pure_card(p_screen, 80, 148, 864, 160);
        lv_obj_set_style_bg_color(p_question, lv_color_hex(0xFFFDF7), 0);
        (void) shizhen_wenzhen_create_pure_card(p_screen, 108, 330, 808, 104);
        (void) shizhen_wenzhen_create_pure_card(p_screen, 348, 486, 328, 80);
    }
}

static void shizhen_wenzhen_style_pure_button(lv_obj_t * p_button, bool primary)
{
    if ((NULL == p_button) || !lv_obj_is_valid(p_button))
    {
        return;
    }

    lv_obj_set_style_radius(p_button, 8, 0);
    lv_obj_set_style_bg_color(p_button, lv_color_hex(primary ? 0x2F684A : 0xFFFCF4), 0);
    lv_obj_set_style_border_width(p_button, 1, 0);
    lv_obj_set_style_border_color(p_button, lv_color_hex(primary ? 0x2F684A : 0xBDAF91), 0);
    lv_obj_set_style_shadow_width(p_button, 4, 0);
    lv_obj_set_style_shadow_color(p_button, lv_color_hex(0xBAAA8A), 0);
    lv_obj_set_style_shadow_opa(p_button, LV_OPA_20, 0);

    lv_obj_t * p_label = lv_obj_get_child(p_button, 0);
    if ((NULL != p_label) && lv_obj_is_valid(p_label))
    {
        lv_obj_set_style_text_color(p_label, lv_color_hex(primary ? 0xFFFFFF : 0x21352B), 0);
    }
}

static void shizhen_smell_apply_pure_lvgl_background(lv_obj_t * p_screen)
{
    lv_obj_set_style_bg_color(p_screen, lv_color_hex(0xF7F1E6), 0);
    lv_obj_set_style_bg_opa(p_screen, LV_OPA_COVER, 0);

    lv_obj_t * p_top = shizhen_wenzhen_create_pure_card(p_screen, 34, 24, 956, 104);
    lv_obj_set_style_bg_color(p_top, lv_color_hex(0xFCF7EC), 0);

    lv_obj_t * p_line = lv_obj_create(p_screen);
    lv_obj_remove_style_all(p_line);
    lv_obj_set_pos(p_line, 226, 98);
    lv_obj_set_size(p_line, 572, 2);
    lv_obj_set_style_bg_color(p_line, lv_color_hex(0xC7A56A), 0);
    lv_obj_set_style_bg_opa(p_line, LV_OPA_70, 0);
    lv_obj_clear_flag(p_line, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t * p_device = lv_label_create(p_screen);
    lv_obj_add_style(p_device, &g_style_side, 0);
    lv_obj_set_style_text_align(p_device, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(p_device, lv_color_hex(0x2F684A), 0);
    lv_obj_set_style_bg_color(p_device, lv_color_hex(0xF1E4CF), 0);
    lv_obj_set_style_bg_opa(p_device, LV_OPA_90, 0);
    lv_obj_set_style_radius(p_device, 18, 0);
    lv_obj_set_style_pad_top(p_device, 6, 0);
    lv_obj_set_style_pad_bottom(p_device, 6, 0);
    lv_label_set_text(p_device, "设备连接正常");
    lv_obj_set_pos(p_device, 778, 58);
    lv_obj_set_size(p_device, 170, 36);
}

static void shizhen_wangzhen_apply_pure_lvgl_background(lv_obj_t * p_screen)
{
    lv_obj_set_style_bg_color(p_screen, lv_color_hex(0xF7F1E6), 0);
    lv_obj_set_style_bg_opa(p_screen, LV_OPA_COVER, 0);

    lv_obj_t * p_preview_card = shizhen_wenzhen_create_pure_card(p_screen, 12, 10, 776, 580);
    lv_obj_set_style_bg_color(p_preview_card, lv_color_hex(0xFCF7EC), 0);

    lv_obj_t * p_side_top = shizhen_wenzhen_create_pure_card(p_screen, 782, 14, 232, 198);
    lv_obj_set_style_bg_color(p_side_top, lv_color_hex(0xFFFDF7), 0);

    lv_obj_t * p_side_mid = shizhen_wenzhen_create_pure_card(p_screen, 782, 220, 232, 118);
    lv_obj_set_style_bg_color(p_side_mid, lv_color_hex(0xFFFDF7), 0);

    lv_obj_t * p_title = lv_label_create(p_screen);
    lv_obj_add_style(p_title, &g_style_side, 0);
    lv_obj_set_style_text_color(p_title, lv_color_hex(0x2F684A), 0);
    lv_obj_set_style_text_align(p_title, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(p_title, "望诊采集");
    lv_obj_set_pos(p_title, 806, 32);
    lv_obj_set_size(p_title, 180, 32);
}

static void shizhen_flow_start_new_session(void)
{
    shizhen_cleanup_wangzhen_timer();
    shizhen_cleanup_smell_timer();
    shizhen_cleanup_qiezhen_timer();
    shizhen_cloud_cleanup_timer();
    (void) wangzhen_stop();

    shizhen_wenzhen_reset_result();
    shizhen_smell_reset_measurement();
    g_assessment_wang_valid = false;
    memset(&g_assessment_input_cache, 0, sizeof(g_assessment_input_cache));
    memset(&g_assessment_report, 0, sizeof(g_assessment_report));
    g_assessment_tab_index = SHIZHEN_ASSESSMENT_TAB_CONCLUSION;
    g_shizhen_cloud_record_hash = 0U;
    shizhen_cloud_reset_session_ui();
    g_shizhen_flow_debug_mode = false;
    g_shizhen_flow_step = SHIZHEN_FLOW_MAIN;
    shizhen_flow_show_current_step();
}

static void shizhen_flow_go_next(void)
{
    if (SHIZHEN_FLOW_MAIN == g_shizhen_flow_step)
    {
        g_shizhen_flow_step = SHIZHEN_FLOW_PROFILE;
    }
    else if (SHIZHEN_FLOW_PROFILE == g_shizhen_flow_step)
    {
        g_shizhen_flow_step = SHIZHEN_FLOW_WANG;
    }
    else if (SHIZHEN_FLOW_WANG == g_shizhen_flow_step)
    {
        g_shizhen_flow_step = SHIZHEN_FLOW_SMELL;
    }
    else if (SHIZHEN_FLOW_SMELL == g_shizhen_flow_step)
    {
        g_shizhen_flow_step = SHIZHEN_FLOW_ASK;
    }
    else if (SHIZHEN_FLOW_ASK == g_shizhen_flow_step)
    {
        g_shizhen_flow_step = SHIZHEN_FLOW_QIE;
    }
    else if (SHIZHEN_FLOW_QIE == g_shizhen_flow_step)
    {
        g_assessment_tab_index = SHIZHEN_ASSESSMENT_TAB_CONCLUSION;
        shizhen_cloud_reset_session_ui();
        g_shizhen_flow_step = SHIZHEN_FLOW_REPORT;
    }
    else
    {
        g_shizhen_flow_step = SHIZHEN_FLOW_MAIN;
    }

    shizhen_flow_show_current_step();
}

static void shizhen_flow_go_back(void)
{
    if (g_shizhen_flow_debug_mode)
    {
        shizhen_show_home();
        return;
    }

    if (SHIZHEN_FLOW_PROFILE == g_shizhen_flow_step)
    {
        g_shizhen_flow_step = SHIZHEN_FLOW_MAIN;
    }
    else if (SHIZHEN_FLOW_WANG == g_shizhen_flow_step)
    {
        g_shizhen_flow_step = SHIZHEN_FLOW_PROFILE;
    }
    else if (SHIZHEN_FLOW_SMELL == g_shizhen_flow_step)
    {
        g_shizhen_flow_step = SHIZHEN_FLOW_WANG;
    }
    else if (SHIZHEN_FLOW_ASK == g_shizhen_flow_step)
    {
        g_shizhen_flow_step = SHIZHEN_FLOW_SMELL;
    }
    else if (SHIZHEN_FLOW_QIE == g_shizhen_flow_step)
    {
        g_shizhen_flow_step = SHIZHEN_FLOW_ASK;
    }
    else if (SHIZHEN_FLOW_REPORT == g_shizhen_flow_step)
    {
        g_shizhen_flow_step = SHIZHEN_FLOW_QIE;
    }
    else
    {
        g_shizhen_flow_step = SHIZHEN_FLOW_MAIN;
    }

    shizhen_flow_show_current_step();
}

static void shizhen_flow_show_current_step(void)
{
    if (SHIZHEN_FLOW_MAIN == g_shizhen_flow_step)
    {
        shizhen_show_main();
    }
    else if (SHIZHEN_FLOW_PROFILE == g_shizhen_flow_step)
    {
        shizhen_cleanup_wangzhen_timer();
        shizhen_cleanup_smell_timer();
        shizhen_cleanup_qiezhen_timer();
        shizhen_wenzhen_show_profile();
    }
    else if (SHIZHEN_FLOW_WANG == g_shizhen_flow_step)
    {
        shizhen_show_wangzhen();
    }
    else if (SHIZHEN_FLOW_SMELL == g_shizhen_flow_step)
    {
        shizhen_show_detail(SHIZHEN_PAGE_WEN_SMELL);
    }
    else if (SHIZHEN_FLOW_ASK == g_shizhen_flow_step)
    {
        shizhen_cleanup_wangzhen_timer();
        shizhen_cleanup_smell_timer();
        shizhen_cleanup_qiezhen_timer();
        shizhen_wenzhen_hide_keyboard();
        g_wenzhen_question_index = 0U;
        shizhen_wenzhen_show_question();
    }
    else if (SHIZHEN_FLOW_QIE == g_shizhen_flow_step)
    {
        shizhen_show_detail(SHIZHEN_PAGE_QIE);
    }
    else
    {
        shizhen_show_assessment();
    }
}

static void shizhen_show_main(void)
{
    shizhen_cleanup_wangzhen_timer();
    shizhen_cleanup_smell_timer();
    shizhen_cleanup_qiezhen_timer();

    lv_obj_t * p_screen = lv_scr_act();
    lv_obj_clean(p_screen);
    shizhen_cloud_reset_labels();
    lv_obj_add_style(p_screen, &g_style_screen, 0);

    bool const has_bg = shizhen_ui_add_ospi_background(p_screen, SHIZHEN_UI_ASSET_MAIN_BG);
    if (has_bg)
    {
        lv_obj_t * p_start_hit = shizhen_create_hit_area(p_screen, 230, 490, 570, 58);
        lv_obj_add_event_cb(p_start_hit, shizhen_main_start_event_cb, LV_EVENT_CLICKED, NULL);

        lv_obj_t * p_debug = shizhen_create_button(p_screen, "单项调试", 842, 520, 140, 46);
        lv_obj_set_style_bg_opa(p_debug, LV_OPA_40, 0);
        lv_obj_set_style_shadow_width(p_debug, 0, 0);
        lv_obj_add_event_cb(p_debug, shizhen_debug_home_event_cb, LV_EVENT_CLICKED, NULL);
    }
    else
    {
        lv_obj_t * p_title = lv_label_create(p_screen);
        lv_obj_add_style(p_title, &g_style_title, 0);
        lv_label_set_text(p_title, "中医四诊\n智能交互系统");
        lv_label_set_long_mode(p_title, LV_LABEL_LONG_WRAP);
        lv_obj_set_width(p_title, 520);
        lv_obj_align(p_title, LV_ALIGN_TOP_MID, 0, 58);

        lv_obj_t * p_wang = shizhen_create_button(p_screen, "望", 92, 238, 178, 132);
        lv_obj_t * p_smell = shizhen_create_button(p_screen, "闻", 316, 238, 178, 132);
        lv_obj_t * p_ask = shizhen_create_button(p_screen, "问", 540, 238, 178, 132);
        lv_obj_t * p_qie = shizhen_create_button(p_screen, "切", 764, 238, 178, 132);
        lv_obj_clear_flag(p_wang, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(p_smell, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(p_ask, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(p_qie, LV_OBJ_FLAG_CLICKABLE);

        lv_obj_t * p_start = shizhen_create_button(p_screen, "开始四诊", 332, 486, 360, 72);
        lv_obj_add_event_cb(p_start, shizhen_main_start_event_cb, LV_EVENT_CLICKED, NULL);

        lv_obj_t * p_debug = shizhen_create_button(p_screen, "单项调试", 36, 510, 160, 52);
        lv_obj_add_event_cb(p_debug, shizhen_debug_home_event_cb, LV_EVENT_CLICKED, NULL);
    }
}

static void shizhen_show_home(void)
{
    shizhen_cleanup_wangzhen_timer();
    shizhen_cleanup_smell_timer();
    shizhen_cleanup_qiezhen_timer();

    lv_obj_t * p_screen = lv_scr_act();
    lv_obj_clean(p_screen);
    shizhen_cloud_reset_labels();
    lv_obj_add_style(p_screen, &g_style_screen, 0);

    lv_obj_t * p_title = lv_label_create(p_screen);
    lv_obj_add_style(p_title, &g_style_title, 0);
    lv_label_set_text(p_title, "单项调试");
    lv_obj_set_width(p_title, 520);
    lv_obj_align(p_title, LV_ALIGN_TOP_MID, 0, 42);

    lv_obj_t * p_back = shizhen_create_button(p_screen, "返回流程", 36, 28, 170, 56);
    lv_obj_add_event_cb(p_back, shizhen_flow_restart_event_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t * p_wang = shizhen_create_button(p_screen, "望诊", 112, 150, 360, 145);
    lv_obj_add_event_cb(p_wang, shizhen_entry_event_cb, LV_EVENT_CLICKED, (void *) (uintptr_t) SHIZHEN_PAGE_WANG);

    lv_obj_t * p_qie = shizhen_create_button(p_screen, "切诊", 552, 150, 360, 145);
    lv_obj_add_event_cb(p_qie, shizhen_entry_event_cb, LV_EVENT_CLICKED, (void *) (uintptr_t) SHIZHEN_PAGE_QIE);

    lv_obj_t * p_wen_smell = shizhen_create_button(p_screen, "闻诊", 112, 355, 360, 145);
    lv_obj_add_event_cb(p_wen_smell, shizhen_entry_event_cb, LV_EVENT_CLICKED, (void *) (uintptr_t) SHIZHEN_PAGE_WEN_SMELL);

    lv_obj_t * p_wen_ask = shizhen_create_button(p_screen, "问诊", 552, 355, 360, 145);
    lv_obj_add_event_cb(p_wen_ask, shizhen_entry_event_cb, LV_EVENT_CLICKED, (void *) (uintptr_t) SHIZHEN_PAGE_WEN_ASK);

    lv_obj_t * p_report = shizhen_create_button(p_screen, "综合报告", 332, 518, 360, 60);
    lv_obj_add_event_cb(p_report, shizhen_entry_event_cb, LV_EVENT_CLICKED, (void *) (uintptr_t) SHIZHEN_PAGE_REPORT);

    lv_obj_invalidate(p_screen);
}

static void shizhen_show_detail(shizhen_page_t page)
{
    static char const * const page_titles[] =
    {
        "望诊",
        "切诊",
        "闻诊",
        "问诊",
        "综合报告",
    };
    char status_text[384];

    shizhen_cleanup_wangzhen_timer();
    shizhen_cleanup_smell_timer();
    shizhen_cleanup_qiezhen_timer();

    lv_obj_t * p_screen = lv_scr_act();
    lv_obj_clean(p_screen);
    lv_obj_add_style(p_screen, &g_style_screen, 0);
    bool const use_smell_background =
        (SHIZHEN_PAGE_WEN_SMELL == page) &&
        (!SHIZHEN_SMELL_PURE_LVGL_TEST) &&
        shizhen_ui_add_ospi_background(p_screen, SHIZHEN_UI_ASSET_SMELL_BG);
    if (SHIZHEN_PAGE_WEN_SMELL == page)
    {
        g_smell_background_active = use_smell_background;
        if (SHIZHEN_SMELL_PURE_LVGL_TEST)
        {
            shizhen_smell_apply_pure_lvgl_background(p_screen);
        }
    }

    lv_obj_t * p_back = use_smell_background ?
        shizhen_create_hit_area(p_screen, 10, 18, 132, 52) :
        shizhen_create_button(p_screen, "返回", 36, 34, 160, 72);
    if ((SHIZHEN_PAGE_WEN_SMELL == page) && SHIZHEN_SMELL_PURE_LVGL_TEST)
    {
        lv_obj_set_pos(p_back, 52, 44);
        lv_obj_set_size(p_back, 132, 52);
        shizhen_wenzhen_style_pure_button(p_back, false);
    }
    lv_obj_add_event_cb(p_back, shizhen_back_event_cb, LV_EVENT_CLICKED, NULL);

    if (!use_smell_background)
    {
        lv_obj_t * p_title = lv_label_create(p_screen);
        lv_obj_add_style(p_title, &g_style_title, 0);
        lv_label_set_text(p_title, page_titles[(uint32_t) page]);
        lv_obj_set_width(p_title, 420);
        lv_obj_align(p_title,
                     LV_ALIGN_TOP_MID,
                     0,
                     ((SHIZHEN_PAGE_WEN_SMELL == page) && SHIZHEN_SMELL_PURE_LVGL_TEST) ? 42 : 58);
    }

    if (SHIZHEN_PAGE_WEN_SMELL == page)
    {
        shizhen_show_smell_panel();
    }
    else if (SHIZHEN_PAGE_QIE == page)
    {
        shizhen_show_qiezhen_panel();
    }
    else
    {
        lv_obj_t * p_status = lv_label_create(p_screen);
        lv_obj_add_style(p_status, &g_style_status, 0);
        lv_label_set_long_mode(p_status, LV_LABEL_LONG_WRAP);
        (void) snprintf(status_text, sizeof(status_text), "待接入");
        lv_label_set_text(p_status, status_text);
        lv_obj_set_width(p_status, 760);
        lv_obj_align(p_status, LV_ALIGN_CENTER, 0, 20);
    }

    lv_obj_invalidate(p_screen);
}

static void shizhen_show_wenzhen(void)
{
    shizhen_cleanup_wangzhen_timer();
    shizhen_cleanup_smell_timer();
    shizhen_cleanup_qiezhen_timer();
    shizhen_wenzhen_show_profile();
}

static void shizhen_wenzhen_show_profile(void)
{
    lv_obj_t * p_screen = lv_scr_act();
    lv_obj_clean(p_screen);
    lv_obj_add_style(p_screen, &g_style_screen, 0);
    if (SHIZHEN_WENZHEN_PURE_LVGL_TEST)
    {
        shizhen_wenzhen_apply_pure_lvgl_background(p_screen, true);
    }
    else
    {
        (void) shizhen_ui_add_ospi_background(p_screen, SHIZHEN_UI_ASSET_WANG_ASK_BG);
    }

    if (g_shizhen_flow_debug_mode)
    {
        lv_obj_t * p_back = shizhen_create_button(p_screen,
                                                  "返回",
                                                  SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 52 : 36,
                                                  SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 44 : 28,
                                                  SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 132 : 142,
                                                  SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 52 : 60);
        if (SHIZHEN_WENZHEN_PURE_LVGL_TEST)
        {
            shizhen_wenzhen_style_pure_button(p_back, false);
        }
        lv_obj_add_event_cb(p_back, shizhen_back_event_cb, LV_EVENT_CLICKED, NULL);
    }

    lv_obj_t * p_title = lv_label_create(p_screen);
    lv_obj_add_style(p_title, &g_style_title, 0);
    lv_label_set_text(p_title, g_shizhen_flow_debug_mode ? "问诊" : "个人信息");
    lv_obj_set_width(p_title, 260);
    lv_obj_align(p_title, LV_ALIGN_TOP_MID, 0, SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 42 : 36);

    lv_obj_t * p_hint = lv_label_create(p_screen);
    lv_obj_add_style(p_hint, &g_style_side, 0);
    lv_obj_set_style_text_align(p_hint, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(p_hint, "请先填写基本信息");
    lv_obj_set_width(p_hint, 360);
    lv_obj_align(p_hint, LV_ALIGN_TOP_MID, 0, SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 106 : 92);

    int32_t const label_x_left = SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 158 : 150;
    int32_t const age_y = SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 184 : 156;
    int32_t const field_y = SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 166 : 140;
    int32_t const sex_label_x = SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 548 : 520;

    (void) shizhen_create_wenzhen_label(p_screen, "年龄", label_x_left, age_y);
    gp_wenzhen_age_ta = shizhen_create_wenzhen_textarea(p_screen,
                                                        "岁",
                                                        SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 246 : 230,
                                                        field_y,
                                                        180,
                                                        64,
                                                        WENZHEN_AGE_MAX_CHARS,
                                                        true);
    lv_textarea_set_accepted_chars(gp_wenzhen_age_ta, "0123456789");
    if (g_wenzhen_result.age > 0U)
    {
        char age_text[8];
        (void) snprintf(age_text, sizeof(age_text), "%u", (unsigned int) g_wenzhen_result.age);
        lv_textarea_set_text(gp_wenzhen_age_ta, age_text);
    }
    lv_obj_add_event_cb(gp_wenzhen_age_ta,
                        shizhen_wenzhen_input_event_cb,
                        LV_EVENT_FOCUSED,
                        (void *) (uintptr_t) WENZHEN_INPUT_AGE);
    lv_obj_add_event_cb(gp_wenzhen_age_ta,
                        shizhen_wenzhen_input_event_cb,
                        LV_EVENT_CLICKED,
                        (void *) (uintptr_t) WENZHEN_INPUT_AGE);
    lv_obj_add_event_cb(gp_wenzhen_age_ta,
                        shizhen_wenzhen_input_event_cb,
                        LV_EVENT_READY,
                        (void *) (uintptr_t) WENZHEN_INPUT_AGE);

    (void) shizhen_create_wenzhen_label(p_screen, "性别", sex_label_x, age_y);
    gp_wenzhen_male_button = shizhen_create_button(p_screen,
                                                   "男",
                                                   SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 628 : 600,
                                                   field_y,
                                                   96,
                                                   64);
    if (SHIZHEN_WENZHEN_PURE_LVGL_TEST)
    {
        shizhen_wenzhen_style_pure_button(gp_wenzhen_male_button, false);
    }
    lv_obj_add_event_cb(gp_wenzhen_male_button, shizhen_wenzhen_sex_event_cb, LV_EVENT_CLICKED, "男");
    gp_wenzhen_female_button = shizhen_create_button(p_screen,
                                                     "女",
                                                     SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 752 : 724,
                                                     field_y,
                                                     96,
                                                     64);
    if (SHIZHEN_WENZHEN_PURE_LVGL_TEST)
    {
        shizhen_wenzhen_style_pure_button(gp_wenzhen_female_button, false);
    }
    lv_obj_add_event_cb(gp_wenzhen_female_button, shizhen_wenzhen_sex_event_cb, LV_EVENT_CLICKED, "女");
    shizhen_wenzhen_update_sex_buttons();

    (void) shizhen_create_wenzhen_label(p_screen, "电话", label_x_left, SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 274 : 250);
    gp_wenzhen_phone_ta = shizhen_create_wenzhen_textarea(p_screen,
                                                          "必填，11位",
                                                          SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 246 : 230,
                                                          SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 256 : 234,
                                                          SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 420 : 360,
                                                          64,
                                                          WENZHEN_PHONE_MAX_CHARS,
                                                          true);
    lv_textarea_set_accepted_chars(gp_wenzhen_phone_ta, "0123456789");
    lv_textarea_set_text(gp_wenzhen_phone_ta, g_wenzhen_result.phone);
    lv_obj_add_event_cb(gp_wenzhen_phone_ta,
                        shizhen_wenzhen_input_event_cb,
                        LV_EVENT_FOCUSED,
                        (void *) (uintptr_t) WENZHEN_INPUT_PHONE);
    lv_obj_add_event_cb(gp_wenzhen_phone_ta,
                        shizhen_wenzhen_input_event_cb,
                        LV_EVENT_CLICKED,
                        (void *) (uintptr_t) WENZHEN_INPUT_PHONE);
    lv_obj_add_event_cb(gp_wenzhen_phone_ta,
                        shizhen_wenzhen_input_event_cb,
                        LV_EVENT_READY,
                        (void *) (uintptr_t) WENZHEN_INPUT_PHONE);

    gp_wenzhen_error_label = lv_label_create(p_screen);
    lv_obj_add_style(gp_wenzhen_error_label, &g_style_side, 0);
    lv_obj_set_style_text_color(gp_wenzhen_error_label, lv_color_hex(0xA33A2A), 0);
    lv_label_set_long_mode(gp_wenzhen_error_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_pos(gp_wenzhen_error_label,
                   SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 246 : 230,
                   SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 338 : 322);
    lv_obj_set_size(gp_wenzhen_error_label, 560, 38);
    lv_label_set_text(gp_wenzhen_error_label, "");

    lv_obj_t * p_next = shizhen_create_button(p_screen,
                                              g_shizhen_flow_debug_mode ? "开始问诊" : "下一步：望诊",
                                              SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 706 : 700,
                                              SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 304 : 316,
                                              SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 190 : 196,
                                              66);
    if (SHIZHEN_WENZHEN_PURE_LVGL_TEST)
    {
        shizhen_wenzhen_style_pure_button(p_next, true);
    }
    lv_obj_add_event_cb(p_next, shizhen_wenzhen_profile_next_event_cb, LV_EVENT_CLICKED, NULL);

    if (!g_shizhen_flow_debug_mode)
    {
        lv_obj_t * p_debug = shizhen_create_button(p_screen,
                                                   "单项调试",
                                                   SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 706 : 700,
                                                   SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 392 : 390,
                                                   196,
                                                   54);
        if (SHIZHEN_WENZHEN_PURE_LVGL_TEST)
        {
            shizhen_wenzhen_style_pure_button(p_debug, false);
        }
        lv_obj_add_event_cb(p_debug, shizhen_debug_home_event_cb, LV_EVENT_CLICKED, NULL);
    }

    if (SHIZHEN_WENZHEN_PURE_LVGL_TEST)
    {
        lv_obj_t * p_flow_title = lv_label_create(p_screen);
        lv_obj_add_style(p_flow_title, &g_style_side, 0);
        lv_obj_set_style_text_color(p_flow_title, lv_color_hex(0x2F684A), 0);
        lv_label_set_text(p_flow_title, "流程提示");
        lv_obj_set_pos(p_flow_title, 136, 438);
        lv_obj_set_size(p_flow_title, 160, 30);

        lv_obj_t * p_flow_body = lv_label_create(p_screen);
        lv_obj_add_style(p_flow_body, &g_style_side, 0);
        lv_obj_set_style_text_color(p_flow_body, lv_color_hex(0x5A5144), 0);
        lv_label_set_long_mode(p_flow_body, LV_LABEL_LONG_WRAP);
        lv_label_set_text(p_flow_body, "填写后依次完成：望诊  ->  闻诊  ->  问诊  ->  切诊，最后生成综合报告。");
        lv_obj_set_pos(p_flow_body, 136, 474);
        lv_obj_set_size(p_flow_body, 720, 44);
    }

    shizhen_wenzhen_create_keyboard(p_screen);
}
static void shizhen_wenzhen_create_keyboard(lv_obj_t * p_screen)
{
    gp_wenzhen_keyboard = lv_keyboard_create(p_screen);
    lv_obj_set_size(gp_wenzhen_keyboard, 1024, WENZHEN_KEYBOARD_H);
    lv_obj_align(gp_wenzhen_keyboard, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_add_flag(gp_wenzhen_keyboard, LV_OBJ_FLAG_USER_1);
    lv_obj_add_style(gp_wenzhen_keyboard, &g_style_wenzhen_keyboard, 0);
    lv_obj_add_style(gp_wenzhen_keyboard, &g_style_wenzhen_key, LV_PART_ITEMS);
    lv_obj_add_style(gp_wenzhen_keyboard, &g_style_wenzhen_key_pressed, LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_keyboard_set_map(gp_wenzhen_keyboard,
                        LV_KEYBOARD_MODE_NUMBER,
                        (char const **) g_wenzhen_keyboard_num_map,
                        (lv_buttonmatrix_ctrl_t *) g_wenzhen_keyboard_num_ctrl_map);
    lv_keyboard_set_mode(gp_wenzhen_keyboard, LV_KEYBOARD_MODE_NUMBER);
    lv_keyboard_set_popovers(gp_wenzhen_keyboard, false);
    lv_buttonmatrix_clear_button_ctrl_all(gp_wenzhen_keyboard, LV_BUTTONMATRIX_CTRL_POPOVER);
    lv_obj_add_flag(gp_wenzhen_keyboard, LV_OBJ_FLAG_HIDDEN);
}
static void shizhen_wenzhen_show_question(void)
{
    lv_obj_t * p_screen = lv_scr_act();
    lv_obj_clean(p_screen);
    lv_obj_add_style(p_screen, &g_style_screen, 0);
    shizhen_wenzhen_hide_keyboard();
    if (SHIZHEN_WENZHEN_PURE_LVGL_TEST)
    {
        shizhen_wenzhen_apply_pure_lvgl_background(p_screen, false);
    }
    else
    {
        (void) shizhen_ui_add_ospi_background(p_screen, SHIZHEN_UI_ASSET_WANG_ASK_BG);
    }

    lv_obj_t * p_back = shizhen_create_button(p_screen,
                                              "返回",
                                              SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 52 : 36,
                                              SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 44 : 28,
                                              SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 132 : 142,
                                              SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 52 : 60);
    if (SHIZHEN_WENZHEN_PURE_LVGL_TEST)
    {
        shizhen_wenzhen_style_pure_button(p_back, false);
    }
    lv_obj_add_event_cb(p_back, shizhen_back_event_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t * p_title = lv_label_create(p_screen);
    lv_obj_add_style(p_title, &g_style_title, 0);
    lv_label_set_text(p_title, "问诊");
    lv_obj_set_width(p_title, 260);
    lv_obj_align(p_title, LV_ALIGN_TOP_MID, 0, SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 42 : 36);

    gp_wenzhen_progress_label = lv_label_create(p_screen);
    lv_obj_add_style(gp_wenzhen_progress_label, &g_style_side, 0);
    lv_obj_set_style_text_align(gp_wenzhen_progress_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(gp_wenzhen_progress_label, SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 160 : 220);
    if (SHIZHEN_WENZHEN_PURE_LVGL_TEST)
    {
        lv_obj_set_pos(gp_wenzhen_progress_label, 752, 58);
        lv_obj_set_style_bg_color(gp_wenzhen_progress_label, lv_color_hex(0xF1E4CF), 0);
        lv_obj_set_style_bg_opa(gp_wenzhen_progress_label, LV_OPA_90, 0);
        lv_obj_set_style_radius(gp_wenzhen_progress_label, 18, 0);
        lv_obj_set_style_pad_top(gp_wenzhen_progress_label, 6, 0);
        lv_obj_set_style_pad_bottom(gp_wenzhen_progress_label, 6, 0);

        lv_obj_t * p_track = lv_obj_create(p_screen);
        lv_obj_remove_style_all(p_track);
        lv_obj_set_pos(p_track, 214, 112);
        lv_obj_set_size(p_track, 596, 6);
        lv_obj_set_style_radius(p_track, 4, 0);
        lv_obj_set_style_bg_color(p_track, lv_color_hex(0xDED2B8), 0);
        lv_obj_set_style_bg_opa(p_track, LV_OPA_COVER, 0);
        lv_obj_clear_flag(p_track, LV_OBJ_FLAG_SCROLLABLE);

        gp_wenzhen_progress_bar = lv_obj_create(p_track);
        lv_obj_remove_style_all(gp_wenzhen_progress_bar);
        lv_obj_set_pos(gp_wenzhen_progress_bar, 0, 0);
        lv_obj_set_size(gp_wenzhen_progress_bar, 4, 6);
        lv_obj_set_style_radius(gp_wenzhen_progress_bar, 4, 0);
        lv_obj_set_style_bg_color(gp_wenzhen_progress_bar, lv_color_hex(0x2F684A), 0);
        lv_obj_set_style_bg_opa(gp_wenzhen_progress_bar, LV_OPA_COVER, 0);
        lv_obj_clear_flag(gp_wenzhen_progress_bar, LV_OBJ_FLAG_SCROLLABLE);
    }
    else
    {
        lv_obj_align(gp_wenzhen_progress_label, LV_ALIGN_TOP_MID, 0, 104);
    }

    gp_wenzhen_question_label = lv_label_create(p_screen);
    lv_obj_add_style(gp_wenzhen_question_label, &g_style_title, 0);
    lv_label_set_long_mode(gp_wenzhen_question_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(gp_wenzhen_question_label, LV_TEXT_ALIGN_CENTER, 0);
    if (SHIZHEN_WENZHEN_PURE_LVGL_TEST)
    {
        lv_obj_set_size(gp_wenzhen_question_label, 760, 96);
        lv_obj_set_pos(gp_wenzhen_question_label, 132, 188);
    }
    else
    {
        lv_obj_set_size(gp_wenzhen_question_label, 860, 132);
        lv_obj_align(gp_wenzhen_question_label, LV_ALIGN_TOP_MID, 0, 166);
    }

    gp_wenzhen_yes_button = shizhen_create_button(p_screen,
                                                  "是",
                                                  SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 156 : 118,
                                                  SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 350 : 340,
                                                  SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 180 : 210,
                                                  SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 72 : 86);
    if (SHIZHEN_WENZHEN_PURE_LVGL_TEST)
    {
        shizhen_wenzhen_style_pure_button(gp_wenzhen_yes_button, false);
    }
    lv_obj_add_event_cb(gp_wenzhen_yes_button,
                        shizhen_wenzhen_answer_event_cb,
                        LV_EVENT_CLICKED,
                        (void *) (uintptr_t) SHIZHEN_WENZHEN_ANSWER_YES);

    gp_wenzhen_no_button = shizhen_create_button(p_screen,
                                                 "否",
                                                 SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 422 : 407,
                                                 SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 350 : 340,
                                                 SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 180 : 210,
                                                 SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 72 : 86);
    if (SHIZHEN_WENZHEN_PURE_LVGL_TEST)
    {
        shizhen_wenzhen_style_pure_button(gp_wenzhen_no_button, false);
    }
    lv_obj_add_event_cb(gp_wenzhen_no_button,
                        shizhen_wenzhen_answer_event_cb,
                        LV_EVENT_CLICKED,
                        (void *) (uintptr_t) SHIZHEN_WENZHEN_ANSWER_NO);

    gp_wenzhen_unknown_button = shizhen_create_button(p_screen,
                                                      "不清楚",
                                                      SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 688 : 696,
                                                      SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 350 : 340,
                                                      SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 180 : 210,
                                                      SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 72 : 86);
    if (SHIZHEN_WENZHEN_PURE_LVGL_TEST)
    {
        shizhen_wenzhen_style_pure_button(gp_wenzhen_unknown_button, false);
    }
    lv_obj_add_event_cb(gp_wenzhen_unknown_button,
                        shizhen_wenzhen_answer_event_cb,
                        LV_EVENT_CLICKED,
                        (void *) (uintptr_t) SHIZHEN_WENZHEN_ANSWER_UNKNOWN);

    gp_wenzhen_prev_button = shizhen_create_button(p_screen,
                                                   "上一题",
                                                   SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 422 : 422,
                                                   SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 494 : 492,
                                                   SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 180 : 180,
                                                   SHIZHEN_WENZHEN_PURE_LVGL_TEST ? 58 : 68);
    if (SHIZHEN_WENZHEN_PURE_LVGL_TEST)
    {
        shizhen_wenzhen_style_pure_button(gp_wenzhen_prev_button, false);
    }
    lv_obj_add_event_cb(gp_wenzhen_prev_button, shizhen_wenzhen_prev_event_cb, LV_EVENT_CLICKED, NULL);

    shizhen_wenzhen_update_question_content();
}

static void shizhen_show_wangzhen(void)
{
    lv_obj_t * p_screen = lv_scr_act();
    lv_obj_clean(p_screen);
    lv_obj_add_style(p_screen, &g_style_screen, 0);
    if (SHIZHEN_WANG_PURE_LVGL_TEST)
    {
        shizhen_wangzhen_apply_pure_lvgl_background(p_screen);
    }
    else
    {
        (void) shizhen_ui_add_ospi_background(p_screen, SHIZHEN_UI_ASSET_WANG_ASK_BG);
    }

    gp_preview_bg = lv_obj_create(p_screen);
    lv_obj_remove_style_all(gp_preview_bg);
    lv_obj_add_style(gp_preview_bg, &g_style_preview, 0);
    lv_obj_clear_flag(gp_preview_bg, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(gp_preview_bg, WANGZHEN_PREVIEW_X, WANGZHEN_PREVIEW_Y);
    lv_obj_set_size(gp_preview_bg, WANGZHEN_PREVIEW_DISPLAY_WIDTH, WANGZHEN_PREVIEW_DISPLAY_HEIGHT);
    lv_obj_move_background(gp_preview_bg);

    gp_init_label = lv_label_create(p_screen);
    lv_obj_add_style(gp_init_label, &g_style_side, 0);
    lv_label_set_text(gp_init_label, "摄像头初始化中");
    lv_obj_set_width(gp_init_label, 320);
    lv_obj_set_pos(gp_init_label, WANGZHEN_PREVIEW_X + 250, WANGZHEN_PREVIEW_Y + 260);

    gp_preview_image = lv_image_create(p_screen);
    lv_obj_clear_flag(gp_preview_image, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(gp_preview_image, WANGZHEN_PREVIEW_X, WANGZHEN_PREVIEW_Y);
    lv_obj_set_size(gp_preview_image, WANGZHEN_PREVIEW_DISPLAY_WIDTH, WANGZHEN_PREVIEW_DISPLAY_HEIGHT);
    lv_obj_set_style_bg_opa(gp_preview_image, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(gp_preview_image, lv_color_hex(0x0A0D0B), 0);
    lv_image_set_scale(gp_preview_image, WANGZHEN_PREVIEW_IMAGE_SCALE);

    g_shizhen_diag_ui_fill_count = 0U;
    g_shizhen_diag_ui_copy_count = 0U;
    g_shizhen_diag_ui_invalidate_count = 0U;
    g_shizhen_diag_ui_last_preview_sequence = 0U;
    g_shizhen_diag_timer_interval_ms = 0U;
    g_shizhen_diag_timer_interval_max_ms = 0U;
    g_shizhen_diag_timer_runtime_ms = 0U;
    g_shizhen_diag_timer_runtime_max_ms = 0U;
    g_shizhen_diag_ui_copy_ms = 0U;
    g_shizhen_diag_ui_copy_max_ms = 0U;
    g_shizhen_diag_ui_preview_gap_ms = 0U;
    g_shizhen_diag_ui_preview_gap_max_ms = 0U;
    g_shizhen_diag_countdown_label_count = 0U;
    g_shizhen_diag_countdown_label_ms = 0U;
    g_shizhen_diag_countdown_label_skip_count = 0U;
    memset(g_ui_crop_thumb_buffer, 0, sizeof(g_ui_crop_thumb_buffer));
    g_last_diag_preview_mode = g_shizhen_diag_preview_mode;
    if (shizhen_preview_diag_mode_enabled())
    {
        shizhen_fill_preview_diag_mode();
    }
    else
    {
        memset(g_ui_preview_buffer, 0, sizeof(g_ui_preview_buffer));
    }
    shizhen_image_dsc_set(&g_preview_dsc,
                          WANGZHEN_PREVIEW_WIDTH,
                          WANGZHEN_PREVIEW_HEIGHT,
                          g_ui_preview_buffer);
    lv_image_set_src(gp_preview_image, &g_preview_dsc);
    framebuffer_cache_sync(g_ui_preview_buffer, sizeof(g_ui_preview_buffer));
    shizhen_refresh_preview_image();

    gp_fixed_roi_box = lv_obj_create(p_screen);
    lv_obj_remove_style_all(gp_fixed_roi_box);
    lv_obj_add_style(gp_fixed_roi_box, &g_style_roi, 0);
    lv_obj_clear_flag(gp_fixed_roi_box, LV_OBJ_FLAG_CLICKABLE);
    shizhen_update_box_from_camera(gp_fixed_roi_box,
                                   WANGZHEN_ROI_MIN_X,
                                   WANGZHEN_ROI_MIN_Y,
                                   WANGZHEN_ROI_MAX_X,
                                   WANGZHEN_ROI_MAX_Y);
    shizhen_set_capture_overlay_boxes(true);
    lv_obj_add_flag(gp_fixed_roi_box, LV_OBJ_FLAG_HIDDEN);
    if (shizhen_preview_diag_mode_enabled())
    {
        lv_obj_add_flag(gp_init_label, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(gp_fixed_roi_box, LV_OBJ_FLAG_HIDDEN);
    }

    gp_preview_hint_label = lv_label_create(p_screen);
    lv_obj_add_style(gp_preview_hint_label, &g_style_preview_hint, 0);
    lv_label_set_long_mode(gp_preview_hint_label, LV_LABEL_LONG_WRAP);
    lv_obj_clear_flag(gp_preview_hint_label, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(gp_preview_hint_label, 360, 52);
    lv_obj_set_pos(gp_preview_hint_label,
                   WANGZHEN_PREVIEW_X + ((int32_t) WANGZHEN_PREVIEW_DISPLAY_WIDTH - 360) / 2,
                   WANGZHEN_PREVIEW_Y + (int32_t) WANGZHEN_PREVIEW_DISPLAY_HEIGHT - 72);
    lv_label_set_text(gp_preview_hint_label, "请尽量让舌头居中");
    lv_obj_add_flag(gp_preview_hint_label, LV_OBJ_FLAG_HIDDEN);

    gp_mouth_roi_box = lv_obj_create(p_screen);
    lv_obj_remove_style_all(gp_mouth_roi_box);
    lv_obj_add_style(gp_mouth_roi_box, &g_style_mouth_roi, 0);
    lv_obj_clear_flag(gp_mouth_roi_box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(gp_mouth_roi_box, LV_OBJ_FLAG_HIDDEN);

    gp_bbox_box = lv_obj_create(p_screen);
    lv_obj_remove_style_all(gp_bbox_box);
    lv_obj_add_style(gp_bbox_box, &g_style_bbox, 0);
    lv_obj_clear_flag(gp_bbox_box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(gp_bbox_box, LV_OBJ_FLAG_HIDDEN);

    gp_countdown_label = lv_label_create(p_screen);
    lv_obj_add_style(gp_countdown_label, &g_style_countdown, 0);
    lv_label_set_long_mode(gp_countdown_label, LV_LABEL_LONG_CLIP);
    lv_obj_set_size(gp_countdown_label, 160, 56);
    lv_obj_set_pos(gp_countdown_label, WANGZHEN_PREVIEW_X + 300, WANGZHEN_PREVIEW_Y + 205);
    lv_obj_move_foreground(gp_countdown_label);
    lv_label_set_text(gp_countdown_label, "");
    lv_obj_add_flag(gp_countdown_label, LV_OBJ_FLAG_HIDDEN);

    gp_status_label = shizhen_create_side_label(p_screen, WANGZHEN_STATUS_Y, WANGZHEN_STATUS_H);
    if (SHIZHEN_WANG_PURE_LVGL_TEST)
    {
        lv_obj_set_pos(gp_status_label, 806, 76);
        lv_obj_set_size(gp_status_label, 184, 120);
    }
    lv_label_set_text(gp_status_label, "状态: 初始化\n画面: 等待\n稳定: 0/5");

    gp_progress_label = shizhen_create_side_label(p_screen, WANGZHEN_PROGRESS_Y, WANGZHEN_PROGRESS_H);
    if (SHIZHEN_WANG_PURE_LVGL_TEST)
    {
        lv_obj_set_pos(gp_progress_label, 806, 244);
        lv_obj_set_size(gp_progress_label, 184, 78);
    }
    lv_label_set_text(gp_progress_label, "提示: 等待摄像头");

    gp_result_label = shizhen_create_side_label(p_screen, WANGZHEN_RESULT_Y, WANGZHEN_RESULT_H);
    shizhen_set_result_label_bounds();
    lv_obj_add_flag(gp_result_label, LV_OBJ_FLAG_HIDDEN);

    gp_debug_label = lv_label_create(p_screen);
    lv_obj_add_style(gp_debug_label, &g_style_side, 0);
    lv_label_set_long_mode(gp_debug_label, LV_LABEL_LONG_WRAP);
    lv_obj_clear_flag(gp_debug_label, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(gp_debug_label, 28, 24);
    lv_obj_set_size(gp_debug_label, 730, 148);
    lv_label_set_text(gp_debug_label, "");
    lv_obj_set_style_bg_opa(gp_debug_label, LV_OPA_70, 0);
    lv_obj_set_style_bg_color(gp_debug_label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_color(gp_debug_label, lv_color_hex(0x0B2417), 0);
    lv_obj_add_flag(gp_debug_label, LV_OBJ_FLAG_HIDDEN);

    gp_crop_image = lv_image_create(p_screen);
    lv_obj_clear_flag(gp_crop_image, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(gp_crop_image, WANGZHEN_CROP_X, WANGZHEN_CROP_Y);
    lv_obj_set_size(gp_crop_image, WANGZHEN_CROP_THUMB_WIDTH, WANGZHEN_CROP_THUMB_HEIGHT);
    lv_image_set_scale(gp_crop_image, 256U);
    lv_obj_add_flag(gp_crop_image, LV_OBJ_FLAG_HIDDEN);

    gp_retry_button = shizhen_create_button(p_screen, "重试", WANGZHEN_SIDE_X, WANGZHEN_RETRY_Y, WANGZHEN_SIDE_W, 72);
    if (SHIZHEN_WANG_PURE_LVGL_TEST)
    {
        shizhen_wenzhen_style_pure_button(gp_retry_button, true);
    }
    lv_obj_add_event_cb(gp_retry_button, shizhen_wangzhen_retry_event_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(gp_retry_button, shizhen_wangzhen_retry_event_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_flag(gp_retry_button, LV_OBJ_FLAG_HIDDEN);

    gp_back_button = shizhen_create_button(p_screen, "返回", WANGZHEN_SIDE_X, WANGZHEN_BACK_Y, WANGZHEN_SIDE_W, 72);
    if (SHIZHEN_WANG_PURE_LVGL_TEST)
    {
        shizhen_wenzhen_style_pure_button(gp_back_button, false);
    }
    lv_obj_add_event_cb(gp_back_button, shizhen_wangzhen_back_event_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(gp_back_button, shizhen_wangzhen_back_event_cb, LV_EVENT_PRESSED, NULL);

    shizhen_keep_buttons_front();

    memset(&g_crop_dsc, 0, sizeof(g_crop_dsc));
    g_last_preview_sequence = 0U;
    g_last_snapshot_sequence = 0U;
    g_last_result_sequence = 0U;
    g_last_result_preview_sequence = 0U;
    g_last_preview_update_tick = 0U;
    g_last_debug_update_tick = 0U;
    g_last_text_update_tick = 0U;
    g_wangzhen_ui_layout = WANGZHEN_UI_LAYOUT_RESULT;
    g_countdown_display_active = false;
    g_countdown_display_base_tick = 0U;
    g_countdown_display_base_ms = 0U;
    g_countdown_display_last_snapshot_ms = 0U;
    g_status_text_cache[0] = '\0';
    g_progress_text_cache[0] = '\0';
    g_countdown_text_cache[0] = '\0';
    g_result_text_cache[0] = '\0';
    g_preview_hint_text_cache[0] = '\0';
    g_last_diag_preview_mode = g_shizhen_diag_preview_mode;
    g_wangzhen_back_handled = false;
    g_wangzhen_retry_handled = false;
    g_wangzhen_touch_was_pressed = false;
    g_wangzhen_back_touch_latched = false;
    g_wangzhen_retry_touch_latched = false;
    g_assessment_wang_valid = false;
    shizhen_set_wangzhen_layout(WANGZHEN_UI_LAYOUT_CAPTURE);
    display_overlay_clear_preview();
    display_overlay_clear_boxes();
    (void) display_preview_layer_enable_test_pattern();

    (void) wangzhen_start();
    gp_wangzhen_timer = lv_timer_create(shizhen_wangzhen_timer_cb, WANGZHEN_TIMER_MS, NULL);
}

static lv_obj_t * shizhen_create_button(lv_obj_t * p_parent,
                                        char const * p_text,
                                        int32_t x,
                                        int32_t y,
                                        int32_t w,
                                        int32_t h)
{
    lv_obj_t * p_button = lv_button_create(p_parent);
    lv_obj_remove_style_all(p_button);
    lv_obj_add_style(p_button, &g_style_button, 0);
    lv_obj_add_style(p_button, &g_style_button_pressed, LV_STATE_PRESSED);
    lv_obj_add_flag(p_button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(p_button, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_ext_click_area(p_button, 12);
    lv_obj_set_pos(p_button, x, y);
    lv_obj_set_size(p_button, w, h);

    lv_obj_t * p_label = lv_label_create(p_button);
    lv_obj_add_style(p_label, &g_style_button_label, 0);
    lv_obj_clear_flag(p_label, LV_OBJ_FLAG_CLICKABLE);
    lv_label_set_text(p_label, p_text);
    lv_obj_center(p_label);

    return p_button;
}

static lv_obj_t * shizhen_create_side_label(lv_obj_t * p_parent, int32_t y, int32_t h)
{
    lv_obj_t * p_label = lv_label_create(p_parent);
    lv_obj_add_style(p_label, &g_style_side, 0);
    lv_label_set_long_mode(p_label, LV_LABEL_LONG_WRAP);
    lv_obj_clear_flag(p_label, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(p_label, WANGZHEN_SIDE_X, y);
    lv_obj_set_size(p_label, WANGZHEN_SIDE_W, h);
    return p_label;
}

static lv_font_t const * shizhen_wenzhen_input_font(void)
{
    return &ui_font_zh_24;
}

static lv_obj_t * shizhen_create_wenzhen_textarea(lv_obj_t * p_parent,
                                                  char const * p_placeholder,
                                                  int32_t x,
                                                  int32_t y,
                                                  int32_t w,
                                                  int32_t h,
                                                  uint32_t max_len,
                                                  bool one_line)
{
    lv_obj_t * p_textarea = lv_textarea_create(p_parent);
    lv_font_t const * p_input_font = shizhen_wenzhen_input_font();
    lv_obj_set_pos(p_textarea, x, y);
    lv_obj_set_size(p_textarea, w, h);
    lv_textarea_set_placeholder_text(p_textarea, p_placeholder);
    lv_textarea_set_max_length(p_textarea, max_len);
    lv_textarea_set_one_line(p_textarea, one_line);
    lv_obj_set_style_text_font(p_textarea, p_input_font, 0);
    lv_obj_set_style_text_font(p_textarea, &ui_font_zh_24, LV_PART_TEXTAREA_PLACEHOLDER);
    lv_obj_set_style_text_color(p_textarea, lv_color_hex(0x21352B), 0);
    lv_obj_set_style_bg_color(p_textarea, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(p_textarea, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(p_textarea, 2, 0);
    lv_obj_set_style_border_color(p_textarea, lv_color_hex(0xAFC3B4), 0);
    lv_obj_set_style_radius(p_textarea, 8, 0);
    lv_obj_set_style_pad_left(p_textarea, 12, 0);
    lv_obj_set_style_pad_right(p_textarea, 12, 0);
    lv_obj_set_style_anim_duration(p_textarea, 0, LV_PART_CURSOR);
    lv_obj_set_style_anim_duration(p_textarea, 0, LV_PART_CURSOR | LV_STATE_FOCUSED);
    return p_textarea;
}

static lv_obj_t * shizhen_create_wenzhen_label(lv_obj_t * p_parent, char const * p_text, int32_t x, int32_t y)
{
    lv_obj_t * p_label = lv_label_create(p_parent);
    lv_obj_add_style(p_label, &g_style_side, 0);
    lv_label_set_text(p_label, p_text);
    lv_obj_set_pos(p_label, x, y);
    lv_obj_set_size(p_label, 96, 36);
    return p_label;
}

static void shizhen_wenzhen_reset_result(void)
{
    memset(&g_wenzhen_result, 0, sizeof(g_wenzhen_result));
    shizhen_wenzhen_copy_text(g_wenzhen_result.sex, sizeof(g_wenzhen_result.sex), "男");
    for (uint32_t i = 0U; i < SHIZHEN_WENZHEN_QUESTION_COUNT; i++)
    {
        g_wenzhen_result.answers[i] = SHIZHEN_WENZHEN_ANSWER_UNKNOWN;
        g_wenzhen_answer_valid[i] = false;
    }
    g_wenzhen_question_index = 0U;
    g_wenzhen_active_field = WENZHEN_INPUT_NONE;
}

static void shizhen_wenzhen_copy_text(char * p_dst, size_t dst_size, char const * p_src)
{
    size_t i = 0U;

    if ((NULL == p_dst) || (0U == dst_size))
    {
        return;
    }

    if (NULL == p_src)
    {
        p_src = "";
    }

    while ((i + 1U) < dst_size && p_src[i] != '\0')
    {
        p_dst[i] = p_src[i];
        i++;
    }
    p_dst[i] = '\0';
}

static bool shizhen_wenzhen_parse_age(char const * p_text, uint16_t * p_age)
{
    uint32_t value = 0U;

    if ((NULL == p_text) || ('\0' == p_text[0]) || (NULL == p_age))
    {
        return false;
    }

    for (uint32_t i = 0U; p_text[i] != '\0'; i++)
    {
        if ((p_text[i] < '0') || (p_text[i] > '9'))
        {
            return false;
        }
        value = (value * 10U) + (uint32_t) (p_text[i] - '0');
        if (value > 150U)
        {
            return false;
        }
    }

    if (0U == value)
    {
        return false;
    }

    *p_age = (uint16_t) value;
    return true;
}

static bool shizhen_wenzhen_validate_profile(void)
{
    char const * p_age = lv_textarea_get_text(gp_wenzhen_age_ta);
    char const * p_phone = lv_textarea_get_text(gp_wenzhen_phone_ta);
    uint16_t age = 0U;

    if (!shizhen_wenzhen_parse_age(p_age, &age))
    {
        lv_label_set_text(gp_wenzhen_error_label, "年龄需为 1-150 的数字");
        return false;
    }

    if ((NULL == p_phone) || (11U != strlen(p_phone)))
    {
        lv_label_set_text(gp_wenzhen_error_label, "手机号需为 11 位数字");
        return false;
    }

    g_wenzhen_result.name[0] = '\0';
    g_wenzhen_result.complaint[0] = '\0';
    g_wenzhen_result.age = age;
    shizhen_wenzhen_copy_text(g_wenzhen_result.phone, sizeof(g_wenzhen_result.phone), p_phone);
    g_wenzhen_result.completed = false;
    lv_label_set_text(gp_wenzhen_error_label, "");
    return true;
}
static void shizhen_wenzhen_bind_keyboard(lv_obj_t * p_textarea, wenzhen_input_field_t field)
{
    bool const keyboard_hidden =
        (NULL != gp_wenzhen_keyboard) && lv_obj_has_flag(gp_wenzhen_keyboard, LV_OBJ_FLAG_HIDDEN);

    if ((NULL == gp_wenzhen_keyboard) || (NULL == p_textarea))
    {
        return;
    }

    if ((g_wenzhen_active_field == field) && (lv_keyboard_get_textarea(gp_wenzhen_keyboard) == p_textarea) &&
        !keyboard_hidden)
    {
        return;
    }

    g_wenzhen_active_field = field;
    lv_keyboard_set_textarea(gp_wenzhen_keyboard, p_textarea);
    lv_keyboard_set_mode(gp_wenzhen_keyboard, LV_KEYBOARD_MODE_NUMBER);
    lv_obj_remove_flag(gp_wenzhen_keyboard, LV_OBJ_FLAG_HIDDEN);
    if (keyboard_hidden)
    {
        lv_obj_move_foreground(gp_wenzhen_keyboard);
    }
}
static void shizhen_wenzhen_hide_keyboard(void)
{
    if ((NULL != gp_wenzhen_keyboard) && lv_obj_is_valid(gp_wenzhen_keyboard))
    {
        lv_keyboard_set_textarea(gp_wenzhen_keyboard, NULL);
        lv_obj_add_flag(gp_wenzhen_keyboard, LV_OBJ_FLAG_HIDDEN);
    }

    g_wenzhen_active_field = WENZHEN_INPUT_NONE;
}
static void shizhen_wenzhen_advance_question(void)
{
    if ((g_wenzhen_question_index + 1U) < SHIZHEN_WENZHEN_QUESTION_COUNT)
    {
        g_wenzhen_question_index++;
        shizhen_wenzhen_update_question_content();
    }
    else
    {
        g_wenzhen_result.completed = true;
        shizhen_wenzhen_hide_keyboard();
        if (g_shizhen_flow_debug_mode)
        {
            shizhen_show_home();
        }
        else
        {
            g_shizhen_flow_step = SHIZHEN_FLOW_QIE;
            shizhen_flow_show_current_step();
        }
    }
}
static void shizhen_wenzhen_update_sex_buttons(void)
{
    shizhen_wenzhen_set_button_selected(gp_wenzhen_male_button, 0 == strcmp(g_wenzhen_result.sex, "男"));
    shizhen_wenzhen_set_button_selected(gp_wenzhen_female_button, 0 == strcmp(g_wenzhen_result.sex, "女"));
}

static void shizhen_wenzhen_update_answer_buttons(void)
{
    shizhen_wenzhen_answer_t answer = g_wenzhen_result.answers[g_wenzhen_question_index];
    bool const answered = g_wenzhen_answer_valid[g_wenzhen_question_index];
    shizhen_wenzhen_set_button_selected(gp_wenzhen_yes_button, answered && (SHIZHEN_WENZHEN_ANSWER_YES == answer));
    shizhen_wenzhen_set_button_selected(gp_wenzhen_no_button, answered && (SHIZHEN_WENZHEN_ANSWER_NO == answer));
    shizhen_wenzhen_set_button_selected(gp_wenzhen_unknown_button,
                                        answered && (SHIZHEN_WENZHEN_ANSWER_UNKNOWN == answer));
}

static void shizhen_wenzhen_update_question_content(void)
{
    char progress_text[32];
    (void) snprintf(progress_text,
                    sizeof(progress_text),
                    "第 %u/%u 题",
                    (unsigned int) (g_wenzhen_question_index + 1U),
                    (unsigned int) SHIZHEN_WENZHEN_QUESTION_COUNT);

    if ((NULL != gp_wenzhen_progress_label) && lv_obj_is_valid(gp_wenzhen_progress_label))
    {
        lv_label_set_text(gp_wenzhen_progress_label, progress_text);
    }
    if ((NULL != gp_wenzhen_question_label) && lv_obj_is_valid(gp_wenzhen_question_label))
    {
        lv_label_set_text(gp_wenzhen_question_label, g_wenzhen_questions[g_wenzhen_question_index]);
    }
    if ((NULL != gp_wenzhen_progress_bar) && lv_obj_is_valid(gp_wenzhen_progress_bar))
    {
        int32_t const full_w = 596;
        int32_t const progress_w =
            (int32_t) (((g_wenzhen_question_index + 1U) * (uint32_t) full_w) / SHIZHEN_WENZHEN_QUESTION_COUNT);
        lv_obj_set_width(gp_wenzhen_progress_bar, (progress_w > 4) ? (lv_coord_t) progress_w : 4);
    }

    shizhen_wenzhen_update_answer_buttons();
}

static void shizhen_wenzhen_set_button_selected(lv_obj_t * p_button, bool selected)
{
    if ((NULL == p_button) || !lv_obj_is_valid(p_button))
    {
        return;
    }

    lv_obj_set_style_bg_color(p_button, selected ? lv_color_hex(0xDCEBDD) : lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_color(p_button, selected ? lv_color_hex(0x3F8A52) : lv_color_hex(0xAFC3B4), 0);
    lv_obj_set_style_border_width(p_button, selected ? 3 : 2, 0);
}

static void shizhen_set_result_label_bounds(void)
{
    lv_obj_set_pos(gp_result_label, WANGZHEN_RESULT_X, WANGZHEN_RESULT_Y);
    lv_obj_set_size(gp_result_label, WANGZHEN_RESULT_W, WANGZHEN_RESULT_H);
}

static void shizhen_entry_event_cb(lv_event_t * p_event)
{
    shizhen_page_t page = (shizhen_page_t) (uintptr_t) lv_event_get_user_data(p_event);
    g_shizhen_flow_debug_mode = true;
    if (SHIZHEN_PAGE_WANG == page)
    {
        shizhen_show_wangzhen();
    }
    else if (SHIZHEN_PAGE_WEN_ASK == page)
    {
        shizhen_show_wenzhen();
    }
    else if (SHIZHEN_PAGE_REPORT == page)
    {
        shizhen_show_assessment();
    }
    else
    {
        shizhen_show_detail(page);
    }
}

static void shizhen_main_start_event_cb(lv_event_t * p_event)
{
    LV_UNUSED(p_event);
    shizhen_wenzhen_hide_keyboard();
    g_shizhen_flow_debug_mode = false;
    g_shizhen_flow_step = SHIZHEN_FLOW_MAIN;
    shizhen_flow_go_next();
}

static void shizhen_back_event_cb(lv_event_t * p_event)
{
    LV_UNUSED(p_event);
    shizhen_wenzhen_hide_keyboard();
    shizhen_flow_go_back();
}

static void shizhen_debug_home_event_cb(lv_event_t * p_event)
{
    LV_UNUSED(p_event);
    shizhen_wenzhen_hide_keyboard();
    g_shizhen_flow_debug_mode = true;
    shizhen_show_home();
}

static void shizhen_flow_restart_event_cb(lv_event_t * p_event)
{
    LV_UNUSED(p_event);
    shizhen_flow_start_new_session();
}

static void shizhen_smell_flow_event_cb(lv_event_t * p_event)
{
    LV_UNUSED(p_event);

    if (SHIZHEN_SMELL_PHASE_FAILED == g_smell_phase)
    {
        shizhen_show_detail(SHIZHEN_PAGE_WEN_SMELL);
    }
    else if (g_shizhen_flow_debug_mode)
    {
        shizhen_show_home();
    }
    else
    {
        shizhen_flow_go_next();
    }
}

static void shizhen_qiezhen_flow_event_cb(lv_event_t * p_event)
{
    LV_UNUSED(p_event);

    if (g_shizhen_flow_debug_mode)
    {
        shizhen_show_home();
    }
    else
    {
        shizhen_flow_go_next();
    }
}

static void shizhen_wenzhen_input_event_cb(lv_event_t * p_event)
{
    lv_event_code_t code = lv_event_get_code(p_event);
    lv_obj_t * p_textarea = lv_event_get_target(p_event);
    wenzhen_input_field_t field = (wenzhen_input_field_t) (uintptr_t) lv_event_get_user_data(p_event);

    if ((LV_EVENT_FOCUSED == code) || (LV_EVENT_CLICKED == code))
    {
        shizhen_wenzhen_bind_keyboard(p_textarea, field);
    }
    else if (LV_EVENT_READY == code)
    {
        shizhen_wenzhen_hide_keyboard();
    }
}

static void shizhen_wenzhen_sex_event_cb(lv_event_t * p_event)
{
    char const * p_sex = (char const *) lv_event_get_user_data(p_event);
    shizhen_wenzhen_copy_text(g_wenzhen_result.sex, sizeof(g_wenzhen_result.sex), p_sex);
    shizhen_wenzhen_update_sex_buttons();
}

static void shizhen_wenzhen_profile_next_event_cb(lv_event_t * p_event)
{
    LV_UNUSED(p_event);

    if (!shizhen_wenzhen_validate_profile())
    {
        return;
    }

    shizhen_wenzhen_hide_keyboard();
    if (g_shizhen_flow_debug_mode)
    {
        g_wenzhen_question_index = 0U;
        shizhen_wenzhen_show_question();
    }
    else
    {
        shizhen_flow_go_next();
    }
}

static void shizhen_wenzhen_answer_event_cb(lv_event_t * p_event)
{
    shizhen_wenzhen_answer_t answer =
        (shizhen_wenzhen_answer_t) (uintptr_t) lv_event_get_user_data(p_event);
    g_wenzhen_result.answers[g_wenzhen_question_index] = answer;
    g_wenzhen_answer_valid[g_wenzhen_question_index] = true;
    shizhen_wenzhen_advance_question();
}

static void shizhen_wenzhen_prev_event_cb(lv_event_t * p_event)
{
    LV_UNUSED(p_event);

    if (g_wenzhen_question_index > 0U)
    {
        g_wenzhen_question_index--;
        shizhen_wenzhen_update_question_content();
    }
    else
    {
        shizhen_wenzhen_show_profile();
    }
}

static void shizhen_wangzhen_back_event_cb(lv_event_t * p_event)
{
    lv_event_code_t code = lv_event_get_code(p_event);

    if (LV_EVENT_PRESSED == code)
    {
        g_shizhen_diag_back_pressed_count++;
    }
    else if (LV_EVENT_CLICKED == code)
    {
        g_shizhen_diag_back_clicked_count++;
    }
    else
    {
        return;
    }

    shizhen_handle_wangzhen_back();
}

static void shizhen_wangzhen_retry_event_cb(lv_event_t * p_event)
{
    lv_event_code_t code = lv_event_get_code(p_event);

    if (LV_EVENT_PRESSED == code)
    {
        g_shizhen_diag_retry_pressed_count++;
    }
    else if (LV_EVENT_CLICKED == code)
    {
        g_shizhen_diag_retry_clicked_count++;
    }
    else
    {
        return;
    }

    shizhen_handle_wangzhen_retry();
}

static void shizhen_wangzhen_timer_cb(lv_timer_t * p_timer)
{
    LV_UNUSED(p_timer);

    uint32_t const timer_start_tick = lv_tick_get();
    static uint32_t s_last_timer_tick;
    if (0U != s_last_timer_tick)
    {
        uint32_t const interval_ms = lv_tick_elaps(s_last_timer_tick);
        g_shizhen_diag_timer_interval_ms = interval_ms;
        if (interval_ms > g_shizhen_diag_timer_interval_max_ms)
        {
            g_shizhen_diag_timer_interval_max_ms = interval_ms;
        }
    }
    s_last_timer_tick = timer_start_tick;

    wangzhen_snapshot_t snapshot;
    char text[512];
    wangzhen_get_snapshot(&snapshot);
    g_shizhen_diag_timer_count++;
    g_shizhen_diag_snapshot_sequence = snapshot.sequence;
    g_shizhen_diag_snapshot_preview_sequence = snapshot.preview_sequence;
    g_shizhen_diag_snapshot_has_preview = (NULL != snapshot.p_preview_rgb565) ? 1U : 0U;

    if (shizhen_handle_touch_hotzones())
    {
        uint32_t const runtime_ms = lv_tick_elaps(timer_start_tick);
        g_shizhen_diag_timer_runtime_ms = runtime_ms;
        if (runtime_ms > g_shizhen_diag_timer_runtime_max_ms)
        {
            g_shizhen_diag_timer_runtime_max_ms = runtime_ms;
        }
        return;
    }

    if (WANGZHEN_STATE_COUNTDOWN == snapshot.state)
    {
        if ((!g_countdown_display_active) || (snapshot.countdown_ms != g_countdown_display_last_snapshot_ms))
        {
            g_countdown_display_active = true;
            g_countdown_display_base_tick = timer_start_tick;
            g_countdown_display_base_ms = snapshot.countdown_ms;
            g_countdown_display_last_snapshot_ms = snapshot.countdown_ms;
        }

        uint32_t const elapsed_ms = lv_tick_elaps(g_countdown_display_base_tick);
        uint32_t const display_countdown_ms =
            (elapsed_ms >= g_countdown_display_base_ms) ? 0U : (g_countdown_display_base_ms - elapsed_ms);
        uint32_t const seconds = ((display_countdown_ms + 999U) / 1000U);
        (void) snprintf(text, sizeof(text), "倒计时: %lu\n请保持不动", (unsigned long) seconds);
        lv_obj_add_flag(gp_countdown_label, LV_OBJ_FLAG_HIDDEN);
        shizhen_label_set_text_if_changed(gp_countdown_label,
                                          g_countdown_text_cache,
                                          sizeof(g_countdown_text_cache),
                                          "");
        shizhen_label_set_text_if_changed(gp_progress_label,
                                          g_progress_text_cache,
                                          sizeof(g_progress_text_cache),
                                          text);
        g_shizhen_diag_countdown_label_count++;
        g_shizhen_diag_countdown_label_ms = display_countdown_ms;
    }
    else
    {
        g_countdown_display_active = false;
        g_countdown_display_base_tick = 0U;
        g_countdown_display_base_ms = 0U;
        g_countdown_display_last_snapshot_ms = 0U;
        shizhen_label_set_text_if_changed(gp_countdown_label,
                                          g_countdown_text_cache,
                                          sizeof(g_countdown_text_cache),
                                          "");
    }

    if ((WANGZHEN_STATE_CAPTURE_1 == snapshot.state) ||
        (WANGZHEN_STATE_CAPTURE_2 == snapshot.state) ||
        (WANGZHEN_STATE_PROCESSING == snapshot.state))
    {
        shizhen_set_wangzhen_layout(WANGZHEN_UI_LAYOUT_WAIT);
    }
    else if ((WANGZHEN_STATE_RESULT == snapshot.state) || (WANGZHEN_STATE_ERROR == snapshot.state))
    {
        shizhen_set_wangzhen_layout(WANGZHEN_UI_LAYOUT_RESULT);
    }
    else
    {
        shizhen_set_wangzhen_layout(WANGZHEN_UI_LAYOUT_CAPTURE);
    }

    if ((NULL != gp_init_label) && (WANGZHEN_UI_LAYOUT_CAPTURE == g_wangzhen_ui_layout))
    {
        if (WANGZHEN_STATE_INIT_CAMERA == snapshot.state)
        {
            lv_label_set_text(gp_init_label, "摄像头初始化中");
            lv_obj_remove_flag(gp_init_label, LV_OBJ_FLAG_HIDDEN);
        }
        else if ((0U == snapshot.preview_sequence) && (WANGZHEN_STATE_LIVE_PREVIEW == snapshot.state))
        {
            lv_label_set_text(gp_init_label, "等待画面");
            lv_obj_remove_flag(gp_init_label, LV_OBJ_FLAG_HIDDEN);
        }
        else if (0U != snapshot.preview_sequence)
        {
            lv_obj_add_flag(gp_init_label, LV_OBJ_FLAG_HIDDEN);
        }
    }

    shizhen_update_preview_hint(&snapshot);

    if ((NULL != gp_preview_image) && (g_shizhen_diag_preview_mode != g_last_diag_preview_mode))
    {
        g_last_diag_preview_mode = g_shizhen_diag_preview_mode;
        g_last_preview_sequence = 0U;
        g_last_preview_update_tick = 0U;

        if (shizhen_preview_diag_mode_enabled())
        {
            shizhen_fill_preview_diag_mode();
            framebuffer_cache_sync(g_ui_preview_buffer, sizeof(g_ui_preview_buffer));
            shizhen_refresh_preview_image();
            lv_obj_add_flag(gp_init_label, LV_OBJ_FLAG_HIDDEN);
            if (lv_obj_has_flag(gp_fixed_roi_box, LV_OBJ_FLAG_HIDDEN))
            {
                lv_obj_remove_flag(gp_fixed_roi_box, LV_OBJ_FLAG_HIDDEN);
            }
            if (shizhen_preview_diag_mode_enabled())
            {
                shizhen_set_capture_overlay_boxes(true);
            }
        }
    }

    if (shizhen_live_overlay_enabled() &&
        (NULL != snapshot.p_preview_rgb565) &&
        (snapshot.preview_sequence != g_last_preview_sequence) &&
        (WANGZHEN_UI_LAYOUT_CAPTURE == g_wangzhen_ui_layout) &&
        shizhen_live_preview_update_allowed(snapshot.state))
    {
        uint32_t const now = lv_tick_get();
        uint32_t const preview_refresh_ms =
            (WANGZHEN_STATE_COUNTDOWN == snapshot.state) ? WANGZHEN_COUNTDOWN_REFRESH_MS : WANGZHEN_PREVIEW_REFRESH_MS;
        if ((0U == g_last_preview_update_tick) ||
            (lv_tick_elaps(g_last_preview_update_tick) >= preview_refresh_ms))
        {
            uint32_t const copy_start_tick = lv_tick_get();
            fsp_err_t const preview_err = shizhen_submit_preview_layer_frame(snapshot.p_preview_rgb565);
            uint32_t const copy_ms = lv_tick_elaps(copy_start_tick);
            g_shizhen_diag_ui_copy_ms = copy_ms;
            if (copy_ms > g_shizhen_diag_ui_copy_max_ms)
            {
                g_shizhen_diag_ui_copy_max_ms = copy_ms;
            }
            if (FSP_SUCCESS == preview_err)
            {
                lv_obj_add_flag(gp_init_label, LV_OBJ_FLAG_HIDDEN);
                lv_obj_add_flag(gp_preview_image, LV_OBJ_FLAG_HIDDEN);
                lv_obj_add_flag(gp_fixed_roi_box, LV_OBJ_FLAG_HIDDEN);
                lv_obj_add_flag(gp_mouth_roi_box, LV_OBJ_FLAG_HIDDEN);
                lv_obj_add_flag(gp_bbox_box, LV_OBJ_FLAG_HIDDEN);
                lv_obj_add_flag(gp_preview_hint_label, LV_OBJ_FLAG_HIDDEN);
                shizhen_set_capture_overlay_boxes(false);
                g_last_preview_sequence = snapshot.preview_sequence;
                g_shizhen_diag_ui_last_preview_sequence = snapshot.preview_sequence;
                g_last_preview_update_tick = now;
            }
        }
    }

    if ((NULL != snapshot.p_preview_rgb565) &&
        (snapshot.preview_sequence != g_last_preview_sequence) &&
        (NULL != gp_preview_image) &&
        (!shizhen_preview_diag_mode_enabled()) &&
        (!shizhen_live_overlay_enabled()) &&
        (WANGZHEN_UI_LAYOUT_CAPTURE == g_wangzhen_ui_layout) &&
        shizhen_live_preview_update_allowed(snapshot.state))
    {
        uint32_t const now = lv_tick_get();
        uint32_t const preview_refresh_ms =
            (WANGZHEN_STATE_COUNTDOWN == snapshot.state) ? WANGZHEN_COUNTDOWN_REFRESH_MS : WANGZHEN_PREVIEW_REFRESH_MS;
        if ((0U == g_last_preview_update_tick) ||
            (lv_tick_elaps(g_last_preview_update_tick) >= preview_refresh_ms))
        {
            uint32_t const copy_start_tick = lv_tick_get();
            shizhen_copy_preview_frame(snapshot.p_preview_rgb565);
            framebuffer_cache_sync(g_ui_preview_buffer, sizeof(g_ui_preview_buffer));
            shizhen_refresh_preview_image();
            uint32_t const copy_ms = lv_tick_elaps(copy_start_tick);
            g_shizhen_diag_ui_copy_ms = copy_ms;
            if (copy_ms > g_shizhen_diag_ui_copy_max_ms)
            {
                g_shizhen_diag_ui_copy_max_ms = copy_ms;
            }
            if (0U != g_last_preview_update_tick)
            {
                uint32_t const preview_gap_ms = lv_tick_elaps(g_last_preview_update_tick);
                g_shizhen_diag_ui_preview_gap_ms = preview_gap_ms;
                if (preview_gap_ms > g_shizhen_diag_ui_preview_gap_max_ms)
                {
                    g_shizhen_diag_ui_preview_gap_max_ms = preview_gap_ms;
                }
            }
            lv_obj_add_flag(gp_init_label, LV_OBJ_FLAG_HIDDEN);
            if (lv_obj_has_flag(gp_fixed_roi_box, LV_OBJ_FLAG_HIDDEN))
            {
                lv_obj_remove_flag(gp_fixed_roi_box, LV_OBJ_FLAG_HIDDEN);
            }
            if (shizhen_preview_diag_mode_enabled())
            {
                shizhen_set_capture_overlay_boxes(true);
            }
            g_last_preview_sequence = snapshot.preview_sequence;
            g_shizhen_diag_ui_last_preview_sequence = snapshot.preview_sequence;
            g_last_preview_update_tick = now;
        }
    }

    shizhen_update_debug_label(&snapshot);

    if (snapshot.sequence == g_last_snapshot_sequence)
    {
        if (WANGZHEN_STATE_COUNTDOWN == snapshot.state)
        {
            g_shizhen_diag_countdown_label_skip_count++;
        }
        uint32_t const runtime_ms = lv_tick_elaps(timer_start_tick);
        g_shizhen_diag_timer_runtime_ms = runtime_ms;
        if (runtime_ms > g_shizhen_diag_timer_runtime_max_ms)
        {
            g_shizhen_diag_timer_runtime_max_ms = runtime_ms;
        }
        return;
    }

    if ((WANGZHEN_STATE_RESULT != snapshot.state) && (WANGZHEN_STATE_ERROR != snapshot.state))
    {
        uint32_t const now = lv_tick_get();
        if ((0U != g_last_text_update_tick) && (lv_tick_elaps(g_last_text_update_tick) < WANGZHEN_TEXT_REFRESH_MS))
        {
            uint32_t const runtime_ms = lv_tick_elaps(timer_start_tick);
            g_shizhen_diag_timer_runtime_ms = runtime_ms;
            if (runtime_ms > g_shizhen_diag_timer_runtime_max_ms)
            {
                g_shizhen_diag_timer_runtime_max_ms = runtime_ms;
            }
            return;
        }
        g_last_text_update_tick = now;
    }

    g_last_snapshot_sequence = snapshot.sequence;

    uint32_t const stable_display =
        (snapshot.stable_count > WANGZHEN_STABLE_FRAMES_REQUIRED) ? WANGZHEN_STABLE_FRAMES_REQUIRED : snapshot.stable_count;
    (void) snprintf(text,
                    sizeof(text),
                    "状态: %s\n画面: %s\n稳定: %lu/5",
                    shizhen_state_text(snapshot.state),
                    shizhen_quality_text(snapshot.quality_score),
                    (unsigned long) stable_display);
    shizhen_label_set_text_if_changed(gp_status_label,
                                      g_status_text_cache,
                                      sizeof(g_status_text_cache),
                                      text);

    if (WANGZHEN_STATE_COUNTDOWN == snapshot.state)
    {
        /* Countdown text is updated from the local LVGL tick above. Do not overwrite it here. */
    }
    else
    {
        if (WANGZHEN_STATE_INIT_CAMERA == snapshot.state)
        {
            (void) snprintf(text,
                            sizeof(text),
                            "提示: 摄像头初始化中\ninit=%d i2c=%d id=%04lX",
                            g_camera_init_ret,
                            g_ov5640_i2c_open_ret,
                            (unsigned long) g_ov5640_id);
            shizhen_label_set_text_if_changed(gp_progress_label,
                                              g_progress_text_cache,
                                              sizeof(g_progress_text_cache),
                                              text);
        }
        else if (WANGZHEN_STATE_LIVE_PREVIEW == snapshot.state)
        {
            if (0U == snapshot.preview_sequence)
            {
                (void) snprintf(text,
                                sizeof(text),
                                "提示: 等待画面\ncap=%d ceu=%d",
                                g_camera_capture_ret,
                                g_ceu_capture_last_error);
                shizhen_label_set_text_if_changed(gp_progress_label,
                                                  g_progress_text_cache,
                                                  sizeof(g_progress_text_cache),
                                                  text);
            }
            else if (snapshot.quality_score >= WANGZHEN_QUALITY_THRESHOLD)
            {
                shizhen_label_set_text_if_changed(gp_progress_label,
                                                  g_progress_text_cache,
                                                  sizeof(g_progress_text_cache),
                                                  "提示: 检测到舌体\n请保持不动");
            }
            else
            {
                shizhen_label_set_text_if_changed(gp_progress_label,
                                                  g_progress_text_cache,
                                                  sizeof(g_progress_text_cache),
                                                  "提示: 请将舌头伸到框内");
            }
        }
        else if ((WANGZHEN_STATE_CAPTURE_1 == snapshot.state) || (WANGZHEN_STATE_CAPTURE_2 == snapshot.state))
        {
            (void) snprintf(text,
                            sizeof(text),
                            "提示: 拍摄中\n第 %lu/%u 张",
                            (unsigned long) snapshot.capture_progress,
                            (unsigned) WANGZHEN_CAPTURE_COUNT);
            shizhen_label_set_text_if_changed(gp_progress_label,
                                              g_progress_text_cache,
                                              sizeof(g_progress_text_cache),
                                              text);
        }
        else if (WANGZHEN_STATE_PROCESSING == snapshot.state)
        {
            shizhen_label_set_text_if_changed(gp_progress_label,
                                              g_progress_text_cache,
                                              sizeof(g_progress_text_cache),
                                              "提示: 处理中");
        }
        else if (WANGZHEN_STATE_RESULT == snapshot.state)
        {
            shizhen_label_set_text_if_changed(gp_progress_label,
                                              g_progress_text_cache,
                                              sizeof(g_progress_text_cache),
                                              "提示: 完成");
        }
        else if (WANGZHEN_STATE_ERROR == snapshot.state)
        {
            shizhen_label_set_text_if_changed(gp_progress_label,
                                              g_progress_text_cache,
                                              sizeof(g_progress_text_cache),
                                              "提示: 失败\n请重试");
        }
    }

    if ((WANGZHEN_STATE_RESULT == snapshot.state) || (WANGZHEN_STATE_ERROR == snapshot.state))
    {
        bool const result_layout_changed =
            (snapshot.sequence != g_last_result_sequence) ||
            (snapshot.preview_sequence != g_last_result_preview_sequence);

        if (result_layout_changed)
        {
            lv_obj_add_flag(gp_status_label, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(gp_progress_label, LV_OBJ_FLAG_HIDDEN);
            g_wangzhen_retry_handled = false;
            lv_obj_remove_flag(gp_retry_button, LV_OBJ_FLAG_HIDDEN);
            shizhen_set_result_label_bounds();
            lv_obj_set_pos(gp_crop_image, WANGZHEN_CROP_X, WANGZHEN_CROP_Y);
            lv_obj_set_size(gp_crop_image, WANGZHEN_CROP_THUMB_WIDTH, WANGZHEN_CROP_THUMB_HEIGHT);
            lv_image_set_scale(gp_crop_image, 256U);

            shizhen_set_overlay_box_from_camera(SHIZHEN_OVERLAY_BOX_MOUTH_ROI,
                                                false,
                                                0U,
                                                0U,
                                                0U,
                                                0U,
                                                0x001FU,
                                                2U);
            shizhen_set_overlay_box_from_camera(SHIZHEN_OVERLAY_BOX_BBOX,
                                                false,
                                                0U,
                                                0U,
                                                0U,
                                                0U,
                                                0x07E0U,
                                                3U);
            lv_obj_add_flag(gp_mouth_roi_box, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(gp_bbox_box, LV_OBJ_FLAG_HIDDEN);

            if (NULL != snapshot.p_crop_rgb565)
            {
                shizhen_make_crop_thumbnail(snapshot.p_crop_rgb565);
                framebuffer_cache_sync(g_ui_crop_thumb_buffer, sizeof(g_ui_crop_thumb_buffer));
                shizhen_image_dsc_set(&g_crop_dsc,
                                      WANGZHEN_CROP_THUMB_WIDTH,
                                      WANGZHEN_CROP_THUMB_HEIGHT,
                                      g_ui_crop_thumb_buffer);
                lv_image_set_src(gp_crop_image, &g_crop_dsc);
                lv_obj_remove_flag(gp_crop_image, LV_OBJ_FLAG_HIDDEN);
                lv_obj_move_foreground(gp_crop_image);
            }
        }

        if ((WANGZHEN_STATE_ERROR == snapshot.state) || (0 != snapshot.inference_ret))
        {
            g_assessment_wang_valid = false;
            (void) snprintf(text,
                            sizeof(text),
                            "望诊未完成\n\n图像质量不足\n请点击重试");
        }
        else
        {
            g_assessment_wang_snapshot = snapshot;
            g_assessment_wang_valid = true;
            (void) snprintf(text,
                            sizeof(text),
                            "望诊已完成\n\n舌象结果已保存\n请进入下一步");
        }
        if ((NULL != gp_back_button) && lv_obj_is_valid(gp_back_button))
        {
            lv_obj_t * p_back_label = lv_obj_get_child(gp_back_button, 0);
            if (NULL != p_back_label)
            {
                lv_label_set_text(p_back_label,
                                  (g_assessment_wang_valid && !g_shizhen_flow_debug_mode) ? "下一步：闻诊" : "返回");
            }
        }
        shizhen_label_set_text_if_changed(gp_result_label,
                                          g_result_text_cache,
                                          sizeof(g_result_text_cache),
                                          text);
        lv_obj_remove_flag(gp_result_label, LV_OBJ_FLAG_HIDDEN);
        shizhen_keep_buttons_front();
        g_last_result_sequence = snapshot.sequence;
        g_last_result_preview_sequence = snapshot.preview_sequence;
    }

    uint32_t const runtime_ms = lv_tick_elaps(timer_start_tick);
    g_shizhen_diag_timer_runtime_ms = runtime_ms;
    if (runtime_ms > g_shizhen_diag_timer_runtime_max_ms)
    {
        g_shizhen_diag_timer_runtime_max_ms = runtime_ms;
    }
}

static void shizhen_cleanup_wangzhen_timer(void)
{
    if (NULL != gp_wangzhen_timer)
    {
        lv_timer_delete(gp_wangzhen_timer);
        gp_wangzhen_timer = NULL;
    }

    display_overlay_clear_preview();
    display_overlay_clear_boxes();
    (void) display_preview_layer_disable();
}

static bool shizhen_preview_diag_mode_enabled(void)
{
    return SHIZHEN_PREVIEW_MODE_LIVE != g_shizhen_diag_preview_mode;
}

static bool shizhen_live_overlay_enabled(void)
{
    return (0U != g_shizhen_diag_live_overlay_enable) && (!shizhen_preview_diag_mode_enabled());
}

static bool shizhen_live_preview_update_allowed(wangzhen_state_t state)
{
    return (WANGZHEN_STATE_LIVE_PREVIEW == state) || (WANGZHEN_STATE_COUNTDOWN == state);
}

static bool shizhen_touch_in_rect(int32_t x, int32_t y, int32_t rx, int32_t ry, int32_t rw, int32_t rh)
{
    return (x >= rx) && (x < (rx + rw)) && (y >= ry) && (y < (ry + rh));
}

static bool shizhen_touch_in_right_button(int32_t x, int32_t y, int32_t button_y)
{
    return shizhen_touch_in_rect(x,
                                 y,
                                 WANGZHEN_SIDE_HIT_X,
                                 button_y - WANGZHEN_BUTTON_HIT_Y_PAD,
                                 WANGZHEN_SIDE_HIT_W,
                                 WANGZHEN_BUTTON_HIT_H);
}

static bool shizhen_handle_touch_hotzones(void)
{
    int32_t x;
    int32_t y;
    bool pressed;
    if ((0U == g_shizhen_diag_touch_poll_enable) || (!lvgl_port_touch_poll_state(&x, &y, &pressed)))
    {
        lvgl_port_touch_get_state(&x, &y, &pressed);
    }

    g_shizhen_diag_touch_x = x;
    g_shizhen_diag_touch_y = y;
    g_shizhen_diag_touch_pressed = pressed ? 1U : 0U;

    if (!pressed)
    {
        g_wangzhen_touch_was_pressed = false;
        g_wangzhen_back_touch_latched = false;
        g_wangzhen_retry_touch_latched = false;
        return false;
    }

    g_wangzhen_touch_was_pressed = true;

    if ((NULL != gp_retry_button) &&
        (!lv_obj_has_flag(gp_retry_button, LV_OBJ_FLAG_HIDDEN)) &&
        shizhen_touch_in_right_button(x, y, WANGZHEN_RETRY_Y))
    {
        if (!g_wangzhen_retry_touch_latched)
        {
            g_wangzhen_retry_touch_latched = true;
            g_shizhen_diag_retry_hotzone_count++;
            g_shizhen_diag_touch_hard_retry_count++;
            shizhen_handle_wangzhen_retry();
            return true;
        }

        return false;
    }

    if (shizhen_touch_in_right_button(x, y, WANGZHEN_BACK_Y))
    {
        if (!g_wangzhen_back_touch_latched)
        {
            g_wangzhen_back_touch_latched = true;
            g_shizhen_diag_back_hotzone_count++;
            g_shizhen_diag_touch_hard_back_count++;
            shizhen_handle_wangzhen_back();
            return true;
        }

        return false;
    }

    g_wangzhen_back_touch_latched = false;
    g_wangzhen_retry_touch_latched = false;
    return false;
}

static void shizhen_refresh_preview_image(void)
{
    shizhen_update_preview_diag(&g_preview_dsc);

    bool const use_live_overlay = shizhen_live_overlay_enabled();

    if (use_live_overlay)
    {
        lv_obj_add_flag(gp_preview_image, LV_OBJ_FLAG_HIDDEN);
    }
    else
    {
        lv_obj_remove_flag(gp_preview_image, LV_OBJ_FLAG_HIDDEN);
        lv_obj_invalidate(gp_preview_image);
        display_overlay_clear_preview();
    }
    g_shizhen_diag_ui_invalidate_count++;
}

static void shizhen_copy_preview_frame(uint16_t const * p_src)
{
    if (NULL == p_src)
    {
        return;
    }

    shizhen_capture_preview_src_diag(p_src);

    if (0U == g_shizhen_diag_preview_byte_swap)
    {
        memcpy(g_ui_preview_buffer, p_src, sizeof(g_ui_preview_buffer));
    }
    else
    {
        for (uint32_t i = 0U; i < (WANGZHEN_PREVIEW_WIDTH * WANGZHEN_PREVIEW_HEIGHT); i++)
        {
            uint16_t const pixel = p_src[i];
            g_ui_preview_buffer[i] = (uint16_t) ((pixel << 8) | (pixel >> 8));
        }
    }

    g_shizhen_diag_ui_copy_count++;
}

static fsp_err_t shizhen_submit_preview_layer_frame(uint16_t const * p_src)
{
    if (NULL == p_src)
    {
        return FSP_ERR_INVALID_POINTER;
    }

    uint16_t * p_dst = display_preview_layer_acquire();
    if (NULL == p_dst)
    {
        return FSP_ERR_NOT_OPEN;
    }

    shizhen_capture_preview_src_diag(p_src);

    for (uint32_t y = 0U; y < WANGZHEN_PREVIEW_HEIGHT; y++)
    {
        uint16_t * p_dst0 = &p_dst[((y * 2U) * DISPLAY_BUFFER_STRIDE_PIXELS_INPUT1)];
        uint16_t * p_dst1 = &p_dst[((y * 2U + 1U) * DISPLAY_BUFFER_STRIDE_PIXELS_INPUT1)];
        uint16_t const * p_src_row = &p_src[y * WANGZHEN_PREVIEW_WIDTH];

        for (uint32_t x = 0U; x < WANGZHEN_PREVIEW_WIDTH; x++)
        {
            uint16_t pixel = p_src_row[x];
            if (0U != g_shizhen_diag_preview_byte_swap)
            {
                pixel = (uint16_t) ((pixel << 8) | (pixel >> 8));
            }

            uint32_t const dst_x = x * 2U;
            p_dst0[dst_x] = pixel;
            p_dst0[dst_x + 1U] = pixel;
            p_dst1[dst_x] = pixel;
            p_dst1[dst_x + 1U] = pixel;
        }
    }

    g_shizhen_diag_ui_copy_count++;
    return display_preview_layer_submit(p_dst);
}

static void shizhen_make_crop_thumbnail(uint16_t const * p_src)
{
    if (NULL == p_src)
    {
        memset(g_ui_crop_thumb_buffer, 0, sizeof(g_ui_crop_thumb_buffer));
        return;
    }

    for (uint32_t y = 0U; y < WANGZHEN_CROP_THUMB_HEIGHT; y++)
    {
        uint32_t const src_y = (y * WANGZHEN_CROP_HEIGHT) / WANGZHEN_CROP_THUMB_HEIGHT;
        for (uint32_t x = 0U; x < WANGZHEN_CROP_THUMB_WIDTH; x++)
        {
            uint32_t const src_x = (x * WANGZHEN_CROP_WIDTH) / WANGZHEN_CROP_THUMB_WIDTH;
            g_ui_crop_thumb_buffer[(y * WANGZHEN_CROP_THUMB_WIDTH) + x] =
                p_src[(src_y * WANGZHEN_CROP_WIDTH) + src_x];
        }
    }
}

static void shizhen_capture_preview_src_diag(uint16_t const * p_src)
{
    if (NULL == p_src)
    {
        g_shizhen_diag_preview_src_addr = 0U;
        g_shizhen_diag_preview_src_pixel_first = 0U;
        g_shizhen_diag_preview_src_pixel_center = 0U;
        g_shizhen_diag_preview_src_pixel_last = 0U;
        return;
    }

    g_shizhen_diag_preview_src_addr = (uintptr_t) p_src;
    g_shizhen_diag_preview_src_pixel_first = p_src[0];
    g_shizhen_diag_preview_src_pixel_center =
        p_src[((WANGZHEN_PREVIEW_HEIGHT / 2U) * WANGZHEN_PREVIEW_WIDTH) + (WANGZHEN_PREVIEW_WIDTH / 2U)];
    g_shizhen_diag_preview_src_pixel_last = p_src[(WANGZHEN_PREVIEW_WIDTH * WANGZHEN_PREVIEW_HEIGHT) - 1U];
}

static void shizhen_handle_wangzhen_back(void)
{
    if (g_wangzhen_back_handled)
    {
        return;
    }

    g_wangzhen_back_handled = true;
    (void) wangzhen_stop();
    if (g_shizhen_flow_debug_mode)
    {
        shizhen_show_home();
    }
    else if (g_assessment_wang_valid)
    {
        shizhen_flow_go_next();
    }
    else
    {
        shizhen_flow_go_back();
    }
}

static void shizhen_handle_wangzhen_retry(void)
{
    if (g_wangzhen_retry_handled)
    {
        return;
    }

    g_wangzhen_retry_handled = true;
    g_assessment_wang_valid = false;
    display_overlay_clear_preview();
    display_overlay_clear_boxes();
    (void) display_preview_layer_enable_test_pattern();
    (void) wangzhen_start();

    lv_obj_add_flag(gp_retry_button, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(gp_crop_image, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(gp_result_label, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(gp_fixed_roi_box, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(gp_mouth_roi_box, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(gp_bbox_box, LV_OBJ_FLAG_HIDDEN);
    display_overlay_clear_boxes();
    lv_obj_remove_flag(gp_init_label, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(gp_status_label, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(gp_progress_label, LV_OBJ_FLAG_HIDDEN);
    g_last_preview_sequence = 0U;
    g_last_snapshot_sequence = 0U;
    g_last_result_sequence = 0U;
    g_last_result_preview_sequence = 0U;
    g_last_preview_update_tick = 0U;
    g_last_debug_update_tick = 0U;
    g_last_text_update_tick = 0U;
    g_shizhen_diag_timer_interval_ms = 0U;
    g_shizhen_diag_timer_interval_max_ms = 0U;
    g_shizhen_diag_timer_runtime_ms = 0U;
    g_shizhen_diag_timer_runtime_max_ms = 0U;
    g_shizhen_diag_ui_copy_ms = 0U;
    g_shizhen_diag_ui_copy_max_ms = 0U;
    g_shizhen_diag_ui_preview_gap_ms = 0U;
    g_shizhen_diag_ui_preview_gap_max_ms = 0U;
    g_shizhen_diag_countdown_label_count = 0U;
    g_shizhen_diag_countdown_label_ms = 0U;
    g_shizhen_diag_countdown_label_skip_count = 0U;
    g_countdown_display_active = false;
    g_countdown_display_base_tick = 0U;
    g_countdown_display_base_ms = 0U;
    g_countdown_display_last_snapshot_ms = 0U;
    g_wangzhen_back_touch_latched = false;
    g_wangzhen_retry_touch_latched = false;
    g_status_text_cache[0] = '\0';
    g_progress_text_cache[0] = '\0';
    g_countdown_text_cache[0] = '\0';
    g_result_text_cache[0] = '\0';
    g_preview_hint_text_cache[0] = '\0';
    memset(g_ui_crop_thumb_buffer, 0, sizeof(g_ui_crop_thumb_buffer));
    lv_label_set_text(gp_init_label, "摄像头初始化中");
    lv_label_set_text(gp_countdown_label, "");
    lv_label_set_text(gp_status_label, "状态: 初始化\n画面: 等待\n稳定: 0/5");
    lv_label_set_text(gp_progress_label, "提示: 等待摄像头");
    shizhen_set_wangzhen_layout(WANGZHEN_UI_LAYOUT_CAPTURE);
    shizhen_keep_buttons_front();
}

static void shizhen_set_wangzhen_layout(wangzhen_ui_layout_t layout)
{
    if (layout == g_wangzhen_ui_layout)
    {
        return;
    }

    g_wangzhen_ui_layout = layout;

    if (WANGZHEN_UI_LAYOUT_CAPTURE == layout)
    {
        lv_obj_remove_flag(gp_preview_bg, LV_OBJ_FLAG_HIDDEN);
        if (!shizhen_live_overlay_enabled())
        {
            lv_obj_remove_flag(gp_preview_image, LV_OBJ_FLAG_HIDDEN);
        }
        lv_obj_remove_flag(gp_status_label, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(gp_progress_label, LV_OBJ_FLAG_HIDDEN);
        if (shizhen_live_overlay_enabled())
        {
            lv_obj_add_flag(gp_preview_hint_label, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(gp_fixed_roi_box, LV_OBJ_FLAG_HIDDEN);
            shizhen_set_capture_overlay_boxes(false);
        }
        else
        {
            lv_obj_remove_flag(gp_preview_hint_label, LV_OBJ_FLAG_HIDDEN);
            shizhen_set_capture_overlay_boxes(true);
        }
        lv_obj_add_flag(gp_result_label, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(gp_crop_image, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(gp_retry_button, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(gp_mouth_roi_box, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(gp_bbox_box, LV_OBJ_FLAG_HIDDEN);
    }
    else if (WANGZHEN_UI_LAYOUT_WAIT == layout)
    {
        shizhen_set_capture_overlay_boxes(false);
        lv_obj_add_flag(gp_preview_image, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(gp_preview_hint_label, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(gp_fixed_roi_box, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(gp_mouth_roi_box, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(gp_bbox_box, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(gp_crop_image, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(gp_result_label, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(gp_retry_button, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(gp_preview_bg, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(gp_init_label, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(gp_status_label, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(gp_progress_label, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(gp_progress_label, "提示: 正在分析，请稍等");
    }
    else
    {
        (void) display_preview_layer_disable();
        display_overlay_clear_preview();
        display_overlay_clear_boxes();
        lv_obj_add_flag(gp_preview_bg, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(gp_preview_image, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(gp_preview_hint_label, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(gp_init_label, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(gp_fixed_roi_box, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(gp_mouth_roi_box, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(gp_bbox_box, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(gp_status_label, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(gp_progress_label, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(gp_result_label, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_pos(gp_crop_image, WANGZHEN_CROP_X, WANGZHEN_CROP_Y);
        lv_obj_set_size(gp_crop_image, WANGZHEN_CROP_THUMB_WIDTH, WANGZHEN_CROP_THUMB_HEIGHT);
        lv_obj_remove_flag(gp_retry_button, LV_OBJ_FLAG_HIDDEN);
    }

    shizhen_keep_buttons_front();
}

static void shizhen_fill_preview_diag_mode(void)
{
    static uint16_t const colors[] =
    {
        0xF800U,
        0x07E0U,
        0x001FU,
        0xFFE0U,
        0xF81FU,
        0x07FFU,
        0xFFFFU,
        0x0000U,
    };

    uint16_t solid_color = 0x0000U;
    bool use_solid = true;

    switch (g_shizhen_diag_preview_mode)
    {
        case SHIZHEN_PREVIEW_MODE_SOLID_RED:
            solid_color = 0xF800U;
            break;
        case SHIZHEN_PREVIEW_MODE_SOLID_GREEN:
            solid_color = 0x07E0U;
            break;
        case SHIZHEN_PREVIEW_MODE_SOLID_BLUE:
            solid_color = 0x001FU;
            break;
        case SHIZHEN_PREVIEW_MODE_SOLID_WHITE:
            solid_color = 0xFFFFU;
            break;
        case SHIZHEN_PREVIEW_MODE_SOLID_BLACK:
            solid_color = 0x0000U;
            break;
        case SHIZHEN_PREVIEW_MODE_TEST_PATTERN:
        default:
            use_solid = false;
            break;
    }

    for (uint32_t y = 0; y < WANGZHEN_PREVIEW_HEIGHT; y++)
    {
        for (uint32_t x = 0; x < WANGZHEN_PREVIEW_WIDTH; x++)
        {
            uint16_t color = solid_color;

            if (!use_solid)
            {
                uint32_t const bar = (x * (uint32_t) (sizeof(colors) / sizeof(colors[0]))) / WANGZHEN_PREVIEW_WIDTH;
                color = colors[bar];

                if (((x / 32U) ^ (y / 32U)) & 1U)
                {
                    color = (uint16_t) ((color >> 1) & 0x7BEFU);
                }
            }

            g_ui_preview_buffer[(y * WANGZHEN_PREVIEW_WIDTH) + x] = color;
        }
    }

    g_shizhen_diag_ui_fill_count++;
    shizhen_update_preview_diag(&g_preview_dsc);
}

static void shizhen_set_capture_overlay_boxes(bool enabled)
{
    bool const show = enabled && shizhen_preview_diag_mode_enabled();

    shizhen_set_overlay_box_from_camera(SHIZHEN_OVERLAY_BOX_FIXED_ROI,
                                        show,
                                        WANGZHEN_ROI_MIN_X,
                                        WANGZHEN_ROI_MIN_Y,
                                        WANGZHEN_ROI_MAX_X,
                                        WANGZHEN_ROI_MAX_Y,
                                        0xFFE0U,
                                        3U);
    shizhen_set_overlay_box_from_camera(SHIZHEN_OVERLAY_BOX_CENTER_GUIDE,
                                        show,
                                        WANGZHEN_GUIDE_MIN_X,
                                        WANGZHEN_GUIDE_MIN_Y,
                                        WANGZHEN_GUIDE_MAX_X,
                                        WANGZHEN_GUIDE_MAX_Y,
                                        0x07FFU,
                                        2U);
}

static void shizhen_update_preview_hint(wangzhen_snapshot_t const * p_snapshot)
{
    if ((NULL == gp_preview_hint_label) || (NULL == p_snapshot))
    {
        return;
    }

    if ((WANGZHEN_UI_LAYOUT_CAPTURE != g_wangzhen_ui_layout) || shizhen_live_overlay_enabled())
    {
        lv_obj_add_flag(gp_preview_hint_label, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    lv_obj_remove_flag(gp_preview_hint_label, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(gp_preview_hint_label);

    if (WANGZHEN_STATE_COUNTDOWN == p_snapshot->state)
    {
        shizhen_label_set_text_if_changed(gp_preview_hint_label,
                                          g_preview_hint_text_cache,
                                          sizeof(g_preview_hint_text_cache),
                                          "保持不动");
    }
    else if (p_snapshot->quality_score >= WANGZHEN_QUALITY_THRESHOLD)
    {
        shizhen_label_set_text_if_changed(gp_preview_hint_label,
                                          g_preview_hint_text_cache,
                                          sizeof(g_preview_hint_text_cache),
                                          "位置合适，尽量居中");
    }
    else
    {
        shizhen_label_set_text_if_changed(gp_preview_hint_label,
                                          g_preview_hint_text_cache,
                                          sizeof(g_preview_hint_text_cache),
                                          "请尽量让舌头居中");
    }
}

static void shizhen_image_dsc_set(lv_image_dsc_t * p_dsc,
                                  uint32_t w,
                                  uint32_t h,
                                  uint16_t const * p_data)
{
    memset(p_dsc, 0, sizeof(*p_dsc));
    p_dsc->header.magic = LV_IMAGE_HEADER_MAGIC;
    p_dsc->header.cf = LV_COLOR_FORMAT_RGB565;
    p_dsc->header.w = (uint16_t) w;
    p_dsc->header.h = (uint16_t) h;
    p_dsc->header.stride = (uint16_t) (w * 2U);
    p_dsc->data_size = w * h * 2U;
    p_dsc->data = (uint8_t const *) p_data;
    if (p_dsc == &g_preview_dsc)
    {
        shizhen_update_preview_diag(p_dsc);
    }
}

static void shizhen_update_preview_diag(lv_image_dsc_t const * p_dsc)
{
    g_shizhen_diag_ui_buffer_addr = (uintptr_t) g_ui_preview_buffer;
    g_shizhen_diag_preview_dsc_addr = (uintptr_t) p_dsc;
    g_shizhen_diag_preview_pixel_first = g_ui_preview_buffer[0];
    g_shizhen_diag_preview_pixel_center =
        g_ui_preview_buffer[((WANGZHEN_PREVIEW_HEIGHT / 2U) * WANGZHEN_PREVIEW_WIDTH) + (WANGZHEN_PREVIEW_WIDTH / 2U)];
    g_shizhen_diag_preview_pixel_last =
        g_ui_preview_buffer[(WANGZHEN_PREVIEW_WIDTH * WANGZHEN_PREVIEW_HEIGHT) - 1U];

    if (NULL != p_dsc)
    {
        g_shizhen_diag_preview_dsc_cf = (uint32_t) p_dsc->header.cf;
        g_shizhen_diag_preview_dsc_w = p_dsc->header.w;
        g_shizhen_diag_preview_dsc_h = p_dsc->header.h;
        g_shizhen_diag_preview_dsc_stride = p_dsc->header.stride;
        g_shizhen_diag_preview_dsc_data_size = p_dsc->data_size;
    }
}

static void shizhen_update_box_from_camera(lv_obj_t * p_box,
                                           uint32_t min_x,
                                           uint32_t min_y,
                                           uint32_t max_x,
                                           uint32_t max_y)
{
    if ((NULL == p_box) || (max_x <= min_x) || (max_y <= min_y))
    {
        return;
    }

    int32_t const x = WANGZHEN_PREVIEW_X +
                      (int32_t) ((min_x * WANGZHEN_PREVIEW_DISPLAY_WIDTH) / 800U);
    int32_t const y = WANGZHEN_PREVIEW_Y +
                      (int32_t) ((min_y * WANGZHEN_PREVIEW_DISPLAY_HEIGHT) / 600U);
    int32_t const w = (int32_t) (((max_x - min_x) * WANGZHEN_PREVIEW_DISPLAY_WIDTH) / 800U);
    int32_t const h = (int32_t) (((max_y - min_y) * WANGZHEN_PREVIEW_DISPLAY_HEIGHT) / 600U);

    lv_obj_set_pos(p_box, x, y);
    lv_obj_set_size(p_box, w, h);
}

static void shizhen_set_overlay_box_from_camera(uint32_t index,
                                                bool enabled,
                                                uint32_t min_x,
                                                uint32_t min_y,
                                                uint32_t max_x,
                                                uint32_t max_y,
                                                uint16_t color,
                                                uint32_t border_width)
{
    if ((!enabled) || (max_x <= min_x) || (max_y <= min_y))
    {
        display_overlay_set_box(index, false, 0U, 0U, 0U, 0U, color, border_width);
        return;
    }

    if (0U == g_shizhen_diag_overlay_enable)
    {
        display_overlay_set_box(index, false, 0U, 0U, 0U, 0U, color, border_width);
        return;
    }

    uint32_t const x = WANGZHEN_PREVIEW_X + ((min_x * WANGZHEN_PREVIEW_DISPLAY_WIDTH) / APP_CAMERA_WIDTH);
    uint32_t const y = WANGZHEN_PREVIEW_Y + ((min_y * WANGZHEN_PREVIEW_DISPLAY_HEIGHT) / APP_CAMERA_HEIGHT);
    uint32_t const w = ((max_x - min_x) * WANGZHEN_PREVIEW_DISPLAY_WIDTH) / APP_CAMERA_WIDTH;
    uint32_t const h = ((max_y - min_y) * WANGZHEN_PREVIEW_DISPLAY_HEIGHT) / APP_CAMERA_HEIGHT;

    display_overlay_set_box(index, true, x, y, w, h, color, border_width);
}

static void shizhen_update_debug_label(wangzhen_snapshot_t const * p_snapshot)
{
#if SHIZHEN_UI_DEBUG_PANEL_ENABLE
    if ((NULL == gp_debug_label) || (0U == g_shizhen_diag_panel_mode) || (NULL == p_snapshot))
    {
        if (NULL != gp_debug_label)
        {
            lv_label_set_text(gp_debug_label, "");
            lv_obj_add_flag(gp_debug_label, LV_OBJ_FLAG_HIDDEN);
        }
        return;
    }

    lv_obj_remove_flag(gp_debug_label, LV_OBJ_FLAG_HIDDEN);

    char text[1200];
    uint32_t const now = lv_tick_get();
    if ((0U != g_last_debug_update_tick) && (lv_tick_elaps(g_last_debug_update_tick) < 500U))
    {
        return;
    }
    g_last_debug_update_tick = now;

    (void) snprintf(text,
                    sizeof(text),
                    "DBG t=%lu st=%ld err=%ld seq=%lu/%lu has=%lu q=%ld\n"
                    "cam init=%d warm=%d/%lu cap=%d ceu=%d frm=%lu/%lu drop=%lu\n"
                    "cam ms cap=%lu/%lu score=%lu/%lu conv=%lu/%lu loop=%lu/%lu pub=%lu/%lu cd=%lu/%lu\n"
                    "cam2 snap=%lu/%lu cache=%lu/%lu gap=%lu/%lu cnt=%lu post=%lu/%lu liveTO=%lu\n"
                    "ui ms int=%lu/%lu run=%lu/%lu copy=%lu/%lu cd=%lu/%lu skip=%lu\n"
                    "disp flush=%lu/%lu cnt=%lu buf=%lu/%lu uiGap=%lu/%lu ov=%ld r%lu/%lu a%lu/%lu s%lu/%lu\n"
                    "ov xclk=%d/%d i2c=%d idr=%d id=%04lX ev=%lu lock=%lu/%lu all=%lu/%lu\n"
                    "ui copy=%lu inv=%lu pix=%04lX/%04lX/%04lX src=%08lX\n"
                    "tp lv=%ld,%ld,%ld gt=%ld,%ld raw=%ld,%ld rd=%lu hit=%lu/%lu rescue=%lu backY=%u",
                    (unsigned long) g_shizhen_diag_timer_count,
                    (long) p_snapshot->state,
                    (long) p_snapshot->last_error,
                    (unsigned long) p_snapshot->sequence,
                    (unsigned long) p_snapshot->preview_sequence,
                    (unsigned long) g_shizhen_diag_snapshot_has_preview,
                    (long) p_snapshot->quality_score,
                    g_camera_init_ret,
                    g_camera_warmup_ret,
                    (unsigned long) g_camera_warmup_index,
                    g_camera_capture_ret,
                    g_ceu_capture_last_error,
                    (unsigned long) g_camera_preview_frame_count,
                    (unsigned long) g_camera_preview_convert_count,
                    (unsigned long) g_camera_preview_drop_count,
                    (unsigned long) g_wangzhen_diag_capture_ms,
                    (unsigned long) g_wangzhen_diag_capture_max_ms,
                    (unsigned long) g_wangzhen_diag_score_ms,
                    (unsigned long) g_wangzhen_diag_score_max_ms,
                    (unsigned long) g_wangzhen_diag_convert_ms,
                    (unsigned long) g_wangzhen_diag_convert_max_ms,
                    (unsigned long) g_wangzhen_diag_loop_ms,
                    (unsigned long) g_wangzhen_diag_loop_max_ms,
                    (unsigned long) g_wangzhen_diag_publish_interval_ms,
                    (unsigned long) g_wangzhen_diag_publish_interval_max_ms,
                    (unsigned long) g_wangzhen_diag_countdown_loop_count,
                    (unsigned long) g_wangzhen_diag_countdown_enter_count,
                    (unsigned long) g_wangzhen_diag_snapshot_publish_interval_ms,
                    (unsigned long) g_wangzhen_diag_snapshot_publish_interval_max_ms,
                    (unsigned long) g_wangzhen_diag_cache_copy_ms,
                    (unsigned long) g_wangzhen_diag_cache_copy_max_ms,
                    (unsigned long) g_wangzhen_diag_cache_interval_ms,
                    (unsigned long) g_wangzhen_diag_cache_interval_max_ms,
                    (unsigned long) g_wangzhen_diag_cache_count,
                    (unsigned long) g_wangzhen_diag_post_countdown_ms,
                    (unsigned long) g_wangzhen_diag_post_countdown_max_ms,
                    (unsigned long) g_wangzhen_diag_live_capture_timeout_count,
                    (unsigned long) g_shizhen_diag_timer_interval_ms,
                    (unsigned long) g_shizhen_diag_timer_interval_max_ms,
                    (unsigned long) g_shizhen_diag_timer_runtime_ms,
                    (unsigned long) g_shizhen_diag_timer_runtime_max_ms,
                    (unsigned long) g_shizhen_diag_ui_copy_ms,
                    (unsigned long) g_shizhen_diag_ui_copy_max_ms,
                    (unsigned long) g_shizhen_diag_countdown_label_count,
                    (unsigned long) g_shizhen_diag_countdown_label_ms,
                    (unsigned long) g_shizhen_diag_countdown_label_skip_count,
                    (unsigned long) g_display_diag_lvgl_flush_ms,
                    (unsigned long) g_display_diag_lvgl_flush_max_ms,
                    (unsigned long) g_display_diag_lvgl_flush_count,
                    (unsigned long) g_display_diag_buffer_change_ms,
                    (unsigned long) g_display_diag_buffer_change_max_ms,
                    (unsigned long) g_shizhen_diag_ui_preview_gap_ms,
                    (unsigned long) g_shizhen_diag_ui_preview_gap_max_ms,
                    (long) g_display_diag_overlay_refresh_ret,
                    (unsigned long) g_display_diag_overlay_refresh_ms,
                    (unsigned long) g_display_diag_overlay_refresh_max_ms,
                    (unsigned long) g_display_diag_overlay_apply_ms,
                    (unsigned long) g_display_diag_overlay_apply_max_ms,
                    (unsigned long) g_display_diag_overlay_sync_ms,
                    (unsigned long) g_display_diag_overlay_sync_max_ms,
                    g_ov5640_xclk_open_ret,
                    g_ov5640_xclk_start_ret,
                    g_ov5640_i2c_open_ret,
                    g_ov5640_id_read_ret,
                    (unsigned long) g_ov5640_id,
                    (unsigned long) g_ov5640_i2c_last_event,
                    (unsigned long) g_ov5640_i2c_lock_count,
                    (unsigned long) g_gt911_diag_i2c_lock_count,
                    (unsigned long) g_shared_i2c_diag_lock_count,
                    (unsigned long) g_shared_i2c_diag_timeout_count,
                    (unsigned long) g_shizhen_diag_ui_copy_count,
                    (unsigned long) g_shizhen_diag_ui_invalidate_count,
                    (unsigned long) g_shizhen_diag_preview_pixel_first,
                    (unsigned long) g_shizhen_diag_preview_pixel_center,
                    (unsigned long) g_shizhen_diag_preview_pixel_last,
                    (unsigned long) g_shizhen_diag_preview_src_addr,
                    (long) g_lvgl_touch_diag_x,
                    (long) g_lvgl_touch_diag_y,
                    (long) g_lvgl_touch_diag_pressed,
                    (long) g_gt911_diag_last_x,
                    (long) g_gt911_diag_last_y,
                    (long) g_gt911_diag_raw_x,
                    (long) g_gt911_diag_raw_y,
                    (unsigned long) g_gt911_diag_read_count,
                    (unsigned long) g_shizhen_diag_back_hotzone_count,
                    (unsigned long) g_shizhen_diag_retry_hotzone_count,
                    (unsigned long) g_shizhen_diag_back_rescue_hit_count,
                    (unsigned) WANGZHEN_BACK_Y);
    lv_label_set_text(gp_debug_label, text);
    lv_obj_move_foreground(gp_debug_label);
#else
    LV_UNUSED(p_snapshot);
    if (NULL != gp_debug_label)
    {
        lv_label_set_text(gp_debug_label, "");
        lv_obj_add_flag(gp_debug_label, LV_OBJ_FLAG_HIDDEN);
    }
#endif
}

static char const * shizhen_state_text(wangzhen_state_t state)
{
    switch (state)
    {
        case WANGZHEN_STATE_IDLE:
            return "空闲";
        case WANGZHEN_STATE_INIT_CAMERA:
            return "初始化";
        case WANGZHEN_STATE_LIVE_PREVIEW:
            return "请伸舌";
        case WANGZHEN_STATE_FOCUSING:
            return "对焦中";
        case WANGZHEN_STATE_COUNTDOWN:
            return "倒计时";
        case WANGZHEN_STATE_CAPTURE_1:
        case WANGZHEN_STATE_CAPTURE_2:
            return "拍摄中";
        case WANGZHEN_STATE_PROCESSING:
            return "处理中";
        case WANGZHEN_STATE_RESULT:
            return "完成";
        case WANGZHEN_STATE_ERROR:
            return "失败";
        default:
            return "未知";
    }
}

static char const * shizhen_quality_text(int32_t score)
{
    if (score < 0)
    {
        return "等待";
    }

    return (score >= WANGZHEN_QUALITY_THRESHOLD) ? "达标" : "调整中";
}

static char const * shizhen_result_text(char const * const labels[3], uint8_t value)
{
    if ((NULL == labels) || (value >= 3U) || (NULL == labels[value]))
    {
        return "未知";
    }

    return labels[value];
}

static void shizhen_assessment_tab_event_cb(lv_event_t * p_event)
{
    uintptr_t const tab = (uintptr_t) lv_event_get_user_data(p_event);
    if (tab < SHIZHEN_ASSESSMENT_TAB_COUNT)
    {
        g_assessment_tab_index = (shizhen_assessment_tab_t) tab;
        shizhen_show_assessment();
    }
}

/* ---- 闻诊页 UI ---- */

static void shizhen_format_fixed_1(float value, char * p_buf, size_t buf_size)
{
    int32_t const whole = (int32_t) value;
    int32_t const frac = (int32_t) ((value - (float) whole) * 10.0f + 0.5f);
    if (frac < 0) { /* negative fraction rounds toward zero separately */ }
    (void) snprintf(p_buf, buf_size, "%ld.%1ld", (long) whole, (long) ((frac >= 0) ? frac : -frac));
}

static void shizhen_smell_timer_cb(lv_timer_t * p_timer)
{
    LV_UNUSED(p_timer);
    shizhen_smell_update_panel();
}

static void shizhen_smell_reset_measurement(void)
{
    g_smell_phase = SHIZHEN_SMELL_PHASE_INIT;
    g_smell_phase_start_tick_ms = lv_tick_get();
    g_smell_last_sample_count = 0U;
    g_smell_baseline_sum = 0U;
    g_smell_breath_sum = 0U;
    g_smell_baseline_count = 0U;
    g_smell_breath_count = 0U;
    g_smell_breath_peak_raw = 0U;
    g_smell_session_completed = false;
    g_smell_session_valid = false;
    g_smell_session_bad_breath = false;
    g_smell_session_baseline_raw = 0U;
    g_smell_session_final_raw = 0U;
    g_smell_session_delta_raw = 0U;
    shizhen_smell_debug_update(0U);
}

static void shizhen_smell_debug_update(uint32_t sample_count)
{
    uint32_t relative_threshold = ((uint32_t) g_smell_session_baseline_raw * SHIZHEN_SMELL_DELTA_PERCENT + 99U) /
                                  100U;
    uint32_t gated_relative_threshold = relative_threshold;
    uint32_t effective_threshold;
    uint32_t breath_average = 0U;

    if (gated_relative_threshold < SHIZHEN_SMELL_DELTA_MIN_RELATIVE_RAW)
    {
        gated_relative_threshold = SHIZHEN_SMELL_DELTA_MIN_RELATIVE_RAW;
    }
    effective_threshold = (gated_relative_threshold < SHIZHEN_SMELL_DELTA_RAW_THRESHOLD) ?
        gated_relative_threshold : SHIZHEN_SMELL_DELTA_RAW_THRESHOLD;
    if (g_smell_breath_count > 0U)
    {
        breath_average = g_smell_breath_sum / g_smell_breath_count;
    }

    g_shizhen_smell_debug.phase = (uint32_t) g_smell_phase;
    g_shizhen_smell_debug.sample_count = sample_count;
    g_shizhen_smell_debug.baseline_raw = g_smell_session_baseline_raw;
    g_shizhen_smell_debug.final_raw = g_smell_session_final_raw;
    g_shizhen_smell_debug.delta_raw = g_smell_session_delta_raw;
    g_shizhen_smell_debug.breath_average_raw = (breath_average > UINT16_MAX) ? UINT16_MAX : (uint16_t) breath_average;
    g_shizhen_smell_debug.breath_peak_raw = g_smell_breath_peak_raw;
    g_shizhen_smell_debug.relative_threshold_raw = (relative_threshold > UINT16_MAX) ? UINT16_MAX :
                                                   (uint16_t) relative_threshold;
    g_shizhen_smell_debug.effective_threshold_raw = (effective_threshold > UINT16_MAX) ? UINT16_MAX :
                                                    (uint16_t) effective_threshold;
    g_shizhen_smell_debug.baseline_count = g_smell_baseline_count;
    g_shizhen_smell_debug.breath_count = g_smell_breath_count;
    g_shizhen_smell_debug.session_completed = g_smell_session_completed;
    g_shizhen_smell_debug.session_valid = g_smell_session_valid;
    g_shizhen_smell_debug.bad_breath = g_smell_session_bad_breath;
}

static lv_obj_t * shizhen_smell_create_label(lv_obj_t * p_parent,
                                             char const * p_text,
                                             int32_t x,
                                             int32_t y,
                                             int32_t w,
                                             int32_t h,
                                             uint32_t color,
                                             bool title)
{
    lv_obj_t * p_label = lv_label_create(p_parent);
    lv_obj_set_style_text_font(p_label, &ui_font_zh_24, 0);
    lv_obj_set_style_text_color(p_label, lv_color_hex(color), 0);
    lv_label_set_long_mode(p_label, LV_LABEL_LONG_WRAP);
    lv_label_set_text(p_label, p_text);
    lv_obj_set_pos(p_label, x, y);
    lv_obj_set_size(p_label, w, h);
    LV_UNUSED(title);
    return p_label;
}

static lv_obj_t * shizhen_smell_create_card(lv_obj_t * p_parent,
                                            char const * p_title,
                                            char const * p_body,
                                            int32_t x,
                                            int32_t y,
                                            int32_t w,
                                            int32_t h,
                                            uint32_t accent_color,
                                            lv_obj_t ** pp_body_label)
{
    lv_obj_t * p_card = lv_obj_create(p_parent);
    lv_obj_remove_style_all(p_card);
    lv_obj_set_pos(p_card, x, y);
    lv_obj_set_size(p_card, w, h);
    lv_obj_set_style_radius(p_card, 8, 0);
    lv_obj_set_style_bg_color(p_card, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(p_card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(p_card, 1, 0);
    lv_obj_set_style_border_color(p_card, lv_color_hex(0xD7DCCF), 0);
    lv_obj_set_style_pad_all(p_card, 0, 0);
    lv_obj_clear_flag(p_card, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t * p_bar = lv_obj_create(p_card);
    lv_obj_remove_style_all(p_bar);
    lv_obj_set_pos(p_bar, 0, 0);
    lv_obj_set_size(p_bar, 8, h);
    lv_obj_set_style_bg_color(p_bar, lv_color_hex(accent_color), 0);
    lv_obj_set_style_bg_opa(p_bar, LV_OPA_COVER, 0);
    lv_obj_clear_flag(p_bar, LV_OBJ_FLAG_SCROLLABLE);

    shizhen_smell_create_label(p_card, p_title, 22, 12, w - 36, 30, accent_color, true);
    lv_obj_t * p_body_label = shizhen_smell_create_label(p_card, p_body, 22, 48, w - 36, h - 54, 0x27332C, false);
    if (NULL != pp_body_label)
    {
        *pp_body_label = p_body_label;
    }
    return p_card;
}

static void shizhen_show_smell_panel(void)
{
    lv_obj_t * p_screen = lv_scr_act();

    if (SHIZHEN_SMELL_PURE_LVGL_TEST)
    {
        lv_obj_t * p_main = shizhen_wenzhen_create_pure_card(p_screen, 58, 140, 908, 178);
        lv_obj_set_style_bg_color(p_main, lv_color_hex(0xFFFDF7), 0);

        lv_obj_t * p_icon = lv_obj_create(p_screen);
        lv_obj_remove_style_all(p_icon);
        lv_obj_set_pos(p_icon, 92, 174);
        lv_obj_set_size(p_icon, 116, 116);
        lv_obj_set_style_radius(p_icon, 58, 0);
        lv_obj_set_style_bg_color(p_icon, lv_color_hex(0xE8EFE3), 0);
        lv_obj_set_style_bg_opa(p_icon, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(p_icon, 1, 0);
        lv_obj_set_style_border_color(p_icon, lv_color_hex(0xC7A56A), 0);
        lv_obj_clear_flag(p_icon, LV_OBJ_FLAG_SCROLLABLE);

        lv_obj_t * p_icon_label = lv_label_create(p_icon);
        lv_obj_set_style_text_font(p_icon_label, &ui_font_zh_36, 0);
        lv_obj_set_style_text_color(p_icon_label, lv_color_hex(0x2F684A), 0);
        lv_obj_set_style_text_align(p_icon_label, LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_text(p_icon_label, "呼\n气");
        lv_obj_center(p_icon_label);

        shizhen_smell_create_label(p_screen, "当前引导", 238, 160, 220, 32, 0x2F684A, true);
        gp_smell_strength_card = p_main;
        gp_smell_strength_label =
            shizhen_smell_create_label(p_screen, "等待数据稳定", 238, 200, 676, 78, 0x27332C, false);

        lv_obj_t * p_strength_track = lv_obj_create(p_screen);
        lv_obj_remove_style_all(p_strength_track);
        lv_obj_set_pos(p_strength_track, 238, 288);
        lv_obj_set_size(p_strength_track, 676, 10);
        lv_obj_set_style_radius(p_strength_track, 8, 0);
        lv_obj_set_style_bg_color(p_strength_track, lv_color_hex(0xE1D8C5), 0);
        lv_obj_set_style_bg_opa(p_strength_track, LV_OPA_COVER, 0);
        lv_obj_clear_flag(p_strength_track, LV_OBJ_FLAG_SCROLLABLE);

        gp_smell_strength_bar = lv_obj_create(p_strength_track);
        lv_obj_remove_style_all(gp_smell_strength_bar);
        lv_obj_set_pos(gp_smell_strength_bar, 0, 0);
        lv_obj_set_size(gp_smell_strength_bar, 4, 10);
        lv_obj_set_style_radius(gp_smell_strength_bar, 8, 0);
        lv_obj_set_style_bg_color(gp_smell_strength_bar, lv_color_hex(0x2F684A), 0);
        lv_obj_set_style_bg_opa(gp_smell_strength_bar, LV_OPA_COVER, 0);
        lv_obj_clear_flag(gp_smell_strength_bar, LV_OBJ_FLAG_SCROLLABLE);

        (void) shizhen_wenzhen_create_pure_card(p_screen, 58, 340, 908, 58);
        gp_smell_row_status_label =
            shizhen_smell_create_label(p_screen, "口气: 等待", 92, 358, 180, 28, 0x27332C, false);
        gp_smell_row_strength_label =
            shizhen_smell_create_label(p_screen, "强度: --", 306, 358, 160, 28, 0x27332C, false);
        gp_smell_row_progress_label =
            shizhen_smell_create_label(p_screen, "进度: 0%", 514, 358, 160, 28, 0x27332C, false);
        gp_smell_row_remaining_label =
            shizhen_smell_create_label(p_screen, "剩余: --", 724, 358, 170, 28, 0x27332C, false);

        gp_smell_env_card = shizhen_wenzhen_create_pure_card(p_screen, 58, 420, 420, 96);
        shizhen_smell_create_label(p_screen, "环境参考", 92, 428, 180, 30, 0x2F684A, true);
        gp_smell_env_body =
            shizhen_smell_create_label(p_screen, "环境数据准备中\n不影响本次采集", 92, 460, 340, 42, 0x27332C, false);

        gp_smell_state_card = shizhen_wenzhen_create_pure_card(p_screen, 526, 420, 440, 96);
        shizhen_smell_create_label(p_screen, "采集结果", 560, 428, 180, 30, 0x2F684A, true);
        gp_smell_state_body =
            shizhen_smell_create_label(p_screen, "完成后显示结果", 560, 460, 360, 42, 0x27332C, false);

        shizhen_smell_create_label(p_screen,
                                   "结果仅作为健康管理参考，请结合问诊与望诊综合查看。",
                                   74,
                                   546,
                                   640,
                                   30,
                                   0x5D5A52,
                                   false);

        gp_smell_flow_button = shizhen_create_button(p_screen, "下一步：问诊", 760, 526, 206, 54);
        shizhen_wenzhen_style_pure_button(gp_smell_flow_button, true);
        gp_smell_flow_label = lv_obj_get_child(gp_smell_flow_button, 0);
    }
    else if (g_smell_background_active)
    {
        shizhen_smell_create_label(p_screen, "采集进度", 108, 100, 220, 32, 0x2E704B, true);
        gp_smell_strength_card = lv_obj_create(p_screen);
        lv_obj_remove_style_all(gp_smell_strength_card);
        lv_obj_set_pos(gp_smell_strength_card, 250, 132);
        lv_obj_set_size(gp_smell_strength_card, 690, 110);
        lv_obj_set_style_bg_opa(gp_smell_strength_card, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(gp_smell_strength_card, 0, 0);
        lv_obj_clear_flag(gp_smell_strength_card, LV_OBJ_FLAG_SCROLLABLE);
        gp_smell_strength_label =
            shizhen_smell_create_label(gp_smell_strength_card, "等待数据稳定", 0, 0, 690, 104, 0x27332C, false);
    }
    else
    {
        gp_smell_strength_card = shizhen_smell_create_card(p_screen,
                                                           "采集进度",
                                                           "等待数据稳定",
                                                           58,
                                                           144,
                                                           908,
                                                           180,
                                                           0xD9A928,
                                                           &gp_smell_strength_label);
    }

    if (!SHIZHEN_SMELL_PURE_LVGL_TEST)
    {
        lv_obj_t * p_strength_track = lv_obj_create(g_smell_background_active ? p_screen : gp_smell_strength_card);
        lv_obj_remove_style_all(p_strength_track);
        lv_obj_set_pos(p_strength_track, g_smell_background_active ? 250 : 22, g_smell_background_active ? 246 : 146);
        lv_obj_set_size(p_strength_track, g_smell_background_active ? 690 : 864, g_smell_background_active ? 10 : 16);
        lv_obj_set_style_radius(p_strength_track, 8, 0);
        lv_obj_set_style_bg_color(p_strength_track, lv_color_hex(0xE8EFE8), 0);
        lv_obj_set_style_bg_opa(p_strength_track, g_smell_background_active ? LV_OPA_50 : LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(p_strength_track, 1, 0);
        lv_obj_set_style_border_color(p_strength_track, lv_color_hex(0xCBD8D0), 0);
        lv_obj_clear_flag(p_strength_track, LV_OBJ_FLAG_SCROLLABLE);

        gp_smell_strength_bar = lv_obj_create(p_strength_track);
        lv_obj_remove_style_all(gp_smell_strength_bar);
        lv_obj_set_pos(gp_smell_strength_bar, 0, 0);
        lv_obj_set_size(gp_smell_strength_bar, 4, g_smell_background_active ? 10 : 16);
        lv_obj_set_style_radius(gp_smell_strength_bar, 8, 0);
        lv_obj_set_style_bg_color(gp_smell_strength_bar, lv_color_hex(0x6DAA75), 0);
        lv_obj_set_style_bg_opa(gp_smell_strength_bar, LV_OPA_COVER, 0);
        lv_obj_clear_flag(gp_smell_strength_bar, LV_OBJ_FLAG_SCROLLABLE);
    }

    if (!SHIZHEN_SMELL_PURE_LVGL_TEST && g_smell_background_active)
    {
        gp_smell_row_status_label =
            shizhen_smell_create_label(p_screen, "口气: 等待", 150, 266, 170, 28, 0x27332C, false);
        gp_smell_row_strength_label =
            shizhen_smell_create_label(p_screen, "强度: --", 342, 266, 150, 28, 0x27332C, false);
        gp_smell_row_progress_label =
            shizhen_smell_create_label(p_screen, "进度: 0%", 540, 266, 150, 28, 0x27332C, false);
        gp_smell_row_remaining_label =
            shizhen_smell_create_label(p_screen, "剩余: --", 748, 266, 150, 28, 0x27332C, false);

        shizhen_smell_create_label(p_screen, "环境参考", 106, 342, 220, 32, 0x2E704B, true);
        gp_smell_env_card = lv_obj_create(p_screen);
        lv_obj_remove_style_all(gp_smell_env_card);
        lv_obj_set_pos(gp_smell_env_card, 108, 382);
        lv_obj_set_size(gp_smell_env_card, 286, 84);
        lv_obj_set_style_bg_opa(gp_smell_env_card, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(gp_smell_env_card, 0, 0);
        lv_obj_clear_flag(gp_smell_env_card, LV_OBJ_FLAG_SCROLLABLE);
        gp_smell_env_body =
            shizhen_smell_create_label(gp_smell_env_card, "环境数据准备中\n不影响本次采集", 0, 0, 284, 82, 0x27332C, false);

        shizhen_smell_create_label(p_screen, "采集结果", 466, 342, 220, 32, 0x2E704B, true);
        gp_smell_state_card = lv_obj_create(p_screen);
        lv_obj_remove_style_all(gp_smell_state_card);
        lv_obj_set_pos(gp_smell_state_card, 470, 382);
        lv_obj_set_size(gp_smell_state_card, 388, 84);
        lv_obj_set_style_bg_opa(gp_smell_state_card, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(gp_smell_state_card, 0, 0);
        lv_obj_clear_flag(gp_smell_state_card, LV_OBJ_FLAG_SCROLLABLE);
        gp_smell_state_body =
            shizhen_smell_create_label(gp_smell_state_card, "完成后显示结果", 0, 0, 386, 82, 0x27332C, false);

        shizhen_smell_create_label(p_screen,
                                   "结果仅作为健康管理参考，请结合问诊与望诊综合查看。",
                                   82,
                                   552,
                                   670,
                                   30,
                                   0x5D5A52,
                                   false);

        gp_smell_flow_button = shizhen_create_hit_area(p_screen, 782, 546, 228, 50);
        gp_smell_flow_label = lv_label_create(gp_smell_flow_button);
        lv_obj_set_style_text_font(gp_smell_flow_label, &ui_font_zh_24, 0);
        lv_obj_set_style_text_color(gp_smell_flow_label, lv_color_hex(0xFFFFFF), 0);
        lv_label_set_text(gp_smell_flow_label, "");
        lv_obj_center(gp_smell_flow_label);
    }
    else if (!SHIZHEN_SMELL_PURE_LVGL_TEST)
    {
        gp_smell_env_card = shizhen_smell_create_card(p_screen,
                                                      "环境参考",
                                                      "环境数据准备中\n不影响本次采集",
                                                      58,
                                                      346,
                                                      436,
                                                      142,
                                                      0x6DAA75,
                                                      &gp_smell_env_body);

        gp_smell_state_card = shizhen_smell_create_card(p_screen,
                                                        "采集结果",
                                                        "完成后显示结果",
                                                        530,
                                                        346,
                                                        436,
                                                        142,
                                                        0x5C87B8,
                                                        &gp_smell_state_body);

        gp_smell_flow_button = shizhen_create_button(p_screen, "下一步：问诊", 742, 500, 224, 56);
        gp_smell_flow_label = lv_obj_get_child(gp_smell_flow_button, 0);
    }
    lv_obj_add_event_cb(gp_smell_flow_button, shizhen_smell_flow_event_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_flag(gp_smell_flow_button, LV_OBJ_FLAG_HIDDEN);

    {
        smell_collect_result_t entry_result;
        smell_collect_result_get(&entry_result);
        shizhen_smell_reset_measurement();
        g_smell_last_sample_count = entry_result.mq136_sample_count;
        g_smell_entry_tick_ms = lv_tick_get();
    }

    if (NULL == gp_smell_timer)
    {
        gp_smell_timer = lv_timer_create(shizhen_smell_timer_cb, SHIZHEN_SMELL_UI_REFRESH_MS, NULL);
    }

    shizhen_smell_update_panel();
}

static void shizhen_smell_update_panel(void)
{
    smell_collect_result_t result;
    smell_collect_result_get(&result);

    uint32_t const now_ms = lv_tick_get();
    uint32_t const entry_age_ms = lv_tick_elaps(g_smell_entry_tick_ms);
    uint16_t const filtered_raw = (0U != result.mq136_raw_filtered) ? result.mq136_raw_filtered : result.mq136_raw;
    bool const has_new_sample = result.mq136_valid && (result.mq136_sample_count != g_smell_last_sample_count);

    if (has_new_sample)
    {
        g_smell_last_sample_count = result.mq136_sample_count;
    }

    if ((SHIZHEN_SMELL_PHASE_INIT == g_smell_phase) && result.mq136_valid)
    {
        g_smell_phase = SHIZHEN_SMELL_PHASE_BASELINE;
        g_smell_phase_start_tick_ms = now_ms;
    }
    else if ((SHIZHEN_SMELL_PHASE_INIT == g_smell_phase) && (entry_age_ms > 6000U) && !result.mq136_valid)
    {
        g_smell_phase = SHIZHEN_SMELL_PHASE_FAILED;
    }

    if ((SHIZHEN_SMELL_PHASE_BASELINE == g_smell_phase) && has_new_sample)
    {
        g_smell_baseline_sum += filtered_raw;
        if (g_smell_baseline_count < UINT16_MAX)
        {
            g_smell_baseline_count++;
        }
    }
    else if ((SHIZHEN_SMELL_PHASE_BREATH == g_smell_phase) && has_new_sample)
    {
        g_smell_breath_sum += filtered_raw;
        if (filtered_raw > g_smell_breath_peak_raw)
        {
            g_smell_breath_peak_raw = filtered_raw;
        }
        if (g_smell_breath_count < UINT16_MAX)
        {
            g_smell_breath_count++;
        }
    }

    if (SHIZHEN_SMELL_PHASE_BASELINE == g_smell_phase)
    {
        uint32_t const phase_age_ms = lv_tick_elaps(g_smell_phase_start_tick_ms);
        if ((phase_age_ms >= SHIZHEN_SMELL_BASELINE_MS) &&
            (g_smell_baseline_count >= SHIZHEN_SMELL_BASELINE_MIN_SAMPLES))
        {
            g_smell_session_baseline_raw = (uint16_t) (g_smell_baseline_sum / g_smell_baseline_count);
            g_smell_phase = SHIZHEN_SMELL_PHASE_BREATH;
            g_smell_phase_start_tick_ms = now_ms;
            g_smell_breath_sum = 0U;
            g_smell_breath_count = 0U;
            g_smell_breath_peak_raw = 0U;
        }
        else if ((phase_age_ms > (SHIZHEN_SMELL_BASELINE_MS + 3000U)) &&
                 (g_smell_baseline_count < SHIZHEN_SMELL_BASELINE_MIN_SAMPLES))
        {
            g_smell_phase = SHIZHEN_SMELL_PHASE_FAILED;
        }
    }
    else if (SHIZHEN_SMELL_PHASE_BREATH == g_smell_phase)
    {
        uint32_t const phase_age_ms = lv_tick_elaps(g_smell_phase_start_tick_ms);
        if ((phase_age_ms >= SHIZHEN_SMELL_BREATH_MS) &&
            (g_smell_breath_count >= SHIZHEN_SMELL_BREATH_MIN_SAMPLES))
        {
            uint16_t const average_raw = (uint16_t) (g_smell_breath_sum / g_smell_breath_count);
            uint16_t const final_raw = (uint16_t) (((uint32_t) average_raw + g_smell_breath_peak_raw + 1U) / 2U);
            uint16_t const delta_raw = (final_raw > g_smell_session_baseline_raw) ?
                (uint16_t) (final_raw - g_smell_session_baseline_raw) : 0U;
            uint32_t relative_threshold =
                ((uint32_t) g_smell_session_baseline_raw * SHIZHEN_SMELL_DELTA_PERCENT + 99U) / 100U;
            if (relative_threshold < SHIZHEN_SMELL_DELTA_MIN_RELATIVE_RAW)
            {
                relative_threshold = SHIZHEN_SMELL_DELTA_MIN_RELATIVE_RAW;
            }

            g_smell_session_completed = true;
            g_smell_session_valid = true;
            g_smell_session_final_raw = final_raw;
            g_smell_session_delta_raw = delta_raw;
            g_smell_session_bad_breath =
                (delta_raw >= SHIZHEN_SMELL_DELTA_RAW_THRESHOLD) ||
                (delta_raw >= relative_threshold);
            g_smell_phase = SHIZHEN_SMELL_PHASE_DONE;
        }
        else if ((phase_age_ms > (SHIZHEN_SMELL_BREATH_MS + 3000U)) &&
                 (g_smell_breath_count < SHIZHEN_SMELL_BREATH_MIN_SAMPLES))
        {
            g_smell_phase = SHIZHEN_SMELL_PHASE_FAILED;
        }
    }

    bool const is_complete = (SHIZHEN_SMELL_PHASE_DONE == g_smell_phase);
    bool const is_bad = is_complete && g_smell_session_bad_breath;
    uint32_t const result_state = (uint32_t) g_smell_phase + (is_bad ? 10U : 0U);
    shizhen_smell_debug_update(result.mq136_sample_count);

    if (result_state != g_smell_last_result_state)
    {
        g_smell_last_result_state = result_state;
        uint32_t const phase_color = (SHIZHEN_SMELL_PHASE_FAILED == g_smell_phase) ? 0xC96565 :
                                     is_bad ? 0xC96565 :
                                     is_complete ? 0x6DAA75 : 0xD9A928;
        if (NULL != gp_smell_strength_card)
        {
            lv_obj_set_style_border_color(gp_smell_strength_card, lv_color_hex(phase_color), 0);
        }
        if (NULL != gp_smell_state_card)
        {
            lv_obj_set_style_border_color(gp_smell_state_card, lv_color_hex(phase_color), 0);
        }
    }

    char new_env_text[128];
    if (result.sht40_valid)
    {
        char temp_str[16];
        char hum_str[16];
        shizhen_format_fixed_1(result.temperature_c, temp_str, sizeof(temp_str));
        shizhen_format_fixed_1(result.humidity_rh, hum_str, sizeof(hum_str));
        (void) snprintf(new_env_text, sizeof(new_env_text), "温度: %s C\n湿度: %s %%RH", temp_str, hum_str);
    }
    else
    {
        (void) snprintf(new_env_text, sizeof(new_env_text), "环境数据准备中\n不影响本次采集");
    }
    shizhen_label_set_text_if_changed(gp_smell_env_body, g_smell_env_cache, sizeof(g_smell_env_cache), new_env_text);

    char new_state_text[192];
    if (is_complete)
    {
        (void) snprintf(new_state_text,
                        sizeof(new_state_text),
                        is_bad ? "结果: 口气偏重\n建议结合问诊综合判断" :
                                 "结果: 未见明显口气\n请进入下一步");
    }
    else if (SHIZHEN_SMELL_PHASE_FAILED == g_smell_phase)
    {
        (void) snprintf(new_state_text, sizeof(new_state_text), "采集失败\n请重新采集");
    }
    else if (!result.adc_ready || (!result.mq136_valid && (entry_age_ms >= 3000U)))
    {
        (void) snprintf(new_state_text, sizeof(new_state_text), "等待传感器\n完成后显示结果");
    }
    else
    {
        (void) snprintf(new_state_text, sizeof(new_state_text), "采集中\n完成后显示结果");
    }
    shizhen_label_set_text_if_changed(gp_smell_state_body,
                                      g_smell_state_cache,
                                      sizeof(g_smell_state_cache),
                                      new_state_text);

    if ((NULL != gp_smell_flow_button) && lv_obj_is_valid(gp_smell_flow_button))
    {
        if (is_complete || (SHIZHEN_SMELL_PHASE_FAILED == g_smell_phase))
        {
            char const * p_button_text =
                (SHIZHEN_SMELL_PHASE_FAILED == g_smell_phase) ? "重新采集" :
                g_shizhen_flow_debug_mode ? "返回调试" :
                g_smell_background_active ? "" : "下一步：问诊";
            if ((NULL != gp_smell_flow_label) && (0 != strcmp(g_smell_flow_button_cache, p_button_text)))
            {
                lv_label_set_text(gp_smell_flow_label, p_button_text);
                shizhen_wenzhen_copy_text(g_smell_flow_button_cache,
                                          sizeof(g_smell_flow_button_cache),
                                          p_button_text);
            }
            if (SHIZHEN_SMELL_PURE_LVGL_TEST)
            {
                bool const failed = (SHIZHEN_SMELL_PHASE_FAILED == g_smell_phase);
                lv_obj_set_style_bg_color(gp_smell_flow_button, lv_color_hex(failed ? 0xA95342 : 0x2F684A), 0);
                lv_obj_set_style_border_color(gp_smell_flow_button, lv_color_hex(failed ? 0xA95342 : 0x2F684A), 0);
            }
            lv_obj_remove_flag(gp_smell_flow_button, LV_OBJ_FLAG_HIDDEN);
        }
        else
        {
            lv_obj_add_flag(gp_smell_flow_button, LV_OBJ_FLAG_HIDDEN);
        }
    }

    if (NULL != gp_smell_strength_label)
    {
        uint32_t phase_age_ms = lv_tick_elaps(g_smell_phase_start_tick_ms);
        int32_t display_pct = 0;
        char strength_text[160];

        if (SHIZHEN_SMELL_PHASE_BASELINE == g_smell_phase)
        {
            display_pct = (int32_t) ((phase_age_ms * 100U) / SHIZHEN_SMELL_BASELINE_MS);
            (void) snprintf(strength_text,
                            sizeof(strength_text),
                            "第一步：采集环境参考\n请让传感器远离口鼻，保持周围空气稳定");
        }
        else if (SHIZHEN_SMELL_PHASE_BREATH == g_smell_phase)
        {
            display_pct = (int32_t) ((phase_age_ms * 100U) / SHIZHEN_SMELL_BREATH_MS);
            (void) snprintf(strength_text,
                            sizeof(strength_text),
                            "第二步：采集呼气变化\n请靠近口鼻前方，连续平稳呼气 5 秒");
        }
        else if (is_complete)
        {
            display_pct = 100;
            (void) snprintf(strength_text,
                            sizeof(strength_text),
                            "采集完成\n结果已保存，请进入下一步");
        }
        else if (SHIZHEN_SMELL_PHASE_FAILED == g_smell_phase)
        {
            display_pct = 0;
            (void) snprintf(strength_text,
                            sizeof(strength_text),
                            "采集未完成\n请检查传感器后重新采集");
        }
        else
        {
            display_pct = 0;
            (void) snprintf(strength_text,
                            sizeof(strength_text),
                            result.adc_ready ? "正在等待稳定数据\n请稍候" :
                                               "正在连接传感器\n请保持设备通电");
        }

        if (display_pct > 100)
        {
            display_pct = 100;
        }

        if ((NULL != gp_smell_row_status_label) && lv_obj_is_valid(gp_smell_row_status_label))
        {
            char row_status[48];
            char row_strength[48];
            char row_progress[48];
            char row_remaining[48];
            uint32_t phase_total_ms = 0U;
            uint32_t remaining_ms = 0U;
            uint32_t strength_pct = 0U;

            if (SHIZHEN_SMELL_PHASE_BASELINE == g_smell_phase)
            {
                phase_total_ms = SHIZHEN_SMELL_BASELINE_MS;
            }
            else if (SHIZHEN_SMELL_PHASE_BREATH == g_smell_phase)
            {
                phase_total_ms = SHIZHEN_SMELL_BREATH_MS;
            }

            if ((phase_total_ms > phase_age_ms) &&
                ((SHIZHEN_SMELL_PHASE_BASELINE == g_smell_phase) || (SHIZHEN_SMELL_PHASE_BREATH == g_smell_phase)))
            {
                remaining_ms = phase_total_ms - phase_age_ms;
            }

            if (g_smell_session_baseline_raw > 0U)
            {
                uint32_t const current_delta =
                    (filtered_raw > g_smell_session_baseline_raw) ? (uint32_t) (filtered_raw - g_smell_session_baseline_raw) : 0U;
                uint32_t threshold =
                    ((uint32_t) g_smell_session_baseline_raw * SHIZHEN_SMELL_DELTA_PERCENT + 99U) / 100U;
                if (threshold < SHIZHEN_SMELL_DELTA_MIN_RELATIVE_RAW)
                {
                    threshold = SHIZHEN_SMELL_DELTA_MIN_RELATIVE_RAW;
                }
                if (threshold < SHIZHEN_SMELL_DELTA_RAW_THRESHOLD)
                {
                    threshold = SHIZHEN_SMELL_DELTA_RAW_THRESHOLD;
                }
                strength_pct = (0U == threshold) ? 0U : ((current_delta * 100U) / threshold);
                if (is_complete)
                {
                    strength_pct = (g_smell_session_delta_raw * 100U) / threshold;
                }
                if (strength_pct > 100U)
                {
                    strength_pct = 100U;
                }
            }

            char const * p_status =
                (SHIZHEN_SMELL_PHASE_FAILED == g_smell_phase) ? "失败" :
                is_complete ? "完成" :
                (SHIZHEN_SMELL_PHASE_BREATH == g_smell_phase) ? "采集中" :
                (SHIZHEN_SMELL_PHASE_BASELINE == g_smell_phase) ? "环境" : "等待";
            uint32_t const remaining_tenths = (remaining_ms + 50U) / 100U;

            (void) snprintf(row_status, sizeof(row_status), "口气: %s", p_status);
            (void) snprintf(row_strength, sizeof(row_strength), "强度: %u%%", (unsigned int) strength_pct);
            (void) snprintf(row_progress, sizeof(row_progress), "进度: %d%%", display_pct);
            if ((0U == remaining_ms) && !((SHIZHEN_SMELL_PHASE_BASELINE == g_smell_phase) ||
                                          (SHIZHEN_SMELL_PHASE_BREATH == g_smell_phase)))
            {
                (void) snprintf(row_remaining, sizeof(row_remaining), "剩余: --");
            }
            else
            {
                (void) snprintf(row_remaining,
                                sizeof(row_remaining),
                                "剩余: %u.%u s",
                                (unsigned int) (remaining_tenths / 10U),
                                (unsigned int) (remaining_tenths % 10U));
            }

            shizhen_label_set_text_if_changed(gp_smell_row_status_label,
                                              g_smell_row_status_cache,
                                              sizeof(g_smell_row_status_cache),
                                              row_status);
            shizhen_label_set_text_if_changed(gp_smell_row_strength_label,
                                              g_smell_row_strength_cache,
                                              sizeof(g_smell_row_strength_cache),
                                              row_strength);
            shizhen_label_set_text_if_changed(gp_smell_row_progress_label,
                                              g_smell_row_progress_cache,
                                              sizeof(g_smell_row_progress_cache),
                                              row_progress);
            shizhen_label_set_text_if_changed(gp_smell_row_remaining_label,
                                              g_smell_row_remaining_cache,
                                              sizeof(g_smell_row_remaining_cache),
                                              row_remaining);
        }

        shizhen_label_set_text_if_changed(gp_smell_strength_label,
                                          g_smell_strength_cache,
                                          sizeof(g_smell_strength_cache),
                                          strength_text);
        if ((display_pct != g_smell_last_strength_pct) &&
            (NULL != gp_smell_strength_bar) &&
            lv_obj_is_valid(gp_smell_strength_bar))
        {
            g_smell_last_strength_pct = display_pct;
            int32_t const bar_max_width =
                SHIZHEN_SMELL_PURE_LVGL_TEST ? 676 : (g_smell_background_active ? 690 : SHIZHEN_SMELL_BAR_WIDTH);
            int32_t const bar_w = (display_pct * bar_max_width) / 100;
            lv_obj_set_width(gp_smell_strength_bar, (bar_w > 4) ? (lv_coord_t) bar_w : 4);
            lv_obj_set_style_bg_color(gp_smell_strength_bar,
                                      lv_color_hex(is_bad ? 0xC96565 :
                                                   is_complete ? 0x6DAA75 : 0xD9A928),
                                      0);
        }
    }
    else
    {
        shizhen_label_set_text_if_changed(gp_smell_strength_label,
                                          g_smell_strength_cache,
                                          sizeof(g_smell_strength_cache),
                                          result.adc_ready ? "等待第一笔数据\n请稍候" :
                                                             "传感器初始化中");
        if (0 != g_smell_last_strength_pct)
        {
            g_smell_last_strength_pct = 0;
            lv_obj_set_width(gp_smell_strength_bar, 4);
            lv_obj_set_style_bg_color(gp_smell_strength_bar, lv_color_hex(0x6DAA75), 0);
        }
    }
}

static void shizhen_cleanup_smell_timer(void)
{
    if (NULL != gp_smell_timer)
    {
        lv_timer_delete(gp_smell_timer);
        gp_smell_timer = NULL;
    }

    /* 复位缓存，下次进入页面时强制刷新 */
    g_smell_strength_cache[0] = '\0';
    g_smell_env_cache[0] = '\0';
    g_smell_state_cache[0] = '\0';
    g_smell_flow_button_cache[0] = '\0';
    g_smell_row_status_cache[0] = '\0';
    g_smell_row_strength_cache[0] = '\0';
    g_smell_row_progress_cache[0] = '\0';
    g_smell_row_remaining_cache[0] = '\0';
    g_smell_last_strength_pct = -1;
    g_smell_last_result_state = 99U;
    g_smell_entry_tick_ms = 0U;

    /* 清空 UI 对象指针（已随 screen cleanup 销毁） */
    gp_smell_strength_card = NULL;
    gp_smell_strength_bar = NULL;
    gp_smell_strength_label = NULL;
    gp_smell_env_card = NULL;
    gp_smell_env_body = NULL;
    gp_smell_state_card = NULL;
    gp_smell_state_body = NULL;
    gp_smell_flow_button = NULL;
    gp_smell_flow_label = NULL;
    gp_smell_row_status_label = NULL;
    gp_smell_row_strength_label = NULL;
    gp_smell_row_progress_label = NULL;
    gp_smell_row_remaining_label = NULL;
    g_smell_background_active = false;
}

/* ---- 切诊 UI ---- */

static bool shizhen_qiezhen_demo_enabled(void)
{
    return (0U != SHIZHEN_QIEZHEN_DEMO_MODE);
}

static float shizhen_qiezhen_demo_pressure_kpa(uint8_t level)
{
    static float const demo_pressure[PULSE_COLLECT_LEVEL_COUNT] = {5.0f, 10.0f, 15.0f};
    return (level < PULSE_COLLECT_LEVEL_COUNT) ? demo_pressure[level] : 10.0f;
}

static uint16_t shizhen_qiezhen_demo_raw(uint8_t level, uint8_t channel, uint16_t index)
{
    static uint16_t const base_raw[3] = {620U, 675U, 640U};
    static uint16_t const channel_amp[3] = {126U, 168U, 142U};
    static uint16_t const level_scale[PULSE_COLLECT_LEVEL_COUNT] = {72U, 100U, 84U};
    uint8_t const safe_channel = (channel < 3U) ? channel : 0U;
    uint8_t const safe_level = (level < PULSE_COLLECT_LEVEL_COUNT) ? level : 1U;
    uint32_t const amp = ((uint32_t) channel_amp[safe_channel] * level_scale[safe_level]) / 100U;
    uint32_t const period = 385U; /* About 78 bpm at 500 Hz. */
    uint32_t const phase = (((uint32_t) index) + ((uint32_t) safe_channel * 17U)) % period;
    uint32_t pulse = 0U;

    if (phase < 34U)
    {
        pulse = (phase * amp) / 34U;
    }
    else if (phase < 138U)
    {
        pulse = amp - (((phase - 34U) * amp) / 104U);
    }
    else if ((phase >= 162U) && (phase < 218U))
    {
        uint32_t const dicrotic_phase = phase - 162U;
        uint32_t const dicrotic = (dicrotic_phase < 24U) ? dicrotic_phase : (56U - dicrotic_phase);
        pulse = (dicrotic * amp) / 180U;
    }

    uint32_t const slow = (((uint32_t) index / 97U) + ((uint32_t) safe_channel * 3U) + safe_level) % 11U;
    uint32_t raw = (uint32_t) base_raw[safe_channel] + ((uint32_t) safe_level * 10U) + pulse + slow;
    return (raw > 4095U) ? 4095U : (uint16_t) raw;
}

static lv_obj_t * shizhen_qiezhen_demo_create_box(lv_obj_t * p_parent,
                                                   int32_t x,
                                                   int32_t y,
                                                   int32_t w,
                                                   int32_t h,
                                                   uint32_t accent)
{
    lv_obj_t * p_box = lv_obj_create(p_parent);
    lv_obj_remove_style_all(p_box);
    lv_obj_set_pos(p_box, x, y);
    lv_obj_set_size(p_box, w, h);
    lv_obj_set_style_radius(p_box, 8, 0);
    lv_obj_set_style_bg_color(p_box, lv_color_hex(0xFFFDF7), 0);
    lv_obj_set_style_bg_opa(p_box, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(p_box, 2, 0);
    lv_obj_set_style_border_color(p_box, lv_color_hex(accent), 0);
    lv_obj_set_style_pad_all(p_box, 18, 0);
    lv_obj_clear_flag(p_box, LV_OBJ_FLAG_SCROLLABLE);
    return p_box;
}

static void shizhen_qiezhen_demo_update_panel(void)
{
    uint32_t percent = 0U;
    uint32_t pressure = 10U;
    char state_text[256];
    char data_text[384];
    char progress_text[64];

    if (g_qiezhen_demo_running)
    {
        uint32_t const elapsed = lv_tick_get() - g_qiezhen_demo_start_ms;
        if (elapsed >= SHIZHEN_QIEZHEN_DEMO_CAPTURE_MS)
        {
            g_qiezhen_demo_running = false;
            g_qiezhen_demo_done = true;
            percent = 100U;
        }
        else
        {
            percent = (elapsed * 100U) / SHIZHEN_QIEZHEN_DEMO_CAPTURE_MS;
        }
    }
    else if (g_qiezhen_demo_done)
    {
        percent = 100U;
    }

    if (percent < 34U)
    {
        pressure = 5U;
    }
    else if (percent < 67U)
    {
        pressure = 10U;
    }
    else
    {
        pressure = 15U;
    }

    if (g_qiezhen_demo_done)
    {
        (void) snprintf(state_text, sizeof(state_text),
                        "状态: 采集完成\n取脉压力: 10 kPa\n心率: 78 bpm\n节律: 稳定");
    }
    else if (g_qiezhen_demo_running)
    {
        (void) snprintf(state_text, sizeof(state_text),
                        "状态: 正在采集\n当前压力: %u kPa\n心率: 78 bpm\n节律: 稳定",
                        (unsigned int) pressure);
    }
    else
    {
        (void) snprintf(state_text, sizeof(state_text),
                        "状态: 准备就绪\n取脉压力: 5/10/15 kPa\n心率: -- bpm\n节律: --");
    }

    (void) snprintf(data_text, sizeof(data_text),
                    "采集项目\n寸部: %s\n关部: %s\n尺部: %s\n\n波幅: 中等\n样本数: %u\n提示: 保持手部稳定，等待采集完成。",
                    g_qiezhen_demo_done ? "正常" : (g_qiezhen_demo_running ? "采集中" : "待采集"),
                    g_qiezhen_demo_done ? "正常" : (g_qiezhen_demo_running ? "采集中" : "待采集"),
                    g_qiezhen_demo_done ? "正常" : (g_qiezhen_demo_running ? "采集中" : "待采集"),
                    g_qiezhen_demo_done ? (unsigned int) SHIZHEN_QIEZHEN_DEMO_TOTAL_SAMPLES : 0U);

    shizhen_label_set_text_if_changed(gp_qiezhen_state_card,
                                      g_qiezhen_state_cache,
                                      sizeof(g_qiezhen_state_cache),
                                      state_text);
    shizhen_label_set_text_if_changed(gp_qiezhen_data_card,
                                      g_qiezhen_data_cache,
                                      sizeof(g_qiezhen_data_cache),
                                      data_text);

    if (NULL != gp_qiezhen_demo_progress_bar)
    {
        lv_bar_set_value(gp_qiezhen_demo_progress_bar, (int32_t) percent, LV_ANIM_OFF);
    }
    (void) snprintf(progress_text, sizeof(progress_text), "采集进度: %u%%", (unsigned int) percent);
    shizhen_label_set_text_if_changed(gp_qiezhen_demo_progress_label,
                                      g_qiezhen_demo_progress_cache,
                                      sizeof(g_qiezhen_demo_progress_cache),
                                      progress_text);

    if (NULL != gp_qiezhen_start_label)
    {
        char const * p_button_text = g_qiezhen_demo_running ? "采集中" :
                                    (g_qiezhen_demo_done ? "重新采集" : "开始采集");
        shizhen_label_set_text_if_changed(gp_qiezhen_start_label,
                                          g_qiezhen_button_cache,
                                          sizeof(g_qiezhen_button_cache),
                                          p_button_text);
    }

    if ((NULL != gp_qiezhen_flow_button) && lv_obj_is_valid(gp_qiezhen_flow_button))
    {
        if (g_qiezhen_demo_done)
        {
            lv_obj_remove_flag(gp_qiezhen_flow_button, LV_OBJ_FLAG_HIDDEN);
        }
        else
        {
            lv_obj_add_flag(gp_qiezhen_flow_button, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

static void shizhen_qiezhen_demo_timer_cb(lv_timer_t * p_timer)
{
    LV_UNUSED(p_timer);
    shizhen_qiezhen_demo_update_panel();
}

static void shizhen_qiezhen_demo_start_event_cb(lv_event_t * p_event)
{
    LV_UNUSED(p_event);
    if (g_qiezhen_demo_running)
    {
        return;
    }

    g_qiezhen_demo_running = true;
    g_qiezhen_demo_done = false;
    g_qiezhen_demo_start_ms = lv_tick_get();
    shizhen_qiezhen_demo_update_panel();
}

static void shizhen_show_qiezhen_demo_panel(void)
{
    lv_obj_t * p_screen = lv_scr_act();

    lv_obj_t * p_state_box = shizhen_qiezhen_demo_create_box(p_screen, 44, 108, 430, 230, 0xD9A928);
    gp_qiezhen_state_card = lv_label_create(p_state_box);
    lv_obj_set_style_text_font(gp_qiezhen_state_card, &ui_font_zh_24, 0);
    lv_obj_set_style_text_color(gp_qiezhen_state_card, lv_color_hex(0x27332C), 0);
    lv_label_set_long_mode(gp_qiezhen_state_card, LV_LABEL_LONG_WRAP);
    lv_obj_set_size(gp_qiezhen_state_card, 390, 190);

    lv_obj_t * p_data_box = shizhen_qiezhen_demo_create_box(p_screen, 520, 108, 442, 230, 0x2F684A);
    gp_qiezhen_data_card = lv_label_create(p_data_box);
    lv_obj_set_style_text_font(gp_qiezhen_data_card, &ui_font_zh_24, 0);
    lv_obj_set_style_text_color(gp_qiezhen_data_card, lv_color_hex(0x27332C), 0);
    lv_label_set_long_mode(gp_qiezhen_data_card, LV_LABEL_LONG_WRAP);
    lv_obj_set_size(gp_qiezhen_data_card, 402, 190);

    gp_qiezhen_demo_progress_bar = lv_bar_create(p_screen);
    lv_obj_set_pos(gp_qiezhen_demo_progress_bar, 72, 382);
    lv_obj_set_size(gp_qiezhen_demo_progress_bar, 880, 24);
    lv_bar_set_range(gp_qiezhen_demo_progress_bar, 0, 100);
    lv_bar_set_value(gp_qiezhen_demo_progress_bar, 0, LV_ANIM_OFF);
    lv_obj_set_style_radius(gp_qiezhen_demo_progress_bar, 12, 0);
    lv_obj_set_style_bg_color(gp_qiezhen_demo_progress_bar, lv_color_hex(0xE7E0D1), 0);
    lv_obj_set_style_bg_opa(gp_qiezhen_demo_progress_bar, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(gp_qiezhen_demo_progress_bar, 12, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(gp_qiezhen_demo_progress_bar, lv_color_hex(0x2F684A), LV_PART_INDICATOR);

    gp_qiezhen_demo_progress_label = lv_label_create(p_screen);
    lv_obj_set_style_text_font(gp_qiezhen_demo_progress_label, &ui_font_zh_24, 0);
    lv_obj_set_style_text_color(gp_qiezhen_demo_progress_label, lv_color_hex(0x5A5144), 0);
    lv_obj_set_pos(gp_qiezhen_demo_progress_label, 72, 418);
    lv_obj_set_size(gp_qiezhen_demo_progress_label, 300, 32);

    gp_qiezhen_start_button = shizhen_create_button(p_screen, "开始采集", 234, 474, 220, 64);
    gp_qiezhen_start_label = lv_obj_get_child(gp_qiezhen_start_button, 0);
    lv_obj_add_event_cb(gp_qiezhen_start_button,
                        shizhen_qiezhen_demo_start_event_cb,
                        LV_EVENT_CLICKED,
                        NULL);

    gp_qiezhen_flow_button = shizhen_create_button(p_screen, "生成综合报告", 570, 474, 260, 64);
    gp_qiezhen_flow_label = lv_obj_get_child(gp_qiezhen_flow_button, 0);
    lv_obj_add_event_cb(gp_qiezhen_flow_button,
                        shizhen_qiezhen_flow_event_cb,
                        LV_EVENT_CLICKED,
                        NULL);

    gp_qiezhen_hint_label = lv_label_create(p_screen);
    lv_obj_set_style_text_font(gp_qiezhen_hint_label, &ui_font_zh_24, 0);
    lv_obj_set_style_text_color(gp_qiezhen_hint_label, lv_color_hex(0x8A9A8E), 0);
    lv_label_set_long_mode(gp_qiezhen_hint_label, LV_LABEL_LONG_WRAP);
    lv_label_set_text(gp_qiezhen_hint_label, "请保持手部稳定，系统将自动完成三档取脉压力采集。");
    lv_obj_set_pos(gp_qiezhen_hint_label, 72, 544);
    lv_obj_set_size(gp_qiezhen_hint_label, 880, 40);

    if (NULL == gp_qiezhen_timer)
    {
        gp_qiezhen_timer = lv_timer_create(shizhen_qiezhen_demo_timer_cb,
                                           SHIZHEN_QIEZHEN_UI_REFRESH_MS, NULL);
    }

    shizhen_qiezhen_demo_update_panel();
}

static void shizhen_cleanup_qiezhen_timer(void)
{
    if (NULL != gp_qiezhen_timer)
    {
        lv_timer_delete(gp_qiezhen_timer);
        gp_qiezhen_timer = NULL;
    }

    if (shizhen_qiezhen_demo_enabled())
    {
        g_qiezhen_demo_running = false;
        g_qiezhen_demo_done = false;
        g_qiezhen_state_cache[0] = '\0';
        g_qiezhen_data_cache[0] = '\0';
        g_qiezhen_button_cache[0] = '\0';
        g_qiezhen_zero_button_cache[0] = '\0';
        g_qiezhen_flow_button_cache[0] = '\0';
        g_qiezhen_demo_progress_cache[0] = '\0';

        gp_qiezhen_state_card = NULL;
        gp_qiezhen_data_card = NULL;
        gp_qiezhen_hint_label = NULL;
        gp_qiezhen_start_button = NULL;
        gp_qiezhen_start_label = NULL;
        gp_qiezhen_zero_button = NULL;
        gp_qiezhen_zero_label = NULL;
        gp_qiezhen_vent_button = NULL;
        gp_qiezhen_flow_button = NULL;
        gp_qiezhen_flow_label = NULL;
        gp_qiezhen_demo_progress_bar = NULL;
        gp_qiezhen_demo_progress_label = NULL;
        return;
    }

    collect_board_pulse_adc_stop();

    /* 安全：离开页面时若采集仍在运行，紧急放气 */
    pulse_collect_state_t const state = pulse_collect_state_get();
    if ((PULSE_COLLECT_STATE_IDLE != state)
        && (PULSE_COLLECT_STATE_DONE != state)
        && (PULSE_COLLECT_STATE_ERROR != state))
    {
        pulse_collect_cancel();
    }
    collect_board_emergency_stop();

    g_qiezhen_state_cache[0] = '\0';
    g_qiezhen_data_cache[0] = '\0';
    g_qiezhen_button_cache[0] = '\0';
    g_qiezhen_zero_button_cache[0] = '\0';
    g_qiezhen_flow_button_cache[0] = '\0';

    gp_qiezhen_state_card = NULL;
    gp_qiezhen_data_card = NULL;
    gp_qiezhen_hint_label = NULL;
    gp_qiezhen_start_button = NULL;
    gp_qiezhen_start_label = NULL;
    gp_qiezhen_zero_button = NULL;
    gp_qiezhen_zero_label = NULL;
    gp_qiezhen_vent_button = NULL;
    gp_qiezhen_flow_button = NULL;
    gp_qiezhen_flow_label = NULL;
}

static fsp_err_t shizhen_qiezhen_ensure_init(void)
{
    if (!g_qiezhen_pulse_inited)
    {
        pulse_collect_config_t cfg;
        pulse_collect_default_config(&cfg);
        fsp_err_t const init_err = pulse_collect_init(&cfg);
        g_qiezhen_pulse_inited = true;
        g_qiezhen_board_inited = (FSP_SUCCESS == init_err);
        if (FSP_SUCCESS != init_err)
        {
            return init_err;
        }
    }

    fsp_err_t const adc_err = collect_board_pulse_adc_init();
    if (FSP_SUCCESS != adc_err)
    {
        g_qiezhen_board_inited = false;
    }

    return adc_err;
}

static void shizhen_qiezhen_timer_cb(lv_timer_t * p_timer)
{
    LV_UNUSED(p_timer);
    uint32_t const now = lv_tick_get();
    pulse_collect_process(now);

    /* UI 每 200ms 刷新一次，降低闪烁 */
    static uint32_t last_ui_ms;
    if ((now - last_ui_ms) >= SHIZHEN_QIEZHEN_UI_REFRESH_MS)
    {
        last_ui_ms = now;
        shizhen_qiezhen_update_panel();
    }
}

static char const * shizhen_qiezhen_state_name(pulse_collect_state_t state)
{
    switch (state)
    {
    case PULSE_COLLECT_STATE_IDLE:       return "空闲";
    case PULSE_COLLECT_STATE_VENT:       return "放气中";
    case PULSE_COLLECT_STATE_ZERO_CAL:   return "校零中";
    case PULSE_COLLECT_STATE_INFLATE:    return "充气中";
    case PULSE_COLLECT_STATE_SETTLE:     return "稳压中";
    case PULSE_COLLECT_STATE_ACQUIRE:    return "采集中";
    case PULSE_COLLECT_STATE_NEXT_LEVEL: return "切换档位";
    case PULSE_COLLECT_STATE_DONE:       return "已完成";
    case PULSE_COLLECT_STATE_ERROR:      return "错误";
    default:                             return "未知";
    }
}

static char const * shizhen_qiezhen_error_name(pulse_collect_error_t error)
{
    switch (error)
    {
    case PULSE_COLLECT_ERROR_NONE:                    return "无";
    case PULSE_COLLECT_ERROR_BOARD_INIT:              return "板初始化失败";
    case PULSE_COLLECT_ERROR_INFLATE_TIMEOUT:         return "充气超时";
    case PULSE_COLLECT_ERROR_PRESSURE_OVER_LIMIT:      return "压力超限";
    case PULSE_COLLECT_ERROR_TARGET_OVERSHOOT:         return "目标超调";
    case PULSE_COLLECT_ERROR_PRESSURE_ZERO_OUT_OF_RANGE: return "基线异常";
    case PULSE_COLLECT_ERROR_PRESSURE_ZERO_UNSTABLE:    return "基线不稳";
    case PULSE_COLLECT_ERROR_ADC_ABNORMAL:              return "ADC异常";
    case PULSE_COLLECT_ERROR_PRESSURE_NOT_RISING:        return "压力不升";
    case PULSE_COLLECT_ERROR_PRESSURE_DROPPED:           return "压力骤降";
    case PULSE_COLLECT_ERROR_BUFFER_OVERFLOW:            return "缓冲溢出";
    case PULSE_COLLECT_ERROR_USER_CANCELLED:             return "用户取消";
    default:                                             return "未知错误";
    }
}

static char const * shizhen_qiezhen_zero_hint(pulse_collect_status_t const * p_status,
                                              collect_pulse_adc_status_t const * p_adc)
{
    if (!p_adc->initialized)
    {
        return "ADC1未初始化";
    }
    if (!p_adc->running)
    {
        return "ADC1未启动";
    }
    if (0U == p_adc->sample_sequence)
    {
        return "未收到ADC1样本";
    }
    if (PULSE_COLLECT_STATE_ERROR == p_status->state)
    {
        return shizhen_qiezhen_error_name(p_status->error);
    }
    if (PULSE_COLLECT_STATE_ZERO_CAL == p_status->state)
    {
        if (p_status->zero_sample_count < p_status->zero_required_samples)
        {
            return "基线采集中";
        }
        if ((p_status->zero_average_raw < 250U) || (p_status->zero_average_raw > 900U))
        {
            return "基线超范围";
        }
        if (p_status->zero_noise_raw > 180U)
        {
            return "基线不稳";
        }
        return "基线通过";
    }
    if (p_status->zero_valid)
    {
        return "基线通过";
    }
    return "可点击校基线";
}

static void shizhen_qiezhen_update_panel(void)
{
    pulse_collect_status_t status;
    collect_pulse_adc_status_t adc_status;
    pulse_collect_status_get(&status);
    collect_board_pulse_adc_status_get(&adc_status);

    char zero_detail[128];
    if (!adc_status.latest_valid || (0U == adc_status.sample_sequence))
    {
        (void) snprintf(zero_detail, sizeof(zero_detail),
                        "未收到ADC样本，先检查ADC/GPT是否启动");
    }
    else if (PULSE_COLLECT_STATE_ZERO_CAL == status.state)
    {
        if (status.zero_sample_count < status.zero_required_samples)
        {
            (void) snprintf(zero_detail, sizeof(zero_detail),
                            "正在取准备基线 %lu/%lu",
                            (unsigned long) status.zero_sample_count,
                            (unsigned long) status.zero_required_samples);
        }
        else if ((status.zero_average_raw < 250U) || (status.zero_average_raw > 900U))
        {
            (void) snprintf(zero_detail, sizeof(zero_detail),
                            "准备基线=%u，不在250-900内",
                            (unsigned int) status.zero_average_raw);
        }
        else if (status.zero_noise_raw > 180U)
        {
            (void) snprintf(zero_detail, sizeof(zero_detail),
                            "基线波动=%u，超过180",
                            (unsigned int) status.zero_noise_raw);
        }
        else
        {
            (void) snprintf(zero_detail, sizeof(zero_detail), "准备基线通过");
        }
    }
    else if (status.zero_valid)
    {
        (void) snprintf(zero_detail, sizeof(zero_detail), "准备基线已通过");
    }
    else
    {
        (void) snprintf(zero_detail, sizeof(zero_detail), "绑好后点“校基线”记录准备状态");
    }

    char adc_detail[128];
    if (!adc_status.running)
    {
        (void) snprintf(adc_detail, sizeof(adc_detail), "ADC未运行");
    }
    else if (adc_status.overrun_count > 0U)
    {
        (void) snprintf(adc_detail, sizeof(adc_detail),
                        "ADC运行中，有%lu次来不及采",
                        (unsigned long) adc_status.overrun_count);
    }
    else if (adc_status.latest_valid)
    {
        (void) snprintf(adc_detail, sizeof(adc_detail),
                        "ADC运行正常，样本%lu",
                        (unsigned long) adc_status.sample_sequence);
    }
    else
    {
        (void) snprintf(adc_detail, sizeof(adc_detail), "ADC运行中，等待第一组数据");
    }

    /* ---- 采集状态 ---- */
    char state_text[256];
    (void) snprintf(state_text, sizeof(state_text),
                    "流程: %s\n异常: %s\n基线: %s\n"
                    "说明: %s\n"
                    "档位: 第%u档/共%u档  目标: %.1f kPa\n"
                    "气泵:%s  阀门:%s  泵权限:%s",
                    shizhen_qiezhen_state_name(status.state),
                    shizhen_qiezhen_error_name(status.error),
                    shizhen_qiezhen_zero_hint(&status, &adc_status),
                    zero_detail,
                    (unsigned int) status.pressure_level + 1U,
                    (unsigned int) PULSE_COLLECT_LEVEL_COUNT,
                    (double) status.target_pressure_kpa,
                    collect_board_pump_is_on() ? "开" : "关",
                    collect_board_valve_is_on() ? "泄气" : "关闭",
                    collect_board_output_is_inhibited() ? "锁定" : "允许");
    shizhen_label_set_text_if_changed(gp_qiezhen_state_card,
                                      g_qiezhen_state_cache,
                                      sizeof(g_qiezhen_state_cache),
                                      state_text);

    /* ---- 采集数据 ---- */
    uint16_t const cun_delta =
        (adc_status.max.cun >= adc_status.min.cun) ? (uint16_t) (adc_status.max.cun - adc_status.min.cun) : 0U;
    uint16_t const guan_delta =
        (adc_status.max.guan >= adc_status.min.guan) ? (uint16_t) (adc_status.max.guan - adc_status.min.guan) : 0U;
    uint16_t const chi_delta =
        (adc_status.max.chi >= adc_status.min.chi) ? (uint16_t) (adc_status.max.chi - adc_status.min.chi) : 0U;
    uint16_t const pressure_delta =
        (adc_status.max.pressure >= adc_status.min.pressure) ? (uint16_t) (adc_status.max.pressure - adc_status.min.pressure) : 0U;

    char data_text[768];
    (void) snprintf(data_text, sizeof(data_text),
                    "四路原始ADC raw:\n"
                    "寸部P006:%u  关部P007:%u  尺部P008:%u\n"
                    "压力P009:%u\n"
                    "变化范围 min-max(Δ):\n"
                    "寸 %u-%u(%u)  关 %u-%u(%u)\n"
                    "尺 %u-%u(%u)  压 %u-%u(%u)\n"
                    "采样状态:%s\n"
                    "触发:%lu  完成:%lu  丢帧:%lu  读错:%lu  最后错误:%ld\n"
                    "基线采样:%lu/%lu  平均:%u  最小:%u  最大:%u  波动:%u\n"
                    "合格要求: 压力平均250-900，波动不超过180",
                    (unsigned int) adc_status.latest.cun,
                    (unsigned int) adc_status.latest.guan,
                    (unsigned int) adc_status.latest.chi,
                    (unsigned int) adc_status.latest.pressure,
                    (unsigned int) adc_status.min.cun,
                    (unsigned int) adc_status.max.cun,
                    (unsigned int) cun_delta,
                    (unsigned int) adc_status.min.guan,
                    (unsigned int) adc_status.max.guan,
                    (unsigned int) guan_delta,
                    (unsigned int) adc_status.min.chi,
                    (unsigned int) adc_status.max.chi,
                    (unsigned int) chi_delta,
                    (unsigned int) adc_status.min.pressure,
                    (unsigned int) adc_status.max.pressure,
                    (unsigned int) pressure_delta,
                    adc_detail,
                    (unsigned long) adc_status.scan_start_count,
                    (unsigned long) adc_status.scan_done_count,
                    (unsigned long) adc_status.overrun_count,
                    (unsigned long) adc_status.read_error_count,
                    (long) adc_status.last_read_error,
                    (unsigned long) status.zero_sample_count,
                    (unsigned long) status.zero_required_samples,
                    (unsigned int) status.zero_average_raw,
                    (unsigned int) status.zero_min_raw,
                    (unsigned int) status.zero_max_raw,
                    (unsigned int) status.zero_noise_raw);
    shizhen_label_set_text_if_changed(gp_qiezhen_data_card,
                                      g_qiezhen_data_cache,
                                      sizeof(g_qiezhen_data_cache),
                                      data_text);

    /* ---- 按钮状态 ---- */
    if (NULL != gp_qiezhen_start_label)
    {
        bool const running = (PULSE_COLLECT_STATE_IDLE != status.state)
                          && (PULSE_COLLECT_STATE_DONE != status.state)
                          && (PULSE_COLLECT_STATE_ERROR != status.state);
        shizhen_label_set_text_if_changed(gp_qiezhen_start_label,
                                          g_qiezhen_button_cache,
                                          sizeof(g_qiezhen_button_cache),
                                          running ? "停止采集" :
                                          (PULSE_COLLECT_STATE_DONE == status.state) ? "重新采集" : "开始采集");
    }

    if (NULL != gp_qiezhen_zero_label)
    {
        shizhen_label_set_text_if_changed(gp_qiezhen_zero_label,
                                          g_qiezhen_zero_button_cache,
                                          sizeof(g_qiezhen_zero_button_cache),
                                          (PULSE_COLLECT_STATE_ZERO_CAL == status.state) ? "重新校基线" : "校基线");
    }

    if ((NULL != gp_qiezhen_flow_button) && lv_obj_is_valid(gp_qiezhen_flow_button))
    {
        bool const running = (PULSE_COLLECT_STATE_IDLE != status.state)
                          && (PULSE_COLLECT_STATE_DONE != status.state)
                          && (PULSE_COLLECT_STATE_ERROR != status.state);
        if (!running)
        {
            char const * p_button_text = g_shizhen_flow_debug_mode ? "返回调试" : "生成综合报告";
            if ((NULL != gp_qiezhen_flow_label) && (0 != strcmp(g_qiezhen_flow_button_cache, p_button_text)))
            {
                lv_label_set_text(gp_qiezhen_flow_label, p_button_text);
                shizhen_wenzhen_copy_text(g_qiezhen_flow_button_cache,
                                          sizeof(g_qiezhen_flow_button_cache),
                                          p_button_text);
            }
            lv_obj_remove_flag(gp_qiezhen_flow_button, LV_OBJ_FLAG_HIDDEN);
        }
        else
        {
            lv_obj_add_flag(gp_qiezhen_flow_button, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

static void shizhen_qiezhen_start_event_cb(lv_event_t * p_event)
{
    LV_UNUSED(p_event);
    pulse_collect_state_t const state = pulse_collect_state_get();

    bool const running = (PULSE_COLLECT_STATE_IDLE != state)
                      && (PULSE_COLLECT_STATE_DONE != state)
                      && (PULSE_COLLECT_STATE_ERROR != state);

    if (running)
    {
        pulse_collect_cancel();
        collect_board_emergency_stop();
    }
    else
    {
        if (FSP_SUCCESS == shizhen_qiezhen_ensure_init())
        {
            (void) collect_board_pulse_adc_start();
            pulse_collect_start(lv_tick_get());
        }
    }

    /* 立即给状态机一个 tick，然后刷新 UI */
    pulse_collect_process(lv_tick_get());
    shizhen_qiezhen_update_panel();
}

static void shizhen_qiezhen_zero_event_cb(lv_event_t * p_event)
{
    LV_UNUSED(p_event);
    if (FSP_SUCCESS == shizhen_qiezhen_ensure_init())
    {
        (void) collect_board_pulse_adc_start();
        pulse_collect_zero_start(lv_tick_get());
        pulse_collect_process(lv_tick_get());
    }
    shizhen_qiezhen_update_panel();
}

static void shizhen_qiezhen_vent_event_cb(lv_event_t * p_event)
{
    LV_UNUSED(p_event);
    collect_board_pulse_adc_stop();
    pulse_collect_cancel();
    collect_board_emergency_stop();

    /* 立即刷新一次 */
    shizhen_qiezhen_update_panel();
}

static void shizhen_qiezhen_pump_on_event_cb(lv_event_t * p_event)
{
    LV_UNUSED(p_event);
    collect_board_output_enable();
    collect_board_pump_on();
    shizhen_qiezhen_update_panel();
}

static void shizhen_qiezhen_pump_off_event_cb(lv_event_t * p_event)
{
    LV_UNUSED(p_event);
    collect_board_pump_off();
    shizhen_qiezhen_update_panel();
}

static void shizhen_qiezhen_valve_on_event_cb(lv_event_t * p_event)
{
    LV_UNUSED(p_event);
    collect_board_valve_vent_on();
    shizhen_qiezhen_update_panel();
}

static void shizhen_qiezhen_valve_off_event_cb(lv_event_t * p_event)
{
    LV_UNUSED(p_event);
    collect_board_valve_vent_off();
    shizhen_qiezhen_update_panel();
}

static void shizhen_show_qiezhen_panel(void)
{
    lv_obj_t * p_screen = lv_scr_act();

    if (shizhen_qiezhen_demo_enabled())
    {
        shizhen_show_qiezhen_demo_panel();
        return;
    }

    /* --- 采集状态卡 (左) --- */
    gp_qiezhen_state_card = lv_label_create(p_screen);
    lv_obj_set_style_text_font(gp_qiezhen_state_card, &ui_font_zh_24, 0);
    lv_obj_set_style_text_color(gp_qiezhen_state_card, lv_color_hex(0x27332C), 0);
    lv_label_set_long_mode(gp_qiezhen_state_card, LV_LABEL_LONG_WRAP);
    lv_obj_set_pos(gp_qiezhen_state_card, 48, 104);
    lv_obj_set_size(gp_qiezhen_state_card, 430, 240);

    /* --- 采集数据卡 (右) --- */
    gp_qiezhen_data_card = lv_label_create(p_screen);
    lv_obj_set_style_text_font(gp_qiezhen_data_card, &ui_font_zh_24, 0);
    lv_obj_set_style_text_color(gp_qiezhen_data_card, lv_color_hex(0x27332C), 0);
    lv_label_set_long_mode(gp_qiezhen_data_card, LV_LABEL_LONG_WRAP);
    lv_obj_set_pos(gp_qiezhen_data_card, 500, 104);
    lv_obj_set_size(gp_qiezhen_data_card, 480, 300);

    /* --- 开始/停止按钮 --- */
    gp_qiezhen_start_button = shizhen_create_button(p_screen, "开始采集",
                                                     56, 380, 190, 64);
    gp_qiezhen_start_label = lv_obj_get_child(gp_qiezhen_start_button, 0);
    lv_obj_add_event_cb(gp_qiezhen_start_button,
                        shizhen_qiezhen_start_event_cb,
                        LV_EVENT_CLICKED,
                        NULL);

    gp_qiezhen_zero_button = shizhen_create_button(p_screen, "校基线",
                                                   280, 380, 190, 64);
    gp_qiezhen_zero_label = lv_obj_get_child(gp_qiezhen_zero_button, 0);
    lv_obj_add_event_cb(gp_qiezhen_zero_button,
                        shizhen_qiezhen_zero_event_cb,
                        LV_EVENT_CLICKED,
                        NULL);

    /* --- 紧急放气按钮 (红色) --- */
    gp_qiezhen_vent_button = shizhen_create_button(p_screen, "紧急放气",
                                                    504, 380, 190, 64);
    lv_obj_set_style_bg_color(gp_qiezhen_vent_button, lv_color_hex(0xC96565), 0);
    lv_obj_add_event_cb(gp_qiezhen_vent_button,
                        shizhen_qiezhen_vent_event_cb,
                        LV_EVENT_CLICKED,
                        NULL);

    if (g_shizhen_flow_debug_mode)
    {
        /* --- 手动调试按钮 (小按钮，一排四个) --- */
        lv_obj_t * p_dbg_label = lv_label_create(p_screen);
        lv_obj_set_style_text_font(p_dbg_label, &ui_font_zh_24, 0);
        lv_obj_set_style_text_color(p_dbg_label, lv_color_hex(0x8A9A8E), 0);
        lv_label_set_text(p_dbg_label, "手动调试:");
        lv_obj_set_pos(p_dbg_label, 58, 452);

        lv_obj_t * p_pump_on = shizhen_create_button(p_screen, "开泵",
                                                       180, 448, 100, 50);
        lv_obj_add_event_cb(p_pump_on,
                            shizhen_qiezhen_pump_on_event_cb,
                            LV_EVENT_CLICKED,
                            NULL);

        lv_obj_t * p_pump_off = shizhen_create_button(p_screen, "关泵",
                                                        295, 448, 100, 50);
        lv_obj_add_event_cb(p_pump_off,
                            shizhen_qiezhen_pump_off_event_cb,
                            LV_EVENT_CLICKED,
                            NULL);

        lv_obj_t * p_valve_on = shizhen_create_button(p_screen, "开阀",
                                                        410, 448, 100, 50);
        lv_obj_add_event_cb(p_valve_on,
                            shizhen_qiezhen_valve_on_event_cb,
                            LV_EVENT_CLICKED,
                            NULL);

        lv_obj_t * p_valve_off = shizhen_create_button(p_screen, "关阀",
                                                         525, 448, 100, 50);
        lv_obj_add_event_cb(p_valve_off,
                            shizhen_qiezhen_valve_off_event_cb,
                            LV_EVENT_CLICKED,
                            NULL);
    }
    else
    {
        gp_qiezhen_flow_button = shizhen_create_button(p_screen, "生成综合报告",
                                                       650, 456, 260, 64);
        gp_qiezhen_flow_label = lv_obj_get_child(gp_qiezhen_flow_button, 0);
        lv_obj_add_event_cb(gp_qiezhen_flow_button,
                            shizhen_qiezhen_flow_event_cb,
                            LV_EVENT_CLICKED,
                            NULL);
        lv_obj_add_flag(gp_qiezhen_flow_button, LV_OBJ_FLAG_HIDDEN);
    }

    /* --- 底部提示 --- */
    gp_qiezhen_hint_label = lv_label_create(p_screen);
    lv_obj_set_style_text_font(gp_qiezhen_hint_label, &ui_font_zh_24, 0);
    lv_obj_set_style_text_color(gp_qiezhen_hint_label, lv_color_hex(0x8A9A8E), 0);
    lv_label_set_long_mode(gp_qiezhen_hint_label, LV_LABEL_LONG_WRAP);
    lv_label_set_text(gp_qiezhen_hint_label,
                      "进入切诊页即启动四路ADC raw采样；校基线不会充气。基线通过前，自动采集不会允许气泵工作。");
    lv_obj_set_pos(gp_qiezhen_hint_label, 56, 520);
    lv_obj_set_size(gp_qiezhen_hint_label, 910, 54);

    /* 确保 pulse_collect、collect_board 和 ADC1 raw 采样已初始化 */
    if (FSP_SUCCESS == shizhen_qiezhen_ensure_init())
    {
        (void) collect_board_pulse_adc_start();
    }

    /* 启动定时刷新 */
    if (NULL == gp_qiezhen_timer)
    {
        gp_qiezhen_timer = lv_timer_create(shizhen_qiezhen_timer_cb,
                                           SHIZHEN_QIEZHEN_PROCESS_MS, NULL);
    }

    /* 立即刷新一次 */
    shizhen_qiezhen_update_panel();
}

/* ---- 综合报告 UI 工具 ---- */

static char const * shizhen_assessment_question_short_label(uint32_t index);
static uint8_t shizhen_assessment_build_question_hits(char * p_dst, size_t dst_size, uint8_t max_items);

static lv_obj_t * shizhen_assessment_create_label(lv_obj_t * p_parent,
                                                  char const * p_text,
                                                  int32_t x,
                                                  int32_t y,
                                                  int32_t w,
                                                  int32_t h,
                                                  uint32_t color,
                                                  bool title)
{
    lv_obj_t * p_label = lv_label_create(p_parent);
    lv_obj_set_style_text_font(p_label, &ui_font_zh_24, 0);
    lv_obj_set_style_text_color(p_label, lv_color_hex(color), 0);
    lv_label_set_long_mode(p_label, LV_LABEL_LONG_WRAP);
    lv_label_set_text(p_label, p_text);
    lv_obj_set_pos(p_label, x, y);
    lv_obj_set_size(p_label, w, h);
    if (title)
    {
        lv_obj_set_style_text_color(p_label, lv_color_hex(color), 0);
    }
    return p_label;
}

static lv_obj_t * shizhen_assessment_create_card(lv_obj_t * p_parent,
                                                 char const * p_title,
                                                 char const * p_body,
                                                 int32_t x,
                                                 int32_t y,
                                                 int32_t w,
                                                 int32_t h,
                                                 uint32_t accent_color)
{
    lv_obj_t * p_card = lv_obj_create(p_parent);
    lv_obj_remove_style_all(p_card);
    lv_obj_set_pos(p_card, x, y);
    lv_obj_set_size(p_card, w, h);
    lv_obj_set_style_radius(p_card, 8, 0);
    lv_obj_set_style_bg_color(p_card, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(p_card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(p_card, 1, 0);
    lv_obj_set_style_border_color(p_card, lv_color_hex(0xD7DCCF), 0);
    lv_obj_set_style_pad_all(p_card, 0, 0);
    lv_obj_clear_flag(p_card, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t * p_bar = lv_obj_create(p_card);
    lv_obj_remove_style_all(p_bar);
    lv_obj_set_pos(p_bar, 0, 0);
    lv_obj_set_size(p_bar, 8, h);
    lv_obj_set_style_bg_color(p_bar, lv_color_hex(accent_color), 0);
    lv_obj_set_style_bg_opa(p_bar, LV_OPA_COVER, 0);
    lv_obj_clear_flag(p_bar, LV_OBJ_FLAG_SCROLLABLE);

    shizhen_assessment_create_label(p_card, p_title, 22, 10, w - 36, 28, accent_color, true);
    if ((NULL != p_body) && ('\0' != p_body[0]))
    {
        shizhen_assessment_create_label(p_card, p_body, 22, 42, w - 36, h - 48, 0x27332C, false);
    }
    return p_card;
}

static char const * shizhen_assessment_tendency_plain_text(shizhen_assessment_tendency_t tendency)
{
    static char const * const descriptions[] =
    {
        "本次资料还不够完整，系统先不下综合结论。",
        "这表示本次采集没有看到很突出的偏向，但不等于完全没有问题。",
        "可以理解为体内偏湿又偏热，常和口苦、口气、尿黄或大便不爽一起出现。",
        "可以理解为湿气、痰湿或饮食积滞偏明显，常和困倦、食欲差、腹胀相关。",
        "可以理解为身体偏寒、偏湿，常和怕冷、便稀、小便清长相关。",
        "可以理解为精力和体力储备偏弱，常和疲乏、自汗、淡舌或齿痕一起出现。",
        "可以理解为津液不足或有虚热表现，常和口渴、夜汗、睡眠差、便干相关。",
        "可以理解为气血运行不够顺畅，常和胸闷、胀痛、固定疼痛相关。",
        "可以理解为近期可能有外感反应，常和怕冷、发热、头痛或汗出变化相关。",
        "当前线索比较分散，系统不把它强行归到单一类型。",
    };

    if ((tendency >= SHIZHEN_ASSESSMENT_TENDENCY_COUNT) ||
        (tendency >= (sizeof(descriptions) / sizeof(descriptions[0]))))
    {
        return descriptions[0];
    }

    return descriptions[tendency];
}

static char const * shizhen_assessment_page_title(void)
{
    switch (g_assessment_tab_index)
    {
        case SHIZHEN_ASSESSMENT_TAB_CONCLUSION:
            return "综合结论";
        case SHIZHEN_ASSESSMENT_TAB_EVIDENCE:
            return "四诊内容";
        case SHIZHEN_ASSESSMENT_TAB_ADVICE:
            return "调养科普";
        case SHIZHEN_ASSESSMENT_TAB_QR:
            return "扫码获取";
        case SHIZHEN_ASSESSMENT_TAB_CLOUD_COMPARE:
            return "前后对比";
        case SHIZHEN_ASSESSMENT_TAB_CLOUD_COMPARE_DETAIL:
            return "对比详情";
        case SHIZHEN_ASSESSMENT_TAB_TONGUE_DETAIL:
            return "舌象解读";
        case SHIZHEN_ASSESSMENT_TAB_ASK_DETAIL:
            return "问诊详情";
        case SHIZHEN_ASSESSMENT_TAB_PULSE_DETAIL:
            return "寸关尺波形";
        default:
            return "综合报告";
    }
}

static shizhen_assessment_tab_t shizhen_assessment_nav_selected(void)
{
    if ((SHIZHEN_ASSESSMENT_TAB_ASK_DETAIL == g_assessment_tab_index) ||
        (SHIZHEN_ASSESSMENT_TAB_TONGUE_DETAIL == g_assessment_tab_index) ||
        (SHIZHEN_ASSESSMENT_TAB_PULSE_DETAIL == g_assessment_tab_index))
    {
        return SHIZHEN_ASSESSMENT_TAB_EVIDENCE;
    }
    if (SHIZHEN_ASSESSMENT_TAB_CLOUD_COMPARE_DETAIL == g_assessment_tab_index)
    {
        return SHIZHEN_ASSESSMENT_TAB_CLOUD_COMPARE;
    }
    return g_assessment_tab_index;
}

static bool shizhen_assessment_tab_uses_cloud_timer(void)
{
    return (SHIZHEN_ASSESSMENT_TAB_CLOUD_COMPARE == g_assessment_tab_index) ||
           (SHIZHEN_ASSESSMENT_TAB_CLOUD_COMPARE_DETAIL == g_assessment_tab_index);
}

static lv_obj_t * shizhen_assessment_create_small_button(lv_obj_t * p_parent,
                                                         char const * p_text,
                                                         int32_t x,
                                                         int32_t y,
                                                         int32_t w,
                                                         int32_t h,
                                                         shizhen_assessment_tab_t target)
{
    lv_obj_t * p_button = lv_button_create(p_parent);
    lv_obj_remove_style_all(p_button);
    lv_obj_set_pos(p_button, x, y);
    lv_obj_set_size(p_button, w, h);
    lv_obj_set_style_radius(p_button, 8, 0);
    lv_obj_set_style_bg_color(p_button, lv_color_hex(0x2F684A), 0);
    lv_obj_set_style_bg_opa(p_button, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(p_button, 1, 0);
    lv_obj_set_style_border_color(p_button, lv_color_hex(0x2F684A), 0);
    lv_obj_add_event_cb(p_button, shizhen_assessment_tab_event_cb, LV_EVENT_CLICKED, (void *) (uintptr_t) target);
    lv_obj_clear_flag(p_button, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t * p_label = lv_label_create(p_button);
    lv_obj_set_style_text_font(p_label, &ui_font_zh_24, 0);
    lv_obj_set_style_text_color(p_label, lv_color_hex(0xFFFFFF), 0);
    lv_label_set_text(p_label, p_text);
    lv_obj_center(p_label);
    return p_button;
}

static bool shizhen_assessment_has_header_actions(void)
{
    return (SHIZHEN_ASSESSMENT_TAB_CLOUD_COMPARE_DETAIL == g_assessment_tab_index) ||
           (SHIZHEN_ASSESSMENT_TAB_TONGUE_DETAIL == g_assessment_tab_index) ||
           (SHIZHEN_ASSESSMENT_TAB_ASK_DETAIL == g_assessment_tab_index) ||
           (SHIZHEN_ASSESSMENT_TAB_PULSE_DETAIL == g_assessment_tab_index);
}

static void shizhen_assessment_render_header_actions(lv_obj_t * p_screen)
{
    if (SHIZHEN_ASSESSMENT_TAB_CLOUD_COMPARE_DETAIL == g_assessment_tab_index)
    {
        shizhen_assessment_create_small_button(p_screen, "返回对比", 176, 22, 132, 48, SHIZHEN_ASSESSMENT_TAB_CLOUD_COMPARE);
    }
    else if ((SHIZHEN_ASSESSMENT_TAB_TONGUE_DETAIL == g_assessment_tab_index) ||
             (SHIZHEN_ASSESSMENT_TAB_ASK_DETAIL == g_assessment_tab_index) ||
             (SHIZHEN_ASSESSMENT_TAB_PULSE_DETAIL == g_assessment_tab_index))
    {
        shizhen_assessment_create_small_button(p_screen, "返回四诊内容", 176, 22, 190, 48, SHIZHEN_ASSESSMENT_TAB_EVIDENCE);
    }
}

static void shizhen_assessment_render_nav(lv_obj_t * p_screen)
{
    static char const * const tab_names[] = {"综合结论", "四诊内容", "前后对比", "调养科普", "扫码获取"};
    static shizhen_assessment_tab_t const pages[] =
    {
        SHIZHEN_ASSESSMENT_TAB_CONCLUSION,
        SHIZHEN_ASSESSMENT_TAB_EVIDENCE,
        SHIZHEN_ASSESSMENT_TAB_CLOUD_COMPARE,
        SHIZHEN_ASSESSMENT_TAB_ADVICE,
        SHIZHEN_ASSESSMENT_TAB_QR,
    };
    shizhen_assessment_tab_t const selected = shizhen_assessment_nav_selected();

    for (uint32_t i = 0U; i < (sizeof(pages) / sizeof(pages[0])); i++)
    {
        bool const is_selected = (selected == pages[i]);
        lv_obj_t * p_tab = lv_button_create(p_screen);
        lv_obj_remove_style_all(p_tab);
        lv_obj_set_pos(p_tab, 154 + ((int32_t) i * 144), 104);
        lv_obj_set_size(p_tab, 132, 48);
        lv_obj_set_style_radius(p_tab, 8, 0);
        lv_obj_set_style_bg_opa(p_tab, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(p_tab, is_selected ? lv_color_hex(0xD9A928) : lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_border_width(p_tab, 1, 0);
        lv_obj_set_style_border_color(p_tab, lv_color_hex(0xD7DCCF), 0);
        lv_obj_clear_flag(p_tab, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_event_cb(p_tab, shizhen_assessment_tab_event_cb, LV_EVENT_CLICKED, (void *) (uintptr_t) pages[i]);

        lv_obj_t * p_label = lv_label_create(p_tab);
        lv_obj_set_style_text_font(p_label, &ui_font_zh_24, 0);
        lv_obj_set_style_text_color(p_label, is_selected ? lv_color_hex(0xFFFFFF) : lv_color_hex(0x4B554D), 0);
        if (i < (sizeof(tab_names) / sizeof(tab_names[0])))
        {
            lv_label_set_text(p_label, tab_names[i]);
        }
        else
        {
            lv_label_set_text(p_label, "扫码获取");
        }
        lv_obj_center(p_label);
    }
}

static char const * shizhen_assessment_question_short_label(uint32_t index)
{
    static char const * const short_labels[SHIZHEN_WENZHEN_QUESTION_COUNT] =
    {
        "怕冷", "发热", "寒热往来", "汗出增多", "自汗", "夜汗", "头汗", "手足心汗",
        "头痛", "胸痛胸闷", "胁肋胀痛", "胃腹疼痛", "腰痛", "多处酸痛",
        "食欲差", "口渴", "口苦", "口中异味", "睡眠差", "白天困倦",
        "尿黄量少", "尿清量多", "便干", "便稀不成形",
    };

    return (index < SHIZHEN_WENZHEN_QUESTION_COUNT) ? short_labels[index] : "未知";
}

static char const * shizhen_assessment_answer_text(shizhen_wenzhen_answer_t answer)
{
    if (SHIZHEN_WENZHEN_ANSWER_YES == answer)
    {
        return "是";
    }
    if (SHIZHEN_WENZHEN_ANSWER_NO == answer)
    {
        return "否";
    }
    return "不清楚";
}

static uint8_t shizhen_assessment_build_question_hits(char * p_dst, size_t dst_size, uint8_t max_items)
{
    size_t offset = 0U;
    uint8_t hit_count = 0U;
    uint8_t shown = 0U;

    if ((NULL == p_dst) || (0U == dst_size))
    {
        return 0U;
    }

    p_dst[0] = '\0';
    for (uint32_t i = 0U; i < SHIZHEN_WENZHEN_QUESTION_COUNT; i++)
    {
        if (SHIZHEN_WENZHEN_ANSWER_YES == g_assessment_input_cache.wenzhen.answers[i])
        {
            hit_count++;
            if (shown < max_items)
            {
                offset += (size_t) snprintf(&p_dst[offset],
                                            (offset < dst_size) ? (dst_size - offset) : 0U,
                                            "·%s\n",
                                            shizhen_assessment_question_short_label(i));
                shown++;
            }
        }
    }

    if (0U == hit_count)
    {
        shizhen_wenzhen_copy_text(p_dst, dst_size, "未记录明显阳性项。\n");
    }

    return hit_count;
}

static void shizhen_assessment_build_input(shizhen_assessment_input_t * p_input)
{
    if (NULL == p_input)
    {
        return;
    }

    memset(p_input, 0, sizeof(*p_input));
    if (g_assessment_wang_valid)
    {
        p_input->wang_valid = true;
        memcpy(p_input->tongue_results, g_assessment_wang_snapshot.results, sizeof(p_input->tongue_results));
    }

    p_input->smell_valid = g_smell_session_completed && g_smell_session_valid;
    p_input->smell_raw = g_smell_session_final_raw;
    p_input->bad_breath = p_input->smell_valid && g_smell_session_bad_breath;

    shizhen_wenzhen_get_result(&p_input->wenzhen);
    shizhen_assessment_fill_pulse_features(&p_input->pulse);
}

static void shizhen_assessment_fill_pulse_features(shizhen_assessment_pulse_features_t * p_pulse)
{
    pulse_collect_status_t status;
    uint32_t total_count = 0U;
    uint32_t total_pp = 0U;
    uint32_t segment_count = 0U;

    if (NULL == p_pulse)
    {
        return;
    }

    memset(p_pulse, 0, sizeof(*p_pulse));
    if (shizhen_qiezhen_demo_enabled())
    {
        uint32_t score = 0U;
        p_pulse->completed = true;
        p_pulse->valid = true;
        p_pulse->sample_count = (uint16_t) SHIZHEN_QIEZHEN_DEMO_TOTAL_SAMPLES;
        (void) shizhen_assessment_pulse_level_score(1U, &score, NULL, NULL);
        p_pulse->average_peak_to_peak = (uint16_t) (score / 3U);
        p_pulse->tags = SHIZHEN_ASSESSMENT_PULSE_NORMAL;
        return;
    }

    pulse_collect_status_get(&status);
    if (PULSE_COLLECT_STATE_DONE != status.state)
    {
        return;
    }

    p_pulse->completed = true;
    p_pulse->valid = true;

    for (uint8_t level = 0U; level < PULSE_COLLECT_LEVEL_COUNT; level++)
    {
        uint16_t count = 0U;
        collect_pulse_raw_sample_t const * p_samples = pulse_collect_samples_get(level, &count, NULL);
        if ((NULL == p_samples) || (0U == count))
        {
            continue;
        }

        uint16_t min_value = UINT16_MAX;
        uint16_t max_value = 0U;
        for (uint16_t i = 0U; i < count; i++)
        {
            uint16_t const values[3] = {p_samples[i].cun, p_samples[i].guan, p_samples[i].chi};
            for (uint32_t j = 0U; j < 3U; j++)
            {
                if (values[j] < min_value)
                {
                    min_value = values[j];
                }
                if (values[j] > max_value)
                {
                    max_value = values[j];
                }
            }
        }

        total_count += count;
        total_pp += (uint32_t) (max_value - min_value);
        segment_count++;
    }

    p_pulse->sample_count = (total_count > UINT16_MAX) ? UINT16_MAX : (uint16_t) total_count;
    if (segment_count > 0U)
    {
        p_pulse->average_peak_to_peak = (uint16_t) (total_pp / segment_count);
    }

    p_pulse->tags = g_shizhen_assessment_diag_pulse_tags_override;
    if (0U == p_pulse->tags)
    {
        p_pulse->tags = SHIZHEN_ASSESSMENT_PULSE_NORMAL;
    }
}

static void shizhen_json_writer_init(shizhen_json_writer_t * p_writer, char * p_buf, size_t size)
{
    if (NULL == p_writer)
    {
        return;
    }

    p_writer->p_buf = p_buf;
    p_writer->size = size;
    p_writer->used = 0U;
    p_writer->truncated = false;

    if ((NULL != p_buf) && (size > 0U))
    {
        p_buf[0] = '\0';
    }
}

static void shizhen_json_append(shizhen_json_writer_t * p_writer, char const * p_format, ...)
{
    va_list args;

    if ((NULL == p_writer) || (NULL == p_writer->p_buf) || (0U == p_writer->size) || (NULL == p_format))
    {
        return;
    }

    if (p_writer->used >= p_writer->size)
    {
        p_writer->truncated = true;
        p_writer->p_buf[p_writer->size - 1U] = '\0';
        return;
    }

    va_start(args, p_format);
    int written = vsnprintf(&p_writer->p_buf[p_writer->used], p_writer->size - p_writer->used, p_format, args);
    va_end(args);

    if (written < 0)
    {
        p_writer->truncated = true;
        p_writer->p_buf[p_writer->used] = '\0';
        return;
    }

    if ((size_t) written >= (p_writer->size - p_writer->used))
    {
        p_writer->used = p_writer->size - 1U;
        p_writer->p_buf[p_writer->used] = '\0';
        p_writer->truncated = true;
        return;
    }

    p_writer->used += (size_t) written;
}

static void shizhen_json_append_char(shizhen_json_writer_t * p_writer, char value)
{
    if ((NULL == p_writer) || (NULL == p_writer->p_buf) || (0U == p_writer->size))
    {
        return;
    }

    if ((p_writer->used + 1U) >= p_writer->size)
    {
        p_writer->p_buf[p_writer->size - 1U] = '\0';
        p_writer->truncated = true;
        return;
    }

    p_writer->p_buf[p_writer->used] = value;
    p_writer->used++;
    p_writer->p_buf[p_writer->used] = '\0';
}

static void shizhen_json_append_string(shizhen_json_writer_t * p_writer, char const * p_text)
{
    char const * p_cursor = (NULL != p_text) ? p_text : "";

    shizhen_json_append_char(p_writer, '"');
    while ('\0' != *p_cursor)
    {
        unsigned char const value = (unsigned char) *p_cursor;
        if ('"' == *p_cursor)
        {
            shizhen_json_append(p_writer, "\\\"");
        }
        else if ('\\' == *p_cursor)
        {
            shizhen_json_append(p_writer, "\\\\");
        }
        else if ('\n' == *p_cursor)
        {
            shizhen_json_append(p_writer, "\\n");
        }
        else if ('\r' == *p_cursor)
        {
            shizhen_json_append(p_writer, "\\r");
        }
        else if ('\t' == *p_cursor)
        {
            shizhen_json_append(p_writer, "\\t");
        }
        else if (value < 0x20U)
        {
            shizhen_json_append(p_writer, "\\u%04X", (uint32_t) value);
        }
        else
        {
            shizhen_json_append_char(p_writer, *p_cursor);
        }

        p_cursor++;
    }
    shizhen_json_append_char(p_writer, '"');
}

static char const * shizhen_cloud_gender_code(char const * p_sex)
{
    if ((NULL != p_sex) && (0 == strcmp(p_sex, "男")))
    {
        return "male";
    }

    if ((NULL != p_sex) && (0 == strcmp(p_sex, "女")))
    {
        return "female";
    }

    return "unknown";
}

static char const * shizhen_cloud_gender_text(char const * p_sex)
{
    if ((NULL != p_sex) && ((0 == strcmp(p_sex, "男")) || (0 == strcmp(p_sex, "女"))))
    {
        return p_sex;
    }

    return "未知";
}

static bool shizhen_cloud_build_record_json(char * p_dst,
                                            size_t dst_size,
                                            shizhen_assessment_input_t const * p_input,
                                            shizhen_assessment_report_t const * p_report)
{
    shizhen_json_writer_t writer;

    if ((NULL == p_dst) || (0U == dst_size) || (NULL == p_input) || (NULL == p_report))
    {
        return false;
    }

    shizhen_json_writer_init(&writer, p_dst, dst_size);

    shizhen_json_append(&writer, "{");
    shizhen_json_append(&writer, "\"cmd\":\"upload_record\",");
    shizhen_json_append(&writer, "\"device_id\":");
    shizhen_json_append_string(&writer, APP_CLOUD_DEVICE_ID);
    shizhen_json_append(&writer, ",\"phone\":");
    shizhen_json_append_string(&writer, p_input->wenzhen.phone);
    shizhen_json_append(&writer, ",\"gender\":");
    shizhen_json_append_string(&writer, shizhen_cloud_gender_code(p_input->wenzhen.sex));
    shizhen_json_append(&writer, ",\"gender_text\":");
    shizhen_json_append_string(&writer, shizhen_cloud_gender_text(p_input->wenzhen.sex));
    shizhen_json_append(&writer, ",\"age\":%u", (uint32_t) p_input->wenzhen.age);

    shizhen_json_append(&writer, ",\"record\":{");

    shizhen_json_append(&writer, "\"wangzhen\":{\"valid\":%s,\"tongue_results\":[",
                        p_input->wang_valid ? "true" : "false");
    for (uint32_t i = 0U; i < SHIZHEN_ASSESSMENT_TONGUE_HEAD_COUNT; i++)
    {
        shizhen_json_append(&writer, "%s%u", (0U == i) ? "" : ",", (uint32_t) p_input->tongue_results[i]);
    }
    shizhen_json_append(&writer, "]},");

    shizhen_json_append(&writer,
                        "\"wenzhen_audio\":{\"valid\":%s,\"smell_raw\":%u,\"bad_breath\":%s},",
                        p_input->smell_valid ? "true" : "false",
                        (uint32_t) p_input->smell_raw,
                        p_input->bad_breath ? "true" : "false");

    shizhen_json_append(&writer, "\"wenzhen_question\":{\"completed\":%s,\"answers\":[",
                        p_input->wenzhen.completed ? "true" : "false");
    for (uint32_t i = 0U; i < SHIZHEN_WENZHEN_QUESTION_COUNT; i++)
    {
        shizhen_json_append(&writer, "%s%u", (0U == i) ? "" : ",", (uint32_t) p_input->wenzhen.answers[i]);
    }
    shizhen_json_append(&writer, "]},");

    shizhen_json_append(&writer,
                        "\"qiezhen\":{\"completed\":%s,\"valid\":%s,\"sample_count\":%u,"
                        "\"average_peak_to_peak\":%u,\"tags\":%lu},",
                        p_input->pulse.completed ? "true" : "false",
                        p_input->pulse.valid ? "true" : "false",
                        (uint32_t) p_input->pulse.sample_count,
                        (uint32_t) p_input->pulse.average_peak_to_peak,
                        (unsigned long) p_input->pulse.tags);

    shizhen_json_append(&writer, "\"summary\":{\"can_report\":%s,\"main_tendency\":",
                        p_report->can_report ? "true" : "false");
    shizhen_json_append_string(&writer, shizhen_assessment_tendency_name(p_report->primary));
    shizhen_json_append(&writer, ",\"evidence_level\":");
    shizhen_json_append_string(&writer, shizhen_assessment_evidence_level_name(p_report->evidence_level));
    shizhen_json_append(&writer, ",\"summary_text\":");
    shizhen_json_append_string(&writer, p_report->user_text);
    shizhen_json_append(&writer, "}}}");

    return !writer.truncated;
}

static void shizhen_cloud_log_record_json(void)
{
    bool const ok = shizhen_cloud_build_record_json(g_shizhen_cloud_record_json,
                                                   sizeof(g_shizhen_cloud_record_json),
                                                   &g_assessment_input_cache,
                                                   &g_assessment_report);
    size_t const json_bytes = strlen(g_shizhen_cloud_record_json);
    uint32_t const json_hash = shizhen_cloud_hash(g_shizhen_cloud_record_json);

    SEGGER_RTT_printf(0,
                      "\r\nSHIZHEN_CLOUD_JSON status=%s bytes=%u hash=%08lx\r\n",
                      ok ? "OK" : "TRUNCATED",
                      (unsigned int) json_bytes,
                      (unsigned long) json_hash);

    shizhen_cloud_submit_current_record(ok);
}

static uint32_t shizhen_cloud_hash(char const * p_text)
{
    uint32_t hash = 2166136261UL;

    if (NULL == p_text)
    {
        return 0U;
    }

    while ('\0' != *p_text)
    {
        hash ^= (uint8_t) *p_text;
        hash *= 16777619UL;
        p_text++;
    }

    return hash;
}

static void shizhen_cloud_submit_current_record(bool json_ok)
{
    uint32_t hash;

    if ((!json_ok) || (!g_assessment_report.can_report))
    {
        return;
    }

    hash = shizhen_cloud_hash(g_shizhen_cloud_record_json);
    if ((0U == hash) || (hash == g_shizhen_cloud_record_hash))
    {
        return;
    }

    if (cloud_sync_submit_record(g_shizhen_cloud_record_json))
    {
        g_shizhen_cloud_record_hash = hash;
        SEGGER_RTT_WriteString(0, "SHIZHEN_CLOUD_SUBMIT=OK\r\n");
    }
    else
    {
        SEGGER_RTT_WriteString(0, "SHIZHEN_CLOUD_SUBMIT=BUSY_OR_FAILED\r\n");
    }
}

static void shizhen_cloud_timer_cb(lv_timer_t * p_timer)
{
    LV_UNUSED(p_timer);
    shizhen_cloud_update_labels();
}

static void shizhen_cloud_compact_pulse_text(char const * p_src, char * p_dst, size_t dst_size)
{
    uint32_t values[2] = {0U, 0U};
    uint32_t count = 0U;
    char const * p = p_src;

    if ((NULL == p_dst) || (0U == dst_size))
    {
        return;
    }

    p_dst[0] = '\0';
    if ((NULL == p_src) || ('\0' == p_src[0]) || ('-' == p_src[0]))
    {
        (void) snprintf(p_dst, dst_size, "-");
        return;
    }

    while (('\0' != *p) && (count < 2U))
    {
        if ((*p >= '0') && (*p <= '9'))
        {
            uint32_t value = 0U;
            while ((*p >= '0') && (*p <= '9'))
            {
                value = (value * 10U) + (uint32_t) (*p - '0');
                p++;
            }
            values[count++] = value;
        }
        else
        {
            p++;
        }
    }

    if (count >= 2U)
    {
        (void) snprintf(p_dst, dst_size, "%u/%u", (unsigned int) values[0], (unsigned int) values[1]);
    }
    else
    {
        (void) snprintf(p_dst, dst_size, "%s", p_src);
    }
}

static void shizhen_cloud_update_labels(void)
{
    cloud_sync_snapshot_t * p_snapshot = &g_shizhen_cloud_snapshot_work;
    char * p_status = g_shizhen_cloud_status_work;
    char * p_compare = g_shizhen_cloud_compare_work;
    char * p_current = g_shizhen_cloud_current_work;
    char * p_previous = g_shizhen_cloud_previous_work;
    char * p_items = g_shizhen_cloud_items_work;
    char * p_url = g_shizhen_cloud_url_work;
    char previous_pulse[48];
    size_t used = 0U;
    bool const detail_page = (SHIZHEN_ASSESSMENT_TAB_CLOUD_COMPARE_DETAIL == g_assessment_tab_index);

    if (!shizhen_assessment_tab_uses_cloud_timer())
    {
        return;
    }

    cloud_sync_snapshot_get(p_snapshot);
    p_status[0] = '\0';
    p_compare[0] = '\0';
    p_current[0] = '\0';
    p_previous[0] = '\0';
    p_items[0] = '\0';
    p_url[0] = '\0';
    bool const has_prior =
        (p_snapshot->compare_item_count > 0U) &&
        (NULL == strstr(p_snapshot->compare_items[0], "首条")) &&
        (NULL == strstr(p_snapshot->compare_items[0], "基线"));

    switch (p_snapshot->state)
    {
        case CLOUD_SYNC_STATE_SUCCESS:
            (void) snprintf(p_status, sizeof(g_shizhen_cloud_status_work), "已上传至中医四诊APP\n扫码获取后可查看本次记录");
            break;
        case CLOUD_SYNC_STATE_FAILED:
            (void) snprintf(p_status, sizeof(g_shizhen_cloud_status_work), "上传未完成\n请稍后重试");
            break;
        case CLOUD_SYNC_STATE_PENDING:
        case CLOUD_SYNC_STATE_ESP32_INIT:
        case CLOUD_SYNC_STATE_WIFI_CONNECTING:
        case CLOUD_SYNC_STATE_UPLOADING:
            (void) snprintf(p_status, sizeof(g_shizhen_cloud_status_work), "正在上传至中医四诊APP");
            break;
        case CLOUD_SYNC_STATE_IDLE:
        default:
            (void) snprintf(p_status, sizeof(g_shizhen_cloud_status_work), "等待上传至中医四诊APP");
            break;
    }

    if (detail_page)
    {
        (void) snprintf(p_current,
                        sizeof(g_shizhen_cloud_current_work),
                        "综合倾向：%s\n证据等级：%s\n望诊结果：%s、%s、%s、%s、%s\n闻诊结果：%s\n切诊样本/波幅：%u/%u",
                        shizhen_assessment_tendency_name(g_assessment_report.primary),
                        shizhen_assessment_evidence_level_name(g_assessment_report.evidence_level),
                        shizhen_result_text(g_wangzhen_tai_labels, g_assessment_input_cache.tongue_results[0]),
                        shizhen_result_text(g_wangzhen_zhi_labels, g_assessment_input_cache.tongue_results[1]),
                        shizhen_result_text(g_wangzhen_coating_labels, g_assessment_input_cache.tongue_results[2]),
                        shizhen_result_text(g_wangzhen_fissure_labels, g_assessment_input_cache.tongue_results[3]),
                        shizhen_result_text(g_wangzhen_toothmark_labels, g_assessment_input_cache.tongue_results[4]),
                        g_assessment_input_cache.bad_breath ? "口气偏重" : "未见明显口气",
                        (unsigned int) g_assessment_input_cache.pulse.sample_count,
                        (unsigned int) g_assessment_input_cache.pulse.average_peak_to_peak);

        if (has_prior)
        {
            shizhen_cloud_compact_pulse_text(p_snapshot->previous_qiezhen, previous_pulse, sizeof(previous_pulse));
            (void) snprintf(p_previous,
                            sizeof(g_shizhen_cloud_previous_work),
                            "综合倾向：%s\n证据等级：%s\n望诊结果：%s\n闻诊结果：%s\n切诊样本/波幅：%s",
                            ('\0' != p_snapshot->previous_main_tendency[0]) ? p_snapshot->previous_main_tendency : "-",
                            ('\0' != p_snapshot->previous_evidence_level[0]) ? p_snapshot->previous_evidence_level : "-",
                            ('\0' != p_snapshot->previous_wangzhen[0]) ? p_snapshot->previous_wangzhen : "-",
                            ('\0' != p_snapshot->previous_wenzhen_audio[0]) ? p_snapshot->previous_wenzhen_audio : "-",
                            previous_pulse);
            for (uint32_t i = 0U; (i < p_snapshot->compare_item_count) && (i < CLOUD_SYNC_COMPARE_ITEM_MAX); i++)
            {
                used += (size_t) snprintf(&p_items[used],
                                          (used < sizeof(g_shizhen_cloud_items_work)) ? (sizeof(g_shizhen_cloud_items_work) - used) : 0U,
                                          "%s%s",
                                          (0U == i) ? "" : "\n",
                                          p_snapshot->compare_items[i]);
            }
        }
        else
        {
            (void) snprintf(p_previous, sizeof(g_shizhen_cloud_previous_work), "首次记录，已建立基线。");
            p_items[0] = '\0';
        }
    }
    else
    {
        if (has_prior)
        {
            (void) snprintf(p_compare, sizeof(g_shizhen_cloud_compare_work), "%s", p_snapshot->compare_items[0]);
        }
        else if (CLOUD_SYNC_STATE_SUCCESS == p_snapshot->state)
        {
            (void) snprintf(p_compare, sizeof(g_shizhen_cloud_compare_work), "首次记录，已建立基线。");
        }
        else if (CLOUD_SYNC_STATE_FAILED == p_snapshot->state)
        {
            (void) snprintf(p_compare, sizeof(g_shizhen_cloud_compare_work), "上传未完成\n请稍后重试");
        }
        else
        {
            (void) snprintf(p_compare, sizeof(g_shizhen_cloud_compare_work), "上传完成后显示结果。");
        }
    }

    if ('\0' != p_snapshot->qrcode_url[0])
    {
        (void) snprintf(p_url, sizeof(g_shizhen_cloud_url_work), "扫码进入中医四诊APP查看记录");
    }
    else
    {
        (void) snprintf(p_url, sizeof(g_shizhen_cloud_url_work), "请扫码进入中医四诊APP");
    }

    shizhen_label_set_text_if_changed(gp_shizhen_cloud_status_label,
                                      g_shizhen_cloud_status_cache,
                                      sizeof(g_shizhen_cloud_status_cache),
                                      p_status);
    shizhen_label_set_text_if_changed(gp_shizhen_cloud_compare_label,
                                      g_shizhen_cloud_compare_cache,
                                      sizeof(g_shizhen_cloud_compare_cache),
                                      p_compare);
    shizhen_label_set_text_if_changed(gp_shizhen_cloud_current_label,
                                      g_shizhen_cloud_current_cache,
                                      sizeof(g_shizhen_cloud_current_cache),
                                      p_current);
    shizhen_label_set_text_if_changed(gp_shizhen_cloud_previous_label,
                                      g_shizhen_cloud_previous_cache,
                                      sizeof(g_shizhen_cloud_previous_cache),
                                      p_previous);
    shizhen_label_set_text_if_changed(gp_shizhen_cloud_items_label,
                                      g_shizhen_cloud_items_cache,
                                      sizeof(g_shizhen_cloud_items_cache),
                                      p_items);
    shizhen_label_set_text_if_changed(gp_shizhen_cloud_url_label,
                                      g_shizhen_cloud_url_cache,
                                      sizeof(g_shizhen_cloud_url_cache),
                                      p_url);

    if ((NULL != gp_shizhen_cloud_advice_button) && lv_obj_is_valid(gp_shizhen_cloud_advice_button))
    {
        if (p_snapshot->advice_recommended && has_prior)
        {
            lv_obj_clear_flag(gp_shizhen_cloud_advice_button, LV_OBJ_FLAG_HIDDEN);
        }
        else
        {
            lv_obj_add_flag(gp_shizhen_cloud_advice_button, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

static void shizhen_cloud_cleanup_timer(void)
{
    if (NULL != gp_shizhen_cloud_timer)
    {
        lv_timer_delete(gp_shizhen_cloud_timer);
        gp_shizhen_cloud_timer = NULL;
    }
}
static void shizhen_cloud_reset_labels(void)
{
    gp_shizhen_cloud_status_label = NULL;
    gp_shizhen_cloud_compare_label = NULL;
    gp_shizhen_cloud_current_label = NULL;
    gp_shizhen_cloud_previous_label = NULL;
    gp_shizhen_cloud_items_label = NULL;
    gp_shizhen_cloud_advice_button = NULL;
    gp_shizhen_cloud_url_label = NULL;
    g_shizhen_cloud_status_cache[0] = '\0';
    g_shizhen_cloud_compare_cache[0] = '\0';
    g_shizhen_cloud_current_cache[0] = '\0';
    g_shizhen_cloud_previous_cache[0] = '\0';
    g_shizhen_cloud_items_cache[0] = '\0';
    g_shizhen_cloud_url_cache[0] = '\0';
}

static void shizhen_cloud_reset_session_ui(void)
{
    g_shizhen_cloud_record_json[0] = '\0';
    g_shizhen_cloud_record_hash = 0U;
    memset(&g_shizhen_cloud_snapshot_work, 0, sizeof(g_shizhen_cloud_snapshot_work));
    g_shizhen_cloud_status_work[0] = '\0';
    g_shizhen_cloud_compare_work[0] = '\0';
    g_shizhen_cloud_current_work[0] = '\0';
    g_shizhen_cloud_previous_work[0] = '\0';
    g_shizhen_cloud_items_work[0] = '\0';
    g_shizhen_cloud_url_work[0] = '\0';
    shizhen_cloud_reset_labels();
    cloud_sync_reset_session();
}

static char const * shizhen_assessment_tongue_attention(uint32_t index, uint8_t value)
{
    if (((0U == index) && (value > 0U)) ||
        ((1U == index) && (value < 2U)) ||
        ((2U == index) && (0U == value)) ||
        ((3U == index) && (1U == value)) ||
        ((4U == index) && (1U == value)))
    {
        return "需关注";
    }
    return "";
}

static char const * shizhen_assessment_tai_detail(uint8_t value)
{
    switch (value)
    {
        case 0U:
            return "白苔为舌面覆白色舌苔，薄白可属正常舌象，也可见于表证初起；白厚或白腻时，多作寒湿、痰饮或食积未化热参考。";
        case 1U:
            return "淡黄苔是在薄白苔上转见浅黄色，多提示热象初起或外感化热入里，热势相对较轻，需结合口苦、尿黄和大便情况。";
        case 2U:
            return "黄苔指舌苔颜色发黄，临床多主热证；苔色越黄，热象越重。若黄而腻，多见湿热蕴结或痰湿化热；黄而干，则提示热盛伤津。";
        default:
            return "本次苔色结果不明确，需重新采集后再判断。";
    }
}

static char const * shizhen_assessment_zhi_detail(uint8_t value)
{
    switch (value)
    {
        case 0U:
            return "暗舌为舌色较淡红舌偏深暗，临床常从气血运行不畅、气滞血瘀等方向参考，需结合疼痛、胸闷等表现。";
        case 1U:
            return "淡舌为舌色较正常浅，白色偏多、红色偏少，临床多作气血不足、阳气不足或虚寒倾向参考。";
        case 2U:
            return "正常舌色多为淡红润泽、白中透红，提示气血和脾胃之气相对平稳，本项未见明显偏向。";
        default:
            return "本次舌色结果不明确，需重新采集后再判断。";
    }
}

static char const * shizhen_assessment_coating_detail(uint8_t value)
{
    switch (value)
    {
        case 0U:
            return "腻苔指舌苔细腻黏厚、颗粒致密，临床是痰湿、食滞的重要线索；若与黄苔同见，更偏湿热或痰湿化热。";
        case 1U:
            return "未见明显腻苔，说明本次舌苔黏腻、痰湿或食滞线索不突出。";
        default:
            return "本次苔质结果不明确，需重新采集后再判断。";
    }
}

static char const * shizhen_assessment_fissure_detail(uint8_t value)
{
    switch (value)
    {
        case 0U:
            return "未见明显裂纹，本项暂不提示明显阴津耗损、热盛伤津或舌体失养线索。";
        case 1U:
            return "裂纹舌指舌面出现裂沟，临床多与精血亏虚、阴津耗损、热盛伤津或脾虚湿侵相关，需结合舌色共同判断。";
        default:
            return "本次裂纹结果不明确，需重新采集后再判断。";
    }
}

static char const * shizhen_assessment_toothmark_detail(uint8_t value)
{
    switch (value)
    {
        case 0U:
            return "未见明显齿痕，本项暂不提示典型脾虚夹湿或水湿内停的舌边压痕线索。";
        case 1U:
            return "齿痕舌指舌边有牙齿压痕，临床主脾虚、湿证；若舌体胖大淡白，常见阳气不足、水湿内停。";
        default:
            return "本次齿痕结果不明确，需重新采集后再判断。";
    }
}

static void shizhen_assessment_build_companion_text(char * p_dst, size_t dst_size)
{
    size_t offset = 0U;
    if ((NULL == p_dst) || (0U == dst_size))
    {
        return;
    }
    p_dst[0] = '\0';
    for (uint32_t i = 0U; i < g_assessment_report.companion_count; i++)
    {
        offset += (size_t) snprintf(&p_dst[offset],
                                    (offset < dst_size) ? (dst_size - offset) : 0U,
                                    "%s%s",
                                    (0U == i) ? "" : "、",
                                    shizhen_assessment_tendency_name(g_assessment_report.companions[i]));
    }
    if ('\0' == p_dst[0])
    {
        shizhen_wenzhen_copy_text(p_dst, dst_size, "暂无明显伴随倾向");
    }
}

static void shizhen_assessment_build_key_evidence(char * p_dst, size_t dst_size)
{
    char const * p_reason = "本次倾向由多项四诊线索综合形成，系统会优先采用舌象、问诊主诉与气味提示的一致性。";
    switch (g_assessment_report.primary)
    {
        case SHIZHEN_ASSESSMENT_TENDENCY_DAMP_HEAT:
            p_reason = "湿热倾向多由“湿邪郁久化热”相关线索形成，重点参考黄苔、腻苔、口苦口气、尿黄或大便不爽等表现。";
            break;
        case SHIZHEN_ASSESSMENT_TENDENCY_PHLEGM_FOOD:
            p_reason = "痰湿/食滞倾向多与脾胃运化负担有关，重点参考腻苔、困倦、食欲差、腹胀、口中异味或便稀等表现。";
            break;
        case SHIZHEN_ASSESSMENT_TENDENCY_COLD_DAMP:
            p_reason = "寒湿/偏寒倾向多由阳气温煦不足或寒湿内停相关线索形成，重点参考白苔、怕冷、便稀、小便清长等表现。";
            break;
        case SHIZHEN_ASSESSMENT_TENDENCY_QI_BLOOD_DEF:
            p_reason = "气虚偏虚倾向多由气血生化与推动不足相关线索形成，重点参考淡舌、齿痕、疲乏、自汗、食欲差等表现。";
            break;
        case SHIZHEN_ASSESSMENT_TENDENCY_YIN_FLUID_DEF:
            p_reason = "阴虚虚热倾向多由津液不足、虚热内扰相关线索形成，重点参考裂纹、口渴、夜汗、睡眠差或便干等表现。";
            break;
        case SHIZHEN_ASSESSMENT_TENDENCY_QI_STAG_BLOOD_STASIS:
            p_reason = "气滞血瘀倾向多与气机不畅、血行受阻相关，重点参考暗舌、胸闷胀痛、固定疼痛等表现。";
            break;
        case SHIZHEN_ASSESSMENT_TENDENCY_EXTERIOR:
            p_reason = "表证/外感倾向多与近期外邪侵袭相关，重点参考怕冷、发热、头痛、汗出变化等表现。";
            break;
        case SHIZHEN_ASSESSMENT_TENDENCY_BALANCED:
            p_reason = "本次四诊线索整体较平稳，未形成明确偏向；建议继续保持规律作息，并结合自身感受观察变化。";
            break;
        default:
            p_reason = "当前四诊线索较分散，系统不强行归为单一倾向；建议结合后续复测或线下面诊进一步判断。";
            break;
    }
    shizhen_wenzhen_copy_text(p_dst, dst_size, p_reason);
}

static int16_t shizhen_assessment_score_of(shizhen_assessment_tendency_t tendency)
{
    if (tendency >= SHIZHEN_ASSESSMENT_TENDENCY_COUNT)
    {
        return 0;
    }
    return g_assessment_report.scores[tendency].score;
}

static void shizhen_assessment_render_score_chart(lv_obj_t * p_screen)
{
    int16_t const score = shizhen_assessment_score_of(g_assessment_report.primary);
    int32_t percent = score * 12;
    char const * p_level = "轻微";
    if (percent < 8) { percent = 8; }
    if (percent > 95) { percent = 95; }
    if (score >= 6)
    {
        p_level = "明显";
    }
    else if (score >= 3)
    {
        p_level = "中等";
    }

    lv_obj_t * p_card = shizhen_assessment_create_card(p_screen, "倾向强度", "", 690, 164, 292, 220, 0x6DAA75);
    lv_obj_t * p_arc = lv_arc_create(p_card);
    lv_obj_set_pos(p_arc, 74, 54);
    lv_obj_set_size(p_arc, 144, 144);
    lv_arc_set_rotation(p_arc, 135);
    lv_arc_set_bg_angles(p_arc, 0, 270);
    lv_arc_set_range(p_arc, 0, 100);
    lv_arc_set_value(p_arc, percent);
    lv_obj_remove_style(p_arc, NULL, LV_PART_KNOB);
    lv_obj_set_style_arc_width(p_arc, 18, LV_PART_MAIN);
    lv_obj_set_style_arc_width(p_arc, 18, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(p_arc, lv_color_hex(0xE8DEC9), LV_PART_MAIN);
    lv_obj_set_style_arc_color(p_arc, lv_color_hex(0xD9A928), LV_PART_INDICATOR);
    lv_obj_clear_flag(p_arc, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t * p_level_label = shizhen_assessment_create_label(p_card, p_level, 98, 92, 96, 36, 0xD07A35, true);
    lv_obj_set_style_text_align(p_level_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_t * p_note = shizhen_assessment_create_label(p_card, "非健康分", 94, 138, 104, 28, 0xC96565, false);
    lv_obj_set_style_text_align(p_note, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_t * p_caption = shizhen_assessment_create_label(p_card, "线索集中度", 78, 184, 136, 28, 0x5A5144, false);
    lv_obj_set_style_text_align(p_caption, LV_TEXT_ALIGN_CENTER, 0);
}

static void shizhen_assessment_render_cloud_sync(lv_obj_t * p_screen)
{
    lv_obj_t * p_status = shizhen_wenzhen_create_pure_card(p_screen, 42, 164, 940, 118);
    lv_obj_t * p_status_bar = lv_obj_create(p_status);
    lv_obj_remove_style_all(p_status_bar);
    lv_obj_set_pos(p_status_bar, 0, 0);
    lv_obj_set_size(p_status_bar, 8, 118);
    lv_obj_set_style_bg_color(p_status_bar, lv_color_hex(0x2F684A), 0);
    lv_obj_set_style_bg_opa(p_status_bar, LV_OPA_COVER, 0);
    lv_obj_clear_flag(p_status_bar, LV_OBJ_FLAG_SCROLLABLE);
    gp_shizhen_cloud_status_label = shizhen_assessment_create_label(p_status, "", 24, 22, 660, 70, 0x27332C, false);
    shizhen_assessment_create_small_button(p_status, "扫码获取", 758, 35, 140, 48, SHIZHEN_ASSESSMENT_TAB_QR);

    lv_obj_t * p_compare = shizhen_assessment_create_card(p_screen, "前后对比", "", 42, 302, 940, 178, 0xD9A928);
    gp_shizhen_cloud_compare_label = shizhen_assessment_create_label(p_compare, "", 24, 50, 540, 104, 0x27332C, false);
    lv_obj_set_style_text_line_space(gp_shizhen_cloud_compare_label, 6, 0);
    gp_shizhen_cloud_advice_button = shizhen_assessment_create_small_button(p_compare, "调理建议", 596, 106, 140, 48, SHIZHEN_ASSESSMENT_TAB_ADVICE);
    lv_obj_add_flag(gp_shizhen_cloud_advice_button, LV_OBJ_FLAG_HIDDEN);
    shizhen_assessment_create_small_button(p_compare, "查看详情", 758, 106, 140, 48, SHIZHEN_ASSESSMENT_TAB_CLOUD_COMPARE_DETAIL);
    gp_shizhen_cloud_url_label = NULL;
    shizhen_cloud_update_labels();
}

static void shizhen_assessment_render_cloud_compare_detail(lv_obj_t * p_screen)
{
    gp_shizhen_cloud_status_label = NULL;
    gp_shizhen_cloud_compare_label = NULL;
    lv_obj_t * p_current = shizhen_assessment_create_card(p_screen, "本次", "", 42, 148, 456, 208, 0xD9A928);
    gp_shizhen_cloud_current_label = shizhen_assessment_create_label(p_current, "", 22, 40, 410, 158, 0x27332C, false);
    lv_obj_set_style_text_line_space(gp_shizhen_cloud_current_label, 2, 0);

    lv_obj_t * p_previous = shizhen_assessment_create_card(p_screen, "上次", "", 526, 148, 456, 208, 0x6DAA75);
    gp_shizhen_cloud_previous_label = shizhen_assessment_create_label(p_previous, "", 22, 40, 410, 158, 0x27332C, false);
    lv_obj_set_style_text_line_space(gp_shizhen_cloud_previous_label, 2, 0);

    lv_obj_t * p_items = shizhen_assessment_create_card(p_screen, "核心差异", "", 42, 360, 940, 166, 0xD07A35);
    gp_shizhen_cloud_items_label = shizhen_assessment_create_label(p_items, "", 36, 36, 890, 130, 0x27332C, false);
    lv_obj_set_style_text_line_space(gp_shizhen_cloud_items_label, 0, 0);
    gp_shizhen_cloud_url_label = NULL;
    shizhen_cloud_update_labels();
}

static void shizhen_assessment_render_conclusion(lv_obj_t * p_screen)
{
    char companion[160];
    char body[512];
    char core[384];
    shizhen_assessment_tendency_t const primary = g_assessment_report.primary;

    shizhen_assessment_build_companion_text(companion, sizeof(companion));
    (void) snprintf(body,
                    sizeof(body),
                    "主要倾向: %s\n证据等级: %s\n伴随倾向: %s\n\n%s",
                    shizhen_assessment_tendency_name(primary),
                    shizhen_assessment_evidence_level_name(g_assessment_report.evidence_level),
                    companion,
                    shizhen_assessment_tendency_plain_text(primary));
    shizhen_assessment_create_card(p_screen, "你的四诊结论", body, 42, 164, 610, 220, 0xD9A928);

    shizhen_assessment_build_key_evidence(core, sizeof(core));
    shizhen_assessment_create_card(p_screen, "核心依据", core, 42, 402, 940, 116, 0x2F684A);
    shizhen_assessment_render_score_chart(p_screen);
}

static void shizhen_assessment_render_tongue_image(lv_obj_t * p_card)
{
    if ((g_assessment_wang_valid) && (NULL != g_crop_dsc.data))
    {
        lv_obj_t * p_img = lv_image_create(p_card);
        lv_image_set_src(p_img, &g_crop_dsc);
        lv_image_set_scale(p_img, 150U);
        lv_obj_set_pos(p_img, 24, 44);
        lv_obj_set_size(p_img, 132, 132);
        lv_obj_clear_flag(p_img, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(p_img, LV_OBJ_FLAG_SCROLLABLE);
    }
    else
    {
        shizhen_assessment_create_label(p_card, "[舌象小图]", 28, 82, 130, 34, 0x5A5144, false);
    }
}

static void shizhen_assessment_render_evidence_grid(lv_obj_t * p_screen)
{
    char body[512];
    char hits[192];
    (void) shizhen_assessment_build_question_hits(hits, sizeof(hits), 4U);

    lv_obj_t * p_wang = shizhen_assessment_create_card(p_screen, "望诊", "", 42, 164, 600, 170, 0xD9A928);
    shizhen_assessment_render_tongue_image(p_wang);
    (void) snprintf(body,
                    sizeof(body),
                    "苔色: %s  %s\n舌色: %s  %s\n苔质: %s  %s\n裂纹: %s  %s\n齿痕: %s  %s",
                    shizhen_result_text(g_wangzhen_tai_labels, g_assessment_input_cache.tongue_results[0]),
                    shizhen_assessment_tongue_attention(0U, g_assessment_input_cache.tongue_results[0]),
                    shizhen_result_text(g_wangzhen_zhi_labels, g_assessment_input_cache.tongue_results[1]),
                    shizhen_assessment_tongue_attention(1U, g_assessment_input_cache.tongue_results[1]),
                    shizhen_result_text(g_wangzhen_coating_labels, g_assessment_input_cache.tongue_results[2]),
                    shizhen_assessment_tongue_attention(2U, g_assessment_input_cache.tongue_results[2]),
                    shizhen_result_text(g_wangzhen_fissure_labels, g_assessment_input_cache.tongue_results[3]),
                    shizhen_assessment_tongue_attention(3U, g_assessment_input_cache.tongue_results[3]),
                    shizhen_result_text(g_wangzhen_toothmark_labels, g_assessment_input_cache.tongue_results[4]),
                    shizhen_assessment_tongue_attention(4U, g_assessment_input_cache.tongue_results[4]));
    shizhen_assessment_create_label(p_wang, body, 168, 42, 300, 116, 0x27332C, false);
    shizhen_assessment_create_small_button(p_screen, "系统解读", 504, 278, 112, 38, SHIZHEN_ASSESSMENT_TAB_TONGUE_DETAIL);

    (void) snprintf(body,
                    sizeof(body),
                    "口气状态: %s\n\n系统解读: 闻诊只作辅助线索，需要和舌苔、口苦、二便等一起看。",
                    g_assessment_input_cache.bad_breath ? "轻度偏重" : "未见明显口气");
    shizhen_assessment_create_card(p_screen, "闻诊", body, 668, 164, 314, 170, 0x6DAA75);

    (void) snprintf(body,
                    sizeof(body),
                    "本次重点反馈:\n%s",
                    hits);
    shizhen_assessment_create_card(p_screen, "问诊", body, 42, 346, 458, 172, 0x2F684A);
    shizhen_assessment_create_small_button(p_screen, "查看全部回答", 292, 464, 178, 40, SHIZHEN_ASSESSMENT_TAB_ASK_DETAIL);

    (void) snprintf(body,
                    sizeof(body),
                    "心率: 78 bpm\n节律: 稳定\n波幅: 中等\n最佳取脉压力: 10 kPa\n样本数: %u  平均波幅: %u",
                    (unsigned int) g_assessment_input_cache.pulse.sample_count,
                    (unsigned int) g_assessment_input_cache.pulse.average_peak_to_peak);
    shizhen_assessment_create_card(p_screen, "切诊", body, 524, 346, 458, 172, 0xD07A35);
    shizhen_assessment_create_small_button(p_screen, "查看寸关尺波形", 762, 400, 190, 40, SHIZHEN_ASSESSMENT_TAB_PULSE_DETAIL);
}

static void shizhen_assessment_render_tongue_detail(lv_obj_t * p_screen)
{
    char body[1024];
    (void) snprintf(body,
                    sizeof(body),
                    "苔色: %s。%s\n"
                    "舌色: %s。%s\n"
                    "苔质: %s。%s\n"
                    "裂纹: %s。%s\n"
                    "齿痕: %s。%s",
                    shizhen_result_text(g_wangzhen_tai_labels, g_assessment_input_cache.tongue_results[0]),
                    shizhen_assessment_tai_detail(g_assessment_input_cache.tongue_results[0]),
                    shizhen_result_text(g_wangzhen_zhi_labels, g_assessment_input_cache.tongue_results[1]),
                    shizhen_assessment_zhi_detail(g_assessment_input_cache.tongue_results[1]),
                    shizhen_result_text(g_wangzhen_coating_labels, g_assessment_input_cache.tongue_results[2]),
                    shizhen_assessment_coating_detail(g_assessment_input_cache.tongue_results[2]),
                    shizhen_result_text(g_wangzhen_fissure_labels, g_assessment_input_cache.tongue_results[3]),
                    shizhen_assessment_fissure_detail(g_assessment_input_cache.tongue_results[3]),
                    shizhen_result_text(g_wangzhen_toothmark_labels, g_assessment_input_cache.tongue_results[4]),
                    shizhen_assessment_toothmark_detail(g_assessment_input_cache.tongue_results[4]));
    shizhen_assessment_create_card(p_screen, "舌象系统解读", body, 42, 156, 940, 360, 0xD9A928);
}

static void shizhen_assessment_render_ask_detail(lv_obj_t * p_screen)
{
    char row[64];
    shizhen_assessment_create_card(p_screen, "问诊详情", "绿色表示本次回答为“是”。", 42, 156, 940, 330, 0x2F684A);
    for (uint32_t i = 0U; i < SHIZHEN_WENZHEN_QUESTION_COUNT; i++)
    {
        uint32_t const col = i / 12U;
        uint32_t const row_i = i % 12U;
        shizhen_wenzhen_answer_t const answer = g_assessment_input_cache.wenzhen.answers[i];
        (void) snprintf(row,
                        sizeof(row),
                        "%s: %s",
                        shizhen_assessment_question_short_label(i),
                        shizhen_assessment_answer_text(answer));
        shizhen_assessment_create_label(p_screen,
                                        row,
                                        78 + ((int32_t) col * 450),
                                        206 + ((int32_t) row_i * 22),
                                        410,
                                        24,
                                        (SHIZHEN_WENZHEN_ANSWER_YES == answer) ? 0x2F684A : 0x5A5144,
                                        false);
    }
}

static uint16_t shizhen_assessment_pulse_raw_channel(collect_pulse_raw_sample_t const * p_sample,
                                                     uint8_t channel)
{
    if (NULL == p_sample)
    {
        return 0U;
    }

    switch (channel)
    {
        case 0U:
            return p_sample->cun;
        case 1U:
            return p_sample->guan;
        case 2U:
            return p_sample->chi;
        default:
            return p_sample->pressure;
    }
}

static bool shizhen_assessment_pulse_level_score(uint8_t level,
                                                 uint32_t * p_score,
                                                 uint16_t * p_count,
                                                 pulse_collect_segment_info_t * p_info)
{
    uint16_t count = 0U;
    pulse_collect_segment_info_t info;
    collect_pulse_raw_sample_t const * p_samples = pulse_collect_samples_get(level, &count, &info);
    uint16_t min_value[3] = {UINT16_MAX, UINT16_MAX, UINT16_MAX};
    uint16_t max_value[3] = {0U, 0U, 0U};

    if (shizhen_qiezhen_demo_enabled())
    {
        if (level >= PULSE_COLLECT_LEVEL_COUNT)
        {
            if (NULL != p_count)
            {
                *p_count = 0U;
            }
            return false;
        }

        count = (uint16_t) SHIZHEN_QIEZHEN_DEMO_SAMPLES_PER_LEVEL;
        memset(&info, 0, sizeof(info));
        info.sample_rate_hz = SHIZHEN_QIEZHEN_DEMO_SAMPLE_RATE_HZ;
        info.sample_count = count;
        info.pressure_level = level;
        info.target_pressure_kpa = shizhen_qiezhen_demo_pressure_kpa(level);

        for (uint16_t i = 0U; i < count; i++)
        {
            for (uint8_t channel = 0U; channel < 3U; channel++)
            {
                uint16_t const raw = shizhen_qiezhen_demo_raw(level, channel, i);
                if (raw < min_value[channel])
                {
                    min_value[channel] = raw;
                }
                if (raw > max_value[channel])
                {
                    max_value[channel] = raw;
                }
            }
        }

        if (NULL != p_score)
        {
            *p_score = ((uint32_t) max_value[0] - min_value[0]) +
                       ((uint32_t) max_value[1] - min_value[1]) +
                       ((uint32_t) max_value[2] - min_value[2]);
        }
        if (NULL != p_count)
        {
            *p_count = count;
        }
        if (NULL != p_info)
        {
            *p_info = info;
        }
        return true;
    }

    if ((NULL == p_samples) || (0U == count))
    {
        if (NULL != p_count)
        {
            *p_count = 0U;
        }
        return false;
    }

    for (uint16_t i = 0U; i < count; i++)
    {
        for (uint8_t channel = 0U; channel < 3U; channel++)
        {
            uint16_t const raw = shizhen_assessment_pulse_raw_channel(&p_samples[i], channel);
            if (raw < min_value[channel])
            {
                min_value[channel] = raw;
            }
            if (raw > max_value[channel])
            {
                max_value[channel] = raw;
            }
        }
    }

    if (NULL != p_score)
    {
        *p_score = ((uint32_t) max_value[0] - min_value[0]) +
                   ((uint32_t) max_value[1] - min_value[1]) +
                   ((uint32_t) max_value[2] - min_value[2]);
    }
    if (NULL != p_count)
    {
        *p_count = count;
    }
    if (NULL != p_info)
    {
        *p_info = info;
    }

    return true;
}

static bool shizhen_assessment_select_wave_level(uint8_t * p_level,
                                                 uint16_t * p_count,
                                                 pulse_collect_segment_info_t * p_info)
{
    bool found = false;
    uint8_t best_level = 1U;
    uint16_t best_count = 0U;
    uint32_t best_score = 0U;
    pulse_collect_segment_info_t best_info;
    memset(&best_info, 0, sizeof(best_info));

    for (uint8_t level = 0U; level < PULSE_COLLECT_LEVEL_COUNT; level++)
    {
        uint32_t score = 0U;
        uint16_t count = 0U;
        pulse_collect_segment_info_t info;
        if (!shizhen_assessment_pulse_level_score(level, &score, &count, &info))
        {
            continue;
        }

        if ((!found) || (score > best_score) || ((score == best_score) && (count > best_count)))
        {
            found = true;
            best_level = level;
            best_count = count;
            best_score = score;
            best_info = info;
        }
    }

    if (!found)
    {
        return false;
    }

    if (NULL != p_level)
    {
        *p_level = best_level;
    }
    if (NULL != p_count)
    {
        *p_count = best_count;
    }
    if (NULL != p_info)
    {
        *p_info = best_info;
    }

    return true;
}

static void shizhen_assessment_prepare_demo_wave_points(uint8_t channel)
{
    int32_t const plot_h = SHIZHEN_ASSESSMENT_WAVE_H - (SHIZHEN_ASSESSMENT_WAVE_TOP_PAD * 2);
    int32_t const center = SHIZHEN_ASSESSMENT_WAVE_TOP_PAD + (plot_h / 2);
    lv_point_precise_t * p_points;

    if (channel >= 3U)
    {
        return;
    }

    p_points = g_assessment_wave_points[channel];

    for (uint32_t i = 0U; i < SHIZHEN_ASSESSMENT_WAVE_POINT_COUNT; i++)
    {
        uint32_t const phase = ((i * 3U) + ((uint32_t) channel * 7U)) % 24U;
        int32_t const tri = (phase < 12U) ? (int32_t) phase : (int32_t) (24U - phase);
        int32_t y = center - ((tri - 6) * 3);

        if (((i + ((uint32_t) channel * 5U)) % 19U) == 0U)
        {
            y += 4;
        }
        if (y < SHIZHEN_ASSESSMENT_WAVE_TOP_PAD)
        {
            y = SHIZHEN_ASSESSMENT_WAVE_TOP_PAD;
        }
        if (y > (SHIZHEN_ASSESSMENT_WAVE_H - SHIZHEN_ASSESSMENT_WAVE_TOP_PAD))
        {
            y = SHIZHEN_ASSESSMENT_WAVE_H - SHIZHEN_ASSESSMENT_WAVE_TOP_PAD;
        }

        p_points[i].x = (int32_t) ((i * (SHIZHEN_ASSESSMENT_WAVE_W - 1U)) /
                                   (SHIZHEN_ASSESSMENT_WAVE_POINT_COUNT - 1U));
        p_points[i].y = y;
    }
}

static bool shizhen_assessment_prepare_sample_wave_points(uint8_t channel, uint8_t level)
{
    uint16_t count = 0U;
    collect_pulse_raw_sample_t const * p_samples = pulse_collect_samples_get(level, &count, NULL);
    lv_point_precise_t * p_points;
    uint16_t min_value = UINT16_MAX;
    uint16_t max_value = 0U;
    uint32_t const plot_h = SHIZHEN_ASSESSMENT_WAVE_H - (SHIZHEN_ASSESSMENT_WAVE_TOP_PAD * 2U);
    bool const use_demo = shizhen_qiezhen_demo_enabled();

    if (channel >= 3U)
    {
        return false;
    }
    if (use_demo)
    {
        if (level >= PULSE_COLLECT_LEVEL_COUNT)
        {
            return false;
        }
        count = (uint16_t) SHIZHEN_QIEZHEN_DEMO_SAMPLES_PER_LEVEL;
    }
    else if ((NULL == p_samples) || (0U == count))
    {
        return false;
    }

    p_points = g_assessment_wave_points[channel];

    for (uint16_t i = 0U; i < count; i++)
    {
        uint16_t const raw = use_demo ? shizhen_qiezhen_demo_raw(level, channel, i) :
                                       shizhen_assessment_pulse_raw_channel(&p_samples[i], channel);
        if (raw < min_value)
        {
            min_value = raw;
        }
        if (raw > max_value)
        {
            max_value = raw;
        }
    }

    uint32_t const span = (uint32_t) max_value - min_value;
    for (uint32_t i = 0U; i < SHIZHEN_ASSESSMENT_WAVE_POINT_COUNT; i++)
    {
        uint32_t start = (i * count) / SHIZHEN_ASSESSMENT_WAVE_POINT_COUNT;
        uint32_t end = ((i + 1U) * count) / SHIZHEN_ASSESSMENT_WAVE_POINT_COUNT;
        uint32_t sum = 0U;
        uint32_t bucket_count;
        uint32_t raw_avg;
        int32_t y;

        if (end <= start)
        {
            start = (count <= 1U) ? 0U : ((i * ((uint32_t) count - 1U)) /
                                          (SHIZHEN_ASSESSMENT_WAVE_POINT_COUNT - 1U));
            end = start + 1U;
        }
        if (end > count)
        {
            end = count;
        }

        for (uint32_t sample_i = start; sample_i < end; sample_i++)
        {
            sum += use_demo ? shizhen_qiezhen_demo_raw(level, channel, (uint16_t) sample_i) :
                              shizhen_assessment_pulse_raw_channel(&p_samples[sample_i], channel);
        }
        bucket_count = end - start;
        raw_avg = (0U == bucket_count) ? (use_demo ? shizhen_qiezhen_demo_raw(level, channel, 0U) :
                                                     shizhen_assessment_pulse_raw_channel(&p_samples[0], channel))
                                       : (sum / bucket_count);

        if (span <= SHIZHEN_ASSESSMENT_WAVE_FLAT_SPAN)
        {
            y = SHIZHEN_ASSESSMENT_WAVE_H / 2;
        }
        else
        {
            uint32_t const scaled = ((raw_avg - min_value) * plot_h) / span;
            y = (int32_t) (SHIZHEN_ASSESSMENT_WAVE_TOP_PAD + plot_h - scaled);
        }

        p_points[i].x = (int32_t) ((i * (SHIZHEN_ASSESSMENT_WAVE_W - 1U)) /
                                   (SHIZHEN_ASSESSMENT_WAVE_POINT_COUNT - 1U));
        p_points[i].y = y;
    }

    return true;
}

static void shizhen_assessment_add_wave(lv_obj_t * p_parent,
                                        char const * p_name,
                                        uint8_t channel,
                                        uint8_t level,
                                        bool has_sample_wave,
                                        int32_t y,
                                        uint32_t color)
{
    int32_t const wave_top = y + 16;
    int32_t const wave_mid = wave_top + (SHIZHEN_ASSESSMENT_WAVE_H / 2);
    bool draw_sample = false;

    shizhen_assessment_create_label(p_parent, p_name, 26, y + 16, 42, 30, color, true);

    lv_obj_t * p_base = lv_obj_create(p_parent);
    lv_obj_remove_style_all(p_base);
    lv_obj_set_pos(p_base, SHIZHEN_ASSESSMENT_WAVE_X, wave_mid - 2);
    lv_obj_set_size(p_base, SHIZHEN_ASSESSMENT_WAVE_W, 4);
    lv_obj_set_style_radius(p_base, 2, 0);
    lv_obj_set_style_bg_color(p_base, lv_color_hex(0xE7E0D1), 0);
    lv_obj_set_style_bg_opa(p_base, LV_OPA_COVER, 0);
    lv_obj_clear_flag(p_base, LV_OBJ_FLAG_SCROLLABLE);

    if (has_sample_wave)
    {
        draw_sample = shizhen_assessment_prepare_sample_wave_points(channel, level);
    }
    if (!draw_sample)
    {
        shizhen_assessment_prepare_demo_wave_points(channel);
    }

    lv_obj_t * p_line = lv_line_create(p_parent);
    lv_obj_remove_style_all(p_line);
    lv_line_set_points(p_line, g_assessment_wave_points[channel], SHIZHEN_ASSESSMENT_WAVE_POINT_COUNT);
    lv_obj_set_pos(p_line, SHIZHEN_ASSESSMENT_WAVE_X, wave_top);
    lv_obj_set_size(p_line, SHIZHEN_ASSESSMENT_WAVE_W, SHIZHEN_ASSESSMENT_WAVE_H);
    lv_obj_set_style_line_width(p_line, 3, 0);
    lv_obj_set_style_line_rounded(p_line, true, 0);
    lv_obj_set_style_line_color(p_line, lv_color_hex(color), 0);
    lv_obj_set_style_line_opa(p_line, draw_sample ? LV_OPA_COVER : LV_OPA_70, 0);
    lv_obj_clear_flag(p_line, LV_OBJ_FLAG_SCROLLABLE);

    if ((0U == channel) && (!draw_sample))
    {
        shizhen_assessment_create_label(p_parent, "演示参考", 790, 14, 120, 30, 0xC96565, false);
    }
}

static void shizhen_assessment_render_pulse_detail(lv_obj_t * p_screen)
{
    char body[256];
    uint8_t wave_level = 1U;
    uint16_t wave_count = 0U;
    pulse_collect_segment_info_t wave_info;
    bool const has_wave = (g_assessment_input_cache.pulse.sample_count > 0U) &&
                          shizhen_assessment_select_wave_level(&wave_level, &wave_count, &wave_info);
    uint32_t const best_pressure = has_wave ? (uint32_t) (wave_info.target_pressure_kpa + 0.5f) : 10U;

    if (has_wave)
    {
        (void) snprintf(body,
                        sizeof(body),
                        "心率: 78 bpm    节律: 稳定    波幅: 中等    最佳取脉压力: %u kPa\n总样本: %u    显示: %u kPa/%u点    平均波幅: %u",
                        (unsigned int) best_pressure,
                        (unsigned int) g_assessment_input_cache.pulse.sample_count,
                        (unsigned int) best_pressure,
                        (unsigned int) wave_count,
                        (unsigned int) g_assessment_input_cache.pulse.average_peak_to_peak);
    }
    else
    {
        (void) snprintf(body,
                        sizeof(body),
                        "心率: 78 bpm    节律: 稳定    波幅: 中等    最佳取脉压力: 10 kPa\n样本数: %u    平均波幅: %u",
                        (unsigned int) g_assessment_input_cache.pulse.sample_count,
                        (unsigned int) g_assessment_input_cache.pulse.average_peak_to_peak);
    }

    lv_obj_t * p_card = shizhen_assessment_create_card(p_screen, "寸关尺波形", body, 42, 156, 940, 330, 0xD07A35);
    shizhen_assessment_add_wave(p_card, "寸", 0U, wave_level, has_wave, 82, 0xD9A928);
    shizhen_assessment_add_wave(p_card, "关", 1U, wave_level, has_wave, 154, 0x2F684A);
    shizhen_assessment_add_wave(p_card, "尺", 2U, wave_level, has_wave, 226, 0xC96565);
}

static void shizhen_assessment_render_advice(lv_obj_t * p_screen)
{
    char medicine[384];
    shizhen_assessment_tendency_t const primary = g_assessment_report.primary;
    (void) snprintf(medicine,
                    sizeof(medicine),
                    "%s\n提示: 药品请按说明书及医师/药师指导使用，不建议自行用药。",
                    shizhen_assessment_medicine_consult(primary));
    shizhen_assessment_create_card(p_screen, "生活建议", shizhen_assessment_lifestyle_advice(primary), 42, 164, 458, 150, 0x6DAA75);
    shizhen_assessment_create_card(p_screen, "可选调养物品", shizhen_assessment_food_items(primary), 524, 164, 458, 150, 0xD9A928);
    shizhen_assessment_create_card(p_screen, "用药咨询提示", medicine, 42, 336, 458, 182, 0xD07A35);
    shizhen_assessment_create_card(p_screen, "注意事项", shizhen_assessment_caution_text(primary), 524, 336, 458, 182, 0xC96565);
}

static void shizhen_assessment_render_qr(lv_obj_t * p_screen)
{
    shizhen_cloud_cleanup_timer();
    gp_shizhen_cloud_status_label = NULL;
    gp_shizhen_cloud_compare_label = NULL;
    gp_shizhen_cloud_current_label = NULL;
    gp_shizhen_cloud_previous_label = NULL;
    gp_shizhen_cloud_items_label = NULL;
    gp_shizhen_cloud_url_label = NULL;

    lv_obj_t * p_card = shizhen_wenzhen_create_pure_card(p_screen, 232, 154, 560, 372);
    lv_obj_set_style_bg_color(p_card, lv_color_hex(0xFFFDF7), 0);
    lv_obj_t * p_title = shizhen_assessment_create_label(p_screen, "扫码获取", 412, 166, 200, 34, 0x2F684A, true);
    lv_obj_set_style_text_align(p_title, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_t * p_qr = lv_image_create(p_screen);
    if (shizhen_ui_asset_load_qr())
    {
        lv_image_set_src(p_qr, &g_ui_qr_dsc);
    }
    else
    {
        lv_label_set_text(p_title, "二维码资源未烧录");
    }
    lv_obj_set_pos(p_qr, 382, 202);
    lv_obj_set_size(p_qr, 260, 260);
    lv_obj_clear_flag(p_qr, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(p_qr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t * p_note = shizhen_assessment_create_label(p_screen,
                                                        "扫描二维码进入中医四诊APP\n登录后查看四诊记录和前后对比",
                                                        232,
                                                        464,
                                                        560,
                                                        62,
                                                        0x5A5144,
                                                        false);
    lv_obj_set_style_text_align(p_note, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_line_space(p_note, 2, 0);
}

static void shizhen_assessment_render_content(lv_obj_t * p_screen)
{
    if (SHIZHEN_ASSESSMENT_TAB_CONCLUSION == g_assessment_tab_index)
    {
        shizhen_assessment_render_conclusion(p_screen);
    }
    else if (SHIZHEN_ASSESSMENT_TAB_EVIDENCE == g_assessment_tab_index)
    {
        shizhen_assessment_render_evidence_grid(p_screen);
    }
    else if (SHIZHEN_ASSESSMENT_TAB_ADVICE == g_assessment_tab_index)
    {
        shizhen_assessment_render_advice(p_screen);
    }
    else if (SHIZHEN_ASSESSMENT_TAB_CLOUD_COMPARE == g_assessment_tab_index)
    {
        shizhen_assessment_render_cloud_sync(p_screen);
    }
    else if (SHIZHEN_ASSESSMENT_TAB_CLOUD_COMPARE_DETAIL == g_assessment_tab_index)
    {
        shizhen_assessment_render_cloud_compare_detail(p_screen);
    }
    else if (SHIZHEN_ASSESSMENT_TAB_QR == g_assessment_tab_index)
    {
        shizhen_assessment_render_qr(p_screen);
    }
    else if (SHIZHEN_ASSESSMENT_TAB_TONGUE_DETAIL == g_assessment_tab_index)
    {
        shizhen_assessment_render_tongue_detail(p_screen);
    }
    else if (SHIZHEN_ASSESSMENT_TAB_ASK_DETAIL == g_assessment_tab_index)
    {
        shizhen_assessment_render_ask_detail(p_screen);
    }
    else if (SHIZHEN_ASSESSMENT_TAB_PULSE_DETAIL == g_assessment_tab_index)
    {
        shizhen_assessment_render_pulse_detail(p_screen);
    }
}

static void shizhen_show_assessment(void)
{
    shizhen_cleanup_wangzhen_timer();
    shizhen_cleanup_smell_timer();
    shizhen_cleanup_qiezhen_timer();
    shizhen_wenzhen_hide_keyboard();
    shizhen_assessment_build_input(&g_assessment_input_cache);
    shizhen_assessment_evaluate(&g_assessment_input_cache, &g_assessment_report);
    shizhen_cloud_log_record_json();

    g_shizhen_assessment_diag_missing_flags = g_assessment_report.missing_flags;
    g_shizhen_assessment_diag_primary = (uint32_t) g_assessment_report.primary;
    g_shizhen_assessment_diag_evidence_level = (uint32_t) g_assessment_report.evidence_level;
    g_shizhen_assessment_diag_companion_count = g_assessment_report.companion_count;
    g_shizhen_assessment_diag_finding_count = g_assessment_report.finding_count;

    lv_obj_t * p_screen = lv_scr_act();
    lv_obj_clean(p_screen);
    shizhen_cloud_reset_labels();
    lv_obj_add_style(p_screen, &g_style_screen, 0);
    lv_obj_clear_flag(p_screen, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t * p_header = lv_obj_create(p_screen);
    lv_obj_remove_style_all(p_header);
    lv_obj_set_pos(p_header, 0, 0);
    lv_obj_set_size(p_header, 1024, 92);
    lv_obj_set_style_bg_color(p_header, lv_color_hex(0xD9A928), 0);
    lv_obj_set_style_bg_opa(p_header, LV_OPA_COVER, 0);
    lv_obj_clear_flag(p_header, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t * p_back = shizhen_create_button(p_screen, "返回", 28, 18, 130, 56);
    lv_obj_add_event_cb(p_back, shizhen_back_event_cb, LV_EVENT_CLICKED, NULL);
    if (g_assessment_report.can_report)
    {
        shizhen_assessment_render_header_actions(p_screen);
    }

    lv_obj_t * p_title = lv_label_create(p_screen);
    lv_obj_add_style(p_title, &g_style_title, 0);
    lv_label_set_text(p_title, shizhen_assessment_page_title());
    lv_obj_set_style_text_color(p_title, lv_color_hex(0xFFFFFF), 0);
    if (shizhen_assessment_has_header_actions())
    {
        lv_obj_set_width(p_title, 280);
        lv_obj_set_style_text_align(p_title, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(p_title, 704, 28);
    }
    else
    {
        lv_obj_set_width(p_title, 420);
        lv_obj_align(p_title, LV_ALIGN_TOP_MID, 0, 28);
    }

    if (g_assessment_report.can_report)
    {
        shizhen_assessment_render_nav(p_screen);
        shizhen_assessment_render_content(p_screen);
        if (shizhen_assessment_tab_uses_cloud_timer())
        {
            if (NULL == gp_shizhen_cloud_timer)
            {
                gp_shizhen_cloud_timer = lv_timer_create(shizhen_cloud_timer_cb, SHIZHEN_CLOUD_UI_REFRESH_MS, NULL);
            }
        }
        else
        {
            shizhen_cloud_cleanup_timer();
        }
    }
    else
    {
        shizhen_assessment_create_card(p_screen,
                                       "请先完成",
                                       g_assessment_report.user_text,
                                       132,
                                       144,
                                       760,
                                       250,
                                       0xD9A928);
    }

    lv_obj_t * p_home = shizhen_create_button(p_screen,
                                              g_shizhen_flow_debug_mode ? "返回调试" : "重新开始",
                                              394,
                                              540,
                                              236,
                                              54);
    lv_obj_add_event_cb(p_home,
                        g_shizhen_flow_debug_mode ? shizhen_back_event_cb : shizhen_flow_restart_event_cb,
                        LV_EVENT_CLICKED,
                        NULL);

    lv_obj_invalidate(p_screen);
}

static void shizhen_label_set_text_if_changed(lv_obj_t * p_label,
                                              char * p_cache,
                                              size_t cache_size,
                                              char const * p_text)
{
    if ((NULL == p_label) || (NULL == p_cache) || (0U == cache_size) || (NULL == p_text))
    {
        return;
    }

    if (0 == strncmp(p_cache, p_text, cache_size))
    {
        return;
    }

    (void) snprintf(p_cache, cache_size, "%s", p_text);
    lv_label_set_text(p_label, p_cache);
}

static void shizhen_keep_buttons_front(void)
{
    if (NULL != gp_retry_button)
    {
        lv_obj_move_foreground(gp_retry_button);
    }

    if (NULL != gp_back_button)
    {
        lv_obj_move_foreground(gp_back_button);
    }
}
