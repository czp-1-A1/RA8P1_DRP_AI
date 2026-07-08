#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "hal_data.h"
#include "common/app_config.h"
#include "ai_application/conversion_results/src/model.h"
#include "ai_application/conversion_results/src/model_io_data.h"
#include "time_counter.h"

#define TONGUE_MODEL_W          (256)
#define TONGUE_MODEL_H          (256)
#define TONGUE_MODEL_CHANNELS   (3)
#define TONGUE_MAX_SRC_W        ((int) APP_CAMERA_WIDTH)
#define TONGUE_MAX_SRC_H        ((int) APP_CAMERA_HEIGHT)
#define TONGUE_MAX_SRC_PIXELS   ((int) (APP_CAMERA_WIDTH * APP_CAMERA_HEIGHT))
#define TONGUE_MODEL_BYTES      (TONGUE_MODEL_W * TONGUE_MODEL_H * TONGUE_MODEL_CHANNELS)
#define TONGUE_MASK_BYTES       (APP_CAMERA_WIDTH * APP_CAMERA_HEIGHT)
#define TONGUE_STACK_BYTES      (APP_CAMERA_WIDTH * APP_CAMERA_HEIGHT * 4UL)
#define TONGUE_MIN_AREA_PERCENT (5)
#define TONGUE_OUTPUT_MAX_CLASSES (3)
#define TONGUE_HEAD_COUNT       (5)
#define TONGUE_TAI_CLASSES       (3)
#define TONGUE_ZHI_CLASSES       (3)
#define TONGUE_COATING_CLASSES   (2)
#define TONGUE_FISSURE_CLASSES   (2)
#define TONGUE_TOOTHMARK_CLASSES (2)
#define TONGUE_OUTPUT_TAI_OFFSET       (0)
#define TONGUE_OUTPUT_ZHI_OFFSET       (TONGUE_OUTPUT_TAI_OFFSET + TONGUE_TAI_CLASSES)
#define TONGUE_OUTPUT_COATING_OFFSET   (TONGUE_OUTPUT_ZHI_OFFSET + TONGUE_ZHI_CLASSES)
#define TONGUE_OUTPUT_FISSURE_OFFSET   (TONGUE_OUTPUT_COATING_OFFSET + TONGUE_COATING_CLASSES)
#define TONGUE_OUTPUT_TOOTHMARK_OFFSET (TONGUE_OUTPUT_FISSURE_OFFSET + TONGUE_FISSURE_CLASSES)
#define TONGUE_OUTPUT_BYTES            (TONGUE_OUTPUT_TOOTHMARK_OFFSET + TONGUE_TOOTHMARK_CLASSES)
#define TONGUE_WORK_ALIGN       (64UL)
#define TONGUE_ALIGN_UP(value)  (((value) + (TONGUE_WORK_ALIGN - 1UL)) & ~(TONGUE_WORK_ALIGN - 1UL))
#define TONGUE_EXTRACT_ERR_ARGS      (-101)
#define TONGUE_EXTRACT_ERR_STACK     (-102)
#define TONGUE_EXTRACT_ERR_NO_TONGUE (-103)
#define TONGUE_EXTRACT_ERR_BAD_CANDIDATE (-104)
#define TONGUE_RUN_ERR_NPU           (-201)
#define TONGUE_DEBUG_SAMPLE_COUNT    (5)
#define TONGUE_DEBUG_FIRST_BYTES     (16)
#define TONGUE_ENABLE_DEBUG_RAW_MASK (0)
#define TONGUE_MIN_COMPONENT_PERMILLE (2)
#define TONGUE_MAX_COMPONENT_PERMILLE (260)
#define TONGUE_MAX_BBOX_PERMILLE      (450)
#define TONGUE_MIN_STRONG_RATIO       (520)
#define TONGUE_MIN_CORE_RATIO         (120)
#define TONGUE_MIN_CANDIDATE_SCORE    (500)
#define TONGUE_MOUTH_MIN_SCORE        (450)
#define TONGUE_FALLBACK_ROI_MIN_X_PM  (250)
#define TONGUE_FALLBACK_ROI_MIN_Y_PM  (380)
#define TONGUE_FALLBACK_ROI_MAX_X_PM  (750)
#define TONGUE_FALLBACK_ROI_MAX_Y_PM  (770)

#if TONGUE_MODEL_BYTES != model_serving_default_image_0_SIZE
#error "Tongue model input byte count must match AI Translator model input tensor size."
#endif

#if TONGUE_OUTPUT_BYTES != model_StatefulPartitionedCall_1_0_SIZE
#error "Tongue model output byte count must match AI Translator model output tensor size."
#endif

/* Fixed work buffers in the upper 4 MB of the 16 MB external SDRAM. */
#define SDRAM_PHYS_END     (0x69000000UL)
#define SDRAM_WORK_BASE    (0x68C00000UL)
#define SDRAM_WORK_LIMIT   (0x69000000UL)
#define SDRAM_MASK_OFFSET  (0UL)
#define SDRAM_WORK_MASK_OFFSET \
    (SDRAM_MASK_OFFSET + TONGUE_ALIGN_UP(TONGUE_MASK_BYTES))
#define SDRAM_MODEL_INPUT_OFFSET \
    (SDRAM_WORK_MASK_OFFSET + TONGUE_ALIGN_UP(TONGUE_MASK_BYTES))
#define SDRAM_STACK_OFFSET \
    (SDRAM_MODEL_INPUT_OFFSET + TONGUE_ALIGN_UP(TONGUE_MODEL_BYTES))
#define SDRAM_DEBUG_RAW_MASK_OFFSET \
    (SDRAM_STACK_OFFSET + TONGUE_ALIGN_UP(TONGUE_STACK_BYTES))
#define SDRAM_WORK_END \
    (SDRAM_WORK_BASE + SDRAM_DEBUG_RAW_MASK_OFFSET + TONGUE_ALIGN_UP(TONGUE_MASK_BYTES))

#if SDRAM_WORK_LIMIT != SDRAM_PHYS_END
#error "SDRAM work limit must match physical SDRAM end."
#endif

#if SDRAM_WORK_END > SDRAM_WORK_LIMIT
#error "Tongue work buffers exceed the physical SDRAM range."
#endif

static uint8_t *const g_tongue_mask        = (uint8_t *) (SDRAM_WORK_BASE + SDRAM_MASK_OFFSET);
static uint8_t *const g_tongue_work_mask   = (uint8_t *) (SDRAM_WORK_BASE + SDRAM_WORK_MASK_OFFSET);
static uint8_t *const g_tongue_model_input = (uint8_t *) (SDRAM_WORK_BASE + SDRAM_MODEL_INPUT_OFFSET);
static uint32_t *const g_tongue_stack      = (uint32_t *) (SDRAM_WORK_BASE + SDRAM_STACK_OFFSET);
static uint8_t *const g_tongue_raw_mask    = (uint8_t *) (SDRAM_WORK_BASE + SDRAM_DEBUG_RAW_MASK_OFFSET);

