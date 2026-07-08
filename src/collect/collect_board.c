#include "collect/collect_board.h"
#include "collect/pulse_collect.h"

static bool g_collect_pump_on;
static bool g_collect_valve_on;
static volatile bool g_collect_output_inhibited = true;

static volatile bool g_pulse_adc_initialized;
static volatile bool g_pulse_adc_running;
static volatile bool g_pulse_adc_scan_in_progress;
static volatile bool g_pulse_adc_latest_valid;
static volatile uint32_t g_pulse_adc_timer_count;
static volatile uint32_t g_pulse_adc_scan_start_count;
static volatile uint32_t g_pulse_adc_scan_done_count;
static volatile uint32_t g_pulse_adc_overrun_count;
static volatile uint32_t g_pulse_adc_read_error_count;
static volatile uint32_t g_pulse_adc_sample_sequence;
static volatile fsp_err_t g_pulse_adc_last_error = FSP_SUCCESS;
static volatile fsp_err_t g_pulse_adc_last_read_error = FSP_SUCCESS;
static collect_pulse_raw_sample_t g_pulse_adc_latest;
static collect_pulse_raw_sample_t g_pulse_adc_min;
static collect_pulse_raw_sample_t g_pulse_adc_max;
static adc_callback_args_t g_pulse_adc_callback_memory;

static void collect_board_write_pin(bsp_io_port_pin_t pin, bsp_io_level_t level)
{
    (void) R_IOPORT_PinWrite(&g_ioport_ctrl, pin, level);
}

static void collect_board_pulse_adc_pin_cfg(void)
{
    (void) R_IOPORT_PinCfg(&g_ioport_ctrl, BSP_IO_PORT_00_PIN_06, IOPORT_CFG_ANALOG_ENABLE);
    (void) R_IOPORT_PinCfg(&g_ioport_ctrl, BSP_IO_PORT_00_PIN_07, IOPORT_CFG_ANALOG_ENABLE);
    (void) R_IOPORT_PinCfg(&g_ioport_ctrl, BSP_IO_PORT_00_PIN_08, IOPORT_CFG_ANALOG_ENABLE);
    (void) R_IOPORT_PinCfg(&g_ioport_ctrl, BSP_IO_PORT_00_PIN_09, IOPORT_CFG_ANALOG_ENABLE);
}

static fsp_err_t collect_board_accept_already_open(fsp_err_t err)
{
    return (FSP_ERR_ALREADY_OPEN == err) ? FSP_SUCCESS : err;
}

static void collect_board_pulse_adc_range_reset(void)
{
    g_pulse_adc_min.cun = UINT16_MAX;
    g_pulse_adc_min.guan = UINT16_MAX;
    g_pulse_adc_min.chi = UINT16_MAX;
    g_pulse_adc_min.pressure = UINT16_MAX;
    g_pulse_adc_max.cun = 0U;
    g_pulse_adc_max.guan = 0U;
    g_pulse_adc_max.chi = 0U;
    g_pulse_adc_max.pressure = 0U;
}

static void collect_board_pulse_adc_range_update(collect_pulse_raw_sample_t const * p_sample)
{
    if (p_sample->cun < g_pulse_adc_min.cun) { g_pulse_adc_min.cun = p_sample->cun; }
    if (p_sample->guan < g_pulse_adc_min.guan) { g_pulse_adc_min.guan = p_sample->guan; }
    if (p_sample->chi < g_pulse_adc_min.chi) { g_pulse_adc_min.chi = p_sample->chi; }
    if (p_sample->pressure < g_pulse_adc_min.pressure) { g_pulse_adc_min.pressure = p_sample->pressure; }

    if (p_sample->cun > g_pulse_adc_max.cun) { g_pulse_adc_max.cun = p_sample->cun; }
    if (p_sample->guan > g_pulse_adc_max.guan) { g_pulse_adc_max.guan = p_sample->guan; }
    if (p_sample->chi > g_pulse_adc_max.chi) { g_pulse_adc_max.chi = p_sample->chi; }
    if (p_sample->pressure > g_pulse_adc_max.pressure) { g_pulse_adc_max.pressure = p_sample->pressure; }
}

fsp_err_t collect_board_init(void)
{
    fsp_err_t err;

    g_collect_output_inhibited = true;

    err = R_IOPORT_PinCfg(&g_ioport_ctrl,
                          COLLECT_PIN_PUMP_CTRL,
                          IOPORT_CFG_PORT_DIRECTION_OUTPUT | IOPORT_CFG_PORT_OUTPUT_LOW);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    err = R_IOPORT_PinCfg(&g_ioport_ctrl,
                          COLLECT_PIN_VALVE_CTRL,
                          IOPORT_CFG_PORT_DIRECTION_OUTPUT | IOPORT_CFG_PORT_OUTPUT_HIGH);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    g_collect_pump_on = false;
    g_collect_valve_on = true;
    return FSP_SUCCESS;
}

