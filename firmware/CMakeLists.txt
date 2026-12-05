cmake_minimum_required(VERSION 3.15)
project(STM32F429_GyroLogger C ASM)

# =============================================================================
# 工具链文件（ARM GCC）
# 支持通过 -DARM_GNU_TOOLCHAIN_ROOT=... 覆盖默认路径
# =============================================================================
if(NOT DEFINED ARM_GNU_TOOLCHAIN_ROOT)
    set(ARM_GNU_TOOLCHAIN_ROOT "C:/Program Files (x86)/Arm GNU Toolchain arm-none-eabi/13.3 rel1")
endif()
set(CMAKE_TOOLCHAIN_FILE "${CMAKE_CURRENT_LIST_DIR}/cmake/gcc-arm-none-eabi.cmake"
    CACHE PATH "ARM GCC toolchain file" FORCE)

# =============================================================================
# 构建类型
# =============================================================================
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type (Debug/Release)" FORCE)
endif()

# =============================================================================
# 编译选项 (Cortex-M4, FPU, Thumb)
# =============================================================================
set(CPU    -mcpu=cortex-m4)
set(FPU    -mfpu=fpv4-sp-d16 -mfloat-abi=hard)
set(COMMON_FLAGS ${CPU} ${FPU} -mthumb -Wall -Wextra -fdata-sections -ffunction-sections -fno-common)

string(REPLACE ";" " " COMMON_FLAGS_STR "${COMMON_FLAGS}")
set(CMAKE_C_FLAGS_INIT   "${COMMON_FLAGS_STR} -O0 -g3")
set(CMAKE_C_FLAGS_DEBUG  "${COMMON_FLAGS_STR} -O0 -g3")
set(CMAKE_C_FLAGS_RELEASE "${COMMON_FLAGS_STR} -O2 -DNDEBUG")
set(CMAKE_ASM_FLAGS_INIT "${COMMON_FLAGS_STR} -x assembler-with-cpp")

add_compile_definitions(STM32F429xx=1)

# =============================================================================
# 链接脚本
# =============================================================================
set(LINKER_SCRIPT "${CMAKE_CURRENT_LIST_DIR}/STM32F429ZITX_FLASH.ld" CACHE PATH "Linker script")
set(CMAKE_EXE_LINKER_FLAGS_INIT
    "-T${LINKER_SCRIPT}"
    " -Wl,-Map=${PROJECT_BINARY_DIR}/${PROJECT_NAME}.map"
    " --cref"
    " -Wl,--gc-sections"
)
set(CMAKE_EXECUTABLE_SUFFIX .elf)

# =============================================================================
# 头文件搜索路径
# =============================================================================
include_directories(
    Core/Inc
    App/Inc
    Drivers/CMSIS/Include
    Drivers/CMSIS/Device/ST/STM32F4xx/Include
    Drivers/STM32F4xx_HAL_Driver/Inc
    Drivers/STM32F4xx_HAL_Driver/Inc/Legacy
    Drivers/BSP/STM32F429I-Discovery
    Drivers/BSP/Components/l3gd20
)

# =============================================================================
# 源文件收集（CONFIGURE_DEPENDS：新增/删除源文件时自动触发 CMake 重新配置）
# =============================================================================
file(GLOB CORE_SRCS CONFIGURE_DEPENDS Core/Src/*.c)
file(GLOB APP_SRCS  CONFIGURE_DEPENDS App/Src/*.c)
file(GLOB BSP_SRCS  CONFIGURE_DEPENDS
    Drivers/BSP/STM32F429I-Discovery/*.c
    Drivers/BSP/Components/l3gd20/*.c
)
file(GLOB HAL_SRCS  CONFIGURE_DEPENDS Drivers/STM32F4xx_HAL_Driver/Src/*.c)

# 对工程自研代码（Core/App）启用 -Werror，避免隐性告警进入固件
set_source_files_properties(${CORE_SRCS} ${APP_SRCS} PROPERTIES COMPILE_OPTIONS "-Werror")

# =============================================================================
# 可执行目标
# =============================================================================
add_executable(${PROJECT_NAME}
    startup_stm32f429zitx.s
    ${CORE_SRCS}
    ${APP_SRCS}
    ${BSP_SRCS}
    ${HAL_SRCS}
)

#target_link_options(${PROJECT_NAME} PRIVATE -Wl,--gc-sections)
target_link_options(${PROJECT_NAME} PRIVATE 
    "-T${CMAKE_SOURCE_DIR}/STM32F429ZITX_FLASH.ld"
    "-Wl,-Map=${CMAKE_BINARY_DIR}/STM32F429_GyroLogger.map"
)
# =============================================================================
# 后置构建：生成 .hex / .bin 并打印尺寸
# =============================================================================
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O ihex  $<TARGET_FILE_NAME:${PROJECT_NAME}> ${PROJECT_NAME}.hex
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE_NAME:${PROJECT_NAME}> ${PROJECT_NAME}.bin
    COMMAND ${CMAKE_SIZE} $<TARGET_FILE_NAME:${PROJECT_NAME}>
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
    COMMENT "Generate ${PROJECT_NAME}.hex / .bin and print memory usage"
    VERBATIM
)