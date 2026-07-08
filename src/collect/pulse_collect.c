#include "collect/pulse_collect.h"

#include <string.h>

#define PRESSURE_ADC_FULL_SCALE        (4095.0f)
#define PRESSURE_REF_VOLTAGE           (3.3f)
#define PRESSURE_ZERO_VOLTAGE          (0.2f)
#define PRESSURE_SPAN_VOLTAGE          (2.5f)
#define PRESSURE_SPAN_KPA              (40.0f)
#define PRESSURE_DEFAULT_ZERO_ADC \
    ((PRESSURE_ZERO_VOLTAGE / PRESSURE_REF_VOLTAGE) * PRESSURE_ADC_FULL_SCALE)
#define PRESSURE_DEFAULT_KPA_PER_ADC \
    (PRESSURE_SPAN_KPA / ((PRESSURE_SPAN_VOLTAGE / PRESSURE_REF_VOLTAGE) * PRESSURE_ADC_FULL_SCALE))

static pulse_collect_config_t g_cfg;
static volatile pulse_collect_state_t g_state = PULSE_COLLECT_STATE_IDLE;
static volatile pulse_collect_error_t g_error = PULSE_COLLECT_ERROR_NONE;
static volatile pulse_collect_error_t g_fault_pending = PULSE_COLLECT_ERROR_NONE;
static volatile bool g_sampling_enabled;
static volatile bool g_finishing;
static volatile bool g_zero_only;
static volatile bool g_zero_valid;
static volatile uint8_t g_pressure_level;
static uint32_t g_state_enter_ms;
static uint32_t g_last_rise_ms;
static uint32_t g_last_process_ms;
static float g_last_rise_pressure_kpa;
static uint8_t g_overshoot_count;

static volatile uint16_t g_latest_pressure_raw;
static volatile uint32_t g_pressure_sample_sequence;
static volatile uint8_t g_adc_abnormal_count;
static uint32_t g_processed_pressure_sequence;
static volatile uint32_t g_zero_cal_sum;
static volatile uint32_t g_zero_cal_count;
static volatile uint16_t g_zero_cal_min;
static volatile uint16_t g_zero_cal_max;

static float g_pressure_zero_adc;
static uint16_t g_pressure_limit_adc;
static uint16_t g_pressure_raw;
static float g_pressure_fast_kpa;
static float g_pressure_control_kpa;
static float g_pressure_display_kpa;

static collect_pulse_raw_sample_t g_samples[PULSE_COLLECT_LEVEL_COUNT][PULSE_COLLECT_MAX_SAMPLES_PER_LEVEL];
static pulse_collect_segment_info_t g_segment_info[PULSE_COLLECT_LEVEL_COUNT];
static volatile uint16_t g_sample_count[PULSE_COLLECT_LEVEL_COUNT];

static uint32_t pulse_collect_elapsed_ms(uint32_t now_ms)
{
    return now_ms - g_state_enter_ms;
}

static void pulse_collect_zero_cal_reset(void)
{
    g_zero_cal_sum = 0U;
    g_zero_cal_count = 0U;
    g_zero_cal_min = UINT16_MAX;
    g_zero_cal_max = 0U;
}

static void pulse_collect_latch_fault(pulse_collect_error_t error)
{
    collect_board_emergency_stop();
    g_sampling_enabled = false;
    if (PULSE_COLLECT_ERROR_NONE == g_fault_pending)
    {
        g_fault_pending = error;
    }
}

static void pulse_collect_latch_fault_from_isr(pulse_collect_error_t error)
{
    collect_board_emergency_stop();
    g_sampling_enabled = false;
    if (PULSE_COLLECT_ERROR_NONE == g_fault_pending)
    {
        g_fault_pending = error;
    }
}

static uint16_t pulse_collect_requested_samples(void)
{
    uint32_t seconds = g_cfg.acquire_seconds;
    if (seconds > PULSE_COLLECT_MAX_SECONDS)
    {
        seconds = PULSE_COLLECT_MAX_SECONDS;
    }

    return (uint16_t) (seconds * PULSE_COLLECT_SAMPLE_RATE_HZ);
}

static float pulse_collect_pressure_from_raw(uint16_t raw)
{
    float pressure = ((float) raw - g_pressure_zero_adc) * g_cfg.pressure_kpa_per_adc;
    return (pressure > 0.0f) ? pressure : 0.0f;
}

