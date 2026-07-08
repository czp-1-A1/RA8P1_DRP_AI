#include "collect/smell_collect.h"

#include "FreeRTOS.h"
#include "event_groups.h"
#include "hal_data.h"
#include "task.h"

#include <string.h>

#define SMELL_ADC_FULL_SCALE (4095.0f)
#define SMELL_ADC_REF_VOLTAGE (3.3f)
#define SHT40_CRC_INIT (0xFFU)
#define SHT40_CRC_POLY (0x31U)
#define SMELL_MQ136_PERIOD_MS (250U)
#define SMELL_ADC_SCAN_WAIT_MS (10U)
#define SMELL_ADC_CONTINUOUS_SETTLE_MS (2U)
#define SMELL_SHT40_PERIOD_MS (2000U)
#define SMELL_SHT40_MEASURE_WAIT_MS (10U)
#define SMELL_I2C_WAIT_MS (100U)
#define SMELL_MQ136_FILTER_NUMERATOR (3U)
#define SMELL_MQ136_FILTER_DENOMINATOR (4U)
#define SMELL_COLLECT_TASK_STACK_WORDS (4096U)
#define SMELL_I2C_DONE_BIT (1U << 0)
#define SMELL_I2C_ABORT_BIT (1U << 1)
#define SMELL_COLLECT_USE_HAL_ADC0 (1)
#define SMELL_I2C_INSTANCE g_i2c_master2

static smell_collect_result_t g_smell_result;
volatile smell_collect_result_t g_smell_debug_snapshot;
static bool g_smell_started;
static bool g_smell_adc_initialized;
static bool g_smell_adc_ready;
static bool g_smell_i2c_initialized;
static bool g_smell_i2c_ready;
static fsp_err_t g_smell_adc_error = FSP_ERR_NOT_OPEN;
static fsp_err_t g_smell_i2c_error = FSP_ERR_NOT_OPEN;
static StaticTask_t g_smell_task_memory;
static StackType_t g_smell_task_stack[SMELL_COLLECT_TASK_STACK_WORDS];
static EventGroupHandle_t g_smell_i2c_events;
static StaticEventGroup_t g_smell_i2c_events_memory;
static i2c_master_callback_args_t g_smell_i2c_callback_memory;

#if SMELL_COLLECT_USE_HAL_ADC0
#define SMELL_ADC0_INSTANCE g_adc_b_sensors
#else
static adc_b_instance_ctrl_t g_smell_adc0_ctrl;
static const adc_b_virtual_channel_cfg_t g_smell_adc0_vc_mq136_ch3 =
{ .channel_id = ADC_B_VIRTUAL_CHANNEL_0,
  .channel_cfg_bits.group = 1,
  .channel_cfg_bits.channel = ADC_CHANNEL_3,
  .channel_cfg_bits.differential = 0,
  .channel_cfg_bits.sample_table_id = ADC_B_SAMPLING_STATE_TABLE_0,
  .channel_control_a_bits.digital_filter_id = 0,
  .channel_control_a_bits.offset_table_id = ADC_B_USER_OFFSET_TABLE_SELECTION_DISABLED,
  .channel_control_a_bits.gain_table_id = ADC_B_USER_GAIN_TABLE_SELECTION_DISABLED,
  .channel_control_b_bits.addition_average_mode = ADC_B_ADD_AVERAGE_AVERAGE_ENABLE,
  .channel_control_b_bits.addition_average_count = ADC_B_ADD_AVERAGE_16,
  .channel_control_b_bits.compare_match_enable = 0,
  .channel_control_c_bits.limiter_clip_table_id = ADC_B_LIMIT_CLIP_TABLE_SELECTION_NONE,
  .channel_control_c_bits.channel_data_format = ADC_B_DATA_FORMAT_12_BIT,
  .channel_control_c_bits.data_is_unsigned = true, };
static const adc_b_virtual_channel_cfg_t * const g_smell_adc0_group0_vcs[] =
{
    &g_smell_adc0_vc_mq136_ch3,
};
static const adc_b_group_cfg_t g_smell_adc0_group0_cfg =
{ .scan_group_id = ADC_GROUP_ID_0,
  .converter_selection = ADC_B_UNIT_ID_0,
  .scan_group_enable = true,
  .virtual_channel_count = 1,
  .scan_end_interrupt_enable = false,
  .external_trigger_enable_mask = ADC_B_EXTERNAL_TRIGGER_NONE,
  .elc_trigger_enable_mask = (elc_peripheral_t) 0,
  .gpt_trigger_enable_mask = ADC_B_GPT_TRIGGER_NONE,
  .conversion_start_delay = 0,
  .self_diagnosis_mask = (ADC_B_SELF_DIAGNOSIS_DISABLED << R_ADC_B0_ADSGDCR0_DIAGVAL_Pos),
  .limit_clip_interrupt_enable = false,
  .p_virtual_channels = (adc_b_virtual_channel_cfg_t **) g_smell_adc0_group0_vcs, };
