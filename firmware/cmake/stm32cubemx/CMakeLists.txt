# =============================================================================
# STM32CubeMX 底层库 CMake 配置 (占位)
# =============================================================================
# 本文件用于集成 STM32CubeMX 生成的底层库（HAL、CMSIS、BSP 等）。
# 当前工程采用纯手动 CMake 方案（无 .ioc），此文件保留为占位。
# 若未来引入 STM32CubeMX 生成的代码，可在此添加对应的 add_library / target_sources。
# =============================================================================

# 示例（未来可取消注释并根据实际路径调整）：
#
# add_library(stm32f4xx_hal STATIC
#     ${CMAKE_CURRENT_LIST_DIR}/../../../Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal.c
#     ${CMAKE_CURRENT_LIST_DIR}/../../../Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_gpio.c
#     ...
# )
#
# target_include_directories(stm32f4xx_hal PUBLIC
#     ${CMAKE_CURRENT_LIST_DIR}/../../../Drivers/STM32F4xx_HAL_Driver/Inc
#     ${CMAKE_CURRENT_LIST_DIR}/../../../Drivers/CMSIS/Include
#     ${CMAKE_CURRENT_LIST_DIR}/../../../Drivers/CMSIS/Device/ST/STM32F4xx/Include
# )