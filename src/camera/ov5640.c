#include "ov5640.h"

#include "FreeRTOS.h"
#include "event_groups.h"
#include "semphr.h"
#include "task.h"
#include "timers.h"

#include "app_config.h"
#include "framebuffer_utils.h"
#include "ov5640_af_firmware.h"
#include "shared_i2c.h"

#define OV5640_REG_END          (0xFFFFU)
#define OV5640_REG_CHIP_ID_H    (0x300AU)
#define OV5640_REG_CHIP_ID_L    (0x300BU)
#define OV5640_REG_TEST_PATTERN (0x503DU)
#define OV5640_REG_SYS_CTRL0    (0x3000U)
#define OV5640_REG_CLK_ENABLE1  (0x3004U)
#define OV5640_REG_AF_CMD       (0x3022U)
#define OV5640_REG_AF_CMD_ACK   (0x3023U)
#define OV5640_REG_AF_PARA0     (0x3024U)
#define OV5640_REG_AF_PARA1     (0x3025U)
#define OV5640_REG_AF_PARA2     (0x3026U)
#define OV5640_REG_AF_PARA3     (0x3027U)
#define OV5640_REG_AF_PARA4     (0x3028U)
#define OV5640_REG_AF_FW_STATUS (0x3029U)
#define OV5640_REG_AF_FW_START  (0x8000U)
#define OV5640_AF_CMD_SINGLE    (0x03U)
#define OV5640_AF_CMD_PAUSE     (0x06U)
#define OV5640_AF_STATUS_FIRMWARE (0x7FU)
#define OV5640_AF_STATUS_IDLE   (0x70U)
#define OV5640_AF_STATUS_FOCUSED (0x10U)
#define OV5640_CHIP_ID_H        (0x56U)
#define OV5640_CHIP_ID_L        (0x40U)
#define OV5640_RESET_PIN        (BSP_IO_PORT_01_PIN_09)
#define OV5640_PWDN_PIN         (BSP_IO_PORT_07_PIN_09)
#define OV5640_REG_3820_BASE    (0x41U)
#define OV5640_REG_3821_BASE    (0x01U)
#define OV5640_ORIENTATION_BITS (0x06U)
#ifndef OV5640_USE_EXTERNAL_XCLK
#define OV5640_USE_EXTERNAL_XCLK (1)
#endif
#define OV5640_I2C_TIMEOUT_MS   (100U)
#define OV5640_I2C_EVENT_DONE   (1U << 0)
#define OV5640_I2C_EVENT_ABORT  (1U << 1)
#define OV5640_REG_3820_VALUE   ((uint8_t) (OV5640_REG_3820_BASE | (APP_CAMERA_FLIP_VERTICAL ? OV5640_ORIENTATION_BITS : 0U)))
#define OV5640_REG_3821_VALUE   ((uint8_t) (OV5640_REG_3821_BASE | (APP_CAMERA_MIRROR_HORIZONTAL ? OV5640_ORIENTATION_BITS : 0U)))

typedef struct st_ov5640_reg
{
    uint16_t reg;
    uint8_t value;
} ov5640_reg_t;

static i2c_master_callback_args_t g_i2c_callback_memory;
static EventGroupHandle_t g_i2c_event_group;
static StaticEventGroup_t g_i2c_event_group_memory;
static SemaphoreHandle_t g_ceu_frame_done_sem;
static StaticSemaphore_t g_ceu_frame_done_sem_memory;
static bool g_i2c_open;
static bool g_ceu_open;
static bool g_xclk_started;

volatile int g_ov5640_xclk_open_ret = -1;
volatile int g_ov5640_xclk_start_ret = -1;
volatile int g_ov5640_i2c_open_ret = -1;
volatile int g_ov5640_clock_select_ret = -1;
volatile int g_ov5640_id_read_ret = -1;
volatile uint32_t g_ov5640_id = 0U;
volatile uint32_t g_ov5640_i2c_last_event = 0U;
volatile uint32_t g_ov5640_vflip_enabled = APP_CAMERA_FLIP_VERTICAL;
volatile uint32_t g_ov5640_hmirror_enabled = APP_CAMERA_MIRROR_HORIZONTAL;
volatile uint32_t g_ov5640_test_pattern_enabled = APP_CAMERA_OV5640_TEST_PATTERN;
volatile uint32_t g_ov5640_af_diagnostic_enabled = APP_CAMERA_OV5640_AF_DIAGNOSTIC;
volatile uint32_t g_ov5640_af_load_enabled = APP_CAMERA_OV5640_AF_LOAD_ON_BOOT;
volatile uint32_t g_ov5640_af_trigger_enabled = APP_CAMERA_OV5640_AF_TRIGGER_ON_BOOT;
volatile int g_ov5640_af_diag_ret = -1;
volatile int g_ov5640_af_load_ret = -1;
volatile int g_ov5640_af_trigger_ret = -1;
volatile uint32_t g_ov5640_af_cmd = 0U;
volatile uint32_t g_ov5640_af_cmd_ack = 0U;
volatile uint32_t g_ov5640_af_fw_status = 0U;
volatile uint32_t g_ov5640_af_sys_ctrl0 = 0U;
volatile uint32_t g_ov5640_af_clk_enable1 = 0U;
volatile uint32_t g_ov5640_af_firmware_size = OV5640_AF_FIRMWARE_SIZE;
volatile uint32_t g_ov5640_af_load_poll_count = 0U;
volatile uint32_t g_ov5640_af_poll_count = 0U;
volatile uint32_t g_ceu_capture_timeout_count = 0U;
volatile uint32_t g_ceu_capture_retry_count = 0U;
volatile int g_ceu_capture_last_error = 0;
volatile uint32_t g_ov5640_i2c_lock_count = 0U;