static const adc_b_group_cfg_t * const g_smell_adc0_groups[] = { &g_smell_adc0_group0_cfg };
static const adc_b_scan_cfg_t g_smell_adc0_scan_cfg =
{ .group_count = 1, .p_adc_groups = (adc_b_group_cfg_t **) g_smell_adc0_groups };
static const adc_b_isr_cfg_t g_smell_adc0_isr_cfg =
{ .calibration_end_ipl_adc_0 = 12,
  .calibration_end_ipl_adc_1 = 12,
  .limit_clip_ipl = BSP_IRQ_DISABLED,
  .conversion_error_ipl_adc_0 = BSP_IRQ_DISABLED,
  .conversion_error_ipl_adc_1 = BSP_IRQ_DISABLED,
  .overflow_error_ipl_adc_0 = BSP_IRQ_DISABLED,
  .overflow_error_ipl_adc_1 = BSP_IRQ_DISABLED,
  .scan_end_ipl_group_0 = BSP_IRQ_DISABLED,
  .scan_end_ipl_group_1 = BSP_IRQ_DISABLED,
  .scan_end_ipl_group_2 = BSP_IRQ_DISABLED,
  .scan_end_ipl_group_3 = BSP_IRQ_DISABLED,
  .scan_end_ipl_group_4 = BSP_IRQ_DISABLED,
  .scan_end_ipl_group_5 = BSP_IRQ_DISABLED,
  .scan_end_ipl_group_6 = BSP_IRQ_DISABLED,
  .scan_end_ipl_group_7 = BSP_IRQ_DISABLED,
  .scan_end_ipl_group_8 = BSP_IRQ_DISABLED,
  .scan_end_ipl_group_5678 = BSP_IRQ_DISABLED,
  .fifo_overflow_ipl = BSP_IRQ_DISABLED,
  .fifo_read_ipl_group_0 = BSP_IRQ_DISABLED,
  .fifo_read_ipl_group_1 = BSP_IRQ_DISABLED,
  .fifo_read_ipl_group_2 = BSP_IRQ_DISABLED,
  .fifo_read_ipl_group_3 = BSP_IRQ_DISABLED,
  .fifo_read_ipl_group_4 = BSP_IRQ_DISABLED,
  .fifo_read_ipl_group_5 = BSP_IRQ_DISABLED,
  .fifo_read_ipl_group_6 = BSP_IRQ_DISABLED,
  .fifo_read_ipl_group_7 = BSP_IRQ_DISABLED,
  .fifo_read_ipl_group_8 = BSP_IRQ_DISABLED,
  .fifo_read_ipl_group_5678 = BSP_IRQ_DISABLED,
  .calibration_end_irq_adc_0 = VECTOR_NUMBER_ADC_CALEND0,
  .calibration_end_irq_adc_1 = VECTOR_NUMBER_ADC_CALEND1,
  .limit_clip_irq = FSP_INVALID_VECTOR,
  .conversion_error_irq_adc_0 = FSP_INVALID_VECTOR,
  .conversion_error_irq_adc_1 = FSP_INVALID_VECTOR,
  .overflow_error_irq_adc_0 = FSP_INVALID_VECTOR,
  .overflow_error_irq_adc_1 = FSP_INVALID_VECTOR,
  .scan_end_irq_group_0 = FSP_INVALID_VECTOR,
  .scan_end_irq_group_1 = FSP_INVALID_VECTOR,
  .scan_end_irq_group_2 = FSP_INVALID_VECTOR,
  .scan_end_irq_group_3 = FSP_INVALID_VECTOR,
  .scan_end_irq_group_4 = FSP_INVALID_VECTOR,
  .scan_end_irq_group_5 = FSP_INVALID_VECTOR,
  .scan_end_irq_group_6 = FSP_INVALID_VECTOR,
  .scan_end_irq_group_7 = FSP_INVALID_VECTOR,
  .scan_end_irq_group_8 = FSP_INVALID_VECTOR,
  .scan_end_irq_group_5678 = FSP_INVALID_VECTOR,
  .fifo_overflow_irq = FSP_INVALID_VECTOR,
  .fifo_read_irq_group_0 = FSP_INVALID_VECTOR,
  .fifo_read_irq_group_1 = FSP_INVALID_VECTOR,
  .fifo_read_irq_group_2 = FSP_INVALID_VECTOR,
  .fifo_read_irq_group_3 = FSP_INVALID_VECTOR,
  .fifo_read_irq_group_4 = FSP_INVALID_VECTOR,
  .fifo_read_irq_group_5 = FSP_INVALID_VECTOR,
  .fifo_read_irq_group_6 = FSP_INVALID_VECTOR,
  .fifo_read_irq_group_7 = FSP_INVALID_VECTOR,
  .fifo_read_irq_group_8 = FSP_INVALID_VECTOR,
  .fifo_read_irq_group_5678 = FSP_INVALID_VECTOR, };
