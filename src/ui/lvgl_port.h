#ifndef LVGL_PORT_H_
#define LVGL_PORT_H_

#include <stdbool.h>
#include <stdint.h>

void lvgl_port_display_init(void);
void lvgl_port_touch_init(void);
void lvgl_port_touch_get_state(int32_t * p_x, int32_t * p_y, bool * p_pressed);
bool lvgl_port_touch_poll_state(int32_t * p_x, int32_t * p_y, bool * p_pressed);

extern volatile int32_t g_lvgl_touch_diag_x;
extern volatile int32_t g_lvgl_touch_diag_y;
extern volatile int32_t g_lvgl_touch_diag_pressed;
extern volatile uint32_t g_lvgl_touch_diag_read_count;

#endif /* LVGL_PORT_H_ */
