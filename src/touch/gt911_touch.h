#ifndef GT911_TOUCH_H_
#define GT911_TOUCH_H_

#include <stdbool.h>
#include <stdint.h>

#include "hal_data.h"

extern volatile int32_t g_gt911_diag_init_ret;
extern volatile int32_t g_gt911_diag_i2c_ret;
extern volatile int32_t g_gt911_diag_addr;
extern volatile int32_t g_gt911_diag_product_id;
extern volatile int32_t g_gt911_diag_last_status;
extern volatile int32_t g_gt911_diag_raw_x;
extern volatile int32_t g_gt911_diag_raw_y;
extern volatile int32_t g_gt911_diag_last_x;
extern volatile int32_t g_gt911_diag_last_y;
extern volatile int32_t g_gt911_diag_pressed;
extern volatile int32_t g_gt911_diag_hold_reads;
extern volatile int32_t g_gt911_diag_config_ret;
extern volatile uint32_t g_gt911_diag_x_output_max;
extern volatile uint32_t g_gt911_diag_y_output_max;
extern volatile uint8_t g_gt911_diag_point_bytes[8];
extern volatile uint32_t g_gt911_diag_read_count;
extern volatile uint32_t g_gt911_diag_touch_count;

fsp_err_t gt911_touch_init(void);
fsp_err_t gt911_touch_read(int32_t * p_x, int32_t * p_y, bool * p_pressed);

#endif /* GT911_TOUCH_H_ */