uint8_t g_camera_yuv422[APP_CAMERA_YUV422_BYTES] BSP_ALIGN_VARIABLE(64) BSP_PLACE_IN_SECTION(BSP_UNINIT_SECTION_PREFIX ".sdram_noinit");

static fsp_err_t ov5640_i2c_open(void);
static fsp_err_t ov5640_i2c_wait(i2c_master_event_t event);
static fsp_err_t ov5640_write_table(ov5640_reg_t const * p_table);
static fsp_err_t ov5640_xclk_start(void);
static fsp_err_t ov5640_af_diagnostic(void);
#if APP_CAMERA_OV5640_AF_LOAD_ON_BOOT
static fsp_err_t ov5640_af_load_firmware(void);
#endif
static fsp_err_t ov5640_af_trigger_single(void);
void ov5640_i2c_callback(i2c_master_callback_args_t * p_args);

static ov5640_reg_t const g_ov5640_dvp_yuv422_svga[] =
{
    {0x3103, 0x02},

    /* DVP signal polarity. This matches Renesas CEU OV5640 DVP/YUV422 reference configuration. */
    {0x4740, 0x20},
    {0x4050, 0x6e}, {0x4051, 0x8f},
    {0x3017, 0x7f}, {0x3018, 0xff}, {0x302c, 0xc2}, {0x3108, 0x01},
    {0x3630, 0x2e}, {0x3632, 0xe2}, {0x3633, 0x23}, {0x3621, 0xe0},
    {0x3704, 0xa0}, {0x3703, 0x5a}, {0x3715, 0x78}, {0x3717, 0x01},
    {0x370b, 0x60}, {0x3705, 0x1a}, {0x3905, 0x02}, {0x3906, 0x10},
    {0x3901, 0x0a}, {0x3731, 0x12}, {0x3600, 0x08}, {0x3601, 0x33},
    {0x302d, 0x60}, {0x3620, 0x52}, {0x371b, 0x20}, {0x471c, 0x50},
    {0x3a18, 0x00}, {0x3a19, 0xf8},
    {0x3635, 0x1c}, {0x3634, 0x40}, {0x3622, 0x01},
    {0x3c04, 0x28}, {0x3c05, 0x98}, {0x3c06, 0x00}, {0x3c07, 0x08},
    {0x3c08, 0x00}, {0x3c09, 0x1c}, {0x3c0a, 0x9c}, {0x3c0b, 0x40},
    {0x3820, OV5640_REG_3820_VALUE}, {0x3821, OV5640_REG_3821_VALUE},
    /*
     * Explicit SVGA window/offset values. The previous 800x600 path only
     * changed DVP output size and relied on sensor defaults for the input
     * window and ISP offsets, which can leave the scaler/windowing ambiguous.
     */
    {0x3800, 0x00}, {0x3801, 0x00},
    {0x3802, 0x00}, {0x3803, 0x04},
    {0x3804, 0x0a}, {0x3805, 0x3f},
    {0x3806, 0x07}, {0x3807, 0x9b},
    {0x3808, (uint8_t) ((APP_CAMERA_WIDTH >> 8) & 0xffU)},
    {0x3809, (uint8_t) (APP_CAMERA_WIDTH & 0xffU)},
    {0x380a, (uint8_t) ((APP_CAMERA_HEIGHT >> 8) & 0xffU)},
    {0x380b, (uint8_t) (APP_CAMERA_HEIGHT & 0xffU)},
    {0x3810, 0x00}, {0x3811, 0x10},
    {0x3812, 0x00}, {0x3813, 0x06},
    {0x3814, 0x31}, {0x3815, 0x31},
    {0x3034, 0x18}, {0x3035, 0x21}, {0x3036, 0x46}, {0x3037, 0x13},
    {0x3038, 0x00}, {0x3039, 0x00},
    {0x380c, 0x07}, {0x380d, 0x68}, {0x380e, 0x03}, {0x380f, 0xd8},
    {0x3c01, 0xb4}, {0x3c00, 0x04}, {0x3a08, 0x00}, {0x3a09, 0x93},
    {0x3a0e, 0x06}, {0x3a0a, 0x00}, {0x3a0b, 0x7b}, {0x3a0d, 0x08},
    {0x3a00, 0x3c}, {0x3a02, 0x05}, {0x3a03, 0xc4}, {0x3a14, 0x05},
    {0x3a15, 0xc4}, {0x3618, 0x00}, {0x3612, 0x29}, {0x3708, 0x64},
    {0x3709, 0x52}, {0x370c, 0x03}, {0x4001, 0x02}, {0x4004, 0x02},
    {0x3000, 0x00}, {0x3002, 0x1c}, {0x3004, 0xff}, {0x3006, 0xc3},
    {0x300e, 0x58}, {0x302e, 0x00},
    {0x4300, 0x30}, {0x501f, 0x00}, /* YUV422 from ISP over DVP. */
    {0x4713, 0x03}, {0x4407, 0x04}, {0x460c, 0x22}, {0x3824, 0x01},
    {0x5001, 0xa3},
    {0x3406, 0x01}, {0x3400, 0x06}, {0x3401, 0x80}, {0x3402, 0x04},
    {0x3403, 0x00}, {0x3404, 0x06}, {0x3405, 0x00},
    {0x5180, 0xff}, {0x5181, 0xf2}, {0x5182, 0x00}, {0x5183, 0x14},
    {0x5184, 0x25}, {0x5185, 0x24}, {0x5186, 0x16}, {0x5187, 0x16},
    {0x5188, 0x16}, {0x5189, 0x62}, {0x518a, 0x62}, {0x518b, 0xf0},
    {0x518c, 0xb2}, {0x518d, 0x50}, {0x518e, 0x30}, {0x518f, 0x30},
    {0x5190, 0x50}, {0x5191, 0xf8}, {0x5192, 0x04}, {0x5193, 0x70},
    {0x5194, 0xf0}, {0x5195, 0xf0}, {0x5196, 0x03}, {0x5197, 0x01},
    {0x5198, 0x04}, {0x5199, 0x12}, {0x519a, 0x04}, {0x519b, 0x00},
    {0x519c, 0x06}, {0x519d, 0x82}, {0x519e, 0x38},
    {0x5381, 0x1e}, {0x5382, 0x5b}, {0x5383, 0x14}, {0x5384, 0x06},
    {0x5385, 0x82}, {0x5386, 0x88}, {0x5387, 0x7c}, {0x5388, 0x60},
    {0x5389, 0x1c}, {0x538a, 0x01}, {0x538b, 0x98},
    {0x5300, 0x08}, {0x5301, 0x30}, {0x5302, 0x3f}, {0x5303, 0x10},
    {0x5304, 0x08}, {0x5305, 0x30}, {0x5306, 0x18}, {0x5307, 0x28},
    {0x5309, 0x08}, {0x530a, 0x30}, {0x530b, 0x04}, {0x530c, 0x06},
    {0x5480, 0x01}, {0x5481, 0x06}, {0x5482, 0x12}, {0x5483, 0x24},
    {0x5484, 0x4a}, {0x5485, 0x58}, {0x5486, 0x65}, {0x5487, 0x72},
    {0x5488, 0x7d}, {0x5489, 0x88}, {0x548a, 0x92}, {0x548b, 0xa3},
    {0x548c, 0xb2}, {0x548d, 0xc8}, {0x548e, 0xdd}, {0x548f, 0xf0},
    {0x5490, 0x15},
    {0x5580, 0x04}, {0x5583, 0x40}, {0x5584, 0x20}, {0x5589, 0x10},
    {0x558a, 0x00}, {0x558b, 0xf8}, {0x5585, 0x00}, {0x5586, 0x20},
    {0x5587, 0x00}, {0x5588, 0x01}, {0x501d, 0x40},
    {0x5000, 0xa7}, {0x5800, 0x20}, {0x5801, 0x19}, {0x5802, 0x17},
    {0x5803, 0x16}, {0x5804, 0x18}, {0x5805, 0x21}, {0x5806, 0x0f},
    {0x5807, 0x0a}, {0x5808, 0x07}, {0x5809, 0x07}, {0x580a, 0x0a},
    {0x580b, 0x0c}, {0x580c, 0x0a}, {0x580d, 0x03}, {0x580e, 0x01},
    {0x580f, 0x01}, {0x5810, 0x03}, {0x5811, 0x09}, {0x5812, 0x0a},
    {0x5813, 0x03}, {0x5814, 0x01}, {0x5815, 0x01}, {0x5816, 0x03},
    {0x5817, 0x08}, {0x5818, 0x10}, {0x5819, 0x0a}, {0x581a, 0x06},
    {0x581b, 0x06}, {0x581c, 0x08}, {0x581d, 0x0e}, {0x581e, 0x22},
    {0x581f, 0x18}, {0x5820, 0x13}, {0x5821, 0x12}, {0x5822, 0x16},
    {0x5823, 0x1e}, {0x5824, 0x64}, {0x5825, 0x2a}, {0x5826, 0x2c},
    {0x5827, 0x2a}, {0x5828, 0x46}, {0x5829, 0x2a}, {0x582a, 0x26},
    {0x582b, 0x24}, {0x582c, 0x26}, {0x582d, 0x2a}, {0x582e, 0x28},
    {0x582f, 0x42}, {0x5830, 0x40}, {0x5831, 0x42}, {0x5832, 0x08},
    {0x5833, 0x28}, {0x5834, 0x26}, {0x5835, 0x24}, {0x5836, 0x26},
    {0x5837, 0x2a}, {0x5838, 0x44}, {0x5839, 0x4a}, {0x583a, 0x2c},
    {0x583b, 0x2a}, {0x583c, 0x46}, {0x583d, 0xce},
    {0x5688, 0x22}, {0x5689, 0x22}, {0x568a, 0x42}, {0x568b, 0x24},
    {0x568c, 0x42}, {0x568d, 0x24}, {0x568e, 0x22}, {0x568f, 0x22},
    {0x5025, 0x00},
    {0x3a0f, 0x30}, {0x3a10, 0x28}, {0x3a1b, 0x30}, {0x3a1e, 0x28},
    {0x3a11, 0x61}, {0x3a1f, 0x10}, {0x4005, 0x1a}, {0x3406, 0x00},
    {0x3503, 0x00}, {0x3008, 0x02},
    {0x4745, 0x00}, {0x4301, 0x01},
#if APP_CAMERA_OV5640_TEST_PATTERN
    {OV5640_REG_TEST_PATTERN, 0x80},
#else
    {OV5640_REG_TEST_PATTERN, 0x00},
#endif
    {OV5640_REG_END, 0x00},
};