volatile uint32_t g_tongue_dwt_cycles = 0;
volatile uintptr_t g_tongue_mask_addr = (uintptr_t) (SDRAM_WORK_BASE + SDRAM_MASK_OFFSET);
volatile uintptr_t g_tongue_work_mask_addr = (uintptr_t) (SDRAM_WORK_BASE + SDRAM_WORK_MASK_OFFSET);
volatile uintptr_t g_tongue_model_input_addr = (uintptr_t) (SDRAM_WORK_BASE + SDRAM_MODEL_INPUT_OFFSET);
volatile uintptr_t g_tongue_stack_addr = (uintptr_t) (SDRAM_WORK_BASE + SDRAM_STACK_OFFSET);
volatile uintptr_t g_tongue_debug_raw_mask_addr = (uintptr_t) (SDRAM_WORK_BASE + SDRAM_DEBUG_RAW_MASK_OFFSET);
volatile uintptr_t g_tongue_work_end_addr = (uintptr_t) SDRAM_WORK_END;
volatile uint32_t g_tongue_last_src_w = 0U;
volatile uint32_t g_tongue_last_src_h = 0U;
volatile int g_tongue_extract_ret = 0;
volatile int g_tongue_run_ret = -1;
volatile uint32_t g_tongue_mask_pixels = 0U;
volatile uint32_t g_tongue_largest_pixels = 0U;
volatile uint32_t g_tongue_bbox_min_x = 0U;
volatile uint32_t g_tongue_bbox_min_y = 0U;
volatile uint32_t g_tongue_bbox_max_x = 0U;
volatile uint32_t g_tongue_bbox_max_y = 0U;
volatile uint32_t g_tongue_candidate_count = 0U;
volatile int32_t g_tongue_best_score = 0;
volatile uint32_t g_tongue_best_area_permille = 0U;
volatile uint32_t g_tongue_best_bbox_permille = 0U;
volatile uint32_t g_tongue_best_strong_ratio = 0U;
volatile uint32_t g_tongue_best_core_ratio = 0U;
volatile uint32_t g_tongue_bad_candidate_reason = 0U;
volatile uint32_t g_tongue_mouth_found = 0U;
volatile uint32_t g_tongue_mouth_min_x = 0U;
volatile uint32_t g_tongue_mouth_min_y = 0U;
volatile uint32_t g_tongue_mouth_max_x = 0U;
volatile uint32_t g_tongue_mouth_max_y = 0U;
volatile int32_t g_tongue_mouth_score = 0;
volatile uint32_t g_tongue_roi_min_x = 0U;
volatile uint32_t g_tongue_roi_min_y = 0U;
volatile uint32_t g_tongue_roi_max_x = 0U;
volatile uint32_t g_tongue_roi_max_y = 0U;
volatile uint8_t g_tongue_frame_first_bytes[TONGUE_DEBUG_FIRST_BYTES];
volatile uint8_t g_tongue_sample_rgb[TONGUE_DEBUG_SAMPLE_COUNT][TONGUE_MODEL_CHANNELS];

/* 调试用: NPU 5 个头的原始 uint8 输出值 */
volatile uint8_t g_tongue_raw_outputs[TONGUE_HEAD_COUNT][TONGUE_OUTPUT_MAX_CLASSES];

typedef void (*tongue_read_rgb_t)(void const *src, int width, int x, int y, uint8_t rgb[TONGUE_MODEL_CHANNELS]);

typedef struct st_tongue_candidate
{
    int min_x;
    int min_y;
    int max_x;
    int max_y;
    int pixels;
    int strong_pixels;
    int core_pixels;
    int raw_min_x;
    int raw_min_y;
    int raw_max_x;
    int raw_max_y;
    int64_t sum_x;
    int64_t sum_y;
    int64_t sum_r;
    int64_t sum_g;
    int64_t sum_b;
    int32_t score;
    uint32_t area_permille;
    uint32_t bbox_permille;
    uint32_t strong_ratio;
    uint32_t core_ratio;
} tongue_candidate_t;

static void invalidate_dcache_range(void *addr, size_t len)
{
    const uintptr_t line = 32U;
    uintptr_t start = (uintptr_t) addr & ~(line - 1U);
    uintptr_t end = ((uintptr_t) addr + len + (line - 1U)) & ~(line - 1U);
    size_t size = end - start;

    SCB_InvalidateDCache_by_Addr((void *) start, (int32_t) size);
}

static uint8_t argmax_u8(uint8_t const *values, size_t count)
{
    uint8_t max_idx = 0U;
    uint8_t max_val = values[0];

    for (uint8_t i = 1U; i < count; i++)
    {
        if (values[i] > max_val)
        {
            max_val = values[i];
            max_idx = i;
        }
    }

    return max_idx;
}

static uint8_t clamp_u8(int32_t value)
{
    if (value < 0)
    {
        return 0U;
    }

    if (value > 255)
    {
        return 255U;
    }

    return (uint8_t) value;
}

static void yuv_to_rgb888(uint8_t y, uint8_t u, uint8_t v, uint8_t rgb[TONGUE_MODEL_CHANNELS])
{
    int32_t c = (int32_t) y - 16;
    int32_t d = (int32_t) u - 128;
    int32_t e = (int32_t) v - 128;

    if (c < 0)
    {
        c = 0;
    }

    rgb[0] = clamp_u8((298 * c + 409 * e + 128) >> 8);
    rgb[1] = clamp_u8((298 * c - 100 * d - 208 * e + 128) >> 8);
    rgb[2] = clamp_u8((298 * c + 516 * d + 128) >> 8);
}

static void read_rgb888_pixel(void const *src, int width, int x, int y, uint8_t rgb[TONGUE_MODEL_CHANNELS])
{
    uint8_t const *rgb_src = (uint8_t const *) src;
    uint8_t const *pixel = &rgb_src[((y * width) + x) * TONGUE_MODEL_CHANNELS];

    rgb[0] = pixel[0];
    rgb[1] = pixel[1];
    rgb[2] = pixel[2];
}

static void read_yuv422_pixel(void const *src, int width, int x, int y, uint8_t rgb[TONGUE_MODEL_CHANNELS])
{
    uint8_t const *yuv_src = (uint8_t const *) src;
    uint8_t const *pair = &yuv_src[((y * width) + (x & ~1)) * 2];
    uint8_t const cr = pair[0];
    uint8_t const cb = pair[2];
    uint8_t const yy = (0 == (x & 1)) ? pair[1] : pair[3];

    yuv_to_rgb888(yy, cb, cr, rgb);
}

