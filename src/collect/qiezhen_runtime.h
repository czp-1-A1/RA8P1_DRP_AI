#ifndef QIEZHEN_RUNTIME_H_
#define QIEZHEN_RUNTIME_H_

#include <stdbool.h>
#include <stdint.h>

#include "collect/pulse_collect.h"

#define QIEZHEN_VIS_SAMPLE_RATE_HZ (500U)
#define QIEZHEN_VIS_WINDOW_SECONDS (5U)
#define QIEZHEN_VIS_SAMPLE_COUNT   (QIEZHEN_VIS_SAMPLE_RATE_HZ * QIEZHEN_VIS_WINDOW_SECONDS)

typedef struct st_qiezhen_runtime_status
{
    pulse_collect_status_t pulse;
    bool initialized;
    bool running;
    bool adc_stream_active;
    bool adc_configured;
    uint32_t last_tick_ms;
    uint32_t last_sample_sequence;
    uint32_t sample_sequence_delta;
} qiezhen_runtime_status_t;

void qiezhen_runtime_init(void);
void qiezhen_runtime_start(uint32_t now_ms);
void qiezhen_runtime_cancel(void);
void qiezhen_runtime_emergency_vent(void);
void qiezhen_runtime_debug_pump_pulse(uint32_t now_ms);
void qiezhen_runtime_debug_toggle_pump(void);
void qiezhen_runtime_debug_toggle_valve(void);
void qiezhen_runtime_tick(uint32_t now_ms);
void qiezhen_runtime_adc_sample_from_isr(collect_pulse_raw_sample_t const * p_sample);
void qiezhen_runtime_status_get(qiezhen_runtime_status_t * p_status);
uint16_t qiezhen_runtime_visual_snapshot_get(collect_pulse_raw_sample_t * p_dst,
                                             uint16_t max_count,
                                             uint32_t * p_sequence);

#endif /* QIEZHEN_RUNTIME_H_ */
