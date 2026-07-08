#include "display_app.h"

#include <string.h>

#include "FreeRTOS.h"
#include "queue.h"
#include "semphr.h"
#include "task.h"

#include "app_config.h"
#include "board_sdram.h"
#include "dsi_layer.h"
#include "framebuffer_utils.h"
#include "power_diag.h"

#define DISPLAY_BL_PIN                 (BSP_IO_PORT_00_PIN_12)
#define DISPLAY_TP_RST_PIN             (BSP_IO_PORT_00_PIN_13)
#define DISPLAY_LCD_RST_PIN            (BSP_IO_PORT_04_PIN_11)
#define DISPLAY_OVERLAY_BOX_COUNT      (4U)
#define DISPLAY_PREVIEW_LAYER_X        (20U)
#define DISPLAY_PREVIEW_LAYER_Y        (15U)

typedef struct st_display_overlay_box
{
    bool enabled;
    uint32_t x;
    uint32_t y;
    uint32_t width;
    uint32_t height;
    uint16_t color;
    uint32_t border_width;
} display_overlay_box_t;

static QueueHandle_t g_display_free_queue;
static QueueHandle_t g_display_ready_queue;
static SemaphoreHandle_t g_display_vsync_sem;
static StaticSemaphore_t g_display_vsync_sem_memory;
static bool g_display_ready;
static bool g_display_overlay_preview_enabled;
static uint16_t const * gp_display_overlay_preview;
static uint32_t g_display_overlay_preview_x;
static uint32_t g_display_overlay_preview_y;
static uint32_t g_display_overlay_preview_width;
static uint32_t g_display_overlay_preview_height;
static uint32_t g_display_overlay_preview_stride_pixels;
static uint32_t g_display_overlay_preview_scale;
static display_overlay_box_t g_display_overlay_boxes[DISPLAY_OVERLAY_BOX_COUNT];
static uint16_t * gp_current_buffer;
static bool g_display_preview_layer_enabled;
static bool g_display_preview_layer_accept_frames;
static uint32_t g_display_preview_layer_next_index;
static bool g_display_lvgl_flush_area_valid;
static int32_t g_display_lvgl_flush_area_x1;
static int32_t g_display_lvgl_flush_area_y1;
static int32_t g_display_lvgl_flush_area_x2;
static int32_t g_display_lvgl_flush_area_y2;
volatile int32_t g_display_diag_sdram_init = -1;
volatile int32_t g_display_diag_lcd_bl_high = -1;
volatile int32_t g_display_diag_lcd_rst_low = -1;
volatile int32_t g_display_diag_lcd_rst_high = -1;
volatile int32_t g_display_diag_tp_rst_low = -1;
volatile int32_t g_display_diag_tp_rst_high = -1;
volatile int32_t g_display_diag_queue_init = -1;
volatile int32_t g_display_diag_glcdc_open = -1;
volatile int32_t g_display_diag_dsi_config = -1;
volatile int32_t g_display_diag_glcdc_start = -1;
volatile int32_t g_display_diag_brightness = -1;
volatile int32_t g_display_diag_color_bars = -1;
volatile int32_t g_display_diag_buffer_change = -1;
volatile int32_t g_display_diag_link_after_start = -1;
volatile int32_t g_display_diag_link_after_start_delay = -1;
volatile int32_t g_display_diag_link_after_color_bars = -1;
volatile int32_t g_display_diag_panel_i2c_open = -1;
volatile int32_t g_display_diag_panel_i2c_addr45 = -1;
volatile int32_t g_display_diag_panel_power_on = -1;
volatile int32_t g_display_diag_panel_pwm = -1;
volatile int32_t g_display_diag_panel_i2c_last_event = -1;
volatile int32_t g_display_diag_panel_id_read = -1;
volatile int32_t g_display_diag_panel_id_value = -1;
volatile int32_t g_display_diag_panel_porta = -1;
volatile int32_t g_display_diag_panel_portb = -1;
volatile int32_t g_display_diag_panel_portc_reset = -1;
volatile int32_t g_display_diag_panel_portc_run = -1;
volatile int32_t g_display_diag_panel_pwm_96 = -1;
volatile int32_t g_display_diag_panel_pwm_ab = -1;
volatile int32_t g_display_diag_panel_raw_ff = -1;
volatile int32_t g_display_diag_panel_31_pwm_96 = -1;
volatile int32_t g_display_diag_panel_31_raw_ff = -1;
volatile int32_t g_display_diag_panel_45_write00 = -1;
volatile int32_t g_display_diag_panel_45_95_11 = -1;
volatile int32_t g_display_diag_panel_45_95_17 = -1;
volatile int32_t g_display_diag_panel_45_96_00 = -1;
volatile int32_t g_display_diag_panel_45_96_ff = -1;
volatile int32_t g_display_diag_ek79007_init = -1;
volatile int32_t g_display_diag_i2c_probe_38 = -1;
volatile int32_t g_display_diag_i2c_probe_45 = -1;
volatile int32_t g_display_diag_i2c_sda_cfg = -1;
volatile int32_t g_display_diag_i2c_scl_cfg = -1;
volatile int32_t g_display_diag_i2c_sda_level = -1;
volatile int32_t g_display_diag_i2c_scl_level = -1;
volatile int32_t g_display_diag_i2c_recover = -1;
volatile int32_t g_display_diag_i2c_sda_recover_level = -1;
volatile int32_t g_display_diag_i2c_scl_recover_level = -1;
volatile int32_t g_display_diag_i2c_recover_clocks = -1;
volatile int32_t g_display_diag_i2c_scan_count = -1;
volatile int32_t g_display_diag_i2c_scan_addr0 = -1;
volatile int32_t g_display_diag_i2c_scan_addr1 = -1;
volatile int32_t g_display_diag_i2c_scan_addr2 = -1;
volatile int32_t g_display_diag_i2c_scan_addr3 = -1;
volatile int32_t g_display_diag_i2c_scan_addr4 = -1;
volatile int32_t g_display_diag_i2c_scan_addr5 = -1;
volatile int32_t g_display_diag_i2c_scan_addr6 = -1;
volatile int32_t g_display_diag_i2c_scan_addr7 = -1;
volatile uint32_t g_display_diag_overlay_enabled = 0U;
volatile uint32_t g_display_diag_overlay_copy_count = 0U;
volatile uint32_t g_display_diag_overlay_refresh_now_count = 0U;
volatile uint32_t g_display_diag_overlay_attempt_count = 0U;
volatile uint32_t g_display_diag_overlay_skip_reason = 0U;
volatile uintptr_t g_display_diag_overlay_src_addr = 0U;
volatile uintptr_t g_display_diag_overlay_last_fb_addr = 0U;
volatile uint32_t g_display_diag_overlay_box_count = 0U;
volatile uint32_t g_display_diag_overlay_last_x = 0U;
volatile uint32_t g_display_diag_overlay_last_y = 0U;
volatile uint32_t g_display_diag_overlay_last_w = 0U;
volatile uint32_t g_display_diag_overlay_last_h = 0U;
volatile uint32_t g_display_diag_overlay_src_pixel_first = 0U;
volatile uint32_t g_display_diag_overlay_src_pixel_center = 0U;
volatile uint32_t g_display_diag_overlay_src_pixel_last = 0U;
volatile uint32_t g_display_diag_overlay_dst_pixel_first = 0U;
volatile uint32_t g_display_diag_overlay_dst_pixel_center = 0U;
volatile uint32_t g_display_diag_overlay_dst_pixel_last = 0U;
volatile uint32_t g_display_diag_overlay_refresh_ms = 0U;
volatile uint32_t g_display_diag_overlay_refresh_max_ms = 0U;
volatile uint32_t g_display_diag_overlay_apply_ms = 0U;
volatile uint32_t g_display_diag_overlay_apply_max_ms = 0U;
volatile uint32_t g_display_diag_overlay_sync_ms = 0U;
volatile uint32_t g_display_diag_overlay_sync_max_ms = 0U;
volatile int32_t g_display_diag_overlay_refresh_ret = 0;
volatile uint32_t g_display_diag_lvgl_flush_ms = 0U;
volatile uint32_t g_display_diag_lvgl_flush_max_ms = 0U;
volatile uint32_t g_display_diag_lvgl_flush_count = 0U;
volatile uint32_t g_display_diag_buffer_change_ms = 0U;
volatile uint32_t g_display_diag_buffer_change_max_ms = 0U;
volatile int32_t g_display_diag_layer2_enable_ret = -1;
volatile int32_t g_display_diag_layer2_disable_ret = -1;
volatile int32_t g_display_diag_layer2_buffer_ret = -1;
volatile uint32_t g_display_diag_layer2_generation = 0U;
volatile uintptr_t g_display_diag_layer2_buffer_addr = 0U;

