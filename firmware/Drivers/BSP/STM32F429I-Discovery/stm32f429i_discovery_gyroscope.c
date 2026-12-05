/**
 * @file    stm32f429i_discovery_gyroscope.c
 * @brief   STM32F429I-Discovery 板载陀螺仪 (L3GD20) BSP 实现
 *          无 .ioc 方案，手动编写
 */

/* 包含头文件 */
#include "stm32f429i_discovery_gyroscope.h"
#include "l3gd20.h"
#include "stm32f4xx_hal.h"

/* 板载陀螺仪使用 SPI5 (根据实际接线修改) */
#define GYRO_SPIx SPI5
#define GYRO_SPI_CLK_ENABLE() __HAL_RCC_SPI5_CLK_ENABLE()
#define GYRO_SPI_IRQn SPI5_IRQn
#define GYRO_SPI_IRQHandler SPI5_IRQHandler

/* CS 引脚：PC1 (根据实际接线修改) */
#define GYRO_CS_PIN GPIO_PIN_1
#define GYRO_CS_PORT GPIOC
#define GYRO_CS_CLK_ENABLE() __HAL_RCC_GPIOC_CLK_ENABLE()

/* SPi + GYRO MEMS */
#define GYRO_SPI_READ 0x80
#define GYRO_SPI_AUTOINC 0x40
#define GYRO_REG_OUT_X_L 0x28

/* 私有变量 */
extern SPI_HandleTypeDef hspi5; /* 使用 main.c 中的 SPI5 句柄，统一由 MX_SPI5_Init / HAL_SPI_MspInit 初始化 */

/* 私有函数声明 */
void GYRO_CS_Low(void);
void GYRO_CS_High(void);
uint8_t GYRO_SPI_ReadWrite(uint8_t data);

uint32_t g_overrunSample;
uint32_t g_noNewDataCount;
/**
 * @brief  初始化板载陀螺仪
 * @retval GYRO_OK 成功, GYRO_ERROR 失败
 */
GYRO_StatusTypeDef BSP_GYRO_Init(void)
{
    /* 1. SPI5 及 GPIOF(PF7/8/9) 已由 MX_SPI5_Init() / HAL_SPI_MspInit() 初始化；
       PC1(CS) 已由 MX_GPIO_Init() 初始化，此处仅确保片选默认高(非选中) */
    GYRO_CS_High();

    /* 2. 初始化 L3GD20 传感器 */
    if (L3GD20_Init(&hspi5) != L3GD20_OK)
    {
        return GYRO_ERROR;
    }
    g_noNewDataCount = 0;
    g_overrunSample = 0;
    return GYRO_OK;
}

/**
 * @brief  读取三轴原始数据
 * @param  xyz: 输出数组 [x, y, z]
 * @retval GYRO_OK 成功
 */
GYRO_StatusTypeDef BSP_GYRO_GetXYZStatus(void)
{
    uint8_t status = 0;

    GYRO_CS_Low();
    GYRO_SPI_ReadWrite(L3GD20_REG_STATUS_REG);
    status = GYRO_SPI_ReadWrite(0x00);
    GYRO_CS_High();

    return status;
}

/**
 * @brief  读取三轴原始数据
 * @param  xyz: 输出数组 [x, y, z]
 * @retval GYRO_OK 成功
 */
GYRO_StatusTypeDef BSP_GYRO_GetXYZ(int16_t *xyz)
{
    uint8_t cmd = GYRO_REG_OUT_X_L | GYRO_SPI_READ | GYRO_SPI_AUTOINC;
    uint8_t tx[6] = {0};
    uint8_t buf[6] = {0};
    uint8_t regStatus;

    GYRO_StatusTypeDef rtStatus;

    if (xyz == NULL)
    {
        return GYRO_ERROR;
    }

    L3GD20_ReadReg(L3GD20_REG_STATUS_REG, &regStatus);
    if ((regStatus & L3GD20_STATUS_NEWDATA) == L3GD20_STATUS_NEWDATA)
    {
        GYRO_CS_Low();
        /* 读取数据 */
        HAL_StatusTypeDef status = HAL_SPI_Transmit(&hspi5, &cmd, 1, 100);

        if (status == HAL_OK)
        {
            status = HAL_SPI_TransmitReceive(&hspi5, tx, buf, 6, 100);
        }

        GYRO_CS_High();

        if (status != HAL_OK)
        {
            rtStatus = GYRO_HAL_ERROR;
        }
        else
        {
            /* 组合 16 位有符号数据 */
            xyz[0] = (int16_t)((uint16_t)buf[1] << 8 | buf[0]);
            xyz[1] = (int16_t)((uint16_t)buf[3] << 8 | buf[2]);
            xyz[2] = (int16_t)((uint16_t)buf[5] << 8 | buf[4]);

            rtStatus = GYRO_OK;

            if ((regStatus & L3GD20_STATUS_OVERWRITE) == L3GD20_STATUS_OVERWRITE)
            {
                g_overrunSample++;
            }
        }
    }
    else
    {
        g_noNewDataCount++;
        rtStatus = GYRO_GET_FAILED;
    }
    return rtStatus;
}

/**
 * @brief  读取陀螺仪 ID (WHO_AM_I)
 * @retval 器件 ID
 */
uint8_t BSP_GYRO_ReadID(void)
{
    uint8_t id = 0;

    GYRO_CS_Low();
    GYRO_SPI_ReadWrite(L3GD20_REG_WHO_AM_I | 0x80);
    id = GYRO_SPI_ReadWrite(0x00);
    GYRO_CS_High();

    return id;
}

/**
 * @brief  CS 拉低
 */
void GYRO_CS_Low(void)
{
    HAL_GPIO_WritePin(GYRO_CS_PORT, GYRO_CS_PIN, GPIO_PIN_RESET);
}

/**
 * @brief  CS 拉高
 */
void GYRO_CS_High(void)
{
    HAL_GPIO_WritePin(GYRO_CS_PORT, GYRO_CS_PIN, GPIO_PIN_SET);
}

/**
 * @brief  SPI 读写一个字节
 */
uint8_t GYRO_SPI_ReadWrite(uint8_t data)
{
    uint8_t rx_data = 0;

    HAL_StatusTypeDef status =
        HAL_SPI_TransmitReceive(&hspi5, &data, &rx_data, 1, 100);

    if (status != HAL_OK)
    {
        // 在调试器中观察 status 和 hspi5.ErrorCode
        return 0xFF;
    }

    return rx_data;
}