static void read_bilinear_pixel(void const *src,
                                int src_w,
                                int min_x,
                                int min_y,
                                int max_x,
                                int max_y,
                                int x_fp,
                                int y_fp,
                                tongue_read_rgb_t read_rgb,
                                uint8_t rgb[TONGUE_MODEL_CHANNELS])
{
    int x0 = min_x + (x_fp >> 8);
    int y0 = min_y + (y_fp >> 8);
    int x1 = x0 + 1;
    int y1 = y0 + 1;
    int fx = x_fp & 0xff;
    int fy = y_fp & 0xff;
    uint8_t p00[TONGUE_MODEL_CHANNELS];
    uint8_t p10[TONGUE_MODEL_CHANNELS];
    uint8_t p01[TONGUE_MODEL_CHANNELS];
    uint8_t p11[TONGUE_MODEL_CHANNELS];

    if (x0 > max_x)
    {
        x0 = max_x;
    }
    if (y0 > max_y)
    {
        y0 = max_y;
    }
    if (x1 > max_x)
    {
        x1 = max_x;
    }
    if (y1 > max_y)
    {
        y1 = max_y;
    }

    read_rgb(src, src_w, x0, y0, p00);
    read_rgb(src, src_w, x1, y0, p10);
    read_rgb(src, src_w, x0, y1, p01);
    read_rgb(src, src_w, x1, y1, p11);

    for (int c = 0; c < TONGUE_MODEL_CHANNELS; c++)
    {
        int top = ((int) p00[c] * (256 - fx)) + ((int) p10[c] * fx);
        int bottom = ((int) p01[c] * (256 - fx)) + ((int) p11[c] * fx);
        rgb[c] = (uint8_t) (((top * (256 - fy)) + (bottom * fy) + 32768) >> 16);
    }
}

static void tongue_debug_reset(void)
{
    memset(g_tongue_mask, 0, TONGUE_MASK_BYTES);
    memset(g_tongue_work_mask, 0, TONGUE_MASK_BYTES);
    memset(g_tongue_raw_mask, 0, TONGUE_MASK_BYTES);
    memset(g_tongue_model_input, 0, TONGUE_MODEL_BYTES);

    g_tongue_extract_ret = 0;
    g_tongue_run_ret = -1;
    g_tongue_mask_pixels = 0U;
    g_tongue_largest_pixels = 0U;
    g_tongue_bbox_min_x = 0U;
    g_tongue_bbox_min_y = 0U;
    g_tongue_bbox_max_x = 0U;
    g_tongue_bbox_max_y = 0U;
    g_tongue_candidate_count = 0U;
    g_tongue_best_score = 0;
    g_tongue_best_area_permille = 0U;
    g_tongue_best_bbox_permille = 0U;
    g_tongue_best_strong_ratio = 0U;
    g_tongue_best_core_ratio = 0U;
    g_tongue_bad_candidate_reason = 0U;
    g_tongue_mouth_found = 0U;
    g_tongue_mouth_min_x = 0U;
    g_tongue_mouth_min_y = 0U;
    g_tongue_mouth_max_x = 0U;
    g_tongue_mouth_max_y = 0U;
    g_tongue_mouth_score = 0;
    g_tongue_roi_min_x = 0U;
    g_tongue_roi_min_y = 0U;
    g_tongue_roi_max_x = 0U;
    g_tongue_roi_max_y = 0U;

    for (int i = 0; i < TONGUE_DEBUG_FIRST_BYTES; i++)
    {
        g_tongue_frame_first_bytes[i] = 0U;
    }

    for (int i = 0; i < TONGUE_DEBUG_SAMPLE_COUNT; i++)
    {
        g_tongue_sample_rgb[i][0] = 0U;
        g_tongue_sample_rgb[i][1] = 0U;
        g_tongue_sample_rgb[i][2] = 0U;
    }
}

static void tongue_debug_probe_frame(void const *src, int src_w, int src_h, tongue_read_rgb_t read_rgb)
{
    if ((NULL == src) || (NULL == read_rgb) || (src_w <= 0) || (src_h <= 0))
    {
        return;
    }

    uint8_t const *bytes = (uint8_t const *) src;
    for (int i = 0; i < TONGUE_DEBUG_FIRST_BYTES; i++)
    {
        g_tongue_frame_first_bytes[i] = bytes[i];
    }

    int const sample_xy[TONGUE_DEBUG_SAMPLE_COUNT][2] =
    {
        {src_w / 2, src_h / 2},
        {src_w / 4, src_h / 4},
        {(src_w * 3) / 4, src_h / 4},
        {src_w / 4, (src_h * 3) / 4},
        {(src_w * 3) / 4, (src_h * 3) / 4},
    };

    for (int i = 0; i < TONGUE_DEBUG_SAMPLE_COUNT; i++)
    {
        uint8_t rgb[TONGUE_MODEL_CHANNELS];
        read_rgb(src, src_w, sample_xy[i][0], sample_xy[i][1], rgb);
        g_tongue_sample_rgb[i][0] = rgb[0];
        g_tongue_sample_rgb[i][1] = rgb[1];
        g_tongue_sample_rgb[i][2] = rgb[2];
    }
}

/* Relaxed tongue colour detection for mouths that appear dark / desaturated
 * under strong overhead lighting.  The mouth ROI already localises the search
 * area, so we can afford a much looser filter:
 *   - Not cavity-black  (luma floor)
 *   - Not skin           (skin is yellow/brown → G >> B)
 *   - Reddish            (R >= G and R >= B, even if only slightly)
 *
 * This catches tongues that appear muted/brownish rather than vivid red. */
static uint8_t tongue_color_candidate(uint8_t r_u8, uint8_t g_u8, uint8_t b_u8)
{
    int r = r_u8;
    int g = g_u8;
    int b = b_u8;
    int luma = ((r * 30) + (g * 59) + (b * 11)) / 100;
    int max_c = r;
    int min_c = r;
    int chroma;
    int red_excess;

    if (g > max_c)
    {
        max_c = g;
    }
    if (b > max_c)
    {
        max_c = b;
    }
    if (g < min_c)
    {
        min_c = g;
    }
    if (b < min_c)
    {
        min_c = b;
    }
    chroma = max_c - min_c;
    red_excess = (2 * r) - g - b;

    /* Too dark → mouth cavity or deep shadow, skip. */
    if (luma < 30)
    {
        return 0U;
    }

    /* Too bright → specular highlight or tooth, skip. */
    if (luma > 245)
    {
        return 0U;
    }

    /* Skin has green much higher than blue (yellow/brown cast).
     * Tongue, even when muted, keeps G and B closer together. */
    if ((g > (b + 52)) && (r < (g + 60)))
    {
        return 0U;
    }

    /* Must lean red: R should be at least as strong as G and B.
     * No hard margin required — even slight redness counts inside the
     * already-constrained mouth ROI. */
    if ((r + 4 < g) || (r + 4 < b))
    {
        return 0U;
    }

    if ((red_excess < 8) && (chroma < 16))
    {
        return 0U;
    }

    return 1U;
}

