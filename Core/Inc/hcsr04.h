/**
 * @file    hcsr04.h
 * @brief   HC-SR04 ultrasonic distance sensor with timer hardware (FreeRTOS).
 *
 * Trigger: TIM2 CH1 on PA15, PWM mode 1, 10 us pulse every 60 ms.
 * Echo:    TIM3 CH1/CH2 on PC6, PWM input mode (slave reset on TI1FP1,
 *          CH1 rising, CH2 falling). The CC2 interrupt sends the pulse width
 *          to the waiting task with a task notification - no polling, no delay.
 *
 * The timers are configured at runtime, so a CubeMX code generation does not
 * overwrite this setup. The equivalent CubeMX values (at the 16 MHz APB1 timer
 * clock of this project) are in the README.
 */
#ifndef HCSR04_H
#define HCSR04_H

#ifdef __cplusplus
extern "C" {
#endif

#include "main.h"
#include "hcsr04_math.h"

#include "FreeRTOS.h"
#include "task.h"

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    HCSR04_OK = 0,
    HCSR04_ERR_PARAM,
    HCSR04_ERR_CLOCK,      /**< timer clock is not a multiple of 1 MHz   */
    HCSR04_ERR_HAL,
    HCSR04_ERR_TIMEOUT,    /**< no echo within the timeout                */
    HCSR04_ERR_RANGE       /**< echo outside 2 cm .. 4 m                  */
} hcsr04_status_t;

typedef struct {
    TaskHandle_t task;      /**< task that waits for the echo width        */
    bool         started;
} hcsr04_t;

/**
 * Configure both timers and the pins, start the trigger PWM and the echo
 * capture interrupt. Must be called from the task that later calls
 * hcsr04_wait_echo(), because that task receives the notifications.
 */
hcsr04_status_t hcsr04_start(hcsr04_t *dev);

/**
 * Sleep until the next echo pulse was captured, at most @p timeout.
 * Stale notifications are discarded first, so the returned value belongs to
 * a pulse that ended after this call (the first measurement after start may
 * still be a partial pulse and should be discarded by the caller).
 */
hcsr04_status_t hcsr04_wait_echo(hcsr04_t *dev, uint32_t *echo_us, TickType_t timeout);

#ifdef __cplusplus
}
#endif

#endif /* HCSR04_H */