fsp_err_t ov5640_hw_reset(void)
{
    R_BSP_PinAccessEnable();
    R_BSP_PinCfg(OV5640_PWDN_PIN,
                  IOPORT_CFG_PORT_DIRECTION_OUTPUT | IOPORT_CFG_PORT_OUTPUT_LOW | IOPORT_CFG_DRIVE_MID);
    R_BSP_PinCfg(OV5640_RESET_PIN,
                  IOPORT_CFG_PORT_DIRECTION_OUTPUT | IOPORT_CFG_PORT_OUTPUT_LOW | IOPORT_CFG_DRIVE_MID);
    R_BSP_PinWrite(OV5640_PWDN_PIN, BSP_IO_LEVEL_LOW);
    R_BSP_PinAccessDisable();

    R_BSP_SoftwareDelay(5, BSP_DELAY_UNITS_MILLISECONDS);

    R_BSP_PinAccessEnable();
    R_BSP_PinWrite(OV5640_RESET_PIN, BSP_IO_LEVEL_LOW);
    R_BSP_PinAccessDisable();
    R_BSP_SoftwareDelay(1, BSP_DELAY_UNITS_MILLISECONDS);

    R_BSP_PinAccessEnable();
    R_BSP_PinWrite(OV5640_RESET_PIN, BSP_IO_LEVEL_HIGH);
    R_BSP_PinAccessDisable();
    R_BSP_SoftwareDelay(20, BSP_DELAY_UNITS_MILLISECONDS);

    return FSP_SUCCESS;
}