static uint8_t tongue_core_candidate(uint8_t r_u8, uint8_t g_u8, uint8_t b_u8)
{
    int r = r_u8;
    int g = g_u8;
    int b = b_u8;
    int luma = ((r * 30) + (g * 59) + (b * 11)) / 100;
    int max_c = r;
    int min_c = r;
    int chroma;
    int red_excess = (2 * r) - g - b;

    if (g > max_c)
    {
        max_c = g;
    }
    if (b > max_c)
    {
        max_c = b;
    }
    if (g < min_c)
    {
        min_c = g;
    }
    if (b < min_c)
    {
        min_c = b;
    }
    chroma = max_c - min_c;

    if ((luma < 34) || (luma > 238))
    {
        return 0U;
    }

    if ((r < (g + 6)) || (r < (b + 4)))
    {
        return 0U;
    }

    if ((red_excess < 28) && (chroma < 24))
    {
        return 0U;
    }

    return 1U;
}

static uint8_t mouth_dark_candidate(uint8_t r, uint8_t g, uint8_t b)
{
    int luma = ((int) r + ((int) g * 2) + (int) b) / 4;
    int max_c = r;

    if (g > max_c)
    {
        max_c = g;
    }
    if (b > max_c)
    {
        max_c = b;
    }

    return (uint8_t) (((luma < 62) && (max_c < 105)) ? 1U : 0U);
}

static int32_t mouth_candidate_score(int min_x, int min_y, int max_x, int max_y, int pixels, int src_w, int src_h)
{
    int bbox_w = (max_x - min_x) + 1;
    int bbox_h = (max_y - min_y) + 1;
    int bbox_area = bbox_w * bbox_h;
    int center_x = (min_x + max_x) / 2;
    int center_y = (min_y + max_y) / 2;
    int fill_permille = 0;
    int32_t score = 0;

    if ((pixels < 80) || (bbox_w < 20) || (bbox_h < 12) || (bbox_area <= 0))
    {
        return -100000;
    }

    fill_permille = (int) (((int64_t) pixels * 1000LL) / bbox_area);
    score += pixels / 12;
    score += fill_permille;

    if (((bbox_w * 100) >= (bbox_h * 45)) && ((bbox_w * 100) <= (bbox_h * 250)))
    {
        score += 200;
    }
    else
    {
        score -= 450;
    }

    if (bbox_h > ((src_h * 35) / 100))
    {
        score -= 1000;
    }

    if (bbox_w > ((src_w * 38) / 100))
    {
        score -= 800;
    }

    if ((center_y > (src_h / 4)) && (center_y < ((src_h * 68) / 100)))
    {
        score += 300;
    }
    else
    {
        score -= 500;
    }

    int center_distance_x = center_x - (src_w / 2);
    if (center_distance_x < 0)
    {
        center_distance_x = -center_distance_x;
    }
    score += 180 - ((center_distance_x * 360) / src_w);

    if ((min_x <= 2) || (max_x >= (src_w - 3)))
    {
        score -= 500;
    }

    if (min_y < ((src_h * 12) / 100))
    {
        score -= 600;
    }

    if (max_y > ((src_h * 76) / 100))
    {
        score -= 900;
    }

    if (bbox_area > ((src_w * src_h) / 10))
    {
        score -= 700;
    }

    return score;
}

static int find_mouth_roi(void const *src,
                          int src_w,
                          int src_h,
                          tongue_read_rgb_t read_rgb,
                          int *roi_min_x,
                          int *roi_min_y,
                          int *roi_max_x,
                          int *roi_max_y)
{
    int full_area = src_w * src_h;
    int best_min_x = 0;
    int best_min_y = 0;
    int best_max_x = -1;
    int best_max_y = -1;
    int32_t best_score = -100000;

    for (int y = 0; y < src_h; y++)
    {
        for (int x = 0; x < src_w; x++)
        {
            uint8_t rgb[TONGUE_MODEL_CHANNELS];
            read_rgb(src, src_w, x, y, rgb);
            g_tongue_work_mask[(y * src_w) + x] = mouth_dark_candidate(rgb[0], rgb[1], rgb[2]);
        }
    }

    memset(g_tongue_mask, 0, (size_t) full_area);
    for (int y = 0; y < src_h; y++)
    {
        for (int x = 0; x < src_w; x++)
        {
            int seed = (y * src_w) + x;

            if ((0U == g_tongue_work_mask[seed]) || (0U != g_tongue_mask[seed]))
            {
                continue;
            }

            int min_x = x;
            int min_y = y;
            int max_x = x;
            int max_y = y;
            int pixels = 0;
            int stack_count = 0;

            g_tongue_mask[seed] = 1U;
            g_tongue_stack[stack_count] = (uint32_t) seed;
            stack_count++;

            while (stack_count > 0)
            {
                stack_count--;
                uint32_t idx = g_tongue_stack[stack_count];
                int cy = (int) (idx / (uint32_t) src_w);
                int cx = (int) (idx - ((uint32_t) cy * (uint32_t) src_w));

                pixels++;
                if (cx < min_x)
                {
                    min_x = cx;
                }
                if (cx > max_x)
                {
                    max_x = cx;
                }
                if (cy < min_y)
                {
                    min_y = cy;
                }
                if (cy > max_y)
                {
                    max_y = cy;
                }

                for (int ky = -1; ky <= 1; ky++)
                {
                    int ny = cy + ky;
                    if ((ny < 0) || (ny >= src_h))
                    {
                        continue;
                    }

                    for (int kx = -1; kx <= 1; kx++)
                    {
                        int nx = cx + kx;
                        if ((nx < 0) || (nx >= src_w))
                        {
                            continue;
                        }

                        int next = (ny * src_w) + nx;
                        if ((0U != g_tongue_work_mask[next]) && (0U == g_tongue_mask[next]))
                        {
                            if (stack_count >= TONGUE_MAX_SRC_PIXELS)
                            {
                                return -1;
                            }
                            g_tongue_mask[next] = 1U;
                            g_tongue_stack[stack_count] = (uint32_t) next;
                            stack_count++;
                        }
                    }
                }
            }

            int32_t score = mouth_candidate_score(min_x, min_y, max_x, max_y, pixels, src_w, src_h);
            if (score > best_score)
            {
                best_score = score;
                best_min_x = min_x;
                best_min_y = min_y;
                best_max_x = max_x;
                best_max_y = max_y;
            }
        }
    }

    g_tongue_mouth_score = best_score;
    if ((best_score < TONGUE_MOUTH_MIN_SCORE) || (best_max_x < best_min_x) || (best_max_y < best_min_y))
    {
        return -1;
    }

    int mouth_w = (best_max_x - best_min_x) + 1;
    int mouth_h = (best_max_y - best_min_y) + 1;
    int x1 = best_min_x - (mouth_w / 3);
    int x2 = best_max_x + (mouth_w / 3);
    int y1 = best_min_y + (mouth_h / 4);
    int y2 = best_max_y + (mouth_h * 2);

    if (x1 < 0)
    {
        x1 = 0;
    }
    if (y1 < 0)
    {
        y1 = 0;
    }
    if (x2 >= src_w)
    {
        x2 = src_w - 1;
    }
    if (y2 >= src_h)
    {
        y2 = src_h - 1;
    }

    *roi_min_x = x1;
    *roi_min_y = y1;
    *roi_max_x = x2;
    *roi_max_y = y2;
    g_tongue_mouth_found = 1U;
    g_tongue_mouth_min_x = (uint32_t) best_min_x;
    g_tongue_mouth_min_y = (uint32_t) best_min_y;
    g_tongue_mouth_max_x = (uint32_t) best_max_x;
    g_tongue_mouth_max_y = (uint32_t) best_max_y;
    g_tongue_roi_min_x = (uint32_t) x1;
    g_tongue_roi_min_y = (uint32_t) y1;
    g_tongue_roi_max_x = (uint32_t) x2;
    g_tongue_roi_max_y = (uint32_t) y2;

    return 0;
}

