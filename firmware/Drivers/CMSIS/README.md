# CMSIS 目录占位

本目录应包含 ARM CMSIS 核心头文件和设备头文件，需从 **STM32CubeF4 固件包** 中拷贝：

```
Drivers/CMSIS/
├── Include/
│   ├── arm_cm4.h
│   ├── core_cm4.h
│   ├── cmsis_gcc.h
│   ├── cmsis_armcc.h
│   ├── cmsis_armclang.h
│   ├── cmsis_nvic.h
│   └── ...
└── Device/ST/STM32F4xx/
    ├── Include/
    │   ├── stm32f429xx.h
    │   └── system_stm32f4xx.h
    └── Source/Templates/
        ├── gcc/
        │   └── startup_stm32f429xx.s
        └── system_stm32f4xx.c
```

**获取方式：**
1. 下载 [STM32CubeF4 固件包](https://www.st.com/en/embedded-software/stm32cubef4.html)
2. 解压后，将 `Drivers/CMSIS/` 下的 `Include/` 和 `Device/` 拷贝到本目录
3. 确保 `stm32f429xx.h` 等设备头文件可被 CMake 包含路径找到

> **注意**：本工程不使用 `.ioc` / STM32CubeMX，CMSIS 头文件需手动拷贝，不能自动生成。