# STM32F4xx HAL Driver 目录占位

本目录应包含 STM32 HAL 库源码和头文件，需从 **STM32CubeF4 固件包** 中拷贝：

```
Drivers/STM32F4xx_HAL_Driver/
├── Inc/
│   ├── stm32f4xx_hal.h
│   ├── stm32f4xx_hal_gpio.h
│   ├── stm32f4xx_hal_rcc.h
│   ├── stm32f4xx_hal_spi.h
│   ├── stm32f4xx_hal_i2c.h
│   ├── stm32f4xx_hal_uart.h
│   ├── stm32f4xx_hal_dma.h
│   ├── stm32f4xx_hal_pwr.h
│   ├── stm32f4xx_hal_cortex.h
│   └── ...
└── Src/
    ├── stm32f4xx_hal.c
    ├── stm32f4xx_hal_gpio.c
    ├── stm32f4xx_hal_rcc.c
    ├── stm32f4xx_hal_spi.c
    ├── stm32f4xx_hal_i2c.c
    ├── stm32f4xx_hal_uart.c
    ├── stm32f4xx_hal_dma.c
    ├── stm32f4xx_hal_pwr.c
    └── ...
```

**获取方式：**
1. 下载 [STM32CubeF4 固件包](https://www.st.com/en/embedded-software/stm32cubef4.html)
2. 解压后，将 `Drivers/STM32F4xx_HAL_Driver/` 下的 `Inc/` 和 `Src/` 拷贝到本目录
3. 在 `Core/Inc/stm32f4xx_hal_conf.h` 中按需启用对应的 `HAL_XXX_MODULE_ENABLED`

> **注意**：本工程不使用 `.ioc` / STM32CubeMX，HAL 库需手动拷贝，不能自动生成。