static void tongue_set_fallback_roi(int src_w, int src_h, int *roi_min_x, int *roi_min_y, int *roi_max_x, int *roi_max_y)
{
    int x1 = (src_w * TONGUE_FALLBACK_ROI_MIN_X_PM) / 1000;
    int y1 = (src_h * TONGUE_FALLBACK_ROI_MIN_Y_PM) / 1000;
    int x2 = (src_w * TONGUE_FALLBACK_ROI_MAX_X_PM) / 1000;
    int y2 = (src_h * TONGUE_FALLBACK_ROI_MAX_Y_PM) / 1000;

    if (x1 < 0)
    {
        x1 = 0;
    }
    if (y1 < 0)
    {
        y1 = 0;
    }
    if (x2 >= src_w)
    {
        x2 = src_w - 1;
    }
    if (y2 >= src_h)
    {
        y2 = src_h - 1;
    }

    *roi_min_x = x1;
    *roi_min_y = y1;
    *roi_max_x = x2;
    *roi_max_y = y2;
    g_tongue_roi_min_x = (uint32_t) x1;
    g_tongue_roi_min_y = (uint32_t) y1;
    g_tongue_roi_max_x = (uint32_t) x2;
    g_tongue_roi_max_y = (uint32_t) y2;
}

static int32_t tongue_candidate_score(tongue_candidate_t *candidate, int src_w, int src_h)
{
    int full_area = src_w * src_h;
    int raw_min_x = candidate->raw_min_x;
    int raw_min_y = candidate->raw_min_y;
    int raw_max_x = candidate->raw_max_x;
    int raw_max_y = candidate->raw_max_y;
    int bbox_w = (raw_max_x - raw_min_x) + 1;
    int bbox_h = (raw_max_y - raw_min_y) + 1;
    int bbox_area = bbox_w * bbox_h;
    int32_t score = 0;

    if ((candidate->pixels <= 0) || (candidate->strong_pixels <= 0) ||
        (bbox_w <= 0) || (bbox_h <= 0) || (bbox_area <= 0))
    {
        candidate->area_permille = 0U;
        candidate->bbox_permille = 0U;
        candidate->strong_ratio = 0U;
        candidate->core_ratio = 0U;
        return -100000;
    }

    candidate->area_permille = (uint32_t) (((int64_t) candidate->strong_pixels * 1000LL) / full_area);
    candidate->bbox_permille = (uint32_t) (((int64_t) bbox_area * 1000LL) / full_area);
    candidate->strong_ratio = (uint32_t) (((int64_t) candidate->strong_pixels * 1000LL) / candidate->pixels);
    candidate->core_ratio = (uint32_t) (((int64_t) candidate->core_pixels * 1000LL) / candidate->pixels);

    int fill_permille = (int) (((int64_t) candidate->strong_pixels * 1000LL) / bbox_area);
    int avg_r = (int) (candidate->sum_r / candidate->strong_pixels);
    int avg_g = (int) (candidate->sum_g / candidate->strong_pixels);
    int avg_b = (int) (candidate->sum_b / candidate->strong_pixels);
    int center_x = (int) (candidate->sum_x / candidate->strong_pixels);
    int center_y = (int) (candidate->sum_y / candidate->strong_pixels);

    score += (int32_t) candidate->strong_ratio * 2;
    score += (int32_t) candidate->core_ratio;
    score += fill_permille;
    score += (int32_t) ((avg_r - avg_g) * 8);
    score += (int32_t) ((avg_r - avg_b) * 5);

    if (avg_g > (avg_b + 34))
    {
        score -= 1000;
    }
    else if (avg_g > (avg_b + 24))
    {
        score -= 420;
    }

    if (((avg_r - avg_b) > 92) && (avg_g > (avg_b + 14)))
    {
        score -= 650;
    }

    if (candidate->area_permille >= TONGUE_MIN_COMPONENT_PERMILLE)
    {
        score += 160;
    }
    else
    {
        score -= (int32_t) ((TONGUE_MIN_COMPONENT_PERMILLE - candidate->area_permille) * 70U);
    }

    if (candidate->area_permille > TONGUE_MAX_COMPONENT_PERMILLE)
    {
        score -= (int32_t) ((candidate->area_permille - TONGUE_MAX_COMPONENT_PERMILLE) * 12U);
    }
    if (candidate->bbox_permille > TONGUE_MAX_BBOX_PERMILLE)
    {
        score -= (int32_t) ((candidate->bbox_permille - TONGUE_MAX_BBOX_PERMILLE) * 18U);
    }

    if ((bbox_w * 100) < (bbox_h * 35))
    {
        score -= 450;
    }
    if ((bbox_w * 100) > (bbox_h * 260))
    {
        score -= 450;
    }
    if ((bbox_h * 100) < (bbox_w * 50))
    {
        score -= 180;
    }

    if ((raw_min_x <= 1) || (raw_max_x >= (src_w - 2)))
    {
        score -= 220;
    }
    if (raw_min_y <= 1)
    {
        score -= 180;
    }
    if (raw_max_y >= (src_h - 2))
    {
        score -= 80;
    }

    int center_distance_x = center_x - (src_w / 2);
    if (center_distance_x < 0)
    {
        center_distance_x = -center_distance_x;
    }
    score += 120 - ((center_distance_x * 240) / src_w);

    if (center_y < ((src_h * 30) / 100))
    {
        score -= 280;
    }
    else if (center_y < ((src_h * 40) / 100))
    {
        score -= 80;
    }
    else if (center_y > ((src_h * 72) / 100))
    {
        score -= 160;
    }
    else
    {
        score += 120;
    }

    if (candidate->strong_ratio < TONGUE_MIN_STRONG_RATIO)
    {
        score -= (int32_t) ((TONGUE_MIN_STRONG_RATIO - candidate->strong_ratio) * 3U);
    }
    if (candidate->core_ratio < TONGUE_MIN_CORE_RATIO)
    {
        score -= (int32_t) ((TONGUE_MIN_CORE_RATIO - candidate->core_ratio) * 4U);
    }

    candidate->score = score;
    return score;
}