static fsp_err_t display_queue_init(void);
static void display_enable_board_lcd_controls(void);
static void display_fill_solid_color(uint16_t * p_fb, uint16_t color);
static void display_fill_color_bars(uint16_t * p_fb);
static void display_fill_preview_underlay(uint16_t * p_fb);
static void display_prepare_preview_underlay(void);
static bool display_flush_area_intersects_preview(void);
static void display_lvgl_cache_sync(uint16_t * p_fb);
static void display_cache_sync_area(uint16_t * p_fb, int32_t x1, int32_t y1, int32_t x2, int32_t y2);
static void display_lvgl_merge_current_outside_flush(uint16_t * p_target, uint16_t const * p_current);
static bool display_apply_preview_overlay(uint16_t * p_fb);
static void display_draw_overlay_boxes(uint16_t * p_fb);
static void display_draw_box_border(uint16_t * p_fb, display_overlay_box_t const * p_box);
static void display_draw_hline(uint16_t * p_fb, uint32_t x1, uint32_t x2, uint32_t y, uint16_t color);
static void display_draw_vline(uint16_t * p_fb, uint32_t x, uint32_t y1, uint32_t y2, uint16_t color);
static fsp_err_t display_buffer_change(uint16_t * p_rgb565);
static fsp_err_t display_preview_layer_change(uint16_t * p_rgb565, bool full_cfg);

fsp_err_t display_init(void)
{
    display_enable_board_lcd_controls();

    fsp_err_t err = board_sdram_init();
    g_display_diag_sdram_init = (int32_t) err;
    if (FSP_SUCCESS != err)
    {
        return err;
    }

#if GLCDC_CFG_LAYER_2_ENABLE
    memset(&fb_foreground[0][0], 0, sizeof(fb_foreground));
    framebuffer_cache_sync(&fb_foreground[0][0], sizeof(fb_foreground));
#endif

    err = display_queue_init();
    g_display_diag_queue_init = (int32_t) err;
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    /* With GLCDC_CFG_USING_DSI, R_GLCDC_Open opens g_mipi_dsi0 through the GLCDC phy_layer. */
    gp_current_buffer = (uint16_t *) &fb_background[0][0];
    err = R_GLCDC_Open(&g_display0_ctrl, &g_display0_cfg);
    g_display_diag_glcdc_open = (int32_t) err;
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    err = dsi_layer_configure_peripheral();
    g_display_diag_dsi_config = (int32_t) err;
    g_display_diag_ek79007_init = (int32_t) err;
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    display_fill_solid_color((uint16_t *) &fb_background[0][0], 0xFFFF);
    display_fill_solid_color((uint16_t *) &fb_background[1][0], 0xFFFF);
    framebuffer_cache_sync(&fb_background[0][0], APP_DISPLAY_RGB565_BYTES);
    framebuffer_cache_sync(&fb_background[1][0], APP_DISPLAY_RGB565_BYTES);

    err = R_GLCDC_Start(&g_display0_ctrl);
    g_display_diag_glcdc_start = (int32_t) err;
    (void) dsi_layer_capture_status();
    g_display_diag_link_after_start = g_dsi_diag_link_status;
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    vTaskDelay(pdMS_TO_TICKS(100));
    (void) dsi_layer_capture_status();
    g_display_diag_link_after_start_delay = g_dsi_diag_link_status;

#if GLCDC_CFG_LAYER_2_ENABLE
    (void) display_preview_layer_change(NULL, false);
    g_display_preview_layer_enabled = false;
    g_display_preview_layer_accept_frames = false;
    g_display_diag_layer2_buffer_addr = 0U;
#endif

    g_display_ready = true;
    return FSP_SUCCESS;
}

bool display_is_ready(void)
{
    return g_display_ready;
}

fsp_err_t display_show_color_bars(void)
{
    if (!board_sdram_is_ready())
    {
        return FSP_ERR_NOT_OPEN;
    }

    uint16_t * p_fb = (uint16_t *) &fb_background[0][0];
    display_fill_color_bars(p_fb);
    framebuffer_cache_sync(p_fb, APP_DISPLAY_RGB565_BYTES);

    if (p_fb == gp_current_buffer)
    {
        (void) dsi_layer_capture_status();
        g_display_diag_link_after_color_bars = g_dsi_diag_link_status;
        g_display_diag_color_bars = (int32_t) FSP_SUCCESS;
        return FSP_SUCCESS;
    }

    fsp_err_t err = display_buffer_change(p_fb);
    (void) dsi_layer_capture_status();
    g_display_diag_link_after_color_bars = g_dsi_diag_link_status;
    g_display_diag_color_bars = (int32_t) err;
    return err;
}

