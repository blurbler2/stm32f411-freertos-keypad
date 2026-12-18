/**
 * @file    bmp180_math.h
 * @brief   BMP180 compensation in 32-bit integer arithmetic (no HAL, no RTOS).
 *
 * Pure function, so it can be tested on the PC with the data sheet example
 * (UT = 27898, UP = 23843, oss = 0 -> T = 150, p = 69964 Pa).
 * Formulas and data types are taken unchanged from the Bosch data sheet.
 */
#ifndef BMP180_MATH_H
#define BMP180_MATH_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/** 11 calibration constants from the sensor EEPROM (0xAA..0xBF). */
typedef struct {
    int16_t  ac1;
    int16_t  ac2;
    int16_t  ac3;
    uint16_t ac4;
    uint16_t ac5;
    uint16_t ac6;
    int16_t  b1;
    int16_t  b2;
    int16_t  mb;    /* not used by the formulas, kept for completeness */
    int16_t  mc;
    int16_t  md;
} bmp180_calib_t;

/** Compensated measurement. */
typedef struct {
    int32_t temperature_0p1;   /**< temperature in 0.1 degC (150 = 15.0 degC) */
    int32_t pressure_pa;       /**< pressure in Pa (69964 = 699.64 hPa)       */
    int32_t b5;                /**< temperature in 1/160 degC, kept for pressure */
} bmp180_value_t;

/**
 * Convert the raw values to temperature and pressure.
 *
 * @param calib  calibration constants read from the sensor
 * @param ut     uncompensated temperature (16 bit)
 * @param up     uncompensated pressure, already shifted by (8 - oss)
 * @param oss    oversampling setting 0..3 (must match the command and UP shift)
 * @param out    compensated values
 *
 * All divisions are integer divisions as in the data sheet; shifts on negative
 * values are arithmetic on GCC (host and ARM).
 */
void bmp180_compensate(const bmp180_calib_t *calib, int32_t ut, int32_t up,
                       uint8_t oss, bmp180_value_t *out);

#ifdef __cplusplus
}
#endif

#endif /* BMP180_MATH_H */