static uint16_t pulse_collect_pressure_to_adc(float pressure_kpa)
{
    float raw = g_pressure_zero_adc;
    if (g_cfg.pressure_kpa_per_adc > 0.0f)
    {
        raw += pressure_kpa / g_cfg.pressure_kpa_per_adc;
    }

    if (raw < 0.0f)
    {
        return 0U;
    }
    if (raw > PRESSURE_ADC_FULL_SCALE)
    {
        return 4095U;
    }

    return (uint16_t) (raw + 0.5f);
}

static bool pulse_collect_zero_calibration_valid(float zero_adc)
{
    uint16_t const noise =
        (g_zero_cal_max >= g_zero_cal_min) ? (uint16_t) (g_zero_cal_max - g_zero_cal_min) : 0U;

    if ((zero_adc < (float) g_cfg.pressure_zero_adc_min) ||
        (zero_adc > (float) g_cfg.pressure_zero_adc_max))
    {
        pulse_collect_latch_fault(PULSE_COLLECT_ERROR_PRESSURE_ZERO_OUT_OF_RANGE);
        return false;
    }

    if (noise > g_cfg.pressure_zero_noise_max)
    {
        pulse_collect_latch_fault(PULSE_COLLECT_ERROR_PRESSURE_ZERO_UNSTABLE);
        return false;
    }

    return true;
}

static uint16_t pulse_collect_zero_average_raw(void)
{
    uint32_t const count = g_zero_cal_count;
    if (0U == count)
    {
        return 0U;
    }

    return (uint16_t) ((g_zero_cal_sum + (count / 2U)) / count);
}

static uint16_t pulse_collect_zero_noise_raw(void)
{
    if ((0U == g_zero_cal_count) || (g_zero_cal_max < g_zero_cal_min))
    {
        return 0U;
    }

    return (uint16_t) (g_zero_cal_max - g_zero_cal_min);
}

static bool pulse_collect_target_overshot(float target)
{
    float const check_pressure =
        (g_pressure_fast_kpa > g_pressure_control_kpa) ? g_pressure_fast_kpa : g_pressure_control_kpa;

    if (check_pressure > (target + g_cfg.pressure_overshoot_kpa))
    {
        if (g_overshoot_count < 3U)
        {
            g_overshoot_count++;
        }
    }
    else
    {
        g_overshoot_count = 0U;
    }

    if (g_overshoot_count >= 3U)
    {
        pulse_collect_latch_fault(PULSE_COLLECT_ERROR_TARGET_OVERSHOOT);
        return true;
    }

    return false;
}

static void pulse_collect_refresh_pressure(uint16_t raw)
{
    float const pressure = pulse_collect_pressure_from_raw(raw);

    g_pressure_raw = raw;
    g_pressure_fast_kpa = pressure;
    g_pressure_control_kpa = (g_pressure_control_kpa * 0.75f) + (pressure * 0.25f);
    g_pressure_display_kpa = (g_pressure_display_kpa * 0.92f) + (pressure * 0.08f);
}

static void pulse_collect_enter_state(pulse_collect_state_t state, uint32_t now_ms)
{
    g_state = state;
    g_state_enter_ms = now_ms;
}

static void pulse_collect_enter_error(pulse_collect_error_t error)
{
    pulse_collect_latch_fault(error);
    g_sampling_enabled = false;
    g_error = error;
    g_fault_pending = PULSE_COLLECT_ERROR_NONE;
    g_state = PULSE_COLLECT_STATE_ERROR;
}

static void pulse_collect_prepare_level(uint8_t level, uint32_t now_ms)
{
    g_pressure_level = level;
    g_sample_count[level] = 0U;
    g_segment_info[level].sample_rate_hz = PULSE_COLLECT_SAMPLE_RATE_HZ;
    g_segment_info[level].sample_count = 0U;
    g_segment_info[level].pressure_level = level;
    g_segment_info[level].target_pressure_kpa = g_cfg.target_pressure_kpa[level];
    g_segment_info[level].start_ms = 0U;
    g_last_rise_ms = now_ms;
    g_last_rise_pressure_kpa = g_pressure_control_kpa;
    g_overshoot_count = 0U;
}

static void pulse_collect_enter_inflate(uint32_t now_ms)
{
    g_sampling_enabled = false;
    collect_board_valve_vent_off();
    collect_board_pump_off();
    g_last_rise_ms = now_ms;
    g_last_rise_pressure_kpa = g_pressure_control_kpa;
    g_overshoot_count = 0U;
    pulse_collect_enter_state(PULSE_COLLECT_STATE_INFLATE, now_ms);
}

