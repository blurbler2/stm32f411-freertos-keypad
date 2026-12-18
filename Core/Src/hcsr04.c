/**
 * @file    hcsr04.c
 * @brief   HC-SR04 driver: TIM2 trigger PWM, TIM3 PWM input, task notification.
 */
#include "hcsr04.h"

#define TRIGGER_PERIOD_US   60000u  /* >= 60 ms between two measurements */
#define TRIGGER_PULSE_US    10u

static TIM_HandleTypeDef s_htim_trigger;   /* TIM2, PA15 */
static TIM_HandleTypeDef s_htim_echo;      /* TIM3, PC6  */
static hcsr04_t         *s_dev;

/** APB1 timer clock: PCLK1, doubled when the APB1 prescaler is not 1. */
static uint32_t timer_clock_hz(void)
{
    const uint32_t pclk1 = HAL_RCC_GetPCLK1Freq();

    if ((RCC->CFGR & RCC_CFGR_PPRE1) == RCC_CFGR_PPRE1_DIV1) {
        return pclk1;
    }
    return pclk1 * 2u;
}

static void gpio_init(void)
{
    GPIO_InitTypeDef gpio = {0};

    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();

    /* PA15 = TIM2_CH1 (trigger output) */
    gpio.Pin       = GPIO_PIN_15;
    gpio.Mode      = GPIO_MODE_AF_PP;
    gpio.Pull      = GPIO_NOPULL;
    gpio.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = GPIO_AF1_TIM2;
    HAL_GPIO_Init(GPIOA, &gpio);

    /* PC6 = TIM3_CH1 (echo input); no pull-up: it is driven by the shifter */
    gpio.Pin       = GPIO_PIN_6;
    gpio.Alternate = GPIO_AF2_TIM3;
    HAL_GPIO_Init(GPIOC, &gpio);
}

