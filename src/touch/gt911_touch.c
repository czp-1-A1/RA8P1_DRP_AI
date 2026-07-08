#include "gt911_touch.h"

#include <stddef.h>

#include "FreeRTOS.h"
#include "event_groups.h"
#include "task.h"

#include "common/app_config.h"
#include "common/shared_i2c.h"

#define GT911_ADDR_14              (0x14U)
#define GT911_ADDR_5D              (0x5DU)
#define GT911_REG_PRODUCT_ID       (0x8140U)
#define GT911_REG_CONFIG_DATA      (0x8047U)
#define GT911_REG_STATUS           (0x814EU)
#define GT911_REG_POINT1           (0x814FU)
#define GT911_BUFFER_READY         (0x80U)
#define GT911_TOUCH_COUNT_MASK     (0x0FU)
#define GT911_TP_RST_PIN           (BSP_IO_PORT_00_PIN_13)
#define GT911_TP_INT_PIN           (BSP_IO_PORT_04_PIN_12)
#define GT911_I2C_DONE_BIT         (1U << 0)
#define GT911_I2C_ABORT_BIT        (1U << 1)
#define GT911_INVERT_X             (0)
#define GT911_INVERT_Y             (0)
#define GT911_PRESS_HOLD_READS     (40U)

static EventGroupHandle_t g_gt911_i2c_events;
static StaticEventGroup_t g_gt911_i2c_events_memory;
static i2c_master_callback_args_t g_gt911_i2c_callback_memory;
static uint8_t g_gt911_addr = GT911_ADDR_14;
static bool g_gt911_i2c_open;
static bool g_gt911_ready;
static bool g_gt911_pressed;
static uint8_t g_gt911_press_hold_reads;
static uint32_t g_gt911_x_output_max = APP_DISPLAY_WIDTH;
static uint32_t g_gt911_y_output_max = APP_DISPLAY_HEIGHT;
static int32_t g_gt911_last_x;
static int32_t g_gt911_last_y;
static volatile i2c_master_event_t g_gt911_last_event;

volatile int32_t g_gt911_diag_init_ret = -1;
volatile int32_t g_gt911_diag_i2c_ret = -1;
volatile int32_t g_gt911_diag_addr = -1;
volatile int32_t g_gt911_diag_product_id = -1;
volatile int32_t g_gt911_diag_last_status = -1;
volatile int32_t g_gt911_diag_raw_x = -1;
volatile int32_t g_gt911_diag_raw_y = -1;
volatile int32_t g_gt911_diag_last_x = -1;
volatile int32_t g_gt911_diag_last_y = -1;
volatile int32_t g_gt911_diag_pressed = 0;
volatile int32_t g_gt911_diag_hold_reads = 0;
volatile int32_t g_gt911_diag_config_ret = -1;
volatile uint32_t g_gt911_diag_x_output_max = 0U;
volatile uint32_t g_gt911_diag_y_output_max = 0U;
volatile uint8_t g_gt911_diag_point_bytes[8] = {0U};
volatile uint32_t g_gt911_diag_read_count = 0U;
volatile uint32_t g_gt911_diag_touch_count = 0U;
volatile uint32_t g_gt911_diag_i2c_lock_count = 0U;

static fsp_err_t gt911_i2c_open(void);
static fsp_err_t gt911_i2c_wait(i2c_master_event_t event);
static fsp_err_t gt911_read_reg(uint16_t reg, uint8_t * p_data, uint32_t bytes);
static fsp_err_t gt911_write_u8(uint16_t reg, uint8_t value);
static fsp_err_t gt911_probe(uint8_t addr);
static fsp_err_t gt911_read_config(void);
static void gt911_reset_for_addr(uint8_t addr);
static int32_t gt911_map_x(uint16_t raw_x);
static int32_t gt911_map_y(uint16_t raw_y);
void gt911_i2c_callback(i2c_master_callback_args_t * p_args);

fsp_err_t gt911_touch_init(void)
{
    fsp_err_t err = gt911_i2c_open();
    if (FSP_SUCCESS == err)
    {
        err = gt911_probe(GT911_ADDR_14);
        if (FSP_SUCCESS != err)
        {
            err = gt911_probe(GT911_ADDR_5D);
        }
    }

    g_gt911_ready = (FSP_SUCCESS == err);
    g_gt911_diag_init_ret = (int32_t) err;
    return err;
}

