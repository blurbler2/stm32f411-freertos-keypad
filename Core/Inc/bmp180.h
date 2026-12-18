/**
 * @file    bmp180.h
 * @brief   BMP180 pressure/temperature sensor on the shared I2C bus (FreeRTOS).
 *
 * The sensor is measured by one task; every I2C transfer takes the bus mutex
 * that is also used by the LCD driver, and gives it back before the conversion
 * delay. The mutex therefore never covers the 4.5..25.5 ms conversion time.
 */
#ifndef BMP180_H
#define BMP180_H

#ifdef __cplusplus
extern "C" {
#endif

#include "main.h"
#include "bmp180_math.h"

#include "FreeRTOS.h"
#include "semphr.h"

#include <stdbool.h>
#include <stdint.h>

/* 7-bit address, the HAL wants it shifted left by one (0xEE) */
#define BMP180_I2C_ADDR     0x77u
#define BMP180_CHIP_ID      0x55u
#define BMP180_OSS_DEFAULT  1u      /* standard: 2x internal averaging */

typedef enum {
    BMP180_OK = 0,
    BMP180_ERR_PARAM,
    BMP180_ERR_BUSY,        /**< bus mutex not available in time        */
    BMP180_ERR_I2C,         /**< no ACK / HAL transfer failed           */
    BMP180_ERR_ID,          /**< chip ID is not 0x55                    */
    BMP180_ERR_CALIB        /**< calibration contains 0x0000 or 0xFFFF  */
} bmp180_status_t;

typedef struct {
    I2C_HandleTypeDef *hi2c;
    SemaphoreHandle_t  bus_mutex;
    uint8_t            oss;         /* 0..3 */
    bool               ready;
    bmp180_calib_t     calib;
    bmp180_value_t     value;
} bmp180_t;

/**
 * Read the chip ID and the 22 calibration bytes. Call in task context after
 * the scheduler and the LCD driver are started.
 */
bmp180_status_t bmp180_init(bmp180_t *bmp, I2C_HandleTypeDef *hi2c,
                            SemaphoreHandle_t bus_mutex, uint8_t oss);

/**
 * One temperature and one pressure conversion (about 13 ms with oss = 1).
 * The bus mutex is held only for the register transfers, not while waiting.
 */
bmp180_status_t bmp180_measure(bmp180_t *bmp);

#ifdef __cplusplus
}
#endif

#endif /* BMP180_H */