static const adc_b_extended_cfg_t g_smell_adc0_extend =
{ .clock_control_data = ((ADC_B_CLOCK_SOURCE_ADC << R_ADC_B0_ADCLKCR_CLKSEL_Pos) |
                         (ADC_B_CLOCK_DIV_4 << R_ADC_B0_ADCLKCR_DIVR_Pos)),
  .sync_operation_control = (((1U) << R_ADC_B0_ADSYCR_ADSYDIS0_Pos) |
                             ((1U) << R_ADC_B0_ADSYCR_ADSYDIS1_Pos) |
                             (100U << R_ADC_B0_ADSYCR_ADSYCYC_Pos)),
  .adc_b_converter_mode[0] = { .mode = ADC_B_CONVERTER_MODE_SINGLE_SCAN, .method = ADC_B_CONVERSION_METHOD_SAR },
  .adc_b_converter_mode[1] = { .mode = ADC_B_CONVERTER_MODE_SINGLE_SCAN, .method = ADC_B_CONVERSION_METHOD_SAR },
  .converter_selection_0 = (1U << R_ADC_B0_ADSGCR0_SGADS0_Pos),
  .converter_selection_1 = 0,
  .converter_selection_2 = 0,
  .fifo_enable_mask = 0,
  .fifo_interrupt_enable_mask = 0,
  .calibration_adc_state = ((95U << R_ADC_B0_ADCALSTCR_CALADSST_Pos) | (5U << R_ADC_B0_ADCALSTCR_CALADCST_Pos)),
  .calibration_sample_and_hold = ((95U << R_ADC_B0_ADCALSHCR_CALSHSST_Pos) | (5U << R_ADC_B0_ADCALSHCR_CALSHHST_Pos)),
  .p_isr_cfg = &g_smell_adc0_isr_cfg,
  .sampling_state_tables =
  { ((95U << R_ADC_B0_ADSSTR0_SST0_Pos) | (95U << R_ADC_B0_ADSSTR0_SST1_Pos)),
    ((95U << R_ADC_B0_ADSSTR1_SST2_Pos) | (95U << R_ADC_B0_ADSSTR1_SST3_Pos)),
    ((95U << R_ADC_B0_ADSSTR2_SST4_Pos) | (95U << R_ADC_B0_ADSSTR2_SST5_Pos)),
    ((95U << R_ADC_B0_ADSSTR3_SST6_Pos) | (95U << R_ADC_B0_ADSSTR3_SST7_Pos)),
    ((95U << R_ADC_B0_ADSSTR4_SST8_Pos) | (95U << R_ADC_B0_ADSSTR4_SST9_Pos)),
    ((95U << R_ADC_B0_ADSSTR5_SST10_Pos) | (95U << R_ADC_B0_ADSSTR5_SST11_Pos)),
    ((95U << R_ADC_B0_ADSSTR6_SST12_Pos) | (95U << R_ADC_B0_ADSSTR6_SST13_Pos)),
    ((95U << R_ADC_B0_ADSSTR7_SST14_Pos) | (95U << R_ADC_B0_ADSSTR7_SST15_Pos)), },
  .sample_and_hold_enable_mask = ADC_B_SAMPLE_AND_HOLD_MASK_NONE,
  .sample_and_hold_config_012 = ((95U << R_ADC_B0_ADSHSTR1_SHSST_Pos) | (5U << R_ADC_B0_ADSHSTR0_SHHST_Pos)),
  .sample_and_hold_config_456 = ((95U << R_ADC_B0_ADSHSTR1_SHSST_Pos) | (5U << R_ADC_B0_ADSHSTR1_SHHST_Pos)),
  .conversion_state = ((25U << R_ADC_B0_ADCNVSTR_CST0_Pos) | (25U << R_ADC_B0_ADCNVSTR_CST1_Pos)),
  .user_offset_tables = { 0, 0, 0, 0, 0, 0, 0, 0 },
  .user_gain_tables =
  { (1U << R_ADC_B0_ADUGTR0_UGAINI_Pos), (1U << R_ADC_B0_ADUGTR1_UGAINI_Pos),
    (1U << R_ADC_B0_ADUGTR2_UGAINI_Pos), (1U << R_ADC_B0_ADUGTR3_UGAINI_Pos),
    (1U << R_ADC_B0_ADUGTR4_UGAINI_Pos), (1U << R_ADC_B0_ADUGTR5_UGAINI_Pos),
    (1U << R_ADC_B0_ADUGTR6_UGAINI_Pos), (1U << R_ADC_B0_ADUGTR7_UGAINI_Pos), },
  .limiter_clip_interrupt_enable_mask = 0,
  .limiter_clip_tables = { 0, 0, 0, 0, 0, 0, 0, 0 },
  .pga_gain =
  { ADC_B_PGA_GAIN_DISABLED, ADC_B_PGA_GAIN_DISABLED, ADC_B_PGA_GAIN_DISABLED, ADC_B_PGA_GAIN_DISABLED }, };
