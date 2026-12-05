#ifndef STM32F429I_DISCOVERY_H
#define STM32F429I_DISCOVERY_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* 板载 LED 引脚定义 (STM32F429I-Discovery) */
#define LED1_PIN   GPIO_PIN_12
#define LED1_PORT  GPIOD
#define LED2_PIN   GPIO_PIN_13
#define LED2_PORT  GPIOD
#define LED3_PIN   GPIO_PIN_14
#define LED3_PORT  GPIOD
#define LED4_PIN   GPIO_PIN_15
#define LED4_PORT  GPIOD

/* 板载用户按钮 */
#define USER_BUTTON_PIN   GPIO_PIN_0
#define USER_BUTTON_PORT  GPIOA

/* 初始化 BSP 板级支持包 */
void BSP_Init(void);

/* LED 控制 */
void BSP_LED_On(uint32_t led);
void BSP_LED_Off(uint32_t led);
void BSP_LED_Toggle(uint32_t led);

#ifdef __cplusplus
}
#endif

#endif /* STM32F429I_DISCOVERY_H */