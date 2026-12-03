/**
 * @file    hcsr04_math.h
 * @brief   HC-SR04 echo time to distance, integer arithmetic (no HAL, no RTOS).
 *
 * Pure function so it can be tested on the PC. Air temperature comes from the
 * BMP180 in 0.1 degC; the speed of sound is c = 331.3 + 0.606 * T[degC] m/s.
 */
#ifndef HCSR04_MATH_H
#define HCSR04_MATH_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* Valid echo widths: 2 cm .. 4 m, see the course handout. */
#define HCSR04_MIN_US   116u
#define HCSR04_MAX_US   23300u

/**
 * @param echo_us       echo pulse width in microseconds (1 us timer tick)
 * @param air_temp_0p1  air temperature in 0.1 degC (200 = 20.0 degC)
 * @return distance in mm (rounded)
 */
uint32_t hcsr04_echo_to_mm(uint32_t echo_us, int32_t air_temp_0p1);

#ifdef __cplusplus
}
#endif

#endif /* HCSR04_MATH_H */