static const adc_cfg_t g_smell_adc0_cfg =
{ .unit = 0xFFFC,
  .mode = (adc_mode_t) 0,
  .resolution = (adc_resolution_t) 0,
  .alignment = ADC_ALIGNMENT_RIGHT,
  .trigger = (adc_trigger_t) 0,
  .p_callback = NULL,
  .p_context = NULL,
  .p_extend = &g_smell_adc0_extend,
  .scan_end_irq = FSP_INVALID_VECTOR,
  .scan_end_ipl = BSP_IRQ_DISABLED,
  .scan_end_b_irq = FSP_INVALID_VECTOR,
  .scan_end_b_ipl = BSP_IRQ_DISABLED, };
static const adc_instance_t g_smell_adc0 =
{ .p_ctrl = &g_smell_adc0_ctrl, .p_cfg = &g_smell_adc0_cfg, .p_channel_cfg = &g_smell_adc0_scan_cfg, .p_api = &g_adc_on_adc_b };
#define SMELL_ADC0_INSTANCE g_smell_adc0
#endif

static bool smell_adc_is_continuous_scan(void)
{
    adc_b_extended_cfg_t const * const p_extend = (adc_b_extended_cfg_t const *) SMELL_ADC0_INSTANCE.p_cfg->p_extend;

    return (NULL != p_extend) &&
           (ADC_B_CONVERTER_MODE_CONTINUOUS_SCAN == p_extend->adc_b_converter_mode[0].mode);
}

static void smell_collect_task(void * p_context);
static void smell_collect_debug_snapshot_update(void);
static fsp_err_t smell_adc_init(void);
static void smell_adc_sample(void);
static bool smell_adc_read_once(uint16_t * p_raw, fsp_err_t * p_read_error);
static void smell_collect_set_mq136_probe(uint16_t raw, bool valid);
static void smell_collect_set_mq136_sample(uint16_t raw, uint8_t adc_channel);
static fsp_err_t smell_i2c_init(void);
static void smell_sht40_sample(void);
static fsp_err_t smell_i2c_wait(i2c_master_event_t event);
static void smell_i2c_callback(i2c_master_callback_args_t * p_args);
static void smell_result_set_adc_state(fsp_err_t err, bool ready);
static void smell_result_set_i2c_state(fsp_err_t err, bool ready);
static uint32_t smell_now_ms(void);
static uint8_t sht40_crc8(uint8_t const * p_data, uint32_t len);

static void smell_collect_debug_snapshot_update(void)
{
    g_smell_debug_snapshot = g_smell_result;
}

void smell_collect_init(void)
{
    taskENTER_CRITICAL();
    memset(&g_smell_result, 0, sizeof(g_smell_result));
    g_smell_result.adc_error = (int32_t) g_smell_adc_error;
    g_smell_result.last_read_error = (int32_t) g_smell_adc_error;
    g_smell_result.iic_error = (int32_t) g_smell_i2c_error;
    g_smell_result.running = g_smell_started;
    g_smell_result.adc_ready = g_smell_adc_ready;
    g_smell_result.iic_ready = g_smell_i2c_ready;
    smell_collect_debug_snapshot_update();
    taskEXIT_CRITICAL();
}

fsp_err_t smell_collect_start(void)
{
    if (g_smell_started)
    {
        return FSP_SUCCESS;
    }

    smell_collect_init();
    g_smell_i2c_events = xEventGroupCreateStatic(&g_smell_i2c_events_memory);
    if (NULL == g_smell_i2c_events)
    {
        return FSP_ERR_OUT_OF_MEMORY;
    }

    TaskHandle_t const task = xTaskCreateStatic(smell_collect_task,
                                                "smell",
                                                SMELL_COLLECT_TASK_STACK_WORDS,
                                                NULL,
                                                tskIDLE_PRIORITY + 2,
                                                g_smell_task_stack,
                                                &g_smell_task_memory);
    if (NULL == task)
    {
        return FSP_ERR_OUT_OF_MEMORY;
    }

    g_smell_started = true;
    taskENTER_CRITICAL();
    g_smell_result.running = true;
    smell_collect_debug_snapshot_update();
    taskEXIT_CRITICAL();
    return FSP_SUCCESS;
}

void smell_collect_set_mq136_raw(uint16_t raw)
{
    smell_collect_set_mq136_sample(raw, ADC_CHANNEL_3);
}

