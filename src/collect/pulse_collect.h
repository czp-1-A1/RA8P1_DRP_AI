#ifndef PULSE_COLLECT_H_
#define PULSE_COLLECT_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "collect/collect_board.h"

#define PULSE_COLLECT_SAMPLE_RATE_HZ       (500U)
#define PULSE_COLLECT_PROCESS_PERIOD_MS    (10U)
#define PULSE_COLLECT_LEVEL_COUNT          (3U)
#define PULSE_COLLECT_DEFAULT_SECONDS      (5U)
#define PULSE_COLLECT_MAX_SECONDS          (5U)
#define PULSE_COLLECT_MAX_SAMPLES_PER_LEVEL \
    (PULSE_COLLECT_SAMPLE_RATE_HZ * PULSE_COLLECT_MAX_SECONDS)

typedef enum e_pulse_collect_state
{
    PULSE_COLLECT_STATE_IDLE = 0,
    PULSE_COLLECT_STATE_VENT,
    PULSE_COLLECT_STATE_ZERO_CAL,
    PULSE_COLLECT_STATE_INFLATE,
    PULSE_COLLECT_STATE_SETTLE,
    PULSE_COLLECT_STATE_ACQUIRE,
    PULSE_COLLECT_STATE_NEXT_LEVEL,
    PULSE_COLLECT_STATE_DONE,
    PULSE_COLLECT_STATE_ERROR,
} pulse_collect_state_t;

typedef enum e_pulse_collect_error
{
    PULSE_COLLECT_ERROR_NONE = 0,
    PULSE_COLLECT_ERROR_BOARD_INIT,
    PULSE_COLLECT_ERROR_INFLATE_TIMEOUT,
    PULSE_COLLECT_ERROR_PRESSURE_OVER_LIMIT,
    PULSE_COLLECT_ERROR_TARGET_OVERSHOOT,
    PULSE_COLLECT_ERROR_PRESSURE_ZERO_OUT_OF_RANGE,
    PULSE_COLLECT_ERROR_PRESSURE_ZERO_UNSTABLE,
    PULSE_COLLECT_ERROR_ADC_ABNORMAL,
    PULSE_COLLECT_ERROR_PRESSURE_NOT_RISING,
    PULSE_COLLECT_ERROR_PRESSURE_DROPPED,
    PULSE_COLLECT_ERROR_BUFFER_OVERFLOW,
    PULSE_COLLECT_ERROR_USER_CANCELLED,
} pulse_collect_error_t;

typedef struct st_pulse_collect_config
{
    float target_pressure_kpa[PULSE_COLLECT_LEVEL_COUNT];
    float pressure_limit_kpa;
    float pressure_tolerance_kpa;
    float pressure_overshoot_kpa;
    float pressure_drop_kpa;
    float pressure_rise_min_kpa;
    uint32_t vent_ms;
    uint32_t zero_cal_samples;
    uint32_t inflate_timeout_ms;
    uint32_t pressure_rise_timeout_ms;
    uint32_t settle_ms;
    uint32_t acquire_seconds;
    uint32_t pump_pulse_on_ms;
    uint32_t pump_pulse_off_ms;
    uint16_t pressure_adc_low_fault;
    uint16_t pressure_adc_high_fault;
    uint16_t pressure_zero_adc_min;
    uint16_t pressure_zero_adc_max;
    uint16_t pressure_zero_noise_max;
    float pressure_zero_adc;
    float pressure_kpa_per_adc;
} pulse_collect_config_t;

typedef struct st_pulse_collect_segment_info
{
    uint32_t start_ms;
    uint16_t sample_rate_hz;
    uint16_t sample_count;
    uint8_t pressure_level;
    float target_pressure_kpa;
} pulse_collect_segment_info_t;

typedef struct st_pulse_collect_status
{
    pulse_collect_state_t state;
    pulse_collect_error_t error;
    uint8_t pressure_level;
    float target_pressure_kpa;
    float pressure_fast_kpa;
    float pressure_control_kpa;
    float pressure_display_kpa;
    uint16_t pressure_raw;
    uint16_t sample_count;
    uint32_t zero_sample_count;
    uint32_t zero_required_samples;
    uint16_t zero_average_raw;
    uint16_t zero_min_raw;
    uint16_t zero_max_raw;
    uint16_t zero_noise_raw;
    bool zero_valid;
    bool sampling_enabled;
} pulse_collect_status_t;

void pulse_collect_default_config(pulse_collect_config_t * p_cfg);
fsp_err_t pulse_collect_init(pulse_collect_config_t const * p_cfg);
void pulse_collect_zero_start(uint32_t now_ms);
void pulse_collect_start(uint32_t now_ms);
void pulse_collect_cancel(void);
void pulse_collect_process(uint32_t now_ms);
void pulse_collect_on_adc_sample_from_isr(collect_pulse_raw_sample_t const * p_sample);

pulse_collect_state_t pulse_collect_state_get(void);
pulse_collect_error_t pulse_collect_error_get(void);
void pulse_collect_status_get(pulse_collect_status_t * p_status);

collect_pulse_raw_sample_t const * pulse_collect_samples_get(uint8_t level,
                                                             uint16_t * p_count,
                                                             pulse_collect_segment_info_t * p_info);

#endif /* PULSE_COLLECT_H_ */