static void pulse_collect_enter_acquire(uint32_t now_ms)
{
    uint8_t const level = g_pressure_level;

    collect_board_pump_off();
    collect_board_valve_vent_off();
    g_sample_count[level] = 0U;
    g_segment_info[level].start_ms = now_ms;
    g_segment_info[level].sample_count = 0U;
    g_sampling_enabled = true;
    pulse_collect_enter_state(PULSE_COLLECT_STATE_ACQUIRE, now_ms);
}

static void pulse_collect_pump_pulse(uint32_t now_ms)
{
    uint32_t const period = g_cfg.pump_pulse_on_ms + g_cfg.pump_pulse_off_ms;
    if (0U == period)
    {
        collect_board_pump_off();
        return;
    }

    uint32_t const phase = pulse_collect_elapsed_ms(now_ms) % period;
    if (phase < g_cfg.pump_pulse_on_ms)
    {
        collect_board_pump_on();
    }
    else
    {
        collect_board_pump_off();
    }
}

void pulse_collect_default_config(pulse_collect_config_t * p_cfg)
{
    if (NULL == p_cfg)
    {
        return;
    }

    memset(p_cfg, 0, sizeof(*p_cfg));
    p_cfg->target_pressure_kpa[0] = 5.0f;
    p_cfg->target_pressure_kpa[1] = 10.0f;
    p_cfg->target_pressure_kpa[2] = 15.0f;
    p_cfg->pressure_limit_kpa = 25.0f;
    p_cfg->pressure_tolerance_kpa = 0.2f;
    p_cfg->pressure_overshoot_kpa = 0.8f;
    p_cfg->pressure_drop_kpa = 1.0f;
    p_cfg->pressure_rise_min_kpa = 0.3f;
    p_cfg->vent_ms = 1500U;
    p_cfg->zero_cal_samples = 300U;
    p_cfg->inflate_timeout_ms = 10000U;
    p_cfg->pressure_rise_timeout_ms = 2000U;
    p_cfg->settle_ms = 500U;
    p_cfg->acquire_seconds = PULSE_COLLECT_DEFAULT_SECONDS;
    p_cfg->pump_pulse_on_ms = 35U;
    p_cfg->pump_pulse_off_ms = 80U;
    p_cfg->pressure_adc_low_fault = 8U;
    p_cfg->pressure_adc_high_fault = 4088U;
    p_cfg->pressure_zero_adc_min = 250U;
    p_cfg->pressure_zero_adc_max = 900U;
    p_cfg->pressure_zero_noise_max = 180U;
    p_cfg->pressure_zero_adc = PRESSURE_DEFAULT_ZERO_ADC;
    p_cfg->pressure_kpa_per_adc = PRESSURE_DEFAULT_KPA_PER_ADC;
}