fsp_err_t display_set_brightness(uint8_t value)
{
    fsp_err_t err = R_IOPORT_PinWrite(&g_ioport_ctrl,
                                      DISPLAY_BL_PIN,
                                      (0U == value) ? BSP_IO_LEVEL_LOW : BSP_IO_LEVEL_HIGH);
    g_display_diag_brightness = (int32_t) err;
    g_display_diag_lcd_bl_high = (int32_t) err;
    return err;
}

fsp_err_t display_wait_vsync(TickType_t ticks_to_wait)
{
    if (NULL == g_display_vsync_sem)
    {
        return FSP_ERR_NOT_OPEN;
    }

    while (pdTRUE == xSemaphoreTake(g_display_vsync_sem, 0))
    {
        /* Drain stale line-detect events so the caller waits for a fresh frame. */
    }

    return (pdTRUE == xSemaphoreTake(g_display_vsync_sem, ticks_to_wait)) ? FSP_SUCCESS : FSP_ERR_TIMEOUT;
}

uint16_t * display_acquire_back_buffer(TickType_t ticks_to_wait)
{
    uint16_t * p_buffer = NULL;

    while (NULL == g_display_free_queue)
    {
        vTaskDelay(pdMS_TO_TICKS(10));
    }

    if (pdTRUE == xQueueReceive(g_display_free_queue, &p_buffer, ticks_to_wait))
    {
        return p_buffer;
    }

    return NULL;
}

void display_release_back_buffer(uint16_t * p_rgb565)
{
    if ((NULL != p_rgb565) && (NULL != g_display_free_queue))
    {
        (void) xQueueSend(g_display_free_queue, &p_rgb565, 0);
    }
}

fsp_err_t display_submit_frame(uint16_t * p_rgb565)
{
    if ((NULL == p_rgb565) || (NULL == g_display_ready_queue))
    {
        return FSP_ERR_ASSERTION;
    }

    return (pdTRUE == xQueueSend(g_display_ready_queue, &p_rgb565, portMAX_DELAY)) ? FSP_SUCCESS : FSP_ERR_TIMEOUT;
}

fsp_err_t display_present_next_frame(TickType_t ticks_to_wait)
{
    uint16_t * p_next = NULL;

    if (pdTRUE != xQueueReceive(g_display_ready_queue, &p_next, ticks_to_wait))
    {
        return FSP_ERR_TIMEOUT;
    }

    uint16_t * p_old = gp_current_buffer;
    fsp_err_t err = display_buffer_change(p_next);
    if (FSP_SUCCESS == err)
    {
        gp_current_buffer = p_next;
        if (NULL != p_old)
        {
            (void) xQueueSend(g_display_free_queue, &p_old, 0);
        }
    }
    else
    {
        (void) xQueueSend(g_display_free_queue, &p_next, 0);
    }

    return err;
}

void display_set_lvgl_flush_area(int32_t x1, int32_t y1, int32_t x2, int32_t y2, bool valid)
{
    taskENTER_CRITICAL();
    g_display_lvgl_flush_area_valid = valid;
    g_display_lvgl_flush_area_x1 = x1;
    g_display_lvgl_flush_area_y1 = y1;
    g_display_lvgl_flush_area_x2 = x2;
    g_display_lvgl_flush_area_y2 = y2;
    taskEXIT_CRITICAL();
}

fsp_err_t display_lvgl_flush(uint16_t * p_rgb565)
{
    TickType_t const flush_start_tick = xTaskGetTickCount();
    if ((NULL == p_rgb565) || (NULL == g_display_vsync_sem) || (!g_display_ready))
    {
        g_display_diag_buffer_change = (int32_t) FSP_ERR_NOT_OPEN;
        return FSP_ERR_NOT_OPEN;
    }

    bool const preview_overlay_applied = display_apply_preview_overlay(p_rgb565);
    if (preview_overlay_applied)
    {
        framebuffer_cache_sync(p_rgb565, APP_DISPLAY_RGB565_BYTES);
    }
    else
    {
        display_lvgl_cache_sync(p_rgb565);
    }

    if (p_rgb565 == gp_current_buffer)
    {
        (void) xSemaphoreTake(g_display_vsync_sem, pdMS_TO_TICKS(100));
        g_display_diag_buffer_change = (int32_t) FSP_SUCCESS;
        uint32_t const flush_ms = (uint32_t) ((xTaskGetTickCount() - flush_start_tick) * portTICK_PERIOD_MS);
        g_display_diag_lvgl_flush_ms = flush_ms;
        if (flush_ms > g_display_diag_lvgl_flush_max_ms)
        {
            g_display_diag_lvgl_flush_max_ms = flush_ms;
        }
        g_display_diag_lvgl_flush_count++;
        return FSP_SUCCESS;
    }

    if (!preview_overlay_applied)
    {
        display_lvgl_merge_current_outside_flush(p_rgb565, gp_current_buffer);
        framebuffer_cache_sync(p_rgb565, APP_DISPLAY_RGB565_BYTES);
    }

    fsp_err_t err = display_buffer_change(p_rgb565);
    if (FSP_SUCCESS == err)
    {
        gp_current_buffer = p_rgb565;
    }

    g_display_diag_buffer_change = (int32_t) err;
    uint32_t const flush_ms = (uint32_t) ((xTaskGetTickCount() - flush_start_tick) * portTICK_PERIOD_MS);
    g_display_diag_lvgl_flush_ms = flush_ms;
    if (flush_ms > g_display_diag_lvgl_flush_max_ms)
    {
        g_display_diag_lvgl_flush_max_ms = flush_ms;
    }
    g_display_diag_lvgl_flush_count++;
    return err;
}

void display_overlay_set_preview(uint16_t const * p_rgb565,
                                 uint32_t x,
                                 uint32_t y,
                                 uint32_t width,
                                 uint32_t height,
                                 uint32_t stride_pixels)
{
    display_overlay_set_preview_scaled(p_rgb565, x, y, width, height, stride_pixels, 1U);
}

