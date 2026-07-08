#include <stdint.h>

#include "bsp_api.h"

typedef struct st_app_fault_info
{
    uint32_t exception_number;
    uint32_t r0;
    uint32_t r1;
    uint32_t r2;
    uint32_t r3;
    uint32_t r12;
    uint32_t lr;
    uint32_t pc;
    uint32_t psr;
    uint32_t cfsr;
    uint32_t hfsr;
    uint32_t dfsr;
    uint32_t mmfar;
    uint32_t bfar;
    uint32_t afsr;
} app_fault_info_t;

volatile app_fault_info_t g_app_fault_info;

static void app_fault_capture(uint32_t exception_number, uint32_t const * p_stack_frame) __attribute__((noreturn));
void app_hardfault_handler_c(uint32_t const * p_stack_frame) __attribute__((noreturn));

static void app_fault_capture(uint32_t exception_number, uint32_t const * p_stack_frame)
{
    g_app_fault_info.exception_number = exception_number;

    if (NULL != p_stack_frame)
    {
        g_app_fault_info.r0 = p_stack_frame[0];
        g_app_fault_info.r1 = p_stack_frame[1];
        g_app_fault_info.r2 = p_stack_frame[2];
        g_app_fault_info.r3 = p_stack_frame[3];
        g_app_fault_info.r12 = p_stack_frame[4];
        g_app_fault_info.lr = p_stack_frame[5];
        g_app_fault_info.pc = p_stack_frame[6];
        g_app_fault_info.psr = p_stack_frame[7];
    }

    g_app_fault_info.cfsr = SCB->CFSR;
    g_app_fault_info.hfsr = SCB->HFSR;
    g_app_fault_info.dfsr = SCB->DFSR;
    g_app_fault_info.mmfar = SCB->MMFAR;
    g_app_fault_info.bfar = SCB->BFAR;
    g_app_fault_info.afsr = SCB->AFSR;

    __BKPT(0);
    while (1)
    {
        __NOP();
    }
}

void app_hardfault_handler_c(uint32_t const * p_stack_frame)
{
    app_fault_capture(3U, p_stack_frame);
}

void HardFault_Handler(void) __attribute__((naked));
void HardFault_Handler(void)
{
    __asm volatile
    (
        "tst lr, #4        \n"
        "ite eq            \n"
        "mrseq r0, msp     \n"
        "mrsne r0, psp     \n"
        "b app_hardfault_handler_c \n"
    );
}

void MemManage_Handler(void)
{
    app_fault_capture(4U, NULL);
}

void BusFault_Handler(void)
{
    app_fault_capture(5U, NULL);
}

void UsageFault_Handler(void)
{
    app_fault_capture(6U, NULL);
}

void SecureFault_Handler(void)
{
    app_fault_capture(7U, NULL);
}