fsp_err_t ov5640_write_reg16_8(uint16_t reg, uint8_t value)
{
    if (!shared_i2c_lock(pdMS_TO_TICKS(250)))
    {
        return FSP_ERR_TIMEOUT;
    }
    g_ov5640_i2c_lock_count++;

    fsp_err_t err = ov5640_i2c_open();
    if (FSP_SUCCESS != err)
    {
        shared_i2c_unlock();
        return err;
    }

    uint8_t data[3] =
    {
        (uint8_t) ((reg >> 8) & 0xFFU),
        (uint8_t) (reg & 0xFFU),
        value,
    };

    (void) xEventGroupClearBits(g_i2c_event_group, OV5640_I2C_EVENT_DONE | OV5640_I2C_EVENT_ABORT);
    err = R_IIC_MASTER_Write(&g_i2c_master0_ctrl, data, sizeof(data), false);
    if (FSP_SUCCESS == err)
    {
        err = ov5640_i2c_wait(I2C_MASTER_EVENT_TX_COMPLETE);
    }

    shared_i2c_unlock();
    return err;
}

fsp_err_t ov5640_read_reg16_8(uint16_t reg, uint8_t * p_value)
{
    if (NULL == p_value)
    {
        return FSP_ERR_ASSERTION;
    }

    if (!shared_i2c_lock(pdMS_TO_TICKS(250)))
    {
        return FSP_ERR_TIMEOUT;
    }
    g_ov5640_i2c_lock_count++;

    fsp_err_t err = ov5640_i2c_open();
    if (FSP_SUCCESS != err)
    {
        shared_i2c_unlock();
        return err;
    }

    uint8_t data[2] =
    {
        (uint8_t) ((reg >> 8) & 0xFFU),
        (uint8_t) (reg & 0xFFU),
    };

    (void) xEventGroupClearBits(g_i2c_event_group, OV5640_I2C_EVENT_DONE | OV5640_I2C_EVENT_ABORT);
    err = R_IIC_MASTER_Write(&g_i2c_master0_ctrl, data, sizeof(data), true);
    if (FSP_SUCCESS == err)
    {
        err = ov5640_i2c_wait(I2C_MASTER_EVENT_TX_COMPLETE);
    }

    if (FSP_SUCCESS == err)
    {
        (void) xEventGroupClearBits(g_i2c_event_group, OV5640_I2C_EVENT_DONE | OV5640_I2C_EVENT_ABORT);
        err = R_IIC_MASTER_Read(&g_i2c_master0_ctrl, p_value, 1, false);
    }

    if (FSP_SUCCESS == err)
    {
        err = ov5640_i2c_wait(I2C_MASTER_EVENT_RX_COMPLETE);
    }

    shared_i2c_unlock();
    return err;
}