void display_overlay_set_preview_scaled(uint16_t const * p_rgb565,
                                        uint32_t x,
                                        uint32_t y,
                                        uint32_t width,
                                        uint32_t height,
                                        uint32_t stride_pixels,
                                        uint32_t scale)
{
    if ((NULL == p_rgb565) || (0U == width) || (0U == height) || (0U == stride_pixels) ||
        (x >= APP_DISPLAY_WIDTH) || (y >= APP_DISPLAY_HEIGHT))
    {
        display_overlay_clear_preview();
        return;
    }

    if (0U == scale)
    {
        scale = 1U;
    }

    taskENTER_CRITICAL();
    gp_display_overlay_preview = p_rgb565;
    g_display_overlay_preview_x = x;
    g_display_overlay_preview_y = y;
    g_display_overlay_preview_width = width;
    g_display_overlay_preview_height = height;
    g_display_overlay_preview_stride_pixels = stride_pixels;
    g_display_overlay_preview_scale = scale;
    g_display_overlay_preview_enabled = true;
    taskEXIT_CRITICAL();

    g_display_diag_overlay_enabled = 1U;
    g_display_diag_overlay_src_addr = (uintptr_t) p_rgb565;
}

void display_overlay_clear_preview(void)
{
    taskENTER_CRITICAL();
    g_display_overlay_preview_enabled = false;
    gp_display_overlay_preview = NULL;
    g_display_overlay_preview_scale = 1U;
    taskEXIT_CRITICAL();

    g_display_diag_overlay_enabled = 0U;
    g_display_diag_overlay_src_addr = 0U;
}

void display_overlay_refresh_now(void)
{
    g_display_diag_overlay_refresh_ret = (int32_t) FSP_ERR_UNSUPPORTED;
}

void display_overlay_refresh_all(void)
{
    g_display_diag_overlay_refresh_ret = (int32_t) FSP_ERR_UNSUPPORTED;
}

fsp_err_t display_preview_layer_enable_test_pattern(void)
{
#if GLCDC_CFG_LAYER_2_ENABLE
    g_display_preview_layer_accept_frames = true;
    g_display_preview_layer_enabled = false;
    g_display_diag_layer2_buffer_addr = 0U;
    g_display_diag_layer2_enable_ret = (int32_t) FSP_SUCCESS;
    return FSP_SUCCESS;
#else
    g_display_diag_layer2_enable_ret = (int32_t) FSP_ERR_UNSUPPORTED;
    return FSP_ERR_UNSUPPORTED;
#endif
}

fsp_err_t display_preview_layer_disable(void)
{
#if GLCDC_CFG_LAYER_2_ENABLE
    g_display_preview_layer_accept_frames = false;
    if ((!g_display_ready) || (NULL == g_display_vsync_sem))
    {
        g_display_diag_layer2_disable_ret = (int32_t) FSP_ERR_NOT_OPEN;
        return FSP_ERR_NOT_OPEN;
    }

    fsp_err_t err = display_preview_layer_change(NULL, false);
    g_display_diag_layer2_disable_ret = (int32_t) err;
    if (FSP_SUCCESS == err)
    {
        g_display_preview_layer_enabled = false;
        g_display_diag_layer2_buffer_addr = 0U;
    }

    return err;
#else
    g_display_diag_layer2_disable_ret = (int32_t) FSP_ERR_UNSUPPORTED;
    return FSP_ERR_UNSUPPORTED;
#endif
}

uint16_t * display_preview_layer_acquire(void)
{
#if GLCDC_CFG_LAYER_2_ENABLE
    if ((!g_display_ready) || (!board_sdram_is_ready()) || (!g_display_preview_layer_accept_frames))
    {
        return NULL;
    }

    uint32_t const index = g_display_preview_layer_next_index & 1U;
    return (uint16_t *) &fb_foreground[index][0];
#else
    return NULL;
#endif
}

fsp_err_t display_preview_layer_submit(uint16_t * p_rgb565)
{
#if GLCDC_CFG_LAYER_2_ENABLE
    if ((NULL == p_rgb565) || (!g_display_ready) || (NULL == g_display_vsync_sem) ||
        (!g_display_preview_layer_accept_frames))
    {
        g_display_diag_layer2_buffer_ret = (int32_t) FSP_ERR_NOT_OPEN;
        return FSP_ERR_NOT_OPEN;
    }

    uint32_t index;
    if (p_rgb565 == ((uint16_t *) &fb_foreground[0][0]))
    {
        index = 0U;
    }
    else if (p_rgb565 == ((uint16_t *) &fb_foreground[1][0]))
    {
        index = 1U;
    }
    else
    {
        g_display_diag_layer2_buffer_ret = (int32_t) FSP_ERR_ASSERTION;
        return FSP_ERR_ASSERTION;
    }

    bool const was_enabled = g_display_preview_layer_enabled;
    framebuffer_cache_sync(p_rgb565, DISPLAY_BUFFER_STRIDE_BYTES_INPUT1 * DISPLAY_VSIZE_INPUT1);
    fsp_err_t err = display_preview_layer_change(p_rgb565, !was_enabled);
    if (FSP_SUCCESS == err)
    {
        if (!was_enabled)
        {
            display_prepare_preview_underlay();
        }
        g_display_preview_layer_enabled = true;
        g_display_preview_layer_next_index = index ^ 1U;
        g_display_diag_layer2_generation++;
        g_display_diag_layer2_buffer_addr = (uintptr_t) p_rgb565;
    }

    g_display_diag_layer2_buffer_ret = (int32_t) err;
    return err;
#else
    g_display_diag_layer2_buffer_ret = (int32_t) FSP_ERR_UNSUPPORTED;
    return FSP_ERR_UNSUPPORTED;
#endif
}

void display_overlay_set_box(uint32_t index,
                             bool enabled,
                             uint32_t x,
                             uint32_t y,
                             uint32_t width,
                             uint32_t height,
                             uint16_t color,
                             uint32_t border_width)
{
    if (index >= DISPLAY_OVERLAY_BOX_COUNT)
    {
        return;
    }

    if ((!enabled) || (0U == width) || (0U == height) ||
        (x >= APP_DISPLAY_WIDTH) || (y >= APP_DISPLAY_HEIGHT))
    {
        taskENTER_CRITICAL();
        g_display_overlay_boxes[index].enabled = false;
        taskEXIT_CRITICAL();
        return;
    }

    taskENTER_CRITICAL();
    g_display_overlay_boxes[index].enabled = true;
    g_display_overlay_boxes[index].x = x;
    g_display_overlay_boxes[index].y = y;
    g_display_overlay_boxes[index].width = width;
    g_display_overlay_boxes[index].height = height;
    g_display_overlay_boxes[index].color = color;
    g_display_overlay_boxes[index].border_width = (0U == border_width) ? 1U : border_width;
    taskEXIT_CRITICAL();
}

void display_overlay_clear_boxes(void)
{
    taskENTER_CRITICAL();
    for (uint32_t i = 0U; i < DISPLAY_OVERLAY_BOX_COUNT; i++)
    {
        g_display_overlay_boxes[i].enabled = false;
    }
    taskEXIT_CRITICAL();

    g_display_diag_overlay_box_count = 0U;
}