static void smell_collect_set_mq136_sample(uint16_t raw, uint8_t adc_channel)
{
    uint32_t const now_ms = smell_now_ms();
    uint32_t filtered;
    uint32_t voltage_mv;

    taskENTER_CRITICAL();
    if (g_smell_result.mq136_valid)
    {
        filtered = (((uint32_t) g_smell_result.mq136_raw_filtered * SMELL_MQ136_FILTER_NUMERATOR) + raw +
                    (SMELL_MQ136_FILTER_DENOMINATOR / 2U)) / SMELL_MQ136_FILTER_DENOMINATOR;
    }
    else
    {
        filtered = raw;
    }
    if (filtered > 4095U)
    {
        filtered = 4095U;
    }
    voltage_mv = (filtered * 3300U + 2047U) / 4095U;

    g_smell_result.mq136_raw = raw;
    g_smell_result.mq136_raw_filtered = (uint16_t) filtered;
    g_smell_result.mq136_voltage = ((float) filtered * SMELL_ADC_REF_VOLTAGE) / SMELL_ADC_FULL_SCALE;
    g_smell_result.mq136_voltage_mv = voltage_mv;
    g_smell_result.mq136_valid = true;
    g_smell_result.adc_ready = true;
    g_smell_result.mq136_adc_channel = adc_channel;
    g_smell_result.mq136_sample_count++;
    g_smell_result.last_update_ms = now_ms;
    smell_collect_debug_snapshot_update();
    taskEXIT_CRITICAL();
}

static void smell_collect_set_mq136_probe(uint16_t raw, bool valid)
{
    taskENTER_CRITICAL();
    g_smell_result.mq136_probe_raw[0] = raw;
    g_smell_result.mq136_probe_raw[1] = 0U;
    g_smell_result.mq136_probe_raw[2] = 0U;
    g_smell_result.mq136_probe_valid_mask = valid ? 1U : 0U;
    smell_collect_debug_snapshot_update();
    taskEXIT_CRITICAL();
}

bool smell_collect_decode_sht40(uint8_t const data[6], float * p_temperature_c, float * p_humidity_rh)
{
    uint16_t raw_temp;
    uint16_t raw_humidity;
    float humidity;

    if ((NULL == data) || (NULL == p_temperature_c) || (NULL == p_humidity_rh))
    {
        return false;
    }
    if ((sht40_crc8(&data[0], 2U) != data[2]) || (sht40_crc8(&data[3], 2U) != data[5]))
    {
        return false;
    }

    raw_temp = (uint16_t) (((uint16_t) data[0] << 8U) | data[1]);
    raw_humidity = (uint16_t) (((uint16_t) data[3] << 8U) | data[4]);
    *p_temperature_c = -45.0f + (175.0f * (float) raw_temp / 65535.0f);
    humidity = -6.0f + (125.0f * (float) raw_humidity / 65535.0f);
    if (humidity < 0.0f)
    {
        humidity = 0.0f;
    }
    else if (humidity > 100.0f)
    {
        humidity = 100.0f;
    }
    *p_humidity_rh = humidity;
    return true;
}

void smell_collect_set_sht40_measurement(float temperature_c, float humidity_rh)
{
    uint32_t const now_ms = smell_now_ms();

    taskENTER_CRITICAL();
    g_smell_result.temperature_c = temperature_c;
    g_smell_result.humidity_rh = humidity_rh;
    g_smell_result.sht40_valid = true;
    g_smell_result.iic_ready = true;
    g_smell_result.sht40_sample_count++;
    g_smell_result.last_sht40_update_ms = now_ms;
    smell_collect_debug_snapshot_update();
    taskEXIT_CRITICAL();
}

void smell_collect_result_get(smell_collect_result_t * p_result)
{
    if (NULL == p_result)
    {
        return;
    }

    taskENTER_CRITICAL();
    *p_result = g_smell_result;
    smell_collect_debug_snapshot_update();
    taskEXIT_CRITICAL();
}

static void smell_collect_task(void * p_context)
{
    uint32_t last_mq136_ms = 0U;
    uint32_t last_sht40_ms = 0U;
    FSP_PARAMETER_NOT_USED(p_context);

    (void) smell_adc_init();
    (void) smell_i2c_init();

    while (true)
    {
        uint32_t const now_ms = smell_now_ms();
        if ((0U == last_mq136_ms) || ((now_ms - last_mq136_ms) >= SMELL_MQ136_PERIOD_MS))
        {
            last_mq136_ms = now_ms;
            smell_adc_sample();
        }
        if ((0U == last_sht40_ms) || ((now_ms - last_sht40_ms) >= SMELL_SHT40_PERIOD_MS))
        {
            last_sht40_ms = now_ms;
            smell_sht40_sample();
        }
        vTaskDelay(pdMS_TO_TICKS(25U));
    }
}

