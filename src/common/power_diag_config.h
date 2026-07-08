#ifndef POWER_DIAG_CONFIG_H_
#define POWER_DIAG_CONFIG_H_

/* Set one of these to 1 for one burn-and-measure diagnostic pass.
 * Defaults preserve the normal firmware behavior.
 */
#ifndef APP_POWER_DIAG_DISABLE_DISPLAY
#define APP_POWER_DIAG_DISABLE_DISPLAY   (0U)
#endif

#ifndef APP_POWER_DIAG_DISABLE_BACKLIGHT
#define APP_POWER_DIAG_DISABLE_BACKLIGHT (0U)
#endif

#ifndef APP_POWER_DIAG_DISABLE_TOUCH
#define APP_POWER_DIAG_DISABLE_TOUCH     (0U)
#endif

#ifndef APP_POWER_DIAG_DISABLE_CAMERA
#define APP_POWER_DIAG_DISABLE_CAMERA    (0U)
#endif

#ifndef APP_POWER_DIAG_LOW_CLOCKS
#define APP_POWER_DIAG_LOW_CLOCKS        (0U)
#endif

#endif /* POWER_DIAG_CONFIG_H_ */