fsp_err_t ov5640_init_dvp_800x600_yuv422(void)
{
    fsp_err_t err = ov5640_xclk_start();
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    err = ov5640_hw_reset();
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    err = ov5640_i2c_open();
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    g_ov5640_clock_select_ret = 0;

    uint8_t id_h = 0;
    uint8_t id_l = 0;
    err = ov5640_read_reg16_8(OV5640_REG_CHIP_ID_H, &id_h);
    if (FSP_SUCCESS == err)
    {
        err = ov5640_read_reg16_8(OV5640_REG_CHIP_ID_L, &id_l);
    }
    g_ov5640_id_read_ret = (int) err;
    g_ov5640_id = ((uint32_t) id_h << 8) | (uint32_t) id_l;

    if ((FSP_SUCCESS != err) || (OV5640_CHIP_ID_H != id_h) || (OV5640_CHIP_ID_L != id_l))
    {
        return (FSP_SUCCESS == err) ? FSP_ERR_ASSERTION : err;
    }

    err = ov5640_write_reg16_8(0x3008, 0x82);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    R_BSP_SoftwareDelay(100, BSP_DELAY_UNITS_MILLISECONDS);

    err = ov5640_write_table(g_ov5640_dvp_yuv422_svga);
    if (FSP_SUCCESS == err)
    {
        R_BSP_SoftwareDelay(50, BSP_DELAY_UNITS_MILLISECONDS);
#if APP_CAMERA_OV5640_AF_LOAD_ON_BOOT
        (void) ov5640_af_load_firmware();
#endif
#if APP_CAMERA_OV5640_AF_DIAGNOSTIC
        (void) ov5640_af_diagnostic();
#endif
#if APP_CAMERA_OV5640_AF_TRIGGER_ON_BOOT
        (void) ov5640_af_trigger_single();
#if APP_CAMERA_OV5640_AF_DIAGNOSTIC
        (void) ov5640_af_diagnostic();
#endif
#endif
    }

    return err;
}

fsp_err_t camera_capture_frame(uint8_t * p_yuv422_buffer, size_t bytes)
{
    return camera_capture_frame_timeout(p_yuv422_buffer,
                                        bytes,
                                        APP_CAMERA_CAPTURE_TIMEOUT_MS,
                                        APP_CAMERA_CAPTURE_RETRIES);
}

