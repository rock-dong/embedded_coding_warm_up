#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Lives in its own translation unit (kernels.c): without LTO the compiler cannot inline it into main.cpp. */
uint32_t mix_extern(uint32_t acc, uint32_t value);

#ifdef __cplusplus
}
#endif