static void erode_3x3_rect(uint8_t const *src,
                           uint8_t *dst,
                           int width,
                           int height,
                           int min_x,
                           int min_y,
                           int max_x,
                           int max_y)
{
    for (int y = min_y; y <= max_y; y++)
    {
        for (int x = min_x; x <= max_x; x++)
        {
            uint8_t keep = 1U;

            if ((0 == x) || (0 == y) || ((width - 1) == x) || ((height - 1) == y))
            {
                keep = 0U;
            }
            else
            {
                for (int ky = -1; ky <= 1; ky++)
                {
                    for (int kx = -1; kx <= 1; kx++)
                    {
                        if (0U == src[((y + ky) * width) + (x + kx)])
                        {
                            keep = 0U;
                        }
                    }
                }
            }

            dst[(y * width) + x] = keep;
        }
    }
}

static void dilate_3x3_rect(uint8_t const *src,
                            uint8_t *dst,
                            int width,
                            int height,
                            int min_x,
                            int min_y,
                            int max_x,
                            int max_y)
{
    for (int y = min_y; y <= max_y; y++)
    {
        for (int x = min_x; x <= max_x; x++)
        {
            uint8_t keep = 0U;

            for (int ky = -1; ky <= 1; ky++)
            {
                int yy = y + ky;
                if ((yy < 0) || (yy >= height))
                {
                    continue;
                }

                for (int kx = -1; kx <= 1; kx++)
                {
                    int xx = x + kx;
                    if ((xx < 0) || (xx >= width))
                    {
                        continue;
                    }

                    if (0U != src[(yy * width) + xx])
                    {
                        keep = 1U;
                    }
                }
            }

            dst[(y * width) + x] = keep;
        }
    }
}

