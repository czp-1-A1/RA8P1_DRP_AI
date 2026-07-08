#ifndef DISPLAY_APP_H_
#define DISPLAY_APP_H_

#include <stdbool.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "hal_data.h"

extern volatile int32_t g_display_diag_sdram_init;
extern volatile int32_t g_display_diag_lcd_bl_high;
extern volatile int32_t g_display_diag_lcd_rst_low;
extern volatile int32_t g_display_diag_lcd_rst_high;
extern volatile int32_t g_display_diag_tp_rst_low;
extern volatile int32_t g_display_diag_tp_rst_high;
extern volatile int32_t g_display_diag_queue_init;
extern volatile int32_t g_display_diag_glcdc_open;
extern volatile int32_t g_display_diag_dsi_config;
extern volatile int32_t g_display_diag_glcdc_start;
extern volatile int32_t g_display_diag_brightness;
extern volatile int32_t g_display_diag_color_bars;
extern volatile int32_t g_display_diag_buffer_change;
extern volatile int32_t g_display_diag_link_after_start;
extern volatile int32_t g_display_diag_link_after_start_delay;
extern volatile int32_t g_display_diag_link_after_color_bars;
extern volatile int32_t g_display_diag_panel_i2c_open;
extern volatile int32_t g_display_diag_panel_i2c_addr45;
extern volatile int32_t g_display_diag_panel_power_on;
extern volatile int32_t g_display_diag_panel_pwm;
extern volatile int32_t g_display_diag_panel_i2c_last_event;
extern volatile int32_t g_display_diag_panel_id_read;
extern volatile int32_t g_display_diag_panel_id_value;
extern volatile int32_t g_display_diag_panel_porta;
extern volatile int32_t g_display_diag_panel_portb;
extern volatile int32_t g_display_diag_panel_portc_reset;
extern volatile int32_t g_display_diag_panel_portc_run;
extern volatile int32_t g_display_diag_panel_pwm_96;
extern volatile int32_t g_display_diag_panel_pwm_ab;
extern volatile int32_t g_display_diag_panel_raw_ff;
extern volatile int32_t g_display_diag_panel_31_pwm_96;
extern volatile int32_t g_display_diag_panel_31_raw_ff;
extern volatile int32_t g_display_diag_panel_45_write00;
extern volatile int32_t g_display_diag_panel_45_95_11;
extern volatile int32_t g_display_diag_panel_45_95_17;
extern volatile int32_t g_display_diag_panel_45_96_00;
extern volatile int32_t g_display_diag_panel_45_96_ff;
extern volatile int32_t g_display_diag_ek79007_init;
extern volatile int32_t g_display_diag_i2c_probe_38;
extern volatile int32_t g_display_diag_i2c_probe_45;
extern volatile int32_t g_display_diag_i2c_sda_cfg;
extern volatile int32_t g_display_diag_i2c_scl_cfg;
extern volatile int32_t g_display_diag_i2c_sda_level;
extern volatile int32_t g_display_diag_i2c_scl_level;
extern volatile int32_t g_display_diag_i2c_recover;
extern volatile int32_t g_display_diag_i2c_sda_recover_level;
extern volatile int32_t g_display_diag_i2c_scl_recover_level;
extern volatile int32_t g_display_diag_i2c_recover_clocks;
extern volatile int32_t g_display_diag_i2c_scan_count;
extern volatile int32_t g_display_diag_i2c_scan_addr0;
extern volatile int32_t g_display_diag_i2c_scan_addr1;
extern volatile int32_t g_display_diag_i2c_scan_addr2;
extern volatile int32_t g_display_diag_i2c_scan_addr3;
extern volatile int32_t g_display_diag_i2c_scan_addr4;
extern volatile int32_t g_display_diag_i2c_scan_addr5;
extern volatile int32_t g_display_diag_i2c_scan_addr6;
extern volatile int32_t g_display_diag_i2c_scan_addr7;
extern volatile uint32_t g_display_diag_overlay_enabled;
extern volatile uint32_t g_display_diag_overlay_copy_count;
extern volatile uint32_t g_display_diag_overlay_refresh_now_count;
extern volatile uint32_t g_display_diag_overlay_attempt_count;
extern volatile uint32_t g_display_diag_overlay_skip_reason;
extern volatile uintptr_t g_display_diag_overlay_src_addr;
extern volatile uintptr_t g_display_diag_overlay_last_fb_addr;
extern volatile uint32_t g_display_diag_overlay_box_count;
extern volatile uint32_t g_display_diag_overlay_last_x;
extern volatile uint32_t g_display_diag_overlay_last_y;
extern volatile uint32_t g_display_diag_overlay_last_w;
extern volatile uint32_t g_display_diag_overlay_last_h;
extern volatile uint32_t g_display_diag_overlay_src_pixel_first;
extern volatile uint32_t g_display_diag_overlay_src_pixel_center;
extern volatile uint32_t g_display_diag_overlay_src_pixel_last;
extern volatile uint32_t g_display_diag_overlay_dst_pixel_first;
extern volatile uint32_t g_display_diag_overlay_dst_pixel_center;
extern volatile uint32_t g_display_diag_overlay_dst_pixel_last;
extern volatile uint32_t g_display_diag_overlay_refresh_ms;
extern volatile uint32_t g_display_diag_overlay_refresh_max_ms;
extern volatile uint32_t g_display_diag_overlay_apply_ms;
extern volatile uint32_t g_display_diag_overlay_apply_max_ms;
extern volatile uint32_t g_display_diag_overlay_sync_ms;
extern volatile uint32_t g_display_diag_overlay_sync_max_ms;
extern volatile int32_t g_display_diag_overlay_refresh_ret;
extern volatile uint32_t g_display_diag_lvgl_flush_ms;
extern volatile uint32_t g_display_diag_lvgl_flush_max_ms;
extern volatile uint32_t g_display_diag_lvgl_flush_count;
extern volatile uint32_t g_display_diag_buffer_change_ms;
extern volatile uint32_t g_display_diag_buffer_change_max_ms;
extern volatile int32_t g_display_diag_layer2_enable_ret;
extern volatile int32_t g_display_diag_layer2_disable_ret;
extern volatile int32_t g_display_diag_layer2_buffer_ret;
extern volatile uint32_t g_display_diag_layer2_generation;
extern volatile uintptr_t g_display_diag_layer2_buffer_addr;

