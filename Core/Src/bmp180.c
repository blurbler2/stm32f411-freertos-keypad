/**
 * @file    bmp180.c
 * @brief   BMP180 driver: register access with the shared bus mutex and the
 *          data sheet measurement sequence. See bmp180.h.
 */
#include "bmp180.h"

#define REG_CALIB        0xAAu
#define REG_CHIP_ID      0xD0u
#define REG_CTRL_MEAS    0xF4u
#define REG_OUT          0xF6u

#define CMD_TEMPERATURE  0x2Eu
#define CMD_PRESSURE     0x34u   /* + (oss << 6) */

#define I2C_TIMEOUT_MS   10u
#define MUTEX_TIMEOUT_MS 50u

static uint16_t be16u(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static bmp180_status_t read_regs(bmp180_t *bmp, uint8_t reg, uint8_t *buf, uint16_t len)
{
    HAL_StatusTypeDef st;

    if (bmp == NULL || bmp->hi2c == NULL || bmp->bus_mutex == NULL || buf == NULL) {
        return BMP180_ERR_PARAM;
    }
    if (xSemaphoreTake(bmp->bus_mutex, pdMS_TO_TICKS(MUTEX_TIMEOUT_MS)) != pdTRUE) {
        return BMP180_ERR_BUSY;
    }
    st = HAL_I2C_Mem_Read(bmp->hi2c, (uint16_t)(BMP180_I2C_ADDR << 1), reg,
                          I2C_MEMADD_SIZE_8BIT, buf, len, I2C_TIMEOUT_MS);
    (void)xSemaphoreGive(bmp->bus_mutex);
    return (st == HAL_OK) ? BMP180_OK : BMP180_ERR_I2C;
}

static bmp180_status_t write_reg(bmp180_t *bmp, uint8_t reg, uint8_t value)
{
    HAL_StatusTypeDef st;

    if (bmp == NULL || bmp->hi2c == NULL || bmp->bus_mutex == NULL) {
        return BMP180_ERR_PARAM;
    }
    if (xSemaphoreTake(bmp->bus_mutex, pdMS_TO_TICKS(MUTEX_TIMEOUT_MS)) != pdTRUE) {
        return BMP180_ERR_BUSY;
    }
    st = HAL_I2C_Mem_Write(bmp->hi2c, (uint16_t)(BMP180_I2C_ADDR << 1), reg,
                           I2C_MEMADD_SIZE_8BIT, &value, 1u, I2C_TIMEOUT_MS);
    (void)xSemaphoreGive(bmp->bus_mutex);
    return (st == HAL_OK) ? BMP180_OK : BMP180_ERR_I2C;
}

/** vTaskDelay waits (n-1)..n ticks; +1 makes sure the conversion is over. */
static void wait_ms(uint32_t ms)
{
    vTaskDelay(pdMS_TO_TICKS(ms) + 1u);
}

bmp180_status_t bmp180_init(bmp180_t *bmp, I2C_HandleTypeDef *hi2c,
                            SemaphoreHandle_t bus_mutex, uint8_t oss)
{
    uint8_t id = 0;
    uint8_t raw[22];
    bmp180_status_t st;

    if (bmp == NULL || hi2c == NULL || bus_mutex == NULL || oss > 3u) {
        return BMP180_ERR_PARAM;
    }
    bmp->hi2c      = hi2c;
    bmp->bus_mutex = bus_mutex;
    bmp->oss       = oss;
    bmp->ready     = false;

    st = read_regs(bmp, REG_CHIP_ID, &id, 1u);
    if (st != BMP180_OK) {
        return st;
    }
    if (id != BMP180_CHIP_ID) {
        return BMP180_ERR_ID;
    }

    st = read_regs(bmp, REG_CALIB, raw, (uint16_t)sizeof(raw));
    if (st != BMP180_OK) {
        return st;
    }

    /* 0x0000 or 0xFFFF in any constant means a broken transfer or sensor */
    for (uint8_t i = 0; i < sizeof(raw); i += 2u) {
        uint16_t word = be16u(&raw[i]);
        if (word == 0x0000u || word == 0xFFFFu) {
            return BMP180_ERR_CALIB;
        }
    }

    bmp->calib.ac1 = (int16_t)be16u(&raw[0]);
    bmp->calib.ac2 = (int16_t)be16u(&raw[2]);
    bmp->calib.ac3 = (int16_t)be16u(&raw[4]);
    bmp->calib.ac4 = be16u(&raw[6]);
    bmp->calib.ac5 = be16u(&raw[8]);
    bmp->calib.ac6 = be16u(&raw[10]);
    bmp->calib.b1  = (int16_t)be16u(&raw[12]);
    bmp->calib.b2  = (int16_t)be16u(&raw[14]);
    bmp->calib.mb  = (int16_t)be16u(&raw[16]);
    bmp->calib.mc  = (int16_t)be16u(&raw[18]);
    bmp->calib.md  = (int16_t)be16u(&raw[20]);

    bmp->ready = true;
    return BMP180_OK;
}

bmp180_status_t bmp180_measure(bmp180_t *bmp)
{
    static const uint8_t pressure_wait_ms[4] = { 5u, 8u, 14u, 26u };
    uint8_t buf[3];
    bmp180_status_t st;

    if (bmp == NULL || !bmp->ready) {
        return BMP180_ERR_PARAM;
    }

    /* temperature first: the pressure formula needs B5 */
    st = write_reg(bmp, REG_CTRL_MEAS, CMD_TEMPERATURE);
    if (st != BMP180_OK) {
        return st;
    }
    wait_ms(5u);
    st = read_regs(bmp, REG_OUT, buf, 2u);
    if (st != BMP180_OK) {
        return st;
    }
    const int32_t ut = (int32_t)(((uint16_t)buf[0] << 8) | (uint16_t)buf[1]);

    st = write_reg(bmp, REG_CTRL_MEAS,
                   (uint8_t)(CMD_PRESSURE | (uint8_t)(bmp->oss << 6)));
    if (st != BMP180_OK) {
        return st;
    }
    wait_ms(pressure_wait_ms[bmp->oss]);
    st = read_regs(bmp, REG_OUT, buf, 3u);
    if (st != BMP180_OK) {
        return st;
    }

    const uint32_t up_raw = ((uint32_t)buf[0] << 16) | ((uint32_t)buf[1] << 8) |
                            (uint32_t)buf[2];
    const int32_t up = (int32_t)(up_raw >> (8u - bmp->oss));

    bmp180_compensate(&bmp->calib, ut, up, bmp->oss, &bmp->value);
    return BMP180_OK;
}
