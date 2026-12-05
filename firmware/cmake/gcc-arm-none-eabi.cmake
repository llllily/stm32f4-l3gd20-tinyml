# =============================================================================
# ARM GCC 交叉编译工具链文件 (gcc-arm-none-eabi.cmake)
# =============================================================================
# 支持通过 CMake 变量 -DARM_GNU_TOOLCHAIN_ROOT=... 指定工具链根目录
# 若未指定，默认使用本机安装路径：
#   C:/Program Files (x86)/Arm GNU Toolchain arm-none-eabi/13.3 rel1
# =============================================================================

if(NOT DEFINED ARM_GNU_TOOLCHAIN_ROOT)
    set(ARM_GNU_TOOLCHAIN_ROOT "C:/Program Files (x86)/Arm GNU Toolchain arm-none-eabi/13.3 rel1")
endif()

set(ARM_TOOLCHAIN_BIN "${ARM_GNU_TOOLCHAIN_ROOT}/bin")

find_program(ARM_GCC  arm-none-eabi-gcc  PATHS "${ARM_TOOLCHAIN_BIN}" NO_DEFAULT_PATH)
find_program(ARM_GPP  arm-none-eabi-g++  PATHS "${ARM_TOOLCHAIN_BIN}" NO_DEFAULT_PATH)
find_program(ARM_AS   arm-none-eabi-as   PATHS "${ARM_TOOLCHAIN_BIN}" NO_DEFAULT_PATH)
find_program(ARM_AR   arm-none-eabi-ar   PATHS "${ARM_TOOLCHAIN_BIN}" NO_DEFAULT_PATH)
find_program(ARM_LD   arm-none-eabi-ld   PATHS "${ARM_TOOLCHAIN_BIN}" NO_DEFAULT_PATH)
find_program(ARM_OBJCOPY arm-none-eabi-objcopy PATHS "${ARM_TOOLCHAIN_BIN}" NO_DEFAULT_PATH)
find_program(ARM_OBJDUMP arm-none-eabi-objdump PATHS "${ARM_TOOLCHAIN_BIN}" NO_DEFAULT_PATH)
find_program(ARM_SIZE arm-none-eabi-size PATHS "${ARM_TOOLCHAIN_BIN}" NO_DEFAULT_PATH)
find_program(ARM_GDB  arm-none-eabi-gdb  PATHS "${ARM_TOOLCHAIN_BIN}" NO_DEFAULT_PATH)

if(NOT ARM_GCC)
    message(FATAL_ERROR
        "arm-none-eabi-gcc not found in ${ARM_TOOLCHAIN_BIN}.\n"
        "Please install GNU Arm Embedded Toolchain or set -DARM_GNU_TOOLCHAIN_ROOT=<path>")
endif()

set(CMAKE_SYSTEM_NAME Generic)

set(CMAKE_C_COMPILER   ${ARM_GCC})
set(CMAKE_CXX_COMPILER ${ARM_GPP})
set(CMAKE_ASM_COMPILER ${ARM_AS})
set(CMAKE_AR           ${ARM_AR})
set(CMAKE_LINKER       ${ARM_LD})
set(CMAKE_OBJCOPY      ${ARM_OBJCOPY})
set(CMAKE_SIZE         ${ARM_SIZE})

set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

# 不允许跨编译尝试运行目标可执行文件
set(CMAKE_CROSSCOMPILING_EMULATOR "")

message(STATUS "ARM GNU Toolchain: ${ARM_GNU_TOOLCHAIN_ROOT}")
message(STATUS "arm-none-eabi-gcc: ${ARM_GCC}")