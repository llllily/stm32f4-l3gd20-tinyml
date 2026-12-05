/**
 * @file    stm32f429i_discovery.c
 * @brief   STM32F429I-Discovery 开发板 BSP 实现
 *          无 .ioc 方案，手动编写
 */

/* 包含头文件 */
#include "stm32f429i_discovery.h"
#include "stm32f4xx_hal.h"

/**
 * @brief  BSP 初始化
 * @retval 无
 */
void BSP_Init(void)
{
    /* 使能 GPIOD 时钟（LED 所在端口） */
    __HAL_RCC_GPIOD_CLK_ENABLE();

    /* 配置 LED 引脚为推挽输出 */
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    GPIO_InitStruct.Pin   = LED1_PIN | LED2_PIN | LED3_PIN | LED4_PIN;
    GPIO_InitStruct.Mode  = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull  = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(LED1_PORT, &GPIO_InitStruct);

    /* 默认关闭所有 LED */
    BSP_LED_Off(LED1_PIN | LED2_PIN | LED3_PIN | LED4_PIN);
}

/**
 * @brief  点亮 LED
 * @param  led: LED 引脚掩码
 * @retval 无
 */
void BSP_LED_On(uint32_t led)
{
    HAL_GPIO_WritePin(LED1_PORT, led, GPIO_PIN_SET);
}

/**
 * @brief  熄灭 LED
 * @param  led: LED 引脚掩码
 * @retval 无
 */
void BSP_LED_Off(uint32_t led)
{
    HAL_GPIO_WritePin(LED1_PORT, led, GPIO_PIN_RESET);
}

/**
 * @brief  翻转 LED
 * @param  led: LED 引脚掩码
 * @retval 无
 */
void BSP_LED_Toggle(uint32_t led)
{
    HAL_GPIO_TogglePin(LED1_PORT, led);
}