static int tongue_extract_with_reader(void const *src,
                                      int src_w,
                                      int src_h,
                                      uint8_t *tongue_out,
                                      tongue_read_rgb_t read_rgb)
{
    if ((NULL == src) || (NULL == tongue_out) || (NULL == read_rgb) ||
        (src_w <= 0) || (src_h <= 0) ||
        (src_w > TONGUE_MAX_SRC_W) || (src_h > TONGUE_MAX_SRC_H) ||
        (0 != (src_w & 1)))
    {
        g_tongue_extract_ret = TONGUE_EXTRACT_ERR_ARGS;
        return TONGUE_EXTRACT_ERR_ARGS;
    }

    g_tongue_last_src_w = (uint32_t) src_w;
    g_tongue_last_src_h = (uint32_t) src_h;
    tongue_debug_probe_frame(src, src_w, src_h, read_rgb);

    int roi_min_x = 0;
    int roi_min_y = 0;
    int roi_max_x = src_w - 1;
    int roi_max_y = src_h - 1;
    bool tried_mouth_roi = false;

    /*
     * The wangzhen UI already guides the user into a fixed capture area. Use that
     * ROI first so the normal path avoids a full-frame mouth search while GLCDC is
     * still scanning SDRAM. If it fails, fall back to the heavier dynamic search.
     */
    tongue_set_fallback_roi(src_w, src_h, &roi_min_x, &roi_min_y, &roi_max_x, &roi_max_y);

retry_extract_roi:
    g_tongue_mask_pixels = 0U;
    g_tongue_largest_pixels = 0U;
    g_tongue_bbox_min_x = 0U;
    g_tongue_bbox_min_y = 0U;
    g_tongue_bbox_max_x = 0U;
    g_tongue_bbox_max_y = 0U;
    g_tongue_candidate_count = 0U;
    g_tongue_best_score = 0;
    g_tongue_best_area_permille = 0U;
    g_tongue_best_bbox_permille = 0U;
    g_tongue_best_strong_ratio = 0U;
    g_tongue_best_core_ratio = 0U;

    int full_area = src_w * src_h;
    memset(g_tongue_mask, 0, (size_t) full_area);
    memset(g_tongue_work_mask, 0, (size_t) full_area);
    memset(g_tongue_raw_mask, 0, (size_t) full_area);

    int mask_pixels = 0;
    for (int y = roi_min_y; y <= roi_max_y; y++)
    {
        for (int x = roi_min_x; x <= roi_max_x; x++)
        {
            int pixel = (y * src_w) + x;
            uint8_t rgb[TONGUE_MODEL_CHANNELS];
            read_rgb(src, src_w, x, y, rgb);

            uint8_t const is_candidate = tongue_color_candidate(rgb[0], rgb[1], rgb[2]);
            g_tongue_mask[pixel] = is_candidate;
            if (0U != is_candidate)
            {
                g_tongue_raw_mask[pixel] =
                    (0U != tongue_core_candidate(rgb[0], rgb[1], rgb[2])) ? 2U : 1U;
            }
            mask_pixels += (int) g_tongue_mask[pixel];
        }
    }
    g_tongue_mask_pixels = (uint32_t) mask_pixels;

    int proc_min_x = (roi_min_x > 1) ? (roi_min_x - 1) : 0;
    int proc_min_y = (roi_min_y > 1) ? (roi_min_y - 1) : 0;
    int proc_max_x = (roi_max_x < (src_w - 2)) ? (roi_max_x + 1) : (src_w - 1);
    int proc_max_y = (roi_max_y < (src_h - 2)) ? (roi_max_y + 1) : (src_h - 1);

    /* Overhead lighting creates specular micro-highlights on the tongue surface,
     * producing a salt-and-pepper mask.  Erosion destroys these scattered but
     * genuine tongue pixels before dilation can bridge them.
     * Strategy: skip erosion, use dilation-only to merge scattered fragments
     * into a solid region.  The tightened colour candidate already suppresses
     * most non-tongue noise. */
    dilate_3x3_rect(g_tongue_mask, g_tongue_work_mask, src_w, src_h, proc_min_x, proc_min_y, proc_max_x, proc_max_y);
    dilate_3x3_rect(g_tongue_work_mask, g_tongue_mask, src_w, src_h, proc_min_x, proc_min_y, proc_max_x, proc_max_y);
    dilate_3x3_rect(g_tongue_mask, g_tongue_work_mask, src_w, src_h, proc_min_x, proc_min_y, proc_max_x, proc_max_y);
    dilate_3x3_rect(g_tongue_work_mask, g_tongue_mask, src_w, src_h, proc_min_x, proc_min_y, proc_max_x, proc_max_y);

    tongue_candidate_t best_candidate;
    memset(&best_candidate, 0, sizeof(best_candidate));
    best_candidate.min_x = 0;
    best_candidate.min_y = 0;
    best_candidate.max_x = -1;
    best_candidate.max_y = -1;
    best_candidate.score = -100000;
    int largest_pixels = 0;

    memset(g_tongue_work_mask, 0, (size_t) full_area);
    for (int y = proc_min_y; y <= proc_max_y; y++)
    {
        for (int x = proc_min_x; x <= proc_max_x; x++)
        {
            int seed = (y * src_w) + x;

            if ((0U == g_tongue_mask[seed]) || (0U != g_tongue_work_mask[seed]))
            {
                continue;
            }

            tongue_candidate_t candidate;
            memset(&candidate, 0, sizeof(candidate));
            candidate.min_x = x;
            candidate.min_y = y;
            candidate.max_x = x;
            candidate.max_y = y;
            candidate.raw_min_x = src_w;
            candidate.raw_min_y = src_h;
            candidate.raw_max_x = -1;
            candidate.raw_max_y = -1;
            int stack_count = 0;

            g_tongue_work_mask[seed] = 1U;
            g_tongue_stack[stack_count] = (uint32_t) seed;
            stack_count++;

            while (stack_count > 0)
            {
                stack_count--;
                uint32_t idx = g_tongue_stack[stack_count];
                int cy = (int) (idx / (uint32_t) src_w);
                int cx = (int) (idx - ((uint32_t) cy * (uint32_t) src_w));
                uint8_t rgb[TONGUE_MODEL_CHANNELS];
                read_rgb(src, src_w, cx, cy, rgb);

                candidate.pixels++;
                uint8_t const raw_level = g_tongue_raw_mask[idx];
                if (0U != raw_level)
                {
                    candidate.strong_pixels++;
                    if (raw_level > 1U)
                    {
                        candidate.core_pixels++;
                    }
                    candidate.sum_x += cx;
                    candidate.sum_y += cy;
                    candidate.sum_r += rgb[0];
                    candidate.sum_g += rgb[1];
                    candidate.sum_b += rgb[2];

                    if (cx < candidate.raw_min_x)
                    {
                        candidate.raw_min_x = cx;
                    }
                    if (cx > candidate.raw_max_x)
                    {
                        candidate.raw_max_x = cx;
                    }
                    if (cy < candidate.raw_min_y)
                    {
                        candidate.raw_min_y = cy;
                    }
                    if (cy > candidate.raw_max_y)
                    {
                        candidate.raw_max_y = cy;
                    }
                }

                if (cx < candidate.min_x)
                {
                    candidate.min_x = cx;
                }
                if (cx > candidate.max_x)
                {
                    candidate.max_x = cx;
                }
                if (cy < candidate.min_y)
                {
                    candidate.min_y = cy;
                }
                if (cy > candidate.max_y)
                {
                    candidate.max_y = cy;
                }

                for (int ky = -1; ky <= 1; ky++)
                {
                    int ny = cy + ky;
                    if ((ny < 0) || (ny >= src_h))
                    {
                        continue;
                    }

                    for (int kx = -1; kx <= 1; kx++)
                    {
                        int nx = cx + kx;
                        if ((nx < 0) || (nx >= src_w))
                        {
                            continue;
                        }

                        int next = (ny * src_w) + nx;
                        if ((0U != g_tongue_mask[next]) && (0U == g_tongue_work_mask[next]))
                        {
                            if (stack_count >= TONGUE_MAX_SRC_PIXELS)
                            {
                                g_tongue_extract_ret = TONGUE_EXTRACT_ERR_STACK;
                                return TONGUE_EXTRACT_ERR_STACK;
                            }
                            g_tongue_work_mask[next] = 1U;
                            g_tongue_stack[stack_count] = (uint32_t) next;
                            stack_count++;
                        }
                    }
                }
            }

            if (candidate.pixels > largest_pixels)
            {
                largest_pixels = candidate.pixels;
            }

            g_tongue_candidate_count++;
            (void) tongue_candidate_score(&candidate, src_w, src_h);
            if (candidate.score > best_candidate.score)
            {
                best_candidate = candidate;
            }
        }
    }

    g_tongue_largest_pixels = (uint32_t) largest_pixels;
    g_tongue_best_score = best_candidate.score;
    g_tongue_best_area_permille = best_candidate.area_permille;
    g_tongue_best_bbox_permille = best_candidate.bbox_permille;
    g_tongue_best_strong_ratio = best_candidate.strong_ratio;
    g_tongue_best_core_ratio = best_candidate.core_ratio;
    g_tongue_bbox_min_x = (uint32_t) ((best_candidate.raw_max_x < best_candidate.raw_min_x) ? 0 : best_candidate.raw_min_x);
    g_tongue_bbox_min_y = (uint32_t) ((best_candidate.raw_max_y < best_candidate.raw_min_y) ? 0 : best_candidate.raw_min_y);
    g_tongue_bbox_max_x = (uint32_t) ((best_candidate.raw_max_x < 0) ? 0 : best_candidate.raw_max_x);
    g_tongue_bbox_max_y = (uint32_t) ((best_candidate.raw_max_y < 0) ? 0 : best_candidate.raw_max_y);

    if ((0U == g_tongue_candidate_count) || (best_candidate.pixels <= 0))
    {
        if (!tried_mouth_roi)
        {
            tried_mouth_roi = true;
            if (0 == find_mouth_roi(src, src_w, src_h, read_rgb, &roi_min_x, &roi_min_y, &roi_max_x, &roi_max_y))
            {
                goto retry_extract_roi;
            }
        }

        g_tongue_bad_candidate_reason = 1U;
        g_tongue_extract_ret = TONGUE_EXTRACT_ERR_NO_TONGUE;
        return TONGUE_EXTRACT_ERR_NO_TONGUE;
    }

    if ((best_candidate.score < TONGUE_MIN_CANDIDATE_SCORE) ||
        (best_candidate.strong_ratio < TONGUE_MIN_STRONG_RATIO) ||
        (best_candidate.core_ratio < TONGUE_MIN_CORE_RATIO) ||
        (best_candidate.area_permille < TONGUE_MIN_COMPONENT_PERMILLE) ||
        (best_candidate.area_permille > TONGUE_MAX_COMPONENT_PERMILLE) ||
        (best_candidate.bbox_permille > TONGUE_MAX_BBOX_PERMILLE))
    {
        if (!tried_mouth_roi)
        {
            tried_mouth_roi = true;
            if (0 == find_mouth_roi(src, src_w, src_h, read_rgb, &roi_min_x, &roi_min_y, &roi_max_x, &roi_max_y))
            {
                goto retry_extract_roi;
            }
        }

        if (best_candidate.score < TONGUE_MIN_CANDIDATE_SCORE)
        {
            g_tongue_bad_candidate_reason = 2U;
        }
        else if ((best_candidate.strong_ratio < TONGUE_MIN_STRONG_RATIO) ||
                 (best_candidate.core_ratio < TONGUE_MIN_CORE_RATIO))
        {
            g_tongue_bad_candidate_reason = 3U;
        }
        else if (best_candidate.area_permille < TONGUE_MIN_COMPONENT_PERMILLE)
        {
            g_tongue_bad_candidate_reason = 4U;
        }
        else if (best_candidate.area_permille > TONGUE_MAX_COMPONENT_PERMILLE)
        {
            g_tongue_bad_candidate_reason = 5U;
        }
        else
        {
            g_tongue_bad_candidate_reason = 6U;
        }
        g_tongue_extract_ret = TONGUE_EXTRACT_ERR_BAD_CANDIDATE;
        return TONGUE_EXTRACT_ERR_BAD_CANDIDATE;
    }

    int min_x = best_candidate.raw_min_x;
    int min_y = best_candidate.raw_min_y;
    int max_x = best_candidate.raw_max_x;
    int max_y = best_candidate.raw_max_y;
    int bbox_w = (max_x - min_x) + 1;
    int bbox_h = (max_y - min_y) + 1;
    int pad_x = bbox_w / 15;
    int pad_y = bbox_h / 15;

    min_x -= pad_x;
    min_y -= pad_y;
    max_x += pad_x;
    max_y += pad_y;

    if (min_x < 0)
    {
        min_x = 0;
    }
    if (min_y < 0)
    {
        min_y = 0;
    }
    if (max_x >= src_w)
    {
        max_x = src_w - 1;
    }
    if (max_y >= src_h)
    {
        max_y = src_h - 1;
    }

    bbox_w = (max_x - min_x) + 1;
    bbox_h = (max_y - min_y) + 1;

    for (int y = 0; y < TONGUE_MODEL_H; y++)
    {
        int y_fp = (bbox_h > 1) ? ((y * (bbox_h - 1) * 256) / (TONGUE_MODEL_H - 1)) : 0;

        for (int x = 0; x < TONGUE_MODEL_W; x++)
        {
            int x_fp = (bbox_w > 1) ? ((x * (bbox_w - 1) * 256) / (TONGUE_MODEL_W - 1)) : 0;
            uint8_t *dst_pixel = &tongue_out[((y * TONGUE_MODEL_W) + x) * TONGUE_MODEL_CHANNELS];

            read_bilinear_pixel(src, src_w, min_x, min_y, max_x, max_y, x_fp, y_fp, read_rgb, dst_pixel);
        }
    }

    g_tongue_extract_ret = 0;
    return 0;
}