static fsp_err_t smell_adc_init(void)
{
    adc_status_t status;
    uint32_t timeout;

    if (g_smell_adc_ready)
    {
        return FSP_SUCCESS;
    }

    if (g_smell_adc_initialized)
    {
        /* Retry: reset and re-open from scratch. */
        g_smell_adc_initialized = false;
    }

    g_smell_adc_initialized = true;
    g_smell_adc_ready = false;

    g_smell_adc_error = R_IOPORT_PinCfg(&g_ioport_ctrl, BSP_IO_PORT_00_PIN_03, IOPORT_CFG_ANALOG_ENABLE);
    if (FSP_SUCCESS != g_smell_adc_error)
    {
        g_smell_adc_initialized = false;
        smell_result_set_adc_state(g_smell_adc_error, false);
        return g_smell_adc_error;
    }
    g_smell_adc_error = SMELL_ADC0_INSTANCE.p_api->open(SMELL_ADC0_INSTANCE.p_ctrl, SMELL_ADC0_INSTANCE.p_cfg);
    if (FSP_SUCCESS != g_smell_adc_error)
    {
        g_smell_adc_initialized = false;
        smell_result_set_adc_state(g_smell_adc_error, false);
        return g_smell_adc_error;
    }
    g_smell_adc_error = SMELL_ADC0_INSTANCE.p_api->scanCfg(SMELL_ADC0_INSTANCE.p_ctrl, SMELL_ADC0_INSTANCE.p_channel_cfg);
    if (FSP_SUCCESS != g_smell_adc_error)
    {
        g_smell_adc_initialized = false;
        smell_result_set_adc_state(g_smell_adc_error, false);
        return g_smell_adc_error;
    }
    g_smell_adc_error = SMELL_ADC0_INSTANCE.p_api->calibrate(SMELL_ADC0_INSTANCE.p_ctrl, NULL);
    if (FSP_SUCCESS != g_smell_adc_error)
    {
        g_smell_adc_initialized = false;
        smell_result_set_adc_state(g_smell_adc_error, false);
        return g_smell_adc_error;
    }

    for (timeout = 0U; timeout < 500U; timeout++)
    {
        g_smell_adc_error = SMELL_ADC0_INSTANCE.p_api->scanStatusGet(SMELL_ADC0_INSTANCE.p_ctrl, &status);
        if (FSP_SUCCESS != g_smell_adc_error)
        {
            g_smell_adc_initialized = false;
            smell_result_set_adc_state(g_smell_adc_error, false);
            return g_smell_adc_error;
        }
        if (ADC_STATE_CALIBRATION_IN_PROGRESS != status.state)
        {
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(2));
    }
    if (500U == timeout)
    {
        g_smell_adc_initialized = false;
        g_smell_adc_error = FSP_ERR_TIMEOUT;
        smell_result_set_adc_state(g_smell_adc_error, false);
        return g_smell_adc_error;
    }

    g_smell_adc_ready = true;
    smell_result_set_adc_state(FSP_SUCCESS, true);
    return FSP_SUCCESS;
}

static void smell_adc_sample(void)
{
    uint16_t discard_raw = 0U;
    uint16_t raw = 0U;
    fsp_err_t read_error;
    fsp_err_t discard_error;

    if (!g_smell_adc_ready)
    {
        (void) smell_adc_init();
        return;
    }

    if (!smell_adc_read_once(&discard_raw, &discard_error))
    {
        return;
    }

    if ((FSP_SUCCESS != discard_error) && (FSP_ERR_INVALID_DATA != discard_error))
    {
        g_smell_adc_error = discard_error;
        smell_collect_set_mq136_probe(0U, false);
        smell_result_set_adc_state(g_smell_adc_error, true);
        return;
    }

    if (!smell_adc_read_once(&raw, &read_error))
    {
        return;
    }

    if ((FSP_SUCCESS == read_error) || (FSP_ERR_INVALID_DATA == read_error))
    {
        g_smell_adc_error = read_error;
        smell_collect_set_mq136_probe(raw, true);
        smell_result_set_adc_state(read_error, true);
        smell_collect_set_mq136_sample(raw, ADC_CHANNEL_3);
    }
    else
    {
        g_smell_adc_error = read_error;
        smell_collect_set_mq136_probe(0U, false);
        smell_result_set_adc_state(g_smell_adc_error, true);
    }
}

