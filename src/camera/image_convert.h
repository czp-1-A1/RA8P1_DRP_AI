#ifndef IMAGE_CONVERT_H_
#define IMAGE_CONVERT_H_

#include <stdint.h>

void yuv422_to_rgb565_centered_display(uint8_t const * p_yuv, uint16_t * p_rgb565);
void yuv422_to_rgb565_scaled(uint8_t const * p_yuv,
                             uint32_t src_w,
                             uint32_t src_h,
                             uint16_t * p_rgb565,
                             uint32_t dst_w,
                             uint32_t dst_h);
void yuv422_to_rgb565_scaled_stride(uint8_t const * p_yuv,
                                    uint32_t src_w,
                                    uint32_t src_h,
                                    uint16_t * p_rgb565,
                                    uint32_t dst_w,
                                    uint32_t dst_h,
                                    uint32_t dst_stride_pixels);
void rgb888_to_rgb565(uint8_t const * p_rgb888, uint16_t * p_rgb565, uint32_t pixels);

#endif /* IMAGE_CONVERT_H_ */