static fsp_err_t display_queue_init(void)
{
    if (NULL == g_display_vsync_sem)
    {
        g_display_vsync_sem = xSemaphoreCreateBinaryStatic(&g_display_vsync_sem_memory);
    }

    if (NULL == g_display_free_queue)
    {
        g_display_free_queue = xQueueCreate(2, sizeof(uint16_t *));
    }

    if (NULL == g_display_ready_queue)
    {
        g_display_ready_queue = xQueueCreate(2, sizeof(uint16_t *));
    }

    if ((NULL == g_display_vsync_sem) || (NULL == g_display_free_queue) || (NULL == g_display_ready_queue))
    {
        return FSP_ERR_OUT_OF_MEMORY;
    }

    uint16_t * p_free = (uint16_t *) &fb_background[1][0];
    (void) xQueueSend(g_display_free_queue, &p_free, 0);

    return FSP_SUCCESS;
}

static void display_enable_board_lcd_controls(void)
{
    fsp_err_t err = R_IOPORT_PinWrite(&g_ioport_ctrl, DISPLAY_BL_PIN, BSP_IO_LEVEL_LOW);
    g_display_diag_lcd_bl_high = (int32_t) err;

    err = R_IOPORT_PinWrite(&g_ioport_ctrl, DISPLAY_TP_RST_PIN, BSP_IO_LEVEL_LOW);
    g_display_diag_tp_rst_low = (int32_t) err;
    R_BSP_SoftwareDelay(20, BSP_DELAY_UNITS_MILLISECONDS);

    err = R_IOPORT_PinWrite(&g_ioport_ctrl, DISPLAY_TP_RST_PIN, BSP_IO_LEVEL_HIGH);
    g_display_diag_tp_rst_high = (int32_t) err;

    R_BSP_SoftwareDelay(5, BSP_DELAY_UNITS_MILLISECONDS);

    /* WKS LCD_RST is pulled up to 1.8 V through the adapter. P411 drives an NMOS gate:
     * P411 low releases LCD_RST high, P411 high asserts LCD_RST low.
     */
    err = R_IOPORT_PinWrite(&g_ioport_ctrl, DISPLAY_LCD_RST_PIN, BSP_IO_LEVEL_LOW);
    g_display_diag_lcd_rst_high = (int32_t) err;
    R_BSP_SoftwareDelay(5, BSP_DELAY_UNITS_MILLISECONDS);

    err = R_IOPORT_PinWrite(&g_ioport_ctrl, DISPLAY_LCD_RST_PIN, BSP_IO_LEVEL_HIGH);
    g_display_diag_lcd_rst_low = (int32_t) err;
    R_BSP_SoftwareDelay(10, BSP_DELAY_UNITS_MILLISECONDS);

    err = R_IOPORT_PinWrite(&g_ioport_ctrl, DISPLAY_LCD_RST_PIN, BSP_IO_LEVEL_LOW);
    g_display_diag_lcd_rst_high = (int32_t) err;
    R_BSP_SoftwareDelay(120, BSP_DELAY_UNITS_MILLISECONDS);
}

static void display_fill_solid_color(uint16_t * p_fb, uint16_t color)
{
    for (uint32_t y = 0; y < APP_DISPLAY_HEIGHT; y++)
    {
        for (uint32_t x = 0; x < APP_DISPLAY_STRIDE_PIXELS; x++)
        {
            p_fb[(y * APP_DISPLAY_STRIDE_PIXELS) + x] = color;
        }
    }
}

static void display_fill_color_bars(uint16_t * p_fb)
{
    uint16_t const colors[] =
    {
        0xF800, 0xFFE0, 0x07E0, 0x07FF, 0x001F, 0xF81F, 0xFFFF, 0x0000,
    };

    for (uint32_t y = 0; y < APP_DISPLAY_HEIGHT; y++)
    {
        for (uint32_t x = 0; x < APP_DISPLAY_STRIDE_PIXELS; x++)
        {
            uint32_t visible_x = (x < APP_DISPLAY_WIDTH) ? x : (APP_DISPLAY_WIDTH - 1U);
            p_fb[(y * APP_DISPLAY_STRIDE_PIXELS) + x] = colors[(visible_x * 8U) / APP_DISPLAY_WIDTH];
        }
    }
}

static void display_fill_preview_underlay(uint16_t * p_fb)
{
    if (NULL == p_fb)
    {
        return;
    }

    uint32_t const x0 = DISPLAY_PREVIEW_LAYER_X;
    uint32_t const y0 = DISPLAY_PREVIEW_LAYER_Y;
    uint32_t width = DISPLAY_HSIZE_INPUT1;
    uint32_t height = DISPLAY_VSIZE_INPUT1;

    if (x0 >= APP_DISPLAY_WIDTH || y0 >= APP_DISPLAY_HEIGHT)
    {
        return;
    }

    if ((x0 + width) > APP_DISPLAY_WIDTH)
    {
        width = APP_DISPLAY_WIDTH - x0;
    }

    if ((y0 + height) > APP_DISPLAY_HEIGHT)
    {
        height = APP_DISPLAY_HEIGHT - y0;
    }

    for (uint32_t y = 0U; y < height; y++)
    {
        uint16_t * p_row = &p_fb[((y0 + y) * APP_DISPLAY_STRIDE_PIXELS) + x0];
        for (uint32_t x = 0U; x < width; x++)
        {
            p_row[x] = 0x0000U;
        }
    }

    display_cache_sync_area(p_fb,
                            (int32_t) x0,
                            (int32_t) y0,
                            (int32_t) (x0 + width - 1U),
                            (int32_t) (y0 + height - 1U));
}

static void display_prepare_preview_underlay(void)
{
    display_fill_preview_underlay((uint16_t *) &fb_background[0][0]);
    display_fill_preview_underlay((uint16_t *) &fb_background[1][0]);
}

