#include "dsi_layer.h"

static volatile bool g_message_sent = false;
static volatile fsp_err_t g_dsi_last_error = FSP_SUCCESS;
static volatile bool g_dsi_panel_configured = false;
volatile int32_t g_dsi_diag_last_event = -1;
volatile int32_t g_dsi_diag_last_tx_status = -1;
volatile int32_t g_dsi_diag_last_rx_status = -1;
volatile int32_t g_dsi_diag_last_video_status = -1;
volatile int32_t g_dsi_diag_last_fatal_status = -1;
volatile int32_t g_dsi_diag_last_phy_status = -1;
volatile int32_t g_dsi_diag_last_command = -1;
volatile int32_t g_dsi_diag_last_command_error = -1;
volatile int32_t g_dsi_diag_configured = 0;
volatile int32_t g_dsi_diag_status_get = -1;
volatile int32_t g_dsi_diag_link_status = -1;
volatile int32_t g_dsi_diag_ack_latest = -1;
volatile int32_t g_dsi_diag_ack_accumulated = -1;

static fsp_err_t dsi_layer_wait_message_done(void);

fsp_err_t dsi_layer_configure_peripheral(void)
{
    if (g_dsi_panel_configured)
    {
        return g_dsi_last_error;
    }

    fsp_err_t err = FSP_SUCCESS;
    LCD_setting_table * p_entry = lcd_init_wks70wsv114_wct_ek79007_2lane;

    while ((FSP_SUCCESS == err) && (REGFLAG_END_OF_TABLE != p_entry->msg_id))
    {
        if (REGFLAG_DELAY == p_entry->msg_id)
        {
            R_BSP_SoftwareDelay(p_entry->size, BSP_DELAY_UNITS_MILLISECONDS);
        }
        else
        {
            mipi_dsi_cmd_t msg =
            {
                .channel = 0,
                .cmd_id = (mipi_cmd_id_t) p_entry->msg_id,
                .flags = p_entry->flags,
                .tx_len = p_entry->size,
                .p_tx_buffer = p_entry->buffer,
            };

            g_message_sent = false;
            g_dsi_diag_last_command = p_entry->buffer[0];
            err = R_MIPI_DSI_Command(&g_mipi_dsi0_ctrl, &msg);
            if (FSP_SUCCESS == err)
            {
                err = dsi_layer_wait_message_done();
            }

            g_dsi_diag_last_command_error = (int32_t) err;
        }

        p_entry++;
    }

    g_dsi_last_error = err;
    g_dsi_panel_configured = (FSP_SUCCESS == err);
    g_dsi_diag_configured = g_dsi_panel_configured ? 1 : 0;
    return err;
}

fsp_err_t dsi_layer_send_dcs(uint8_t command, uint8_t const * p_data, uint8_t data_len)
{
    uint8_t buffer[10] = {0};

    if (data_len > (sizeof(buffer) - 1U))
    {
        return FSP_ERR_INVALID_SIZE;
    }

    buffer[0] = command;
    for (uint8_t i = 0; i < data_len; i++)
    {
        buffer[i + 1U] = p_data[i];
    }

    mipi_cmd_id_t cmd_id = MIPI_CMD_ID_DCS_LONG_WRITE;
    if (0U == data_len)
    {
        cmd_id = MIPI_CMD_ID_DCS_SHORT_WRITE_0_PARAM;
    }
    else if (1U == data_len)
    {
        cmd_id = MIPI_CMD_ID_DCS_SHORT_WRITE_1_PARAM;
    }

    mipi_dsi_cmd_t msg =
    {
        .channel = 0,
        .cmd_id = cmd_id,
        .flags = MIPI_DSI_CMD_FLAG_LOW_POWER,
        .tx_len = (uint16_t) (data_len + 1U),
        .p_tx_buffer = buffer,
    };

    g_message_sent = false;
    g_dsi_diag_last_command = command;
    fsp_err_t err = R_MIPI_DSI_Command(&g_mipi_dsi0_ctrl, &msg);
    if (FSP_SUCCESS == err)
    {
        err = dsi_layer_wait_message_done();
    }

    g_dsi_last_error = err;
    g_dsi_diag_last_command_error = (int32_t) err;
    return err;
}

fsp_err_t dsi_layer_get_last_error(void)
{
    return g_dsi_last_error;
}

bool dsi_layer_is_configured(void)
{
    return g_dsi_panel_configured;
}

fsp_err_t dsi_layer_capture_status(void)
{
    mipi_dsi_status_t status;
    fsp_err_t err = R_MIPI_DSI_StatusGet(&g_mipi_dsi0_ctrl, &status);
    g_dsi_diag_status_get = (int32_t) err;
    if (FSP_SUCCESS == err)
    {
        g_dsi_diag_link_status = (int32_t) status.link_status;
        g_dsi_diag_ack_latest = (int32_t) status.ack_err_latest.bits;
        g_dsi_diag_ack_accumulated = (int32_t) status.ack_err_accumulated.bits;
    }

    return err;
}

void mipi_dsi0_callback(mipi_dsi_callback_args_t * p_args)
{
    g_dsi_diag_last_event = (int32_t) p_args->event;

    switch (p_args->event)
    {
        case MIPI_DSI_EVENT_SEQUENCE_0:
        {
            g_dsi_diag_last_tx_status = (int32_t) p_args->tx_status;
            if (MIPI_DSI_SEQUENCE_STATUS_DESCRIPTORS_FINISHED == p_args->tx_status)
            {
                g_message_sent = true;
            }
            break;
        }

        case MIPI_DSI_EVENT_RECEIVE:
        {
            g_dsi_diag_last_rx_status = (int32_t) p_args->rx_status;
            break;
        }

        case MIPI_DSI_EVENT_VIDEO:
        {
            g_dsi_diag_last_video_status = (int32_t) p_args->video_status;
            break;
        }

        case MIPI_DSI_EVENT_FATAL:
        {
            g_dsi_diag_last_fatal_status = (int32_t) p_args->fatal_status;
            break;
        }

        case MIPI_DSI_EVENT_PHY:
        {
            g_dsi_diag_last_phy_status = (int32_t) p_args->phy_status;
            break;
        }

        case MIPI_DSI_EVENT_POST_OPEN:
        {
            break;
        }

        default:
        {
            break;
        }
    }
}

static fsp_err_t dsi_layer_wait_message_done(void)
{
    uint32_t timeout = 1000000U;

    while ((!g_message_sent) && (timeout > 0U))
    {
        timeout--;
    }

    if (0U == timeout)
    {
        return FSP_ERR_TIMEOUT;
    }

    mipi_dsi_status_t status;
    fsp_err_t err = R_MIPI_DSI_StatusGet(&g_mipi_dsi0_ctrl, &status);
    while ((FSP_SUCCESS == err) && (MIPI_DSI_LINK_STATUS_CH0_RUNNING & status.link_status))
    {
        err = R_MIPI_DSI_StatusGet(&g_mipi_dsi0_ctrl, &status);
    }

    return err;
}
