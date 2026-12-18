/*
 * Host unit test for the BMP180 compensation (no hardware needed).
 *
 * Uses the worked example from the Bosch data sheet / course handout:
 * with the calibration below, UT = 27898, UP = 23843 and oss = 0 the result
 * must be T = 150 (15.0 degC) and p = 69964 Pa (+-1).
 *
 * Build and run:  make -C tests/host
 */
#include <assert.h>
#include <stdio.h>

#include "../../Core/Inc/bmp180_math.h"

int main(void)
{
    const bmp180_calib_t calib = {
        .ac1 = 408,   .ac2 = -72,  .ac3 = -14383,
        .ac4 = 32741, .ac5 = 32757, .ac6 = 23153,
        .b1  = 6190,  .b2  = 4,    .mb  = -32768,
        .mc  = -8711, .md  = 2868
    };
    bmp180_value_t v;

    bmp180_compensate(&calib, 27898, 23843, 0, &v);
    printf("test_bmp180: T=%ld (0.1 C), p=%ld Pa, B5=%ld\n",
           (long)v.temperature_0p1, (long)v.pressure_pa, (long)v.b5);

    assert(v.temperature_0p1 == 150);
    assert(v.pressure_pa >= 69963 && v.pressure_pa <= 69965);

    puts("test_bmp180: OK");
    return 0;
}