fsp_err_t pulse_collect_init(pulse_collect_config_t const * p_cfg)
{
    pulse_collect_config_t defaults;
    fsp_err_t err;

    pulse_collect_default_config(&defaults);
    g_cfg = (NULL != p_cfg) ? *p_cfg : defaults;
    if (0U == g_cfg.acquire_seconds)
    {
        g_cfg.acquire_seconds = PULSE_COLLECT_DEFAULT_SECONDS;
    }
    if (g_cfg.acquire_seconds > PULSE_COLLECT_MAX_SECONDS)
    {
        g_cfg.acquire_seconds = PULSE_COLLECT_MAX_SECONDS;
    }
    if (0.0f >= g_cfg.pressure_kpa_per_adc)
    {
        g_cfg.pressure_kpa_per_adc = PRESSURE_DEFAULT_KPA_PER_ADC;
    }
    if (0.0f >= g_cfg.pressure_overshoot_kpa)
    {
        g_cfg.pressure_overshoot_kpa = defaults.pressure_overshoot_kpa;
    }
    if (0U == g_cfg.pressure_zero_adc_min)
    {
        g_cfg.pressure_zero_adc_min = defaults.pressure_zero_adc_min;
    }
    if (0U == g_cfg.pressure_zero_adc_max)
    {
        g_cfg.pressure_zero_adc_max = defaults.pressure_zero_adc_max;
    }
    if (g_cfg.pressure_zero_adc_max < g_cfg.pressure_zero_adc_min)
    {
        g_cfg.pressure_zero_adc_max = g_cfg.pressure_zero_adc_min;
    }
    if (0U == g_cfg.pressure_zero_noise_max)
    {
        g_cfg.pressure_zero_noise_max = defaults.pressure_zero_noise_max;
    }

    g_pressure_zero_adc = g_cfg.pressure_zero_adc;
    g_pressure_limit_adc = pulse_collect_pressure_to_adc(g_cfg.pressure_limit_kpa);
    g_pressure_raw = (uint16_t) (g_pressure_zero_adc + 0.5f);
    g_pressure_fast_kpa = 0.0f;
    g_pressure_control_kpa = 0.0f;
    g_pressure_display_kpa = 0.0f;
    g_state = PULSE_COLLECT_STATE_IDLE;
    g_error = PULSE_COLLECT_ERROR_NONE;
    g_fault_pending = PULSE_COLLECT_ERROR_NONE;
    g_sampling_enabled = false;
    g_finishing = false;
    g_zero_only = false;
    g_zero_valid = false;
    g_pressure_level = 0U;
    g_last_process_ms = 0U;
    g_overshoot_count = 0U;
    g_latest_pressure_raw = g_pressure_raw;
    g_pressure_sample_sequence = 0U;
    g_adc_abnormal_count = 0U;
    g_processed_pressure_sequence = 0U;
    pulse_collect_zero_cal_reset();
    memset((void *) g_sample_count, 0, sizeof(g_sample_count));
    memset(g_segment_info, 0, sizeof(g_segment_info));

    err = collect_board_init();
    if (FSP_SUCCESS != err)
    {
        collect_board_emergency_stop();
        g_error = PULSE_COLLECT_ERROR_BOARD_INIT;
        g_state = PULSE_COLLECT_STATE_ERROR;
        return err;
    }

    return FSP_SUCCESS;
}

void pulse_collect_zero_start(uint32_t now_ms)
{
    g_error = PULSE_COLLECT_ERROR_NONE;
    g_fault_pending = PULSE_COLLECT_ERROR_NONE;
    g_finishing = false;
    g_zero_only = true;
    g_zero_valid = false;
    g_pressure_level = 0U;
    g_sampling_enabled = false;
    g_last_process_ms = now_ms;
    g_overshoot_count = 0U;
    g_adc_abnormal_count = 0U;
    pulse_collect_zero_cal_reset();
    memset((void *) g_sample_count, 0, sizeof(g_sample_count));
    memset(g_segment_info, 0, sizeof(g_segment_info));

    collect_board_output_inhibit();
    pulse_collect_enter_state(PULSE_COLLECT_STATE_VENT, now_ms);
}

void pulse_collect_start(uint32_t now_ms)
{
    g_error = PULSE_COLLECT_ERROR_NONE;
    g_fault_pending = PULSE_COLLECT_ERROR_NONE;
    g_finishing = false;
    g_zero_only = false;
    g_zero_valid = false;
    g_pressure_level = 0U;
    g_sampling_enabled = false;
    g_last_process_ms = now_ms;
    g_overshoot_count = 0U;
    g_adc_abnormal_count = 0U;
    pulse_collect_zero_cal_reset();
    memset((void *) g_sample_count, 0, sizeof(g_sample_count));
    memset(g_segment_info, 0, sizeof(g_segment_info));

    collect_board_output_inhibit();
    pulse_collect_enter_state(PULSE_COLLECT_STATE_VENT, now_ms);
}

void pulse_collect_cancel(void)
{
    pulse_collect_enter_error(PULSE_COLLECT_ERROR_USER_CANCELLED);
}

