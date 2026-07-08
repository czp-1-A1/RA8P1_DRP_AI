#include "framebuffer_utils.h"

#include <stdint.h>

#include "bsp_api.h"

#define D_CACHE_LINE_SIZE_BYTES (32U)

void framebuffer_cache_sync(void * p_buffer, size_t bytes)
{
    if ((NULL == p_buffer) || (0U == bytes))
    {
        return;
    }

    uintptr_t start = ((uintptr_t) p_buffer) & ~(uintptr_t) (D_CACHE_LINE_SIZE_BYTES - 1U);
    uintptr_t end = ((uintptr_t) p_buffer) + bytes;
    end = (end + (D_CACHE_LINE_SIZE_BYTES - 1U)) & ~(uintptr_t) (D_CACHE_LINE_SIZE_BYTES - 1U);

    SCB_CleanInvalidateDCache_by_Addr((void *) start, (int32_t) (end - start));
}

void framebuffer_cache_invalidate(void * p_buffer, size_t bytes)
{
    if ((NULL == p_buffer) || (0U == bytes))
    {
        return;
    }

    uintptr_t start = ((uintptr_t) p_buffer) & ~(uintptr_t) (D_CACHE_LINE_SIZE_BYTES - 1U);
    uintptr_t end = ((uintptr_t) p_buffer) + bytes;
    end = (end + (D_CACHE_LINE_SIZE_BYTES - 1U)) & ~(uintptr_t) (D_CACHE_LINE_SIZE_BYTES - 1U);

    SCB_InvalidateDCache_by_Addr((void *) start, (int32_t) (end - start));
}

bool framebuffer_is_aligned_64(void const * p_buffer)
{
    return (0U == (((uintptr_t) p_buffer) & 0x3FU));
}
