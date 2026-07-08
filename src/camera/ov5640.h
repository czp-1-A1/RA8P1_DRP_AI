#ifndef OV5640_H_
#define OV5640_H_

#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>

#include "hal_data.h"

#define OV5640_I2C_ADDR_7BIT (0x3CU)

fsp_err_t ov5640_hw_reset(void);
fsp_err_t ov5640_write_reg16_8(uint16_t reg, uint8_t value);
fsp_err_t ov5640_read_reg16_8(uint16_t reg, uint8_t * p_value);
fsp_err_t ov5640_init_dvp_800x600_yuv422(void);
fsp_err_t ov5640_trigger_autofocus(void);
fsp_err_t ov5640_autofocus_start(void);
fsp_err_t ov5640_autofocus_poll(bool * p_focused);
fsp_err_t camera_capture_frame(uint8_t * p_yuv422_buffer, size_t bytes);
fsp_err_t camera_capture_frame_timeout(uint8_t * p_yuv422_buffer, size_t bytes, uint32_t timeout_ms, uint32_t retries);
uint8_t * camera_get_yuv422_buffer(void);

extern volatile int g_ov5640_xclk_open_ret;
extern volatile int g_ov5640_xclk_start_ret;
extern volatile int g_ov5640_i2c_open_ret;
extern volatile int g_ov5640_clock_select_ret;
extern volatile int g_ov5640_id_read_ret;
extern volatile uint32_t g_ov5640_id;
extern volatile uint32_t g_ov5640_i2c_last_event;
extern volatile uint32_t g_ov5640_vflip_enabled;
extern volatile uint32_t g_ov5640_hmirror_enabled;
extern volatile uint32_t g_ov5640_test_pattern_enabled;
extern volatile uint32_t g_ov5640_af_diagnostic_enabled;
extern volatile uint32_t g_ov5640_af_load_enabled;
extern volatile uint32_t g_ov5640_af_trigger_enabled;
extern volatile int g_ov5640_af_diag_ret;
extern volatile int g_ov5640_af_load_ret;
extern volatile int g_ov5640_af_trigger_ret;
extern volatile uint32_t g_ov5640_af_cmd;
extern volatile uint32_t g_ov5640_af_cmd_ack;
extern volatile uint32_t g_ov5640_af_fw_status;
extern volatile uint32_t g_ov5640_af_sys_ctrl0;
extern volatile uint32_t g_ov5640_af_clk_enable1;
extern volatile uint32_t g_ov5640_af_firmware_size;
extern volatile uint32_t g_ov5640_af_load_poll_count;
extern volatile uint32_t g_ov5640_af_poll_count;
extern volatile uint32_t g_ceu_capture_timeout_count;
extern volatile uint32_t g_ceu_capture_retry_count;
extern volatile int g_ceu_capture_last_error;

#endif /* OV5640_H_ */