hcsr04_status_t hcsr04_start(hcsr04_t *dev)
{
    if (dev == NULL) {
        return HCSR04_ERR_PARAM;
    }
    if (dev->started) {
        return HCSR04_OK;
    }

    const uint32_t timclk = timer_clock_hz();
    if (timclk < 1000000u) {
        return HCSR04_ERR_CLOCK;
    }
    const uint32_t psc = timclk / 1000000u - 1u;   /* 1 tick = 1 us */
    if (psc > 0xFFFFu) {
        return HCSR04_ERR_CLOCK;
    }

    __HAL_RCC_TIM2_CLK_ENABLE();
    __HAL_RCC_TIM3_CLK_ENABLE();
    gpio_init();

    /* ---- trigger: 10 us high every 60 ms ---- */
    s_htim_trigger.Instance               = TIM2;
    s_htim_trigger.Init.Prescaler         = psc;
    s_htim_trigger.Init.CounterMode       = TIM_COUNTERMODE_UP;
    s_htim_trigger.Init.Period            = TRIGGER_PERIOD_US - 1u;
    s_htim_trigger.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;
    s_htim_trigger.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    if (HAL_TIM_PWM_Init(&s_htim_trigger) != HAL_OK) {
        return HCSR04_ERR_HAL;
    }

    TIM_OC_InitTypeDef oc = {0};
    oc.OCMode     = TIM_OCMODE_PWM1;
    oc.Pulse      = TRIGGER_PULSE_US;
    oc.OCPolarity = TIM_OCPOLARITY_HIGH;
    oc.OCFastMode = TIM_OCFAST_DISABLE;
    if (HAL_TIM_PWM_ConfigChannel(&s_htim_trigger, &oc, TIM_CHANNEL_1) != HAL_OK) {
        return HCSR04_ERR_HAL;
    }

    /* ---- echo: PWM input, CH1 rising direct, CH2 falling indirect ---- */
    s_htim_echo.Instance               = TIM3;
    s_htim_echo.Init.Prescaler         = psc;
    s_htim_echo.Init.CounterMode       = TIM_COUNTERMODE_UP;
    s_htim_echo.Init.Period            = 0xFFFFu;   /* 65.5 ms > 38 ms max echo */
    s_htim_echo.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;
    s_htim_echo.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
    if (HAL_TIM_IC_Init(&s_htim_echo) != HAL_OK) {
        return HCSR04_ERR_HAL;
    }

    TIM_IC_InitTypeDef ic = {0};
    ic.ICPolarity  = TIM_ICPOLARITY_RISING;
    ic.ICSelection = TIM_ICSELECTION_DIRECTTI;
    ic.ICPrescaler = TIM_ICPSC_DIV1;
    ic.ICFilter    = 0;
    if (HAL_TIM_IC_ConfigChannel(&s_htim_echo, &ic, TIM_CHANNEL_1) != HAL_OK) {
        return HCSR04_ERR_HAL;
    }
    ic.ICPolarity  = TIM_ICPOLARITY_FALLING;
    ic.ICSelection = TIM_ICSELECTION_INDIRECTTI;
    if (HAL_TIM_IC_ConfigChannel(&s_htim_echo, &ic, TIM_CHANNEL_2) != HAL_OK) {
        return HCSR04_ERR_HAL;
    }

    TIM_SlaveConfigTypeDef slave = {0};
    slave.SlaveMode       = TIM_SLAVEMODE_RESET;
    slave.InputTrigger    = TIM_TS_TI1FP1;
    slave.TriggerPolarity = TIM_INPUTCHANNELPOLARITY_RISING;
    slave.TriggerPrescaler = TIM_ICPSC_DIV1;
    slave.TriggerFilter   = 0;
    if (HAL_TIM_SlaveConfigSynchro(&s_htim_echo, &slave) != HAL_OK) {
        return HCSR04_ERR_HAL;
    }

    s_dev        = dev;
    dev->task    = xTaskGetCurrentTaskHandle();
    dev->started = false;
    if (dev->task == NULL) {
        s_dev = NULL;
        return HCSR04_ERR_PARAM;
    }

    HAL_NVIC_SetPriority(TIM3_IRQn, 5, 0);   /* >= configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY */
    HAL_NVIC_EnableIRQ(TIM3_IRQn);

    if (HAL_TIM_PWM_Start(&s_htim_trigger, TIM_CHANNEL_1) != HAL_OK) {
        return HCSR04_ERR_HAL;
    }
    if (HAL_TIM_IC_Start(&s_htim_echo, TIM_CHANNEL_1) != HAL_OK) {
        return HCSR04_ERR_HAL;
    }
    if (HAL_TIM_IC_Start_IT(&s_htim_echo, TIM_CHANNEL_2) != HAL_OK) {
        return HCSR04_ERR_HAL;
    }

    dev->started = true;
    return HCSR04_OK;
}

hcsr04_status_t hcsr04_wait_echo(hcsr04_t *dev, uint32_t *echo_us, TickType_t timeout)
{
    uint32_t width = 0;

    if (dev == NULL || !dev->started || echo_us == NULL) {
        return HCSR04_ERR_PARAM;
    }

    /* Drop a value captured before this call (e.g. the first partial pulse) */
    (void)xTaskNotifyStateClear(NULL);

    if (xTaskNotifyWait(0u, 0xFFFFFFFFu, &width, timeout) != pdTRUE) {
        return HCSR04_ERR_TIMEOUT;
    }
    if (width < HCSR04_MIN_US || width > HCSR04_MAX_US) {
        return HCSR04_ERR_RANGE;
    }

    *echo_us = width;
    return HCSR04_OK;
}

/** TIM3 capture/compare interrupt (strong override of the startup vector). */
void TIM3_IRQHandler(void)
{
    HAL_TIM_IRQHandler(&s_htim_echo);
}

/** Called by the HAL for both capture channels of TIM3. */
void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *htim)
{
    if (s_dev == NULL || htim != &s_htim_echo ||
        htim->Channel != HAL_TIM_ACTIVE_CHANNEL_2) {
        return;
    }

    const uint32_t width_us = HAL_TIM_ReadCapturedValue(htim, TIM_CHANNEL_2);
    BaseType_t woken = pdFALSE;

    (void)xTaskNotifyFromISR(s_dev->task, width_us, eSetValueWithOverwrite, &woken);
    portYIELD_FROM_ISR(woken);
}
