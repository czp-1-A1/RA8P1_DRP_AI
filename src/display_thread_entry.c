#include "display_thread.h"

#include "display_app.h"
#include "lvgl/lvgl.h"
#include "power_diag.h"
#include "ui/lvgl_port.h"
#include "ui/shizhen_ui.h"

#if !APP_POWER_DIAG_DISABLE_DISPLAY
static uint32_t display_thread_lvgl_tick_get(void);
#endif

volatile uint32_t g_power_diag_build_flags = APP_POWER_DIAG_BUILD_FLAGS;
volatile uint32_t g_power_diag_display_state = POWER_DIAG_DISPLAY_BOOT;
volatile uint32_t g_power_diag_touch_state = POWER_DIAG_TOUCH_BOOT;
volatile uint32_t g_power_diag_camera_state = POWER_DIAG_CAMERA_BOOT;
volatile uint32_t g_power_diag_model_state = POWER_DIAG_MODEL_BOOT;
volatile uint32_t g_power_diag_npu_state = POWER_DIAG_NPU_BOOT;
volatile uint32_t g_power_diag_lvgl_handler_count = 0U;
volatile int32_t g_power_diag_last_error = 0;

/* Display Thread entry function */
/* pvParameters contains TaskHandle_t */
void display_thread_entry(void *pvParameters)
{
    FSP_PARAMETER_NOT_USED(pvParameters);

    g_power_diag_build_flags = APP_POWER_DIAG_BUILD_FLAGS;

#if APP_POWER_DIAG_DISABLE_DISPLAY
    g_power_diag_display_state = POWER_DIAG_DISPLAY_DISABLED;
    while (1)
    {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
#else
    g_power_diag_display_state = POWER_DIAG_DISPLAY_INIT;
    fsp_err_t err = display_init();

    if (FSP_SUCCESS != err)
    {
        g_power_diag_display_state = POWER_DIAG_DISPLAY_ERROR;
        g_power_diag_last_error = (int32_t) err;
        __BKPT(0);
    }

    lv_init();
    lv_tick_set_cb(display_thread_lvgl_tick_get);
    lvgl_port_display_init();
#if APP_POWER_DIAG_DISABLE_TOUCH
    g_power_diag_touch_state = POWER_DIAG_TOUCH_DISABLED;
#else
    lvgl_port_touch_init();
#endif
    shizhen_ui_init();
    lv_refr_now(NULL);
    g_power_diag_lvgl_handler_count++;
    (void) display_wait_vsync(pdMS_TO_TICKS(50));
    (void) display_wait_vsync(pdMS_TO_TICKS(50));

    err = display_set_brightness(APP_POWER_DIAG_DISABLE_BACKLIGHT ? 0x00U : 0xFFU);
    if (FSP_SUCCESS != err)
    {
        g_power_diag_display_state = POWER_DIAG_DISPLAY_ERROR;
        g_power_diag_last_error = (int32_t) err;
        __BKPT(0);
    }

    g_power_diag_display_state = POWER_DIAG_DISPLAY_RUNNING;

    while (1)
    {
        (void) lv_timer_handler();
        g_power_diag_lvgl_handler_count++;
        vTaskDelay(pdMS_TO_TICKS(5));
    }
#endif
}

#if !APP_POWER_DIAG_DISABLE_DISPLAY
static uint32_t display_thread_lvgl_tick_get(void)
{
    return (uint32_t) (xTaskGetTickCount() * portTICK_PERIOD_MS);
}
#endif