void pulse_collect_process(uint32_t now_ms)
{
    uint32_t const pressure_sequence = g_pressure_sample_sequence;

    if (pressure_sequence != g_processed_pressure_sequence)
    {
        pulse_collect_refresh_pressure(g_latest_pressure_raw);
        g_processed_pressure_sequence = pressure_sequence;
    }

    g_last_process_ms = now_ms;

    if (PULSE_COLLECT_STATE_ERROR == g_state)
    {
        return;
    }

    if (PULSE_COLLECT_ERROR_NONE != g_fault_pending)
    {
        pulse_collect_enter_error(g_fault_pending);
        return;
    }

    if ((PULSE_COLLECT_STATE_IDLE == g_state) ||
        (PULSE_COLLECT_STATE_DONE == g_state))
    {
        return;
    }

    switch (g_state)
    {
        case PULSE_COLLECT_STATE_VENT:
            collect_board_output_inhibit();
            if (pulse_collect_elapsed_ms(now_ms) >= g_cfg.vent_ms)
            {
                if (g_finishing)
                {
                    pulse_collect_enter_state(PULSE_COLLECT_STATE_DONE, now_ms);
                }
                else
                {
                    pulse_collect_zero_cal_reset();
                    pulse_collect_enter_state(PULSE_COLLECT_STATE_ZERO_CAL, now_ms);
                }
            }
            break;

        case PULSE_COLLECT_STATE_ZERO_CAL:
            collect_board_output_inhibit();
            if (g_zero_cal_count >= g_cfg.zero_cal_samples)
            {
                g_pressure_zero_adc = (float) g_zero_cal_sum / (float) g_zero_cal_count;
                g_pressure_limit_adc = pulse_collect_pressure_to_adc(g_cfg.pressure_limit_kpa);
                if (!pulse_collect_zero_calibration_valid(g_pressure_zero_adc))
                {
                    g_zero_valid = false;
                    break;
                }

                g_zero_valid = true;
                if (g_zero_only)
                {
                    collect_board_output_inhibit();
                    g_zero_only = false;
                    pulse_collect_enter_state(PULSE_COLLECT_STATE_DONE, now_ms);
                    break;
                }

                collect_board_output_enable();
                pulse_collect_prepare_level(0U, now_ms);
                pulse_collect_enter_inflate(now_ms);
            }
            break;

        case PULSE_COLLECT_STATE_INFLATE:
        {
            float const target = g_cfg.target_pressure_kpa[g_pressure_level];
            float const error = target - g_pressure_control_kpa;

            if (pulse_collect_elapsed_ms(now_ms) > g_cfg.inflate_timeout_ms)
            {
                pulse_collect_enter_error(PULSE_COLLECT_ERROR_INFLATE_TIMEOUT);
                break;
            }

            if (g_pressure_control_kpa >= (g_last_rise_pressure_kpa + g_cfg.pressure_rise_min_kpa))
            {
                g_last_rise_pressure_kpa = g_pressure_control_kpa;
                g_last_rise_ms = now_ms;
            }
            else if ((now_ms - g_last_rise_ms) > g_cfg.pressure_rise_timeout_ms)
            {
                pulse_collect_enter_error(PULSE_COLLECT_ERROR_PRESSURE_NOT_RISING);
                break;
            }

            if (error > 1.0f)
            {
                collect_board_pump_on();
            }
            else if (error > g_cfg.pressure_tolerance_kpa)
            {
                pulse_collect_pump_pulse(now_ms);
            }
            else
            {
                collect_board_pump_off();
                pulse_collect_enter_state(PULSE_COLLECT_STATE_SETTLE, now_ms);
            }
            break;
        }

        case PULSE_COLLECT_STATE_SETTLE:
        {
            float const target = g_cfg.target_pressure_kpa[g_pressure_level];

            collect_board_pump_off();
            collect_board_valve_vent_off();
            if (pulse_collect_target_overshot(target))
            {
                break;
            }
            if (g_pressure_control_kpa < (target - g_cfg.pressure_drop_kpa))
            {
                pulse_collect_enter_inflate(now_ms);
                break;
            }
            if (pulse_collect_elapsed_ms(now_ms) >= g_cfg.settle_ms)
            {
                pulse_collect_enter_acquire(now_ms);
            }
            break;
        }

        case PULSE_COLLECT_STATE_ACQUIRE:
        {
            uint8_t const level = g_pressure_level;
            float const target = g_cfg.target_pressure_kpa[level];

            collect_board_pump_off();
            collect_board_valve_vent_off();
            if (pulse_collect_target_overshot(target))
            {
                break;
            }
            if (g_pressure_control_kpa < (target - g_cfg.pressure_drop_kpa))
            {
                pulse_collect_enter_error(PULSE_COLLECT_ERROR_PRESSURE_DROPPED);
                break;
            }

            if (g_sample_count[level] >= pulse_collect_requested_samples())
            {
                g_sampling_enabled = false;
                g_segment_info[level].sample_count = g_sample_count[level];
                pulse_collect_enter_state(PULSE_COLLECT_STATE_NEXT_LEVEL, now_ms);
            }
            break;
        }

        case PULSE_COLLECT_STATE_NEXT_LEVEL:
            if ((uint8_t) (g_pressure_level + 1U) < PULSE_COLLECT_LEVEL_COUNT)
            {
                pulse_collect_prepare_level((uint8_t) (g_pressure_level + 1U), now_ms);
                pulse_collect_enter_inflate(now_ms);
            }
            else
            {
                g_finishing = true;
                pulse_collect_enter_state(PULSE_COLLECT_STATE_VENT, now_ms);
            }
            break;

        default:
            break;
    }
}

