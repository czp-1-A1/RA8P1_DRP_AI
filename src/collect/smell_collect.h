#ifndef SMELL_COLLECT_H_
#define SMELL_COLLECT_H_

#include <stdbool.h>
#include <stdint.h>

#include "collect/collect_board.h"

#define SMELL_COLLECT_SHT40_ADDRESS_7BIT          (0x44U)
#define SMELL_COLLECT_SHT40_CMD_MEASURE_HIGH_PREC (0xFDU)
#define SMELL_COLLECT_SHT40_CMD_SOFT_RESET        (0x94U)
#define SMELL_COLLECT_SHT40_CMD_READ_SERIAL       (0x89U)

typedef struct st_smell_collect_result
{
    uint16_t mq136_raw;
    uint16_t mq136_raw_filtered;
    uint16_t mq136_probe_raw[3];
    float mq136_voltage;
    uint32_t mq136_voltage_mv;
    float temperature_c;
    float humidity_rh;
    bool mq136_valid;
    bool sht40_valid;
    uint32_t mq136_sample_count;
    uint8_t mq136_adc_channel;
    uint8_t mq136_probe_valid_mask;
    uint32_t sht40_sample_count;
    uint32_t last_update_ms;
    uint32_t last_sht40_update_ms;
    int32_t adc_error;
    int32_t last_read_error;
    int32_t iic_error;
    uint32_t adc_warning_count;
    uint32_t sht40_crc_error_count;
    bool running;
    bool adc_ready;
    bool iic_ready;
} smell_collect_result_t;

extern volatile smell_collect_result_t g_smell_debug_snapshot;

void smell_collect_init(void);
fsp_err_t smell_collect_start(void);
void smell_collect_set_mq136_raw(uint16_t raw);
bool smell_collect_decode_sht40(uint8_t const data[6], float * p_temperature_c, float * p_humidity_rh);
void smell_collect_set_sht40_measurement(float temperature_c, float humidity_rh);
void smell_collect_result_get(smell_collect_result_t * p_result);

#endif /* SMELL_COLLECT_H_ */