static bool display_flush_area_intersects_preview(void)
{
    bool flush_area_valid;
    int32_t flush_x1;
    int32_t flush_y1;
    int32_t flush_x2;
    int32_t flush_y2;
    bool preview_enabled;
    uint32_t preview_x;
    uint32_t preview_y;
    uint32_t preview_width;
    uint32_t preview_height;
    uint32_t preview_scale;

    taskENTER_CRITICAL();
    flush_area_valid = g_display_lvgl_flush_area_valid;
    flush_x1 = g_display_lvgl_flush_area_x1;
    flush_y1 = g_display_lvgl_flush_area_y1;
    flush_x2 = g_display_lvgl_flush_area_x2;
    flush_y2 = g_display_lvgl_flush_area_y2;
    preview_enabled = g_display_overlay_preview_enabled;
    preview_x = g_display_overlay_preview_x;
    preview_y = g_display_overlay_preview_y;
    preview_width = g_display_overlay_preview_width;
    preview_height = g_display_overlay_preview_height;
    preview_scale = g_display_overlay_preview_scale;
    taskEXIT_CRITICAL();

    if ((!flush_area_valid) || (!preview_enabled) || (0U == preview_width) || (0U == preview_height))
    {
        return true;
    }

    if (0U == preview_scale)
    {
        preview_scale = 1U;
    }

    int32_t const preview_x1 = (int32_t) preview_x;
    int32_t const preview_y1 = (int32_t) preview_y;
    int32_t const preview_x2 = preview_x1 + (int32_t) (preview_width * preview_scale) - 1;
    int32_t const preview_y2 = preview_y1 + (int32_t) (preview_height * preview_scale) - 1;

    return !((flush_x2 < preview_x1) || (flush_x1 > preview_x2) ||
             (flush_y2 < preview_y1) || (flush_y1 > preview_y2));
}

static void display_lvgl_cache_sync(uint16_t * p_fb)
{
    static bool s_prev_area_valid;
    static int32_t s_prev_x1;
    static int32_t s_prev_y1;
    static int32_t s_prev_x2;
    static int32_t s_prev_y2;
    bool flush_area_valid;
    int32_t x1;
    int32_t y1;
    int32_t x2;
    int32_t y2;
    int32_t current_x1;
    int32_t current_y1;
    int32_t current_x2;
    int32_t current_y2;

    if (NULL == p_fb)
    {
        return;
    }

    taskENTER_CRITICAL();
    flush_area_valid = g_display_lvgl_flush_area_valid;
    x1 = g_display_lvgl_flush_area_x1;
    y1 = g_display_lvgl_flush_area_y1;
    x2 = g_display_lvgl_flush_area_x2;
    y2 = g_display_lvgl_flush_area_y2;
    taskEXIT_CRITICAL();

    if (!flush_area_valid)
    {
        framebuffer_cache_sync(p_fb, APP_DISPLAY_RGB565_BYTES);
        s_prev_area_valid = false;
        return;
    }

    current_x1 = x1;
    current_y1 = y1;
    current_x2 = x2;
    current_y2 = y2;

    if (s_prev_area_valid)
    {
        if (s_prev_x1 < x1)
        {
            x1 = s_prev_x1;
        }
        if (s_prev_y1 < y1)
        {
            y1 = s_prev_y1;
        }
        if (s_prev_x2 > x2)
        {
            x2 = s_prev_x2;
        }
        if (s_prev_y2 > y2)
        {
            y2 = s_prev_y2;
        }
    }

    display_cache_sync_area(p_fb, x1, y1, x2, y2);

    s_prev_area_valid = true;
    s_prev_x1 = current_x1;
    s_prev_y1 = current_y1;
    s_prev_x2 = current_x2;
    s_prev_y2 = current_y2;
}

static void display_cache_sync_area(uint16_t * p_fb, int32_t x1, int32_t y1, int32_t x2, int32_t y2)
{
    if (NULL == p_fb)
    {
        return;
    }

    if ((x2 < 0) || (y2 < 0) ||
        (x1 >= (int32_t) APP_DISPLAY_WIDTH) || (y1 >= (int32_t) APP_DISPLAY_HEIGHT))
    {
        return;
    }

    if (x1 < 0)
    {
        x1 = 0;
    }
    if (y1 < 0)
    {
        y1 = 0;
    }
    if (x2 >= (int32_t) APP_DISPLAY_WIDTH)
    {
        x2 = (int32_t) APP_DISPLAY_WIDTH - 1;
    }
    if (y2 >= (int32_t) APP_DISPLAY_HEIGHT)
    {
        y2 = (int32_t) APP_DISPLAY_HEIGHT - 1;
    }

    if ((0 == x1) && (x2 == ((int32_t) APP_DISPLAY_WIDTH - 1)))
    {
        uint16_t * p_start = &p_fb[(uint32_t) y1 * APP_DISPLAY_STRIDE_PIXELS];
        size_t const bytes = (size_t) (y2 - y1 + 1) * DISPLAY_BUFFER_STRIDE_BYTES_INPUT0;
        framebuffer_cache_sync(p_start, bytes);
        return;
    }

    size_t const row_bytes = (size_t) (x2 - x1 + 1) * sizeof(uint16_t);
    for (int32_t y = y1; y <= y2; y++)
    {
        uint16_t * p_row = &p_fb[((uint32_t) y * APP_DISPLAY_STRIDE_PIXELS) + (uint32_t) x1];
        framebuffer_cache_sync(p_row, row_bytes);
    }
}

static void display_lvgl_merge_current_outside_flush(uint16_t * p_target, uint16_t const * p_current)
{
    bool flush_area_valid;
    int32_t x1;
    int32_t y1;
    int32_t x2;
    int32_t y2;

    if ((NULL == p_target) || (NULL == p_current) || (p_target == p_current))
    {
        return;
    }

    taskENTER_CRITICAL();
    flush_area_valid = g_display_lvgl_flush_area_valid;
    x1 = g_display_lvgl_flush_area_x1;
    y1 = g_display_lvgl_flush_area_y1;
    x2 = g_display_lvgl_flush_area_x2;
    y2 = g_display_lvgl_flush_area_y2;
    taskEXIT_CRITICAL();

    if (!flush_area_valid)
    {
        return;
    }

    if ((x2 < 0) || (y2 < 0) ||
        (x1 >= (int32_t) APP_DISPLAY_WIDTH) || (y1 >= (int32_t) APP_DISPLAY_HEIGHT))
    {
        memcpy(p_target, p_current, APP_DISPLAY_RGB565_BYTES);
        return;
    }

    if (x1 < 0)
    {
        x1 = 0;
    }
    if (y1 < 0)
    {
        y1 = 0;
    }
    if (x2 >= (int32_t) APP_DISPLAY_WIDTH)
    {
        x2 = (int32_t) APP_DISPLAY_WIDTH - 1;
    }
    if (y2 >= (int32_t) APP_DISPLAY_HEIGHT)
    {
        y2 = (int32_t) APP_DISPLAY_HEIGHT - 1;
    }

    if (y1 > 0)
    {
        size_t const top_bytes = (size_t) y1 * DISPLAY_BUFFER_STRIDE_BYTES_INPUT0;
        memcpy(p_target, p_current, top_bytes);
    }

    if (y2 < ((int32_t) APP_DISPLAY_HEIGHT - 1))
    {
        uint32_t const bottom_y = (uint32_t) y2 + 1U;
        size_t const bottom_bytes = (size_t) (APP_DISPLAY_HEIGHT - bottom_y) * DISPLAY_BUFFER_STRIDE_BYTES_INPUT0;
        memcpy(&p_target[bottom_y * APP_DISPLAY_STRIDE_PIXELS],
               &p_current[bottom_y * APP_DISPLAY_STRIDE_PIXELS],
               bottom_bytes);
    }

    size_t const left_bytes = (size_t) x1 * sizeof(uint16_t);
    size_t const right_pixels = (size_t) APP_DISPLAY_STRIDE_PIXELS - ((size_t) x2 + 1U);
    size_t const right_bytes = right_pixels * sizeof(uint16_t);
    for (int32_t y = y1; y <= y2; y++)
    {
        uint32_t const row = (uint32_t) y;
        uint16_t * p_target_row = &p_target[row * APP_DISPLAY_STRIDE_PIXELS];
        uint16_t const * p_current_row = &p_current[row * APP_DISPLAY_STRIDE_PIXELS];

        if (left_bytes > 0U)
        {
            memcpy(p_target_row, p_current_row, left_bytes);
        }

        if (right_bytes > 0U)
        {
            memcpy(&p_target_row[(uint32_t) x2 + 1U],
                   &p_current_row[(uint32_t) x2 + 1U],
                   right_bytes);
        }
    }
}

