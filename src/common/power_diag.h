#ifndef POWER_DIAG_H_
#define POWER_DIAG_H_

#include <stdint.h>

#include "power_diag_config.h"

#define APP_POWER_DIAG_FLAG_DISABLE_DISPLAY   (1UL << 0)
#define APP_POWER_DIAG_FLAG_DISABLE_BACKLIGHT (1UL << 1)
#define APP_POWER_DIAG_FLAG_DISABLE_TOUCH     (1UL << 2)
#define APP_POWER_DIAG_FLAG_DISABLE_CAMERA    (1UL << 3)
#define APP_POWER_DIAG_FLAG_LOW_CLOCKS        (1UL << 4)

#define APP_POWER_DIAG_BUILD_FLAGS \
    ((APP_POWER_DIAG_DISABLE_DISPLAY ? APP_POWER_DIAG_FLAG_DISABLE_DISPLAY : 0UL) | \
     (APP_POWER_DIAG_DISABLE_BACKLIGHT ? APP_POWER_DIAG_FLAG_DISABLE_BACKLIGHT : 0UL) | \
     (APP_POWER_DIAG_DISABLE_TOUCH ? APP_POWER_DIAG_FLAG_DISABLE_TOUCH : 0UL) | \
     (APP_POWER_DIAG_DISABLE_CAMERA ? APP_POWER_DIAG_FLAG_DISABLE_CAMERA : 0UL) | \
     (APP_POWER_DIAG_LOW_CLOCKS ? APP_POWER_DIAG_FLAG_LOW_CLOCKS : 0UL))

typedef enum e_power_diag_display_state
{
    POWER_DIAG_DISPLAY_BOOT = 0,
    POWER_DIAG_DISPLAY_DISABLED,
    POWER_DIAG_DISPLAY_INIT,
    POWER_DIAG_DISPLAY_RUNNING,
    POWER_DIAG_DISPLAY_ERROR,
} power_diag_display_state_t;

typedef enum e_power_diag_touch_state
{
    POWER_DIAG_TOUCH_BOOT = 0,
    POWER_DIAG_TOUCH_DISABLED,
    POWER_DIAG_TOUCH_INIT,
    POWER_DIAG_TOUCH_READY,
} power_diag_touch_state_t;

typedef enum e_power_diag_camera_state
{
    POWER_DIAG_CAMERA_BOOT = 0,
    POWER_DIAG_CAMERA_DISABLED,
    POWER_DIAG_CAMERA_WAITING,
    POWER_DIAG_CAMERA_INIT,
    POWER_DIAG_CAMERA_LIVE,
    POWER_DIAG_CAMERA_PROCESSING,
    POWER_DIAG_CAMERA_DONE,
    POWER_DIAG_CAMERA_ERROR,
} power_diag_camera_state_t;

typedef enum e_power_diag_model_state
{
    POWER_DIAG_MODEL_BOOT = 0,
    POWER_DIAG_MODEL_LOADING,
    POWER_DIAG_MODEL_READY,
    POWER_DIAG_MODEL_ERROR,
} power_diag_model_state_t;

typedef enum e_power_diag_npu_state
{
    POWER_DIAG_NPU_BOOT = 0,
    POWER_DIAG_NPU_OPENING,
    POWER_DIAG_NPU_READY,
    POWER_DIAG_NPU_ERROR,
} power_diag_npu_state_t;

extern volatile uint32_t g_power_diag_build_flags;
extern volatile uint32_t g_power_diag_display_state;
extern volatile uint32_t g_power_diag_touch_state;
extern volatile uint32_t g_power_diag_camera_state;
extern volatile uint32_t g_power_diag_model_state;
extern volatile uint32_t g_power_diag_npu_state;
extern volatile uint32_t g_power_diag_lvgl_handler_count;
extern volatile int32_t g_power_diag_last_error;

#endif /* POWER_DIAG_H_ */