fsp_err_t gt911_touch_read(int32_t * p_x, int32_t * p_y, bool * p_pressed)
{
    if ((NULL == p_x) || (NULL == p_y) || (NULL == p_pressed))
    {
        return FSP_ERR_ASSERTION;
    }

    g_gt911_diag_read_count++;
    *p_x = g_gt911_last_x;
    *p_y = g_gt911_last_y;
    *p_pressed = g_gt911_pressed;

    if (!g_gt911_ready)
    {
        return FSP_ERR_NOT_OPEN;
    }

    uint8_t status = 0U;
    fsp_err_t err = gt911_read_reg(GT911_REG_STATUS, &status, 1U);
    g_gt911_diag_last_status = (int32_t) status;
    if (FSP_SUCCESS != err)
    {
        g_gt911_diag_i2c_ret = (int32_t) err;
        return err;
    }

    if (0U == (status & GT911_BUFFER_READY))
    {
        if (g_gt911_press_hold_reads > 0U)
        {
            g_gt911_press_hold_reads--;
            g_gt911_pressed = true;
            *p_pressed = true;
        }
        else
        {
            g_gt911_pressed = false;
            *p_pressed = false;
        }

        g_gt911_diag_hold_reads = (int32_t) g_gt911_press_hold_reads;
        g_gt911_diag_pressed = g_gt911_pressed ? 1 : 0;
        return FSP_SUCCESS;
    }

    uint8_t touch_count = (uint8_t) (status & GT911_TOUCH_COUNT_MASK);
    if (touch_count > 0U)
    {
        uint8_t point[8] = {0};
        err = gt911_read_reg(GT911_REG_POINT1, point, sizeof(point));
        if (FSP_SUCCESS == err)
        {
            for (uint32_t i = 0U; i < sizeof(point); i++)
            {
                g_gt911_diag_point_bytes[i] = point[i];
            }

            uint16_t raw_x = (uint16_t) (point[1] | ((uint16_t) point[2] << 8));
            uint16_t raw_y = (uint16_t) (point[3] | ((uint16_t) point[4] << 8));

            g_gt911_last_x = gt911_map_x(raw_x);
            g_gt911_last_y = gt911_map_y(raw_y);
            g_gt911_pressed = true;
            g_gt911_press_hold_reads = GT911_PRESS_HOLD_READS;
            *p_x = g_gt911_last_x;
            *p_y = g_gt911_last_y;
            *p_pressed = g_gt911_pressed;
            g_gt911_diag_raw_x = (int32_t) raw_x;
            g_gt911_diag_raw_y = (int32_t) raw_y;
            g_gt911_diag_last_x = g_gt911_last_x;
            g_gt911_diag_last_y = g_gt911_last_y;
            g_gt911_diag_touch_count++;
        }
    }
    else
    {
        g_gt911_pressed = false;
        g_gt911_press_hold_reads = 0U;
        *p_pressed = false;
    }

    fsp_err_t clear_err = gt911_write_u8(GT911_REG_STATUS, 0U);
    if (FSP_SUCCESS == err)
    {
        err = clear_err;
    }

    g_gt911_diag_i2c_ret = (int32_t) err;
    g_gt911_diag_hold_reads = (int32_t) g_gt911_press_hold_reads;
    g_gt911_diag_pressed = g_gt911_pressed ? 1 : 0;
    return err;
}

static fsp_err_t gt911_i2c_open(void)
{
    if (NULL == g_gt911_i2c_events)
    {
        g_gt911_i2c_events = xEventGroupCreateStatic(&g_gt911_i2c_events_memory);
    }

    if (NULL == g_gt911_i2c_events)
    {
        return FSP_ERR_OUT_OF_MEMORY;
    }

    if (!g_gt911_i2c_open)
    {
        fsp_err_t err = R_IIC_MASTER_Open(&g_i2c_master0_ctrl, &g_i2c_master0_cfg);
        if ((FSP_SUCCESS != err) && (FSP_ERR_ALREADY_OPEN != err))
        {
            return err;
        }

        g_gt911_i2c_open = true;
    }

    return R_IIC_MASTER_CallbackSet(&g_i2c_master0_ctrl, gt911_i2c_callback, NULL, &g_gt911_i2c_callback_memory);
}

static fsp_err_t gt911_probe(uint8_t addr)
{
    gt911_reset_for_addr(addr);
    g_gt911_addr = addr;

    fsp_err_t err = R_IIC_MASTER_SlaveAddressSet(&g_i2c_master0_ctrl, addr, I2C_MASTER_ADDR_MODE_7BIT);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    uint8_t id[4] = {0};
    err = gt911_read_reg(GT911_REG_PRODUCT_ID, id, sizeof(id));
    if (FSP_SUCCESS == err)
    {
        g_gt911_diag_addr = (int32_t) addr;
        g_gt911_diag_product_id = (int32_t) (id[0] | ((uint32_t) id[1] << 8) |
                                            ((uint32_t) id[2] << 16) | ((uint32_t) id[3] << 24));
        (void) gt911_read_config();
    }

    return err;
}