fsp_err_t camera_capture_frame_timeout(uint8_t * p_yuv422_buffer, size_t bytes, uint32_t timeout_ms, uint32_t retries)
{
    if ((NULL == p_yuv422_buffer) || (bytes < APP_CAMERA_YUV422_BYTES) || (!framebuffer_is_aligned_64(p_yuv422_buffer)))
    {
        return FSP_ERR_ASSERTION;
    }

    if (NULL == g_ceu_frame_done_sem)
    {
        g_ceu_frame_done_sem = xSemaphoreCreateBinaryStatic(&g_ceu_frame_done_sem_memory);
    }

    if (NULL == g_ceu_frame_done_sem)
    {
        return FSP_ERR_OUT_OF_MEMORY;
    }

    uint32_t const capture_retries = (0U == retries) ? 1U : retries;
    TickType_t const timeout_ticks = pdMS_TO_TICKS((0U == timeout_ms) ? 1U : timeout_ms);

    for (uint32_t attempt = 0U; attempt < capture_retries; attempt++)
    {
        if (!g_ceu_open)
        {
            fsp_err_t open_err = R_CEU_Open(&g_ceu0_ctrl, &g_ceu0_cfg);
            if (FSP_SUCCESS != open_err)
            {
                g_ceu_capture_last_error = (int) open_err;
                return open_err;
            }
            g_ceu_open = true;
        }

        (void) xSemaphoreTake(g_ceu_frame_done_sem, 0);
        framebuffer_cache_invalidate(p_yuv422_buffer, bytes);

        fsp_err_t err = R_CEU_CaptureStart(&g_ceu0_ctrl, p_yuv422_buffer);
        if (FSP_SUCCESS != err)
        {
            g_ceu_capture_last_error = (int) err;
            return err;
        }

        if (pdTRUE == xSemaphoreTake(g_ceu_frame_done_sem, timeout_ticks))
        {
            framebuffer_cache_invalidate(p_yuv422_buffer, bytes);
            g_ceu_capture_last_error = 0;
            return FSP_SUCCESS;
        }

        g_ceu_capture_timeout_count++;
        g_ceu_capture_retry_count = attempt + 1U;
        g_ceu_capture_last_error = (int) FSP_ERR_TIMEOUT;

        if (g_ceu_open)
        {
            (void) R_CEU_Close(&g_ceu0_ctrl);
            g_ceu_open = false;
        }

        R_BSP_SoftwareDelay(50, BSP_DELAY_UNITS_MILLISECONDS);
    }

    return FSP_ERR_TIMEOUT;
}

uint8_t * camera_get_yuv422_buffer(void)
{
    return g_camera_yuv422;
}

static fsp_err_t ov5640_xclk_start(void)
{
#if OV5640_USE_EXTERNAL_XCLK
    if (!g_xclk_started)
    {
        fsp_err_t err = R_GPT_Open(&g_timer_camera_xclk_ctrl, &g_timer_camera_xclk_cfg);
        g_ov5640_xclk_open_ret = (int) err;
        if ((FSP_SUCCESS != err) && (FSP_ERR_ALREADY_OPEN != err))
        {
            return err;
        }

        err = R_GPT_Start(&g_timer_camera_xclk_ctrl);
        g_ov5640_xclk_start_ret = (int) err;
        if (FSP_SUCCESS != err)
        {
            return err;
        }

        g_xclk_started = true;
    }

    return FSP_SUCCESS;
#else
    g_ov5640_xclk_open_ret = 0;
    g_ov5640_xclk_start_ret = 0;
    g_xclk_started = true;
    return FSP_SUCCESS;
#endif
}

static fsp_err_t ov5640_af_diagnostic(void)
{
    uint8_t value = 0U;
    fsp_err_t err = ov5640_read_reg16_8(OV5640_REG_AF_CMD, &value);
    if (FSP_SUCCESS != err)
    {
        g_ov5640_af_diag_ret = (int) err;
        return err;
    }
    g_ov5640_af_cmd = value;

    err = ov5640_read_reg16_8(OV5640_REG_AF_CMD_ACK, &value);
    if (FSP_SUCCESS != err)
    {
        g_ov5640_af_diag_ret = (int) err;
        return err;
    }
    g_ov5640_af_cmd_ack = value;

    err = ov5640_read_reg16_8(OV5640_REG_AF_FW_STATUS, &value);
    if (FSP_SUCCESS != err)
    {
        g_ov5640_af_diag_ret = (int) err;
        return err;
    }
    g_ov5640_af_fw_status = value;

    err = ov5640_read_reg16_8(OV5640_REG_SYS_CTRL0, &value);
    if (FSP_SUCCESS != err)
    {
        g_ov5640_af_diag_ret = (int) err;
        return err;
    }
    g_ov5640_af_sys_ctrl0 = value;

    err = ov5640_read_reg16_8(OV5640_REG_CLK_ENABLE1, &value);
    if (FSP_SUCCESS != err)
    {
        g_ov5640_af_diag_ret = (int) err;
        return err;
    }
    g_ov5640_af_clk_enable1 = value;
    g_ov5640_af_diag_ret = 0;
    return FSP_SUCCESS;
}

