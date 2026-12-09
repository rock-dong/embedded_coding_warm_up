#include "kernels.h"

uint32_t mix_extern(uint32_t acc, uint32_t value) {
    return acc * 31u + value;
}