fsp_err_t collect_board_pulse_adc_init(void)
{
    fsp_err_t err;

    collect_board_pulse_adc_pin_cfg();

    err = g_adc_b_sensors.p_api->open(g_adc_b_sensors.p_ctrl, g_adc_b_sensors.p_cfg);
    err = collect_board_accept_already_open(err);
    if (FSP_SUCCESS != err)
    {
        g_pulse_adc_last_error = err;
        return err;
    }

    err = g_adc_b_sensors.p_api->callbackSet(g_adc_b_sensors.p_ctrl,
                                          qiezhen_pulse_adc_callback,
                                          NULL,
                                          &g_pulse_adc_callback_memory);
    if (FSP_SUCCESS != err)
    {
        g_pulse_adc_last_error = err;
        return err;
    }

    err = g_adc_b_sensors.p_api->scanCfg(g_adc_b_sensors.p_ctrl, g_adc_b_sensors.p_channel_cfg);
    if (FSP_SUCCESS != err)
    {
        g_pulse_adc_last_error = err;
        return err;
    }

    err = g_adc_b_sensors.p_api->calibrate(g_adc_b_sensors.p_ctrl, NULL);
    if ((FSP_SUCCESS != err) && (FSP_ERR_IN_USE != err))
    {
        g_pulse_adc_last_error = err;
        return err;
    }

    err = g_timer_pulse_adc_trigger.p_api->open(g_timer_pulse_adc_trigger.p_ctrl,
                                                g_timer_pulse_adc_trigger.p_cfg);
    err = collect_board_accept_already_open(err);
    if (FSP_SUCCESS != err)
    {
        g_pulse_adc_last_error = err;
        return err;
    }

    g_pulse_adc_initialized = true;
    g_pulse_adc_last_error = FSP_SUCCESS;
    return FSP_SUCCESS;
}

fsp_err_t collect_board_pulse_adc_start(void)
{
    fsp_err_t err;

    if (!g_pulse_adc_initialized)
    {
        err = collect_board_pulse_adc_init();
        if (FSP_SUCCESS != err)
        {
            return err;
        }
    }

    g_pulse_adc_running = false;
    g_pulse_adc_scan_in_progress = false;
    g_pulse_adc_latest_valid = false;
    g_pulse_adc_timer_count = 0U;
    g_pulse_adc_scan_start_count = 0U;
    g_pulse_adc_scan_done_count = 0U;
    g_pulse_adc_overrun_count = 0U;
    g_pulse_adc_read_error_count = 0U;
    g_pulse_adc_sample_sequence = 0U;
    g_pulse_adc_last_error = FSP_SUCCESS;
    g_pulse_adc_last_read_error = FSP_SUCCESS;
    collect_board_pulse_adc_range_reset();

    (void) g_adc_b_sensors.p_api->scanStop(g_adc_b_sensors.p_ctrl);
    (void) g_timer_pulse_adc_trigger.p_api->stop(g_timer_pulse_adc_trigger.p_ctrl);
    (void) g_timer_pulse_adc_trigger.p_api->reset(g_timer_pulse_adc_trigger.p_ctrl);

    g_pulse_adc_running = true;
    err = g_timer_pulse_adc_trigger.p_api->start(g_timer_pulse_adc_trigger.p_ctrl);
    if (FSP_SUCCESS != err)
    {
        g_pulse_adc_running = false;
        g_pulse_adc_last_error = err;
        return err;
    }

    return FSP_SUCCESS;
}

void collect_board_pulse_adc_stop(void)
{
    g_pulse_adc_running = false;
    (void) g_timer_pulse_adc_trigger.p_api->stop(g_timer_pulse_adc_trigger.p_ctrl);
    (void) g_adc_b_sensors.p_api->scanStop(g_adc_b_sensors.p_ctrl);
    g_pulse_adc_scan_in_progress = false;
}

void collect_board_pulse_adc_status_get(collect_pulse_adc_status_t * p_status)
{
    if (NULL == p_status)
    {
        return;
    }

    p_status->latest = g_pulse_adc_latest;
    p_status->min = g_pulse_adc_min;
    p_status->max = g_pulse_adc_max;
    p_status->initialized = g_pulse_adc_initialized;
    p_status->running = g_pulse_adc_running;
    p_status->scan_in_progress = g_pulse_adc_scan_in_progress;
    p_status->latest_valid = g_pulse_adc_latest_valid;
    p_status->timer_count = g_pulse_adc_timer_count;
    p_status->scan_start_count = g_pulse_adc_scan_start_count;
    p_status->scan_done_count = g_pulse_adc_scan_done_count;
    p_status->overrun_count = g_pulse_adc_overrun_count;
    p_status->read_error_count = g_pulse_adc_read_error_count;
    p_status->sample_sequence = g_pulse_adc_sample_sequence;
    p_status->last_error = (int32_t) g_pulse_adc_last_error;
    p_status->last_read_error = (int32_t) g_pulse_adc_last_read_error;
}