static fsp_err_t gt911_read_config(void)
{
    uint8_t config[7] = {0U};
    fsp_err_t err = gt911_read_reg(GT911_REG_CONFIG_DATA, config, sizeof(config));
    if (FSP_SUCCESS == err)
    {
        uint32_t const x_max = (uint32_t) config[1] | ((uint32_t) config[2] << 8);
        uint32_t const y_max = (uint32_t) config[3] | ((uint32_t) config[4] << 8);

        if ((x_max > 0U) && (x_max <= 4096U))
        {
            g_gt911_x_output_max = x_max;
        }

        if ((y_max > 0U) && (y_max <= 4096U))
        {
            g_gt911_y_output_max = y_max;
        }
    }

    g_gt911_diag_config_ret = (int32_t) err;
    g_gt911_diag_x_output_max = g_gt911_x_output_max;
    g_gt911_diag_y_output_max = g_gt911_y_output_max;
    return err;
}

static void gt911_reset_for_addr(uint8_t addr)
{
    (void) R_IOPORT_PinWrite(&g_ioport_ctrl, GT911_TP_RST_PIN, BSP_IO_LEVEL_LOW);
    (void) R_IOPORT_PinCfg(&g_ioport_ctrl,
                           GT911_TP_INT_PIN,
                           IOPORT_CFG_PORT_DIRECTION_OUTPUT | IOPORT_CFG_PORT_OUTPUT_LOW);
    R_BSP_SoftwareDelay(100, BSP_DELAY_UNITS_MICROSECONDS);

    (void) R_IOPORT_PinWrite(&g_ioport_ctrl,
                             GT911_TP_INT_PIN,
                             (GT911_ADDR_14 == addr) ? BSP_IO_LEVEL_HIGH : BSP_IO_LEVEL_LOW);
    R_BSP_SoftwareDelay(100, BSP_DELAY_UNITS_MICROSECONDS);

    (void) R_IOPORT_PinWrite(&g_ioport_ctrl, GT911_TP_RST_PIN, BSP_IO_LEVEL_HIGH);
    R_BSP_SoftwareDelay(10, BSP_DELAY_UNITS_MILLISECONDS);

    (void) R_IOPORT_PinWrite(&g_ioport_ctrl, GT911_TP_INT_PIN, BSP_IO_LEVEL_LOW);
    R_BSP_SoftwareDelay(50, BSP_DELAY_UNITS_MILLISECONDS);

    (void) R_IOPORT_PinCfg(&g_ioport_ctrl,
                           GT911_TP_INT_PIN,
                           IOPORT_CFG_PORT_DIRECTION_INPUT | IOPORT_CFG_PULLUP_ENABLE);
    R_BSP_SoftwareDelay(50, BSP_DELAY_UNITS_MILLISECONDS);
}

static fsp_err_t gt911_read_reg(uint16_t reg, uint8_t * p_data, uint32_t bytes)
{
    uint8_t reg_addr[2] = {(uint8_t) (reg >> 8), (uint8_t) reg};

    if (!shared_i2c_lock(pdMS_TO_TICKS(250)))
    {
        g_gt911_diag_i2c_ret = (int32_t) FSP_ERR_TIMEOUT;
        return FSP_ERR_TIMEOUT;
    }
    g_gt911_diag_i2c_lock_count++;

    fsp_err_t err = gt911_i2c_open();
    if (FSP_SUCCESS != err)
    {
        g_gt911_diag_i2c_ret = (int32_t) err;
        shared_i2c_unlock();
        return err;
    }

    err = R_IIC_MASTER_SlaveAddressSet(&g_i2c_master0_ctrl, g_gt911_addr, I2C_MASTER_ADDR_MODE_7BIT);
    if (FSP_SUCCESS != err)
    {
        g_gt911_diag_i2c_ret = (int32_t) err;
        shared_i2c_unlock();
        return err;
    }

    (void) xEventGroupClearBits(g_gt911_i2c_events, GT911_I2C_DONE_BIT | GT911_I2C_ABORT_BIT);
    err = R_IIC_MASTER_Write(&g_i2c_master0_ctrl, reg_addr, sizeof(reg_addr), true);
    if (FSP_SUCCESS == err)
    {
        err = gt911_i2c_wait(I2C_MASTER_EVENT_TX_COMPLETE);
    }

    if (FSP_SUCCESS == err)
    {
        (void) xEventGroupClearBits(g_gt911_i2c_events, GT911_I2C_DONE_BIT | GT911_I2C_ABORT_BIT);
        err = R_IIC_MASTER_Read(&g_i2c_master0_ctrl, p_data, bytes, false);
    }

    if (FSP_SUCCESS == err)
    {
        err = gt911_i2c_wait(I2C_MASTER_EVENT_RX_COMPLETE);
    }

    g_gt911_diag_i2c_ret = (int32_t) err;
    shared_i2c_unlock();
    return err;
}