static bool display_apply_preview_overlay(uint16_t * p_fb)
{
    uint16_t const * p_src;
    uint32_t x;
    uint32_t y;
    uint32_t width;
    uint32_t height;
    uint32_t stride_pixels;
    uint32_t scale;

    taskENTER_CRITICAL();
    bool const enabled = g_display_overlay_preview_enabled;
    p_src = gp_display_overlay_preview;
    x = g_display_overlay_preview_x;
    y = g_display_overlay_preview_y;
    width = g_display_overlay_preview_width;
    height = g_display_overlay_preview_height;
    stride_pixels = g_display_overlay_preview_stride_pixels;
    scale = g_display_overlay_preview_scale;
    taskEXIT_CRITICAL();

    g_display_diag_overlay_attempt_count++;
    g_display_diag_overlay_last_fb_addr = (uintptr_t) p_fb;

    if ((!enabled) || (NULL == p_src) || (NULL == p_fb) ||
        (x >= APP_DISPLAY_WIDTH) || (y >= APP_DISPLAY_HEIGHT))
    {
        g_display_diag_overlay_skip_reason = (!enabled) ? 1U : ((NULL == p_src) ? 2U : ((NULL == p_fb) ? 3U : 4U));
        return false;
    }

    if (!display_flush_area_intersects_preview())
    {
        g_display_diag_overlay_skip_reason = 5U;
        return false;
    }

    if (0U == scale)
    {
        scale = 1U;
    }

    uint32_t display_width = width * scale;
    uint32_t display_height = height * scale;

    if ((x + display_width) > APP_DISPLAY_WIDTH)
    {
        display_width = APP_DISPLAY_WIDTH - x;
    }

    if ((y + display_height) > APP_DISPLAY_HEIGHT)
    {
        display_height = APP_DISPLAY_HEIGHT - y;
    }

    g_display_diag_overlay_skip_reason = 0U;
    g_display_diag_overlay_last_x = x;
    g_display_diag_overlay_last_y = y;
    g_display_diag_overlay_last_w = display_width;
    g_display_diag_overlay_last_h = display_height;
    g_display_diag_overlay_src_pixel_first = p_src[0];
    g_display_diag_overlay_src_pixel_center = p_src[((height / 2U) * stride_pixels) + (width / 2U)];
    g_display_diag_overlay_src_pixel_last = p_src[((height - 1U) * stride_pixels) + (width - 1U)];

    for (uint32_t row = 0U; row < display_height; row++)
    {
        uint16_t * p_dst_row = &p_fb[((y + row) * APP_DISPLAY_STRIDE_PIXELS) + x];
        uint32_t const src_y = row / scale;

        if (1U == scale)
        {
            uint16_t const * p_src_row = &p_src[src_y * stride_pixels];
            memcpy(p_dst_row, p_src_row, display_width * sizeof(uint16_t));
        }
        else if (2U == scale)
        {
            if ((0U != row) && (src_y == ((row - 1U) / scale)))
            {
                uint16_t const * p_prev_row = &p_fb[((y + row - 1U) * APP_DISPLAY_STRIDE_PIXELS) + x];
                memcpy(p_dst_row, p_prev_row, display_width * sizeof(uint16_t));
            }
            else
            {
                uint32_t const src_cols = (display_width + 1U) / 2U;

                for (uint32_t src_x = 0U; src_x < src_cols; src_x++)
                {
                    uint16_t const pixel = p_src[(src_y * stride_pixels) + src_x];
                    uint32_t const dst_x = src_x * 2U;
                    p_dst_row[dst_x] = pixel;
                    if ((dst_x + 1U) < display_width)
                    {
                        p_dst_row[dst_x + 1U] = pixel;
                    }
                }
            }
        }
        else
        {
            for (uint32_t col = 0U; col < display_width; col++)
            {
                uint32_t const src_x = col / scale;
                p_dst_row[col] = p_src[(src_y * stride_pixels) + src_x];
            }
        }
    }

    display_draw_overlay_boxes(p_fb);

    g_display_diag_overlay_dst_pixel_first = p_fb[(y * APP_DISPLAY_STRIDE_PIXELS) + x];
    g_display_diag_overlay_dst_pixel_center =
        p_fb[((y + (display_height / 2U)) * APP_DISPLAY_STRIDE_PIXELS) + x + (display_width / 2U)];
    g_display_diag_overlay_dst_pixel_last =
        p_fb[((y + display_height - 1U) * APP_DISPLAY_STRIDE_PIXELS) + x + display_width - 1U];

    g_display_diag_overlay_copy_count++;
    return true;
}

static void display_draw_overlay_boxes(uint16_t * p_fb)
{
    display_overlay_box_t boxes[DISPLAY_OVERLAY_BOX_COUNT];
    uint32_t enabled_count = 0U;

    taskENTER_CRITICAL();
    memcpy(boxes, g_display_overlay_boxes, sizeof(boxes));
    taskEXIT_CRITICAL();

    for (uint32_t i = 0U; i < DISPLAY_OVERLAY_BOX_COUNT; i++)
    {
        if (boxes[i].enabled)
        {
            display_draw_box_border(p_fb, &boxes[i]);
            enabled_count++;
        }
    }

    g_display_diag_overlay_box_count = enabled_count;
}

