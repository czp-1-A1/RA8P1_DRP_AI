#ifndef SHARED_I2C_H_
#define SHARED_I2C_H_

#include <stdbool.h>
#include <stdint.h>

#include "FreeRTOS.h"

bool shared_i2c_lock(TickType_t ticks_to_wait);
void shared_i2c_unlock(void);

extern volatile uint32_t g_shared_i2c_diag_lock_count;
extern volatile uint32_t g_shared_i2c_diag_timeout_count;

#endif /* SHARED_I2C_H_ */
