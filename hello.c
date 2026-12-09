#include <stdint.h>
#include <stdio.h>

int main(void)
{
    uint8_t reg = 0x0F;
    reg |= (1u << 7);
    reg &= (uint8_t)~(1u << 0);
    printf("reg = 0x%02X\n", reg);
    return 0;
}
