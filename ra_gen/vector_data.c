/* generated vector source file - do not edit */
#include "bsp_api.h"
/* Do not build these data structures if no interrupts are currently allocated because IAR will have build errors. */
#if VECTOR_DATA_IRQ_COUNT > 0
        BSP_DONT_REMOVE const fsp_vector_t g_vector_table[BSP_ICU_VECTOR_NUM_ENTRIES] BSP_PLACE_IN_SECTION(BSP_SECTION_APPLICATION_VECTORS) =
        {
                        [0] = adc_b_limclpi_isr, /* ADC LIMCLPI (Limiter clip interrupt with the limit table 0 to 7) */
            [1] = adc_b_err0_isr, /* ADC ERR0 (A/D converter unit 0 Error) */
            [2] = adc_b_err1_isr, /* ADC ERR1 (A/D converter unit 1 Error) */
            [3] = adc_b_resovf0_isr, /* ADC RESOVF0 (A/D conversion overflow on A/D converter unit 0) */
            [4] = adc_b_resovf1_isr, /* ADC RESOVF1 (A/D conversion overflow on A/D converter unit 1) */
            [5] = adc_b_calend0_isr, /* ADC CALEND0 (End of calibration of A/D converter unit 0) */
            [6] = adc_b_calend1_isr, /* ADC CALEND1 (End of calibration of A/D converter unit 1) */
            [7] = adc_b_adi1_isr, /* ADC ADI1 (End of A/D scanning operation(Gr.1)) */
            [8] = adc_b_adi2_isr, /* ADC ADI2 (End of A/D scanning operation(Gr.2)) */
            [9] = adc_b_adi3_isr, /* ADC ADI3 (End of A/D scanning operation(Gr.3)) */
            [10] = adc_b_adi4_isr, /* ADC ADI4 (End of A/D scanning operation(Gr.4)) */
            [11] = adc_b_fifoovf_isr, /* ADC FIFOOVF (FIFO data overflow) */
            [12] = adc_b_fiforeq0_isr, /* ADC FIFOREQ0 (FIFO data read request interrupt(Gr.0)) */
            [13] = adc_b_fiforeq1_isr, /* ADC FIFOREQ1 (FIFO data read request interrupt(Gr.1)) */
            [14] = adc_b_fiforeq2_isr, /* ADC FIFOREQ2 (FIFO data read request interrupt(Gr.2)) */
            [15] = adc_b_fiforeq3_isr, /* ADC FIFOREQ3 (FIFO data read request interrupt(Gr.3)) */
            [16] = adc_b_fiforeq4_isr, /* ADC FIFOREQ4 (FIFO data read request interrupt(Gr.4)) */
            [17] = gpt_counter_overflow_isr, /* GPT10 COUNTER OVERFLOW (Overflow) */
            [18] = iic_master_rxi_isr, /* IIC2 RXI (Receive data full) */
            [19] = iic_master_txi_isr, /* IIC2 TXI (Transmit data empty) */
            [20] = iic_master_tei_isr, /* IIC2 TEI (Transmit end) */
            [21] = iic_master_eri_isr, /* IIC2 ERI (Transfer error) */
            [22] = glcdc_line_detect_isr, /* GLCDC LINE DETECT (Specified line) */
            [23] = mipi_dsi_seq0_isr, /* MIPIDSI SEQ0 (Sequence operation channel 0 interrupt) */
            [24] = mipi_dsi_seq1_isr, /* MIPIDSI SEQ1 (Sequence operation channel 1 interrupt) */
            [25] = mipi_dsi_vin1_isr, /* MIPIDSI VIN1 (Video-Input operation channel1 interrupt) */
            [26] = mipi_dsi_rcv_isr, /* MIPIDSI RCV (DSI packet receive interrupt) */
            [27] = mipi_dsi_ferr_isr, /* MIPIDSI FERR (DSI fatal error interrupt) */
            [28] = mipi_dsi_ppi_isr, /* MIPIDSI PPI (DSI D-PHY PPI interrupt) */
            [29] = ceu_isr, /* CEU CEUI (CEU interrupt) */
            [30] = iic_master_rxi_isr, /* IIC0 RXI (Receive data full) */
            [31] = iic_master_txi_isr, /* IIC0 TXI (Transmit data empty) */
            [32] = iic_master_tei_isr, /* IIC0 TEI (Transmit end) */
            [33] = iic_master_eri_isr, /* IIC0 ERI (Transfer error) */
            [34] = sci_b_uart_rxi_isr, /* SCI9 RXI (Receive data full) */
            [35] = sci_b_uart_txi_isr, /* SCI9 TXI (Transmit data empty) */
            [36] = sci_b_uart_tei_isr, /* SCI9 TEI (Transmit end) */
            [37] = sci_b_uart_eri_isr, /* SCI9 ERI (Receive error) */
            [38] = rm_ethosu_isr, /* NPU IRQ (NPU IRQ) */
            [39] = sci_b_uart_rxi_isr, /* SCI0 RXI (Receive data full) */
            [40] = sci_b_uart_txi_isr, /* SCI0 TXI (Transmit data empty) */
            [41] = sci_b_uart_tei_isr, /* SCI0 TEI (Transmit end) */
            [42] = sci_b_uart_eri_isr, /* SCI0 ERI (Receive error) */
        };
        #if BSP_FEATURE_ICU_HAS_IELSR
        const bsp_interrupt_event_t g_interrupt_event_link_select[BSP_ICU_VECTOR_NUM_ENTRIES] =
        {
            [0] = BSP_PRV_VECT_ENUM(EVENT_ADC_LIMCLPI,GROUP0), /* ADC LIMCLPI (Limiter clip interrupt with the limit table 0 to 7) */
            [1] = BSP_PRV_VECT_ENUM(EVENT_ADC_ERR0,GROUP1), /* ADC ERR0 (A/D converter unit 0 Error) */
            [2] = BSP_PRV_VECT_ENUM(EVENT_ADC_ERR1,GROUP2), /* ADC ERR1 (A/D converter unit 1 Error) */
            [3] = BSP_PRV_VECT_ENUM(EVENT_ADC_RESOVF0,GROUP3), /* ADC RESOVF0 (A/D conversion overflow on A/D converter unit 0) */
            [4] = BSP_PRV_VECT_ENUM(EVENT_ADC_RESOVF1,GROUP4), /* ADC RESOVF1 (A/D conversion overflow on A/D converter unit 1) */
            [5] = BSP_PRV_VECT_ENUM(EVENT_ADC_CALEND0,GROUP5), /* ADC CALEND0 (End of calibration of A/D converter unit 0) */
            [6] = BSP_PRV_VECT_ENUM(EVENT_ADC_CALEND1,GROUP6), /* ADC CALEND1 (End of calibration of A/D converter unit 1) */
            [7] = BSP_PRV_VECT_ENUM(EVENT_ADC_ADI1,GROUP7), /* ADC ADI1 (End of A/D scanning operation(Gr.1)) */
            [8] = BSP_PRV_VECT_ENUM(EVENT_ADC_ADI2,GROUP0), /* ADC ADI2 (End of A/D scanning operation(Gr.2)) */
            [9] = BSP_PRV_VECT_ENUM(EVENT_ADC_ADI3,GROUP1), /* ADC ADI3 (End of A/D scanning operation(Gr.3)) */
            [10] = BSP_PRV_VECT_ENUM(EVENT_ADC_ADI4,GROUP2), /* ADC ADI4 (End of A/D scanning operation(Gr.4)) */
            [11] = BSP_PRV_VECT_ENUM(EVENT_ADC_FIFOOVF,GROUP3), /* ADC FIFOOVF (FIFO data overflow) */
            [12] = BSP_PRV_VECT_ENUM(EVENT_ADC_FIFOREQ0,GROUP4), /* ADC FIFOREQ0 (FIFO data read request interrupt(Gr.0)) */
            [13] = BSP_PRV_VECT_ENUM(EVENT_ADC_FIFOREQ1,GROUP5), /* ADC FIFOREQ1 (FIFO data read request interrupt(Gr.1)) */
            [14] = BSP_PRV_VECT_ENUM(EVENT_ADC_FIFOREQ2,GROUP6), /* ADC FIFOREQ2 (FIFO data read request interrupt(Gr.2)) */
            [15] = BSP_PRV_VECT_ENUM(EVENT_ADC_FIFOREQ3,GROUP7), /* ADC FIFOREQ3 (FIFO data read request interrupt(Gr.3)) */
            [16] = BSP_PRV_VECT_ENUM(EVENT_ADC_FIFOREQ4,GROUP0), /* ADC FIFOREQ4 (FIFO data read request interrupt(Gr.4)) */
            [17] = BSP_PRV_VECT_ENUM(EVENT_GPT10_COUNTER_OVERFLOW,GROUP1), /* GPT10 COUNTER OVERFLOW (Overflow) */
            [18] = BSP_PRV_VECT_ENUM(EVENT_IIC2_RXI,GROUP2), /* IIC2 RXI (Receive data full) */
            [19] = BSP_PRV_VECT_ENUM(EVENT_IIC2_TXI,GROUP3), /* IIC2 TXI (Transmit data empty) */
            [20] = BSP_PRV_VECT_ENUM(EVENT_IIC2_TEI,GROUP4), /* IIC2 TEI (Transmit end) */
            [21] = BSP_PRV_VECT_ENUM(EVENT_IIC2_ERI,GROUP5), /* IIC2 ERI (Transfer error) */
            [22] = BSP_PRV_VECT_ENUM(EVENT_GLCDC_LINE_DETECT,GROUP6), /* GLCDC LINE DETECT (Specified line) */
            [23] = BSP_PRV_VECT_ENUM(EVENT_MIPIDSI_SEQ0,GROUP7), /* MIPIDSI SEQ0 (Sequence operation channel 0 interrupt) */
            [24] = BSP_PRV_VECT_ENUM(EVENT_MIPIDSI_SEQ1,GROUP0), /* MIPIDSI SEQ1 (Sequence operation channel 1 interrupt) */
            [25] = BSP_PRV_VECT_ENUM(EVENT_MIPIDSI_VIN1,GROUP1), /* MIPIDSI VIN1 (Video-Input operation channel1 interrupt) */
            [26] = BSP_PRV_VECT_ENUM(EVENT_MIPIDSI_RCV,GROUP2), /* MIPIDSI RCV (DSI packet receive interrupt) */
            [27] = BSP_PRV_VECT_ENUM(EVENT_MIPIDSI_FERR,GROUP3), /* MIPIDSI FERR (DSI fatal error interrupt) */
            [28] = BSP_PRV_VECT_ENUM(EVENT_MIPIDSI_PPI,GROUP4), /* MIPIDSI PPI (DSI D-PHY PPI interrupt) */
            [29] = BSP_PRV_VECT_ENUM(EVENT_CEU_CEUI,GROUP5), /* CEU CEUI (CEU interrupt) */
            [30] = BSP_PRV_VECT_ENUM(EVENT_IIC0_RXI,GROUP6), /* IIC0 RXI (Receive data full) */
            [31] = BSP_PRV_VECT_ENUM(EVENT_IIC0_TXI,GROUP7), /* IIC0 TXI (Transmit data empty) */
            [32] = BSP_PRV_VECT_ENUM(EVENT_IIC0_TEI,FIXED), /* IIC0 TEI (Transmit end) */
            [33] = BSP_PRV_VECT_ENUM(EVENT_IIC0_ERI,FIXED), /* IIC0 ERI (Transfer error) */
            [34] = BSP_PRV_VECT_ENUM(EVENT_SCI9_RXI,FIXED), /* SCI9 RXI (Receive data full) */
            [35] = BSP_PRV_VECT_ENUM(EVENT_SCI9_TXI,FIXED), /* SCI9 TXI (Transmit data empty) */
            [36] = BSP_PRV_VECT_ENUM(EVENT_SCI9_TEI,FIXED), /* SCI9 TEI (Transmit end) */
            [37] = BSP_PRV_VECT_ENUM(EVENT_SCI9_ERI,FIXED), /* SCI9 ERI (Receive error) */
            [38] = BSP_PRV_VECT_ENUM(EVENT_NPU_IRQ,FIXED), /* NPU IRQ (NPU IRQ) */
            [39] = BSP_PRV_VECT_ENUM(EVENT_SCI0_RXI,FIXED), /* SCI0 RXI (Receive data full) */
            [40] = BSP_PRV_VECT_ENUM(EVENT_SCI0_TXI,FIXED), /* SCI0 TXI (Transmit data empty) */
            [41] = BSP_PRV_VECT_ENUM(EVENT_SCI0_TEI,FIXED), /* SCI0 TEI (Transmit end) */
            [42] = BSP_PRV_VECT_ENUM(EVENT_SCI0_ERI,FIXED), /* SCI0 ERI (Receive error) */
        };
        #endif
        #endif