int tongue_extract_rgb(const uint8_t *rgb_src, int src_w, int src_h, uint8_t *tongue_out)
{
    return tongue_extract_with_reader(rgb_src, src_w, src_h, tongue_out, read_rgb888_pixel);
}

int tongue_extract_yuv422(const uint8_t *yuv_src, int src_w, int src_h, uint8_t *tongue_out)
{
    return tongue_extract_with_reader(yuv_src, src_w, src_h, tongue_out, read_yuv422_pixel);
}

void tongue_parse_outputs(uint8_t results[TONGUE_HEAD_COUNT])
{
    uint8_t *output = GetModelOutputPtr_StatefulPartitionedCall_1_0_70179();
    uint8_t *outputs[TONGUE_HEAD_COUNT] =
    {
        output + TONGUE_OUTPUT_TAI_OFFSET,
        output + TONGUE_OUTPUT_ZHI_OFFSET,
        output + TONGUE_OUTPUT_COATING_OFFSET,
        output + TONGUE_OUTPUT_FISSURE_OFFSET,
        output + TONGUE_OUTPUT_TOOTHMARK_OFFSET,
    };
    size_t const output_sizes[TONGUE_HEAD_COUNT] =
    {
        TONGUE_TAI_CLASSES,
        TONGUE_ZHI_CLASSES,
        TONGUE_COATING_CLASSES,
        TONGUE_FISSURE_CLASSES,
        TONGUE_TOOTHMARK_CLASSES,
    };

    for (int h = 0; h < TONGUE_HEAD_COUNT; h++)
    {
        invalidate_dcache_range(outputs[h], output_sizes[h]);
        for (size_t c = 0U; c < TONGUE_OUTPUT_MAX_CLASSES; c++)
        {
            g_tongue_raw_outputs[h][c] = (c < output_sizes[h]) ? outputs[h][c] : 0U;
        }
        results[h] = argmax_u8(outputs[h], output_sizes[h]);
    }
}

int tongue_inference_once(const uint8_t *camera_frame, int width, int height, uint8_t results[TONGUE_HEAD_COUNT])
{
    tongue_debug_reset();
    g_tongue_dwt_cycles = 0U;
    if ((NULL == results) || (NULL == camera_frame))
    {
        g_tongue_extract_ret = TONGUE_EXTRACT_ERR_ARGS;
        return TONGUE_EXTRACT_ERR_ARGS;
    }

    int extract_ret = tongue_extract_rgb(camera_frame, width, height, g_tongue_model_input);
    if (0 != extract_ret)
    {
        return extract_ret;
    }

    memcpy(GetModelInputPtr_serving_default_image_0(), g_tongue_model_input, model_serving_default_image_0_SIZE);

    TimeCounter_CountReset();
    uint32_t start = TimeCounter_CurrentCountGet();
    int run_ret = RunModel(false);
    uint32_t end = TimeCounter_CurrentCountGet();
    g_tongue_dwt_cycles = end - start;
    g_tongue_run_ret = run_ret;
    if (0 != run_ret)
    {
        return TONGUE_RUN_ERR_NPU;
    }
    tongue_parse_outputs(results);

    return 0;
}

int tongue_run_prepared_input(uint8_t results[TONGUE_HEAD_COUNT])
{
    g_tongue_dwt_cycles = 0U;
    if (NULL == results)
    {
        g_tongue_run_ret = TONGUE_EXTRACT_ERR_ARGS;
        return TONGUE_EXTRACT_ERR_ARGS;
    }

    memcpy(GetModelInputPtr_serving_default_image_0(), g_tongue_model_input, model_serving_default_image_0_SIZE);

    TimeCounter_CountReset();
    uint32_t start = TimeCounter_CurrentCountGet();
    int run_ret = RunModel(false);
    uint32_t end = TimeCounter_CurrentCountGet();
    g_tongue_dwt_cycles = end - start;
    g_tongue_run_ret = run_ret;
    if (0 != run_ret)
    {
        return TONGUE_RUN_ERR_NPU;
    }
    tongue_parse_outputs(results);

    return 0;
}

int tongue_inference_yuv422(const uint8_t *camera_frame, int width, int height, uint8_t results[TONGUE_HEAD_COUNT])
{
    tongue_debug_reset();
    g_tongue_dwt_cycles = 0U;
    if ((NULL == results) || (NULL == camera_frame))
    {
        g_tongue_extract_ret = TONGUE_EXTRACT_ERR_ARGS;
        return TONGUE_EXTRACT_ERR_ARGS;
    }

    int extract_ret = tongue_extract_yuv422(camera_frame, width, height, g_tongue_model_input);
    if (0 != extract_ret)
    {
        return extract_ret;
    }

    memcpy(GetModelInputPtr_serving_default_image_0(), g_tongue_model_input, model_serving_default_image_0_SIZE);

    TimeCounter_CountReset();
    uint32_t start = TimeCounter_CurrentCountGet();
    int run_ret = RunModel(false);
    uint32_t end = TimeCounter_CurrentCountGet();
    g_tongue_dwt_cycles = end - start;
    g_tongue_run_ret = run_ret;
    if (0 != run_ret)
    {
        return TONGUE_RUN_ERR_NPU;
    }
    tongue_parse_outputs(results);

    return 0;
}
