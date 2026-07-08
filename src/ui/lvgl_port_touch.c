#include "lvgl_port.h"

#include <stdbool.h>
#include <stdint.h>

#include "lvgl/lvgl.h"
#include "power_diag.h"
#include "touch/gt911_touch.h"

#if !APP_POWER_DIAG_DISABLE_TOUCH
static void lvgl_touch_read(lv_indev_t * p_indev, lv_indev_data_t * p_data);
#endif

static int32_t g_lvgl_touch_last_x;
static int32_t g_lvgl_touch_last_y;
static bool g_lvgl_touch_pressed;

volatile int32_t g_lvgl_touch_diag_x = -1;
volatile int32_t g_lvgl_touch_diag_y = -1;
volatile int32_t g_lvgl_touch_diag_pressed = 0;
volatile uint32_t g_lvgl_touch_diag_read_count = 0U;

void lvgl_port_touch_init(void)
{
#if APP_POWER_DIAG_DISABLE_TOUCH
    g_power_diag_touch_state = POWER_DIAG_TOUCH_DISABLED;
    g_lvgl_touch_diag_pressed = 0;
    return;
#else
    g_power_diag_touch_state = POWER_DIAG_TOUCH_INIT;
    (void) gt911_touch_init();

    lv_indev_t * p_indev = lv_indev_create();
    lv_indev_set_type(p_indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_display(p_indev, lv_display_get_default());
    lv_indev_set_read_cb(p_indev, lvgl_touch_read);
    g_power_diag_touch_state = POWER_DIAG_TOUCH_READY;
#endif
}

#if !APP_POWER_DIAG_DISABLE_TOUCH
static void lvgl_touch_read(lv_indev_t * p_indev, lv_indev_data_t * p_data)
{
    LV_UNUSED(p_indev);

    static int32_t last_x = 0;
    static int32_t last_y = 0;

    bool pressed = false;
    int32_t x = last_x;
    int32_t y = last_y;

    if (FSP_SUCCESS == gt911_touch_read(&x, &y, &pressed))
    {
        if (pressed)
        {
            last_x = x;
            last_y = y;
        }
    }

    g_lvgl_touch_last_x = last_x;
    g_lvgl_touch_last_y = last_y;
    g_lvgl_touch_pressed = pressed;
    g_lvgl_touch_diag_x = last_x;
    g_lvgl_touch_diag_y = last_y;
    g_lvgl_touch_diag_pressed = pressed ? 1 : 0;
    g_lvgl_touch_diag_read_count++;

    p_data->point.x = last_x;
    p_data->point.y = last_y;
    p_data->state = pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}
#endif

void lvgl_port_touch_get_state(int32_t * p_x, int32_t * p_y, bool * p_pressed)
{
    if (NULL != p_x)
    {
        *p_x = g_lvgl_touch_last_x;
    }

    if (NULL != p_y)
    {
        *p_y = g_lvgl_touch_last_y;
    }

    if (NULL != p_pressed)
    {
        *p_pressed = g_lvgl_touch_pressed;
    }
}

bool lvgl_port_touch_poll_state(int32_t * p_x, int32_t * p_y, bool * p_pressed)
{
    int32_t x = g_lvgl_touch_last_x;
    int32_t y = g_lvgl_touch_last_y;
    bool pressed = g_lvgl_touch_pressed;

    bool const ok = (FSP_SUCCESS == gt911_touch_read(&x, &y, &pressed));
    if (ok)
    {
        g_lvgl_touch_last_x = x;
        g_lvgl_touch_last_y = y;
        g_lvgl_touch_pressed = pressed;
        g_lvgl_touch_diag_x = x;
        g_lvgl_touch_diag_y = y;
        g_lvgl_touch_diag_pressed = pressed ? 1 : 0;
    }

    if (NULL != p_x)
    {
        *p_x = x;
    }

    if (NULL != p_y)
    {
        *p_y = y;
    }

    if (NULL != p_pressed)
    {
        *p_pressed = pressed;
    }

    return ok;
}