#if APP_CAMERA_OV5640_AF_LOAD_ON_BOOT
static fsp_err_t ov5640_af_load_firmware(void)
{
    g_ov5640_af_firmware_size = OV5640_AF_FIRMWARE_SIZE;
    g_ov5640_af_load_poll_count = 0U;

    fsp_err_t err = ov5640_write_reg16_8(OV5640_REG_SYS_CTRL0, 0x20U);
    if (FSP_SUCCESS != err)
    {
        g_ov5640_af_load_ret = (int) err;
        return err;
    }

    for (uint32_t i = 0U; i < OV5640_AF_FIRMWARE_SIZE; i++)
    {
        err = ov5640_write_reg16_8((uint16_t) (OV5640_REG_AF_FW_START + i), g_ov5640_af_firmware[i]);
        if (FSP_SUCCESS != err)
        {
            g_ov5640_af_load_ret = (int) err;
            return err;
        }
    }

    static uint16_t const af_cmd_regs[] =
    {
        OV5640_REG_AF_CMD,
        OV5640_REG_AF_CMD_ACK,
        OV5640_REG_AF_PARA0,
        OV5640_REG_AF_PARA1,
        OV5640_REG_AF_PARA2,
        OV5640_REG_AF_PARA3,
        OV5640_REG_AF_PARA4,
    };

    for (uint32_t i = 0U; i < (sizeof(af_cmd_regs) / sizeof(af_cmd_regs[0])); i++)
    {
        err = ov5640_write_reg16_8(af_cmd_regs[i], 0x00U);
        if (FSP_SUCCESS != err)
        {
            g_ov5640_af_load_ret = (int) err;
            return err;
        }
    }

    err = ov5640_write_reg16_8(OV5640_REG_AF_FW_STATUS, OV5640_AF_STATUS_FIRMWARE);
    if (FSP_SUCCESS != err)
    {
        g_ov5640_af_load_ret = (int) err;
        return err;
    }

    err = ov5640_write_reg16_8(OV5640_REG_SYS_CTRL0, 0x00U);
    if (FSP_SUCCESS != err)
    {
        g_ov5640_af_load_ret = (int) err;
        return err;
    }

    uint8_t status = 0U;
    uint32_t const max_polls = APP_CAMERA_OV5640_AF_TIMEOUT_MS / 5U;
    for (uint32_t i = 0U; i < max_polls; i++)
    {
        g_ov5640_af_load_poll_count = i + 1U;
        R_BSP_SoftwareDelay(5, BSP_DELAY_UNITS_MILLISECONDS);

        err = ov5640_read_reg16_8(OV5640_REG_AF_FW_STATUS, &status);
        if (FSP_SUCCESS != err)
        {
            g_ov5640_af_load_ret = (int) err;
            return err;
        }

        g_ov5640_af_fw_status = status;
        if (OV5640_AF_STATUS_IDLE == status)
        {
            g_ov5640_af_load_ret = 0;
            return FSP_SUCCESS;
        }
    }

    g_ov5640_af_load_ret = -3;
    return FSP_ERR_TIMEOUT;
}
#endif

static fsp_err_t ov5640_af_trigger_single(void)
{
    g_ov5640_af_poll_count = 0U;

    if (OV5640_AF_STATUS_IDLE != g_ov5640_af_fw_status)
    {
        fsp_err_t diag_err = ov5640_af_diagnostic();
        if (FSP_SUCCESS != diag_err)
        {
            g_ov5640_af_trigger_ret = (int) diag_err;
            return diag_err;
        }
    }

    if ((0U == g_ov5640_af_fw_status) || (OV5640_AF_STATUS_FIRMWARE == g_ov5640_af_fw_status))
    {
        g_ov5640_af_trigger_ret = -2;
        return FSP_ERR_NOT_OPEN;
    }

    fsp_err_t err = ov5640_write_reg16_8(OV5640_REG_AF_CMD, OV5640_AF_CMD_SINGLE);
    if (FSP_SUCCESS != err)
    {
        g_ov5640_af_trigger_ret = (int) err;
        return err;
    }

    uint8_t status = 0U;
    uint32_t const max_polls = APP_CAMERA_OV5640_AF_TIMEOUT_MS / 50U;
    for (uint32_t i = 0U; i < max_polls; i++)
    {
        g_ov5640_af_poll_count = i + 1U;
        R_BSP_SoftwareDelay(50, BSP_DELAY_UNITS_MILLISECONDS);

        err = ov5640_read_reg16_8(OV5640_REG_AF_FW_STATUS, &status);
        if (FSP_SUCCESS != err)
        {
            g_ov5640_af_trigger_ret = (int) err;
            return err;
        }

        g_ov5640_af_fw_status = status;
        if (OV5640_AF_STATUS_FOCUSED == status)
        {
            g_ov5640_af_trigger_ret = 0;
            return FSP_SUCCESS;
        }
    }

    g_ov5640_af_trigger_ret = -3;
    return FSP_ERR_TIMEOUT;
}

fsp_err_t ov5640_trigger_autofocus(void)
{
    return ov5640_af_trigger_single();
}

fsp_err_t ov5640_autofocus_start(void)
{
    g_ov5640_af_poll_count = 0U;

    if (OV5640_AF_STATUS_IDLE != g_ov5640_af_fw_status)
    {
        fsp_err_t diag_err = ov5640_af_diagnostic();
        if (FSP_SUCCESS != diag_err)
        {
            g_ov5640_af_trigger_ret = (int) diag_err;
            return diag_err;
        }
    }

    if ((0U == g_ov5640_af_fw_status) || (OV5640_AF_STATUS_FIRMWARE == g_ov5640_af_fw_status))
    {
        g_ov5640_af_trigger_ret = -2;
        return FSP_ERR_NOT_OPEN;
    }

    fsp_err_t err = ov5640_write_reg16_8(OV5640_REG_AF_CMD, OV5640_AF_CMD_SINGLE);
    g_ov5640_af_trigger_ret = (int) err;
    return err;
}

