/**
 * @file    hcsr04_math.c
 * @brief   HC-SR04 distance conversion, see hcsr04_math.h.
 */
#include "hcsr04_math.h"

uint32_t hcsr04_echo_to_mm(uint32_t echo_us, int32_t air_temp_0p1)
{
    /* c4 = c * 10000, with c in m/s and temperature in 0.1 degC:
     * c = 331.3 + 0.606 * (temp_0p1 / 10)  ->  c4 = 3313000 + 606 * temp_0p1 */
    const int64_t c4 = 3313000 + 606 * (int64_t)air_temp_0p1;

    /* s = c * t / 2; in mm: echo_us * c4 / 2e7, rounded by adding half */
    return (uint32_t)(((int64_t)echo_us * c4 + 10000000) / 20000000);
}
