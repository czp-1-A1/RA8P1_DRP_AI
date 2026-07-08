#ifndef FRAMEBUFFER_UTILS_H_
#define FRAMEBUFFER_UTILS_H_

#include <stddef.h>
#include <stdbool.h>

void framebuffer_cache_sync(void * p_buffer, size_t bytes);
void framebuffer_cache_invalidate(void * p_buffer, size_t bytes);
bool framebuffer_is_aligned_64(void const * p_buffer);

#endif /* FRAMEBUFFER_UTILS_H_ */
