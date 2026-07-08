#include "lvgl_port.h"

#include <stdint.h>

#include "common/app_config.h"
#include "display/display_app.h"
#include "hal_data.h"
#include "lvgl/lvgl.h"
#include "common_data.h"

#define LVGL_PORT_RENDER_MODE LV_DISPLAY_RENDER_MODE_DIRECT

static void lvgl_display_flush(lv_display_t * p_display, const lv_area_t * p_area, uint8_t * p_px_map);
static uint16_t * lvgl_display_framebuffer_base(uint8_t * p_px_map);

volatile uintptr_t g_lvgl_display_diag_px_map_addr;
volatile uintptr_t g_lvgl_display_diag_flush_base_addr;
volatile int32_t g_lvgl_display_diag_area_x1;
volatile int32_t g_lvgl_display_diag_area_y1;
volatile int32_t g_lvgl_display_diag_area_x2;
volatile int32_t g_lvgl_display_diag_area_y2;

void lvgl_port_display_init(void)
{
    lv_display_t * p_display = lv_display_create((int32_t) APP_DISPLAY_WIDTH, (int32_t) APP_DISPLAY_HEIGHT);
    lv_display_set_color_format(p_display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_flush_cb(p_display, lvgl_display_flush);
    lv_display_set_buffers(p_display,
                           &fb_background[0][0],
                           NULL,
                           sizeof(fb_background[0]),
                           LVGL_PORT_RENDER_MODE);
}

static void lvgl_display_flush(lv_display_t * p_display, const lv_area_t * p_area, uint8_t * p_px_map)
{
    static bool s_flush_area_valid;
    static int32_t s_flush_area_x1;
    static int32_t s_flush_area_y1;
    static int32_t s_flush_area_x2;
    static int32_t s_flush_area_y2;
    uint16_t * p_framebuffer = lvgl_display_framebuffer_base(p_px_map);

    g_lvgl_display_diag_px_map_addr = (uintptr_t) p_px_map;
    g_lvgl_display_diag_flush_base_addr = (uintptr_t) p_framebuffer;
    if (NULL != p_area)
    {
        g_lvgl_display_diag_area_x1 = p_area->x1;
        g_lvgl_display_diag_area_y1 = p_area->y1;
        g_lvgl_display_diag_area_x2 = p_area->x2;
        g_lvgl_display_diag_area_y2 = p_area->y2;

        if (!s_flush_area_valid)
        {
            s_flush_area_valid = true;
            s_flush_area_x1 = p_area->x1;
            s_flush_area_y1 = p_area->y1;
            s_flush_area_x2 = p_area->x2;
            s_flush_area_y2 = p_area->y2;
        }
        else
        {
            if (p_area->x1 < s_flush_area_x1)
            {
                s_flush_area_x1 = p_area->x1;
            }
            if (p_area->y1 < s_flush_area_y1)
            {
                s_flush_area_y1 = p_area->y1;
            }
            if (p_area->x2 > s_flush_area_x2)
            {
                s_flush_area_x2 = p_area->x2;
            }
            if (p_area->y2 > s_flush_area_y2)
            {
                s_flush_area_y2 = p_area->y2;
            }
        }
    }

    if (lv_display_flush_is_last(p_display))
    {
        if (s_flush_area_valid)
        {
            display_set_lvgl_flush_area(s_flush_area_x1,
                                        s_flush_area_y1,
                                        s_flush_area_x2,
                                        s_flush_area_y2,
                                        true);
        }
        else
        {
            display_set_lvgl_flush_area(0,
                                        0,
                                        (int32_t) APP_DISPLAY_WIDTH - 1,
                                        (int32_t) APP_DISPLAY_HEIGHT - 1,
                                        false);
        }
        (void) display_lvgl_flush(p_framebuffer);
        s_flush_area_valid = false;
    }

    lv_display_flush_ready(p_display);
}

static uint16_t * lvgl_display_framebuffer_base(uint8_t * p_px_map)
{
    uintptr_t const px = (uintptr_t) p_px_map;
    uintptr_t const fb0 = (uintptr_t) &fb_background[0][0];
    uintptr_t const fb1 = (uintptr_t) &fb_background[1][0];

    if ((px >= fb0) && (px < (fb0 + APP_DISPLAY_RGB565_BYTES)))
    {
        return (uint16_t *) fb0;
    }

    if ((px >= fb1) && (px < (fb1 + APP_DISPLAY_RGB565_BYTES)))
    {
        return (uint16_t *) fb1;
    }

    return (uint16_t *) p_px_map;
}
