/**
 * @file    bmp180_math.c
 * @brief   BMP180 compensation, see bmp180_math.h and the course handout.
 */
#include "bmp180_math.h"

void bmp180_compensate(const bmp180_calib_t *calib, int32_t ut, int32_t up,
                       uint8_t oss, bmp180_value_t *out)
{
    const int32_t ac1 = calib->ac1;
    const int32_t ac2 = calib->ac2;
    const int32_t ac3 = calib->ac3;
    const int32_t ac4 = calib->ac4;
    const int32_t ac5 = calib->ac5;
    const int32_t ac6 = calib->ac6;
    const int32_t b1  = calib->b1;
    const int32_t b2  = calib->b2;
    const int32_t mc  = calib->mc;
    const int32_t md  = calib->md;

    /* ---- temperature: linear part + curvature, B5 is in 1/160 degC ---- */
    int32_t x1 = ((ut - ac6) * ac5) >> 15;
    int32_t x2 = (mc << 11) / (x1 + md);
    int32_t b5 = x1 + x2;
    int32_t t  = (b5 + 8) >> 4;              /* 0.1 degC */

    /* ---- pressure: offset B3 and sensitivity B4 depend on temperature ---- */
    const int32_t b6 = b5 - 4000;            /* deviation from 25 degC */

    x1 = (b2 * ((b6 * b6) >> 12)) >> 11;
    x2 = (ac2 * b6) >> 11;
    const int32_t x3 = x1 + x2;
    const int32_t b3 = ((((ac1 * 4) + x3) << oss) + 2) / 4;

    x1 = (ac3 * b6) >> 13;
    x2 = (b1 * ((b6 * b6) >> 12)) >> 16;
    const int32_t b3_corr = x1 + x2;
    const int32_t b4_scale = ((b3_corr + 2) >> 2) + 32768;
    const uint32_t b4 = ((uint32_t)ac4 * (uint32_t)b4_scale) >> 15;

    const uint32_t b7 = ((uint32_t)up - (uint32_t)b3) * (uint32_t)(50000u >> oss);

    int32_t p;
    if (b7 < 0x80000000UL) {                 /* avoid overflow of b7 * 2 */
        p = (int32_t)((b7 * 2u) / b4);
    } else {
        p = (int32_t)((b7 / b4) * 2u);
    }

    /* ---- second-order linearisation, constants are the same for all chips -- */
    x1 = (p >> 8) * (p >> 8);
    x1 = (x1 * 3038) >> 16;
    x2 = (-7357 * p) >> 16;
    p  = p + ((x1 + x2 + 3791) >> 4);

    out->temperature_0p1 = t;
    out->pressure_pa     = p;
    out->b5              = b5;
}