fsp_err_t ov5640_autofocus_poll(bool * p_focused)
{
    if (NULL == p_focused)
    {
        return FSP_ERR_ASSERTION;
    }

    *p_focused = false;

    uint8_t status = 0U;
    fsp_err_t err = ov5640_read_reg16_8(OV5640_REG_AF_FW_STATUS, &status);
    if (FSP_SUCCESS != err)
    {
        g_ov5640_af_trigger_ret = (int) err;
        return err;
    }

    g_ov5640_af_poll_count++;
    g_ov5640_af_fw_status = status;
    if (OV5640_AF_STATUS_FOCUSED == status)
    {
        *p_focused = true;
        g_ov5640_af_trigger_ret = 0;
    }

    return FSP_SUCCESS;
}

void g_ceu0_user_callback(capture_callback_args_t * p_args)
{
    if ((NULL != p_args) && (CEU_EVENT_FRAME_END == p_args->event) && (NULL != g_ceu_frame_done_sem))
    {
        BaseType_t context_switch = pdFALSE;
        (void) xSemaphoreGiveFromISR(g_ceu_frame_done_sem, &context_switch);
        portYIELD_FROM_ISR(context_switch);
    }
}

static fsp_err_t ov5640_i2c_open(void)
{
    fsp_err_t err = FSP_SUCCESS;

    if (!g_i2c_open)
    {
        if (NULL == g_i2c_event_group)
        {
            g_i2c_event_group = xEventGroupCreateStatic(&g_i2c_event_group_memory);
        }

        if (NULL == g_i2c_event_group)
        {
            return FSP_ERR_OUT_OF_MEMORY;
        }

        err = R_IIC_MASTER_Open(&g_i2c_master0_ctrl, &g_i2c_master0_cfg);
        g_ov5640_i2c_open_ret = (int) err;
        if ((FSP_SUCCESS != err) && (FSP_ERR_ALREADY_OPEN != err))
        {
            return err;
        }

        g_i2c_open = true;
    }

    err = R_IIC_MASTER_CallbackSet(&g_i2c_master0_ctrl, ov5640_i2c_callback, NULL, &g_i2c_callback_memory);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    return R_IIC_MASTER_SlaveAddressSet(&g_i2c_master0_ctrl, OV5640_I2C_ADDR_7BIT, I2C_MASTER_ADDR_MODE_7BIT);
}

static fsp_err_t ov5640_i2c_wait(i2c_master_event_t event)
{
    FSP_PARAMETER_NOT_USED(event);

    EventBits_t bits = xEventGroupWaitBits(g_i2c_event_group,
                                           OV5640_I2C_EVENT_DONE | OV5640_I2C_EVENT_ABORT,
                                           pdTRUE,
                                           pdFALSE,
                                           pdMS_TO_TICKS(OV5640_I2C_TIMEOUT_MS));
    if (0U != (bits & OV5640_I2C_EVENT_ABORT))
    {
        return FSP_ERR_ABORTED;
    }

    return (0U != (bits & OV5640_I2C_EVENT_DONE)) ? FSP_SUCCESS : FSP_ERR_TIMEOUT;
}

static fsp_err_t ov5640_write_table(ov5640_reg_t const * p_table)
{
    while (OV5640_REG_END != p_table->reg)
    {
        fsp_err_t err = ov5640_write_reg16_8(p_table->reg, p_table->value);
        if (FSP_SUCCESS != err)
        {
            return err;
        }

        p_table++;
    }

    return FSP_SUCCESS;
}

void ov5640_i2c_callback(i2c_master_callback_args_t * p_args)
{
    if ((NULL != p_args) && (NULL != g_i2c_event_group))
    {
        EventBits_t bits = 0;
        g_ov5640_i2c_last_event = (uint32_t) p_args->event;
        if (I2C_MASTER_EVENT_ABORTED == p_args->event)
        {
            bits = OV5640_I2C_EVENT_ABORT;
        }
        else if ((I2C_MASTER_EVENT_TX_COMPLETE == p_args->event) || (I2C_MASTER_EVENT_RX_COMPLETE == p_args->event))
        {
            bits = OV5640_I2C_EVENT_DONE;
        }

        if (0U != bits)
        {
            BaseType_t context_switch = pdFALSE;
            (void) xEventGroupSetBitsFromISR(g_i2c_event_group, bits, &context_switch);
            portYIELD_FROM_ISR(context_switch);
        }
    }
}