static bool smell_adc_read_once(uint16_t * p_raw, fsp_err_t * p_read_error)
{
    adc_status_t status;
    uint32_t timeout;
    bool const continuous_scan = smell_adc_is_continuous_scan();

    if ((NULL == p_raw) || (NULL == p_read_error))
    {
        return false;
    }

    g_smell_adc_error = SMELL_ADC0_INSTANCE.p_api->scanGroupStart(SMELL_ADC0_INSTANCE.p_ctrl, ADC_GROUP_MASK_0);
    if (FSP_SUCCESS != g_smell_adc_error)
    {
        smell_result_set_adc_state(g_smell_adc_error, false);
        return false;
    }

    if (continuous_scan)
    {
        vTaskDelay(pdMS_TO_TICKS(SMELL_ADC_CONTINUOUS_SETTLE_MS));
        *p_read_error = SMELL_ADC0_INSTANCE.p_api->read(SMELL_ADC0_INSTANCE.p_ctrl, ADC_CHANNEL_3, p_raw);
        return true;
    }

    for (timeout = 0U; timeout < SMELL_ADC_SCAN_WAIT_MS; timeout++)
    {
        g_smell_adc_error = SMELL_ADC0_INSTANCE.p_api->scanStatusGet(SMELL_ADC0_INSTANCE.p_ctrl, &status);
        if (FSP_SUCCESS != g_smell_adc_error)
        {
            smell_result_set_adc_state(g_smell_adc_error, true);
            return false;
        }
        if (ADC_STATE_SCAN_IN_PROGRESS != status.state)
        {
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(1U));
    }

    if (SMELL_ADC_SCAN_WAIT_MS == timeout)
    {
        g_smell_adc_error = FSP_ERR_TIMEOUT;
        smell_collect_set_mq136_probe(0U, false);
        smell_result_set_adc_state(g_smell_adc_error, true);
        return false;
    }

    *p_read_error = SMELL_ADC0_INSTANCE.p_api->read(SMELL_ADC0_INSTANCE.p_ctrl, ADC_CHANNEL_3, p_raw);
    return true;
}

static fsp_err_t smell_i2c_init(void)
{
    if (g_smell_i2c_ready)
    {
        return FSP_SUCCESS;
    }

    /* Allow retry after previous failure. */
    if (g_smell_i2c_initialized)
    {
        g_smell_i2c_initialized = false;
    }

    g_smell_i2c_initialized = true;
    g_smell_i2c_ready = false;
    g_smell_i2c_error = SMELL_I2C_INSTANCE.p_api->open(SMELL_I2C_INSTANCE.p_ctrl, SMELL_I2C_INSTANCE.p_cfg);
    if (FSP_SUCCESS != g_smell_i2c_error)
    {
        smell_result_set_i2c_state(g_smell_i2c_error, false);
        return g_smell_i2c_error;
    }
    g_smell_i2c_error = SMELL_I2C_INSTANCE.p_api->callbackSet(SMELL_I2C_INSTANCE.p_ctrl,
                                                              smell_i2c_callback,
                                                              NULL,
                                                              &g_smell_i2c_callback_memory);
    if (FSP_SUCCESS != g_smell_i2c_error)
    {
        smell_result_set_i2c_state(g_smell_i2c_error, false);
        return g_smell_i2c_error;
    }
    g_smell_i2c_error = SMELL_I2C_INSTANCE.p_api->slaveAddressSet(SMELL_I2C_INSTANCE.p_ctrl,
                                                                  SMELL_COLLECT_SHT40_ADDRESS_7BIT,
                                                                  I2C_MASTER_ADDR_MODE_7BIT);
    if (FSP_SUCCESS != g_smell_i2c_error)
    {
        smell_result_set_i2c_state(g_smell_i2c_error, false);
        return g_smell_i2c_error;
    }

    g_smell_i2c_ready = true;
    smell_result_set_i2c_state(FSP_SUCCESS, true);
    return FSP_SUCCESS;
}

