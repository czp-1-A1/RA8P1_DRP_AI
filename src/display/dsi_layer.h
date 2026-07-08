#ifndef DSI_LAYER_H_
#define DSI_LAYER_H_

#include <stdbool.h>
#include <stdint.h>

#include "hal_data.h"

#define REGFLAG_DELAY        (0xFEU)
#define REGFLAG_END_OF_TABLE (0xFDU)

typedef struct st_lcd_setting_table
{
    uint8_t size;
    uint8_t buffer[10];
    uint8_t msg_id;
    uint8_t flags;
} LCD_setting_table;

extern LCD_setting_table lcd_init_wks70wsv114_wct_ek79007_2lane[];
extern volatile int32_t g_dsi_diag_last_event;
extern volatile int32_t g_dsi_diag_last_tx_status;
extern volatile int32_t g_dsi_diag_last_rx_status;
extern volatile int32_t g_dsi_diag_last_video_status;
extern volatile int32_t g_dsi_diag_last_fatal_status;
extern volatile int32_t g_dsi_diag_last_phy_status;
extern volatile int32_t g_dsi_diag_last_command;
extern volatile int32_t g_dsi_diag_last_command_error;
extern volatile int32_t g_dsi_diag_configured;
extern volatile int32_t g_dsi_diag_status_get;
extern volatile int32_t g_dsi_diag_link_status;
extern volatile int32_t g_dsi_diag_ack_latest;
extern volatile int32_t g_dsi_diag_ack_accumulated;

fsp_err_t dsi_layer_configure_peripheral(void);
fsp_err_t dsi_layer_send_dcs(uint8_t command, uint8_t const * p_data, uint8_t data_len);
fsp_err_t dsi_layer_get_last_error(void);
bool dsi_layer_is_configured(void);
fsp_err_t dsi_layer_capture_status(void);

#endif /* DSI_LAYER_H_ */
