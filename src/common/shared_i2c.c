#include "shared_i2c.h"

#include "semphr.h"

static SemaphoreHandle_t g_shared_i2c_sem;
static StaticSemaphore_t g_shared_i2c_sem_memory;

volatile uint32_t g_shared_i2c_diag_lock_count;
volatile uint32_t g_shared_i2c_diag_timeout_count;

bool shared_i2c_lock(TickType_t ticks_to_wait)
{
    if (NULL == g_shared_i2c_sem)
    {
        taskENTER_CRITICAL();
        if (NULL == g_shared_i2c_sem)
        {
            g_shared_i2c_sem = xSemaphoreCreateBinaryStatic(&g_shared_i2c_sem_memory);
            if (NULL != g_shared_i2c_sem)
            {
                (void) xSemaphoreGive(g_shared_i2c_sem);
            }
        }
        taskEXIT_CRITICAL();
    }

    if ((NULL != g_shared_i2c_sem) && (pdTRUE == xSemaphoreTake(g_shared_i2c_sem, ticks_to_wait)))
    {
        g_shared_i2c_diag_lock_count++;
        return true;
    }
    else
    {
        g_shared_i2c_diag_timeout_count++;
        return false;
    }
}

void shared_i2c_unlock(void)
{
    if (NULL != g_shared_i2c_sem)
    {
        (void) xSemaphoreGive(g_shared_i2c_sem);
    }
}