void pulse_collect_on_adc_sample_from_isr(collect_pulse_raw_sample_t const * p_sample)
{
    uint8_t level;
    uint16_t index;

    if (NULL == p_sample)
    {
        return;
    }

    g_latest_pressure_raw = p_sample->pressure;
    g_pressure_sample_sequence++;

    if (p_sample->pressure >= g_pressure_limit_adc)
    {
        pulse_collect_latch_fault_from_isr(PULSE_COLLECT_ERROR_PRESSURE_OVER_LIMIT);
        return;
    }

    if ((p_sample->pressure <= g_cfg.pressure_adc_low_fault) ||
        (p_sample->pressure >= g_cfg.pressure_adc_high_fault))
    {
        if (g_adc_abnormal_count < 5U)
        {
            g_adc_abnormal_count++;
        }
        if (g_adc_abnormal_count >= 5U)
        {
            pulse_collect_latch_fault_from_isr(PULSE_COLLECT_ERROR_ADC_ABNORMAL);
            return;
        }
    }
    else
    {
        g_adc_abnormal_count = 0U;
    }

    if (PULSE_COLLECT_STATE_ZERO_CAL == g_state)
    {
        g_zero_cal_sum += p_sample->pressure;
        if (p_sample->pressure < g_zero_cal_min)
        {
            g_zero_cal_min = p_sample->pressure;
        }
        if (p_sample->pressure > g_zero_cal_max)
        {
            g_zero_cal_max = p_sample->pressure;
        }
        g_zero_cal_count++;
        return;
    }

    if (!g_sampling_enabled || (PULSE_COLLECT_STATE_ACQUIRE != g_state))
    {
        return;
    }

    level = g_pressure_level;
    index = g_sample_count[level];
    if (index >= PULSE_COLLECT_MAX_SAMPLES_PER_LEVEL)
    {
        pulse_collect_latch_fault_from_isr(PULSE_COLLECT_ERROR_BUFFER_OVERFLOW);
        return;
    }

    if (index < pulse_collect_requested_samples())
    {
        g_samples[level][index] = *p_sample;
        g_sample_count[level] = (uint16_t) (index + 1U);
    }
}

pulse_collect_state_t pulse_collect_state_get(void)
{
    return g_state;
}

pulse_collect_error_t pulse_collect_error_get(void)
{
    return g_error;
}

void pulse_collect_status_get(pulse_collect_status_t * p_status)
{
    if (NULL == p_status)
    {
        return;
    }

    p_status->state = g_state;
    p_status->error = g_error;
    p_status->pressure_level = g_pressure_level;
    p_status->target_pressure_kpa = g_cfg.target_pressure_kpa[g_pressure_level];
    p_status->pressure_fast_kpa = g_pressure_fast_kpa;
    p_status->pressure_control_kpa = g_pressure_control_kpa;
    p_status->pressure_display_kpa = g_pressure_display_kpa;
    p_status->pressure_raw = g_pressure_raw;
    p_status->sample_count = g_sample_count[g_pressure_level];
    p_status->zero_sample_count = g_zero_cal_count;
    p_status->zero_required_samples = g_cfg.zero_cal_samples;
    p_status->zero_average_raw = pulse_collect_zero_average_raw();
    p_status->zero_min_raw = (0U == g_zero_cal_count) ? 0U : g_zero_cal_min;
    p_status->zero_max_raw = (0U == g_zero_cal_count) ? 0U : g_zero_cal_max;
    p_status->zero_noise_raw = pulse_collect_zero_noise_raw();
    p_status->zero_valid = g_zero_valid;
    p_status->sampling_enabled = g_sampling_enabled;
}

collect_pulse_raw_sample_t const * pulse_collect_samples_get(uint8_t level,
                                                             uint16_t * p_count,
                                                             pulse_collect_segment_info_t * p_info)
{
    if (level >= PULSE_COLLECT_LEVEL_COUNT)
    {
        if (NULL != p_count)
        {
            *p_count = 0U;
        }
        return NULL;
    }

    if (NULL != p_count)
    {
        *p_count = g_sample_count[level];
    }
    if (NULL != p_info)
    {
        *p_info = g_segment_info[level];
        p_info->sample_count = g_sample_count[level];
    }

    return g_samples[level];
}