static void display_draw_box_border(uint16_t * p_fb, display_overlay_box_t const * p_box)
{
    if ((NULL == p_fb) || (NULL == p_box) || (!p_box->enabled) ||
        (0U == p_box->width) || (0U == p_box->height) ||
        (p_box->x >= APP_DISPLAY_WIDTH) || (p_box->y >= APP_DISPLAY_HEIGHT))
    {
        return;
    }

    uint32_t x1 = p_box->x;
    uint32_t y1 = p_box->y;
    uint32_t x2 = p_box->x + p_box->width - 1U;
    uint32_t y2 = p_box->y + p_box->height - 1U;

    if (x2 >= APP_DISPLAY_WIDTH)
    {
        x2 = APP_DISPLAY_WIDTH - 1U;
    }

    if (y2 >= APP_DISPLAY_HEIGHT)
    {
        y2 = APP_DISPLAY_HEIGHT - 1U;
    }

    uint32_t const border_width = (0U == p_box->border_width) ? 1U : p_box->border_width;
    for (uint32_t i = 0U; i < border_width; i++)
    {
        if ((y1 + i) <= y2)
        {
            display_draw_hline(p_fb, x1, x2, y1 + i, p_box->color);
        }

        if ((y2 >= i) && ((y2 - i) >= y1))
        {
            display_draw_hline(p_fb, x1, x2, y2 - i, p_box->color);
        }

        if ((x1 + i) <= x2)
        {
            display_draw_vline(p_fb, x1 + i, y1, y2, p_box->color);
        }

        if ((x2 >= i) && ((x2 - i) >= x1))
        {
            display_draw_vline(p_fb, x2 - i, y1, y2, p_box->color);
        }
    }
}

static void display_draw_hline(uint16_t * p_fb, uint32_t x1, uint32_t x2, uint32_t y, uint16_t color)
{
    if ((NULL == p_fb) || (y >= APP_DISPLAY_HEIGHT) || (x1 >= APP_DISPLAY_WIDTH))
    {
        return;
    }

    if (x2 >= APP_DISPLAY_WIDTH)
    {
        x2 = APP_DISPLAY_WIDTH - 1U;
    }

    uint16_t * p_dst = &p_fb[(y * APP_DISPLAY_STRIDE_PIXELS) + x1];
    for (uint32_t x = x1; x <= x2; x++)
    {
        *p_dst++ = color;
    }
}

static void display_draw_vline(uint16_t * p_fb, uint32_t x, uint32_t y1, uint32_t y2, uint16_t color)
{
    if ((NULL == p_fb) || (x >= APP_DISPLAY_WIDTH) || (y1 >= APP_DISPLAY_HEIGHT))
    {
        return;
    }

    if (y2 >= APP_DISPLAY_HEIGHT)
    {
        y2 = APP_DISPLAY_HEIGHT - 1U;
    }

    for (uint32_t y = y1; y <= y2; y++)
    {
        p_fb[(y * APP_DISPLAY_STRIDE_PIXELS) + x] = color;
    }
}

static fsp_err_t display_preview_layer_change(uint16_t * p_rgb565, bool full_cfg)
{
#if GLCDC_CFG_LAYER_2_ENABLE
    fsp_err_t err = FSP_ERR_INVALID_UPDATE_TIMING;
    for (uint32_t retry = 0U; retry < 24U; retry++)
    {
        if (full_cfg)
        {
            display_runtime_cfg_t cfg = g_display0_runtime_cfg_fg;
            cfg.input.p_base = (uint32_t *) p_rgb565;
            cfg.input.hsize = DISPLAY_HSIZE_INPUT1;
            cfg.input.vsize = DISPLAY_VSIZE_INPUT1;
            cfg.input.hstride = DISPLAY_BUFFER_STRIDE_PIXELS_INPUT1;
            cfg.layer.coordinate.x = DISPLAY_PREVIEW_LAYER_X;
            cfg.layer.coordinate.y = DISPLAY_PREVIEW_LAYER_Y;
            err = R_GLCDC_LayerChange(&g_display0_ctrl, &cfg, DISPLAY_FRAME_LAYER_2);
            g_display_diag_layer2_enable_ret = (int32_t) err;
        }
        else
        {
            err = R_GLCDC_BufferChange(&g_display0_ctrl, (uint8_t *) p_rgb565, DISPLAY_FRAME_LAYER_2);
        }

        if (FSP_ERR_INVALID_UPDATE_TIMING == err)
        {
            vTaskDelay(1);
        }
        else
        {
            break;
        }
    }

    return err;
#else
    FSP_PARAMETER_NOT_USED(p_rgb565);
    FSP_PARAMETER_NOT_USED(full_cfg);
    return FSP_ERR_UNSUPPORTED;
#endif
}

static fsp_err_t display_buffer_change(uint16_t * p_rgb565)
{
    TickType_t const change_start_tick = xTaskGetTickCount();
    if (NULL == g_display_vsync_sem)
    {
        g_display_diag_buffer_change = (int32_t) FSP_ERR_NOT_OPEN;
        return FSP_ERR_NOT_OPEN;
    }

    if (pdTRUE != xSemaphoreTake(g_display_vsync_sem, pdMS_TO_TICKS(100)))
    {
        g_display_diag_buffer_change = (int32_t) FSP_ERR_TIMEOUT;
        return FSP_ERR_TIMEOUT;
    }

    fsp_err_t err;

    do
    {
        err = R_GLCDC_BufferChange(&g_display0_ctrl, (uint8_t *) p_rgb565, DISPLAY_FRAME_LAYER_1);
        if (FSP_ERR_INVALID_UPDATE_TIMING == err)
        {
            vTaskDelay(1);
        }
    } while (FSP_ERR_INVALID_UPDATE_TIMING == err);

    g_display_diag_buffer_change = (int32_t) err;
    uint32_t const change_ms = (uint32_t) ((xTaskGetTickCount() - change_start_tick) * portTICK_PERIOD_MS);
    g_display_diag_buffer_change_ms = change_ms;
    if (change_ms > g_display_diag_buffer_change_max_ms)
    {
        g_display_diag_buffer_change_max_ms = change_ms;
    }
    return err;
}

void display_glcdc_callback(display_callback_args_t * p_args)
{
    if ((NULL != p_args) && (DISPLAY_EVENT_LINE_DETECTION == p_args->event) && (NULL != g_display_vsync_sem))
    {
        BaseType_t context_switch = pdFALSE;
        (void) xSemaphoreGiveFromISR(g_display_vsync_sem, &context_switch);
        portYIELD_FROM_ISR(context_switch);
    }
}