void collect_board_pump_on(void)
{
    if (g_collect_output_inhibited)
    {
        g_collect_pump_on = false;
        collect_board_write_pin(COLLECT_PIN_PUMP_CTRL, BSP_IO_LEVEL_LOW);
        return;
    }

    collect_board_write_pin(COLLECT_PIN_PUMP_CTRL, BSP_IO_LEVEL_HIGH);
    g_collect_pump_on = true;
}

void collect_board_pump_off(void)
{
    collect_board_write_pin(COLLECT_PIN_PUMP_CTRL, BSP_IO_LEVEL_LOW);
    g_collect_pump_on = false;
}

void collect_board_valve_vent_on(void)
{
    collect_board_write_pin(COLLECT_PIN_VALVE_CTRL, BSP_IO_LEVEL_HIGH);
    g_collect_valve_on = true;
}

void collect_board_valve_vent_off(void)
{
    collect_board_write_pin(COLLECT_PIN_VALVE_CTRL, BSP_IO_LEVEL_LOW);
    g_collect_valve_on = false;
}

void collect_board_emergency_stop(void)
{
    g_collect_output_inhibited = true;
    collect_board_pump_off();
    collect_board_valve_vent_on();
}

void collect_board_output_enable(void)
{
    collect_board_pump_off();
    collect_board_valve_vent_on();
    g_collect_output_inhibited = false;
}

void collect_board_output_inhibit(void)
{
    g_collect_output_inhibited = true;
    collect_board_pump_off();
    collect_board_valve_vent_on();
}

bool collect_board_pump_is_on(void)
{
    return g_collect_pump_on;
}

bool collect_board_valve_is_on(void)
{
    return g_collect_valve_on;
}

bool collect_board_output_is_inhibited(void)
{
    return g_collect_output_inhibited;
}

void qiezhen_pulse_timer_callback(timer_callback_args_t * p_args)
{
    if ((NULL == p_args) || (TIMER_EVENT_CYCLE_END != p_args->event) || !g_pulse_adc_running)
    {
        return;
    }

    g_pulse_adc_timer_count++;
    if (g_pulse_adc_scan_in_progress)
    {
        g_pulse_adc_overrun_count++;
        return;
    }

    g_pulse_adc_scan_in_progress = true;
    fsp_err_t const err = g_adc_b_sensors.p_api->scanGroupStart(g_adc_b_sensors.p_ctrl, ADC_GROUP_MASK_1);
    if (FSP_SUCCESS == err)
    {
        g_pulse_adc_scan_start_count++;
    }
    else
    {
        g_pulse_adc_scan_in_progress = false;
        g_pulse_adc_overrun_count++;
        g_pulse_adc_last_error = err;
    }
}

void qiezhen_pulse_adc_callback(adc_callback_args_t * p_args)
{
    collect_pulse_raw_sample_t sample = {0};
    fsp_err_t err;
    fsp_err_t read_error = FSP_SUCCESS;

    if ((NULL == p_args) ||
        (ADC_EVENT_SCAN_COMPLETE != p_args->event) ||
        (0U == ((uint32_t) p_args->group_mask & (uint32_t) ADC_GROUP_MASK_1)))
    {
        return;
    }

    err = g_adc_b_sensors.p_api->read(g_adc_b_sensors.p_ctrl, ADC_CHANNEL_6, &sample.cun);
    if (FSP_SUCCESS != err)
    {
        read_error = err;
    }

    err = g_adc_b_sensors.p_api->read(g_adc_b_sensors.p_ctrl, ADC_CHANNEL_7, &sample.guan);
    if ((FSP_SUCCESS != err) && (FSP_SUCCESS == read_error))
    {
        read_error = err;
    }

    err = g_adc_b_sensors.p_api->read(g_adc_b_sensors.p_ctrl, ADC_CHANNEL_8, &sample.chi);
    if ((FSP_SUCCESS != err) && (FSP_SUCCESS == read_error))
    {
        read_error = err;
    }

    err = g_adc_b_sensors.p_api->read(g_adc_b_sensors.p_ctrl, ADC_CHANNEL_9, &sample.pressure);
    if ((FSP_SUCCESS != err) && (FSP_SUCCESS == read_error))
    {
        read_error = err;
    }

    g_pulse_adc_scan_in_progress = false;
    g_pulse_adc_last_read_error = read_error;
    if (FSP_SUCCESS != read_error)
    {
        g_pulse_adc_read_error_count++;
        g_pulse_adc_last_error = read_error;
        return;
    }

    g_pulse_adc_latest = sample;
    collect_board_pulse_adc_range_update(&sample);
    g_pulse_adc_latest_valid = true;
    g_pulse_adc_scan_done_count++;
    g_pulse_adc_sample_sequence++;
    pulse_collect_on_adc_sample_from_isr(&sample);
}