fsp_err_t display_init(void);
bool display_is_ready(void);
fsp_err_t display_show_color_bars(void);
fsp_err_t display_set_brightness(uint8_t value);
fsp_err_t display_wait_vsync(TickType_t ticks_to_wait);
uint16_t * display_acquire_back_buffer(TickType_t ticks_to_wait);
void display_release_back_buffer(uint16_t * p_rgb565);
fsp_err_t display_submit_frame(uint16_t * p_rgb565);
fsp_err_t display_present_next_frame(TickType_t ticks_to_wait);
void display_set_lvgl_flush_area(int32_t x1, int32_t y1, int32_t x2, int32_t y2, bool valid);
fsp_err_t display_lvgl_flush(uint16_t * p_rgb565);
void display_overlay_set_preview(uint16_t const * p_rgb565,
                                 uint32_t x,
                                 uint32_t y,
                                 uint32_t width,
                                 uint32_t height,
                                 uint32_t stride_pixels);
void display_overlay_set_preview_scaled(uint16_t const * p_rgb565,
                                        uint32_t x,
                                        uint32_t y,
                                        uint32_t width,
                                        uint32_t height,
                                        uint32_t stride_pixels,
                                        uint32_t scale);
void display_overlay_clear_preview(void);
void display_overlay_refresh_now(void);
void display_overlay_refresh_all(void);
fsp_err_t display_preview_layer_enable_test_pattern(void);
fsp_err_t display_preview_layer_disable(void);
uint16_t * display_preview_layer_acquire(void);
fsp_err_t display_preview_layer_submit(uint16_t * p_rgb565);
void display_overlay_set_box(uint32_t index,
                             bool enabled,
                             uint32_t x,
                             uint32_t y,
                             uint32_t width,
                             uint32_t height,
                             uint16_t color,
                             uint32_t border_width);
void display_overlay_clear_boxes(void);
void display_glcdc_callback(display_callback_args_t * p_args);

#endif /* DISPLAY_APP_H_ */
