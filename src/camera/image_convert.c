#include "image_convert.h"

#include "app_config.h"

static uint8_t clamp_u8(int32_t value)
{
    if (value < 0)
    {
        return 0U;
    }

    if (value > 255)
    {
        return 255U;
    }

    return (uint8_t) value;
}

static uint16_t yuv_to_rgb565(uint8_t y, uint8_t u, uint8_t v)
{
    int32_t c = (int32_t) y - 16;
    int32_t d = (int32_t) u - 128;
    int32_t e = (int32_t) v - 128;

    if (c < 0)
    {
        c = 0;
    }

    uint8_t r = clamp_u8((298 * c + 409 * e + 128) >> 8);
    uint8_t g = clamp_u8((298 * c - 100 * d - 208 * e + 128) >> 8);
    uint8_t b = clamp_u8((298 * c + 516 * d + 128) >> 8);

    return (uint16_t) (((r & 0xF8U) << 8) | ((g & 0xFCU) << 3) | (b >> 3));
}

void yuv422_to_rgb565_centered_display(uint8_t const * p_yuv, uint16_t * p_rgb565)
{
    uint32_t const x_offset = (APP_DISPLAY_WIDTH - APP_CAMERA_WIDTH) / 2U;

    for (uint32_t y = 0; y < APP_DISPLAY_HEIGHT; y++)
    {
        uint16_t * p_dst = &p_rgb565[y * APP_DISPLAY_STRIDE_PIXELS];

        for (uint32_t x = 0; x < APP_DISPLAY_STRIDE_PIXELS; x++)
        {
            p_dst[x] = 0x0000;
        }

        uint8_t const * p_src = &p_yuv[y * APP_CAMERA_WIDTH * 2U];
        for (uint32_t x = 0; x < APP_CAMERA_WIDTH; x += 2U)
        {
            uint8_t cr = p_src[0];
            uint8_t y0 = p_src[1];
            uint8_t cb = p_src[2];
            uint8_t y1 = p_src[3];

            p_dst[x_offset + x] = yuv_to_rgb565(y0, cb, cr);
            p_dst[x_offset + x + 1U] = yuv_to_rgb565(y1, cb, cr);
            p_src += 4;
        }
    }
}

void yuv422_to_rgb565_scaled(uint8_t const * p_yuv,
                             uint32_t src_w,
                             uint32_t src_h,
                             uint16_t * p_rgb565,
                             uint32_t dst_w,
                             uint32_t dst_h)
{
    yuv422_to_rgb565_scaled_stride(p_yuv, src_w, src_h, p_rgb565, dst_w, dst_h, dst_w);
}

void yuv422_to_rgb565_scaled_stride(uint8_t const * p_yuv,
                                    uint32_t src_w,
                                    uint32_t src_h,
                                    uint16_t * p_rgb565,
                                    uint32_t dst_w,
                                    uint32_t dst_h,
                                    uint32_t dst_stride_pixels)
{
    if ((NULL == p_yuv) || (NULL == p_rgb565) || (0U == src_w) || (0U == src_h) ||
        (0U == dst_w) || (0U == dst_h) || (dst_stride_pixels < dst_w))
    {
        return;
    }

    for (uint32_t y = 0; y < dst_h; y++)
    {
        uint32_t const src_y = (y * src_h) / dst_h;
        uint16_t * p_dst = &p_rgb565[y * dst_stride_pixels];

        for (uint32_t x = 0; x < dst_w; x++)
        {
            uint32_t const src_x = (x * src_w) / dst_w;
            uint32_t const pair_x = src_x & ~1UL;
            uint8_t const * p_src = &p_yuv[((src_y * src_w) + pair_x) * 2U];
            uint8_t const cr = p_src[0];
            uint8_t const y0 = p_src[1];
            uint8_t const cb = p_src[2];
            uint8_t const y1 = p_src[3];
            uint8_t const sample_y = (0U == (src_x & 1U)) ? y0 : y1;

            p_dst[x] = yuv_to_rgb565(sample_y, cb, cr);
        }

        for (uint32_t x = dst_w; x < dst_stride_pixels; x++)
        {
            p_dst[x] = 0x0000U;
        }
    }
}

void rgb888_to_rgb565(uint8_t const * p_rgb888, uint16_t * p_rgb565, uint32_t pixels)
{
    if ((NULL == p_rgb888) || (NULL == p_rgb565))
    {
        return;
    }

    for (uint32_t i = 0; i < pixels; i++)
    {
        uint8_t const r = p_rgb888[(i * 3U) + 0U];
        uint8_t const g = p_rgb888[(i * 3U) + 1U];
        uint8_t const b = p_rgb888[(i * 3U) + 2U];

        p_rgb565[i] = (uint16_t) (((r & 0xF8U) << 8) | ((g & 0xFCU) << 3) | (b >> 3));
    }
}