static void smell_sht40_sample(void)
{
    uint8_t cmd = SMELL_COLLECT_SHT40_CMD_MEASURE_HIGH_PREC;
    uint8_t data[6] = {0};
    float temperature_c = 0.0f;
    float humidity_rh = 0.0f;

    if (!g_smell_i2c_ready)
    {
        (void) smell_i2c_init();
        return;
    }

    (void) xEventGroupClearBits(g_smell_i2c_events, SMELL_I2C_DONE_BIT | SMELL_I2C_ABORT_BIT);
    g_smell_i2c_error = SMELL_I2C_INSTANCE.p_api->write(SMELL_I2C_INSTANCE.p_ctrl, &cmd, sizeof(cmd), false);
    if (FSP_SUCCESS == g_smell_i2c_error)
    {
        g_smell_i2c_error = smell_i2c_wait(I2C_MASTER_EVENT_TX_COMPLETE);
    }
    if (FSP_SUCCESS != g_smell_i2c_error)
    {
        taskENTER_CRITICAL();
        g_smell_result.sht40_valid = false;
        smell_collect_debug_snapshot_update();
        taskEXIT_CRITICAL();
        smell_result_set_i2c_state(g_smell_i2c_error, true);
        return;
    }

    vTaskDelay(pdMS_TO_TICKS(SMELL_SHT40_MEASURE_WAIT_MS));

    (void) xEventGroupClearBits(g_smell_i2c_events, SMELL_I2C_DONE_BIT | SMELL_I2C_ABORT_BIT);
    g_smell_i2c_error = SMELL_I2C_INSTANCE.p_api->read(SMELL_I2C_INSTANCE.p_ctrl, data, sizeof(data), false);
    if (FSP_SUCCESS == g_smell_i2c_error)
    {
        g_smell_i2c_error = smell_i2c_wait(I2C_MASTER_EVENT_RX_COMPLETE);
    }
    if (FSP_SUCCESS != g_smell_i2c_error)
    {
        taskENTER_CRITICAL();
        g_smell_result.sht40_valid = false;
        smell_collect_debug_snapshot_update();
        taskEXIT_CRITICAL();
        smell_result_set_i2c_state(g_smell_i2c_error, true);
        return;
    }

    if (smell_collect_decode_sht40(data, &temperature_c, &humidity_rh))
    {
        smell_collect_set_sht40_measurement(temperature_c, humidity_rh);
        smell_result_set_i2c_state(FSP_SUCCESS, true);
    }
    else
    {
        taskENTER_CRITICAL();
        g_smell_result.sht40_crc_error_count++;
        g_smell_result.sht40_valid = false;
        smell_collect_debug_snapshot_update();
        taskEXIT_CRITICAL();
        smell_result_set_i2c_state(FSP_ERR_INVALID_DATA, true);
    }
}

static fsp_err_t smell_i2c_wait(i2c_master_event_t event)
{
    EventBits_t const bits = xEventGroupWaitBits(g_smell_i2c_events,
                                                 SMELL_I2C_DONE_BIT | SMELL_I2C_ABORT_BIT,
                                                 pdTRUE,
                                                 pdFALSE,
                                                 pdMS_TO_TICKS(SMELL_I2C_WAIT_MS));
    if (0U != (bits & SMELL_I2C_ABORT_BIT))
    {
        return FSP_ERR_ABORTED;
    }
    if (0U == (bits & SMELL_I2C_DONE_BIT))
    {
        return FSP_ERR_TIMEOUT;
    }
    /* Accept any completion event; the DONE bit already confirms success. */
    FSP_PARAMETER_NOT_USED(event);
    return FSP_SUCCESS;
}

static void smell_i2c_callback(i2c_master_callback_args_t * p_args)
{
    BaseType_t context_switch = pdFALSE;

    if ((NULL == p_args) || (NULL == g_smell_i2c_events))
    {
        return;
    }
    g_smell_i2c_callback_memory = *p_args;
    if ((I2C_MASTER_EVENT_RX_COMPLETE == p_args->event) || (I2C_MASTER_EVENT_TX_COMPLETE == p_args->event))
    {
        (void) xEventGroupSetBitsFromISR(g_smell_i2c_events, SMELL_I2C_DONE_BIT, &context_switch);
    }
    else
    {
        (void) xEventGroupSetBitsFromISR(g_smell_i2c_events, SMELL_I2C_ABORT_BIT, &context_switch);
    }
    portYIELD_FROM_ISR(context_switch);
}

static void smell_result_set_adc_state(fsp_err_t err, bool ready)
{
    g_smell_adc_ready = ready;
    taskENTER_CRITICAL();
    g_smell_result.last_read_error = (int32_t) err;
    if (FSP_ERR_INVALID_DATA == err)
    {
        g_smell_result.adc_warning_count++;
        g_smell_result.adc_error = (int32_t) FSP_SUCCESS;
    }
    else
    {
        g_smell_result.adc_error = (int32_t) err;
    }
    g_smell_result.adc_ready = ready;
    smell_collect_debug_snapshot_update();
    taskEXIT_CRITICAL();
}

static void smell_result_set_i2c_state(fsp_err_t err, bool ready)
{
    g_smell_i2c_ready = ready;
    taskENTER_CRITICAL();
    g_smell_result.iic_error = (int32_t) err;
    g_smell_result.iic_ready = ready;
    smell_collect_debug_snapshot_update();
    taskEXIT_CRITICAL();
}

static uint32_t smell_now_ms(void)
{
    return (uint32_t) (xTaskGetTickCount() * portTICK_PERIOD_MS);
}

static uint8_t sht40_crc8(uint8_t const * p_data, uint32_t len)
{
    uint8_t crc = SHT40_CRC_INIT;

    for (uint32_t i = 0U; i < len; i++)
    {
        crc ^= p_data[i];
        for (uint32_t bit = 0U; bit < 8U; bit++)
        {
            if (0U != (crc & 0x80U))
            {
                crc = (uint8_t) (((uint32_t) crc << 1U) ^ SHT40_CRC_POLY);
            }
            else
            {
                crc <<= 1U;
            }
        }
    }
    return crc;
}
