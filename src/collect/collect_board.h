#ifndef COLLECT_BOARD_H_
#define COLLECT_BOARD_H_

#include <stdbool.h>
#include <stdint.h>

#include "hal_data.h"

#define COLLECT_ADC1_CUN_CHANNEL      (6U)  /* P006 / ADC1 AN006 */
#define COLLECT_ADC1_GUAN_CHANNEL     (7U)  /* P007 / ADC1 AN007 */
#define COLLECT_ADC1_CHI_CHANNEL      (8U)  /* P008 / ADC1 AN008 */
#define COLLECT_ADC1_PRESSURE_CHANNEL (9U)  /* P009 / ADC1 AN009 */
#define COLLECT_ADC0_MQ136_CHANNEL    (3U)  /* P003 / ADC0 AN003, external smell sensor */

#define COLLECT_PIN_PUMP_CTRL         BSP_IO_PORT_07_PIN_04 /* P704 */
#define COLLECT_PIN_VALVE_CTRL        BSP_IO_PORT_05_PIN_00 /* P500 */
#define COLLECT_PIN_SHT40_SCL         BSP_IO_PORT_05_PIN_15 /* P515 / IIC2 SCL2, external smell sensor */
#define COLLECT_PIN_SHT40_SDA         BSP_IO_PORT_05_PIN_14 /* P514 / IIC2 SDA2, external smell sensor */

typedef struct st_collect_pulse_raw_sample
{
    uint16_t cun;
    uint16_t guan;
    uint16_t chi;
    uint16_t pressure;
} collect_pulse_raw_sample_t;

typedef struct st_collect_pulse_adc_status
{
    collect_pulse_raw_sample_t latest;
    collect_pulse_raw_sample_t min;
    collect_pulse_raw_sample_t max;
    bool initialized;
    bool running;
    bool scan_in_progress;
    bool latest_valid;
    uint32_t timer_count;
    uint32_t scan_start_count;
    uint32_t scan_done_count;
    uint32_t overrun_count;
    uint32_t read_error_count;
    uint32_t sample_sequence;
    int32_t last_error;
    int32_t last_read_error;
} collect_pulse_adc_status_t;

fsp_err_t collect_board_init(void);
fsp_err_t collect_board_pulse_adc_init(void);
fsp_err_t collect_board_pulse_adc_start(void);
void collect_board_pulse_adc_stop(void);
void collect_board_pulse_adc_status_get(collect_pulse_adc_status_t * p_status);

void collect_board_pump_on(void);
void collect_board_pump_off(void);
void collect_board_valve_vent_on(void);
void collect_board_valve_vent_off(void);
void collect_board_emergency_stop(void);
void collect_board_output_enable(void);
void collect_board_output_inhibit(void);

bool collect_board_pump_is_on(void);
bool collect_board_valve_is_on(void);
bool collect_board_output_is_inhibited(void);

void qiezhen_pulse_adc_callback(adc_callback_args_t * p_args);
void qiezhen_pulse_timer_callback(timer_callback_args_t * p_args);

#endif /* COLLECT_BOARD_H_ */