static fsp_err_t gt911_write_u8(uint16_t reg, uint8_t value)
{
    uint8_t data[3] = {(uint8_t) (reg >> 8), (uint8_t) reg, value};

    if (!shared_i2c_lock(pdMS_TO_TICKS(250)))
    {
        g_gt911_diag_i2c_ret = (int32_t) FSP_ERR_TIMEOUT;
        return FSP_ERR_TIMEOUT;
    }
    g_gt911_diag_i2c_lock_count++;

    fsp_err_t err = gt911_i2c_open();
    if (FSP_SUCCESS != err)
    {
        g_gt911_diag_i2c_ret = (int32_t) err;
        shared_i2c_unlock();
        return err;
    }

    err = R_IIC_MASTER_SlaveAddressSet(&g_i2c_master0_ctrl, g_gt911_addr, I2C_MASTER_ADDR_MODE_7BIT);
    if (FSP_SUCCESS != err)
    {
        g_gt911_diag_i2c_ret = (int32_t) err;
        shared_i2c_unlock();
        return err;
    }

    (void) xEventGroupClearBits(g_gt911_i2c_events, GT911_I2C_DONE_BIT | GT911_I2C_ABORT_BIT);
    err = R_IIC_MASTER_Write(&g_i2c_master0_ctrl, data, sizeof(data), false);
    if (FSP_SUCCESS == err)
    {
        err = gt911_i2c_wait(I2C_MASTER_EVENT_TX_COMPLETE);
    }

    g_gt911_diag_i2c_ret = (int32_t) err;
    shared_i2c_unlock();
    return err;
}

static fsp_err_t gt911_i2c_wait(i2c_master_event_t event)
{
    EventBits_t bits = xEventGroupWaitBits(g_gt911_i2c_events,
                                           GT911_I2C_DONE_BIT | GT911_I2C_ABORT_BIT,
                                           pdTRUE,
                                           pdFALSE,
                                           pdMS_TO_TICKS(100));
    if (0U != (bits & GT911_I2C_ABORT_BIT))
    {
        return FSP_ERR_ABORTED;
    }

    if ((0U == (bits & GT911_I2C_DONE_BIT)) || ((uint32_t) event != (uint32_t) g_gt911_last_event))
    {
        return FSP_ERR_TIMEOUT;
    }

    return FSP_SUCCESS;
}

static int32_t gt911_map_x(uint16_t raw_x)
{
    int32_t x = (int32_t) ((((uint32_t) raw_x) * APP_DISPLAY_WIDTH) / g_gt911_x_output_max);
    if (x < 0)
    {
        x = 0;
    }
    if (x >= (int32_t) APP_DISPLAY_WIDTH)
    {
        x = (int32_t) APP_DISPLAY_WIDTH - 1;
    }
#if GT911_INVERT_X
    x = ((int32_t) APP_DISPLAY_WIDTH - 1) - x;
#endif
    return x;
}

static int32_t gt911_map_y(uint16_t raw_y)
{
    int32_t y = (int32_t) ((((uint32_t) raw_y) * APP_DISPLAY_HEIGHT) / g_gt911_y_output_max);
    if (y < 0)
    {
        y = 0;
    }
    if (y >= (int32_t) APP_DISPLAY_HEIGHT)
    {
        y = (int32_t) APP_DISPLAY_HEIGHT - 1;
    }
#if GT911_INVERT_Y
    y = ((int32_t) APP_DISPLAY_HEIGHT - 1) - y;
#endif
    return y;
}

void gt911_i2c_callback(i2c_master_callback_args_t * p_args)
{
    if ((NULL != p_args) && (NULL != g_gt911_i2c_events))
    {
        BaseType_t context_switch = pdFALSE;
        g_gt911_last_event = p_args->event;
        EventBits_t bits = (I2C_MASTER_EVENT_ABORTED == p_args->event) ? GT911_I2C_ABORT_BIT : GT911_I2C_DONE_BIT;
        (void) xEventGroupSetBitsFromISR(g_gt911_i2c_events, bits, &context_switch);
        portYIELD_FROM_ISR(context_switch);
    }
}
