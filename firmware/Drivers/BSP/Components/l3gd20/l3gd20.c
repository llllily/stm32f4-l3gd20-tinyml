/**
 * @file    l3gd20.c
 * @brief   ST L3GD20 三轴数字陀螺仪底层驱动
 *          无 .ioc 方案，手动编写 SPI 读写
 */

/* 包含头文件 */
#include "l3gd20.h"
#include "stm32f4xx_hal.h"

/* 私有变量 */
static void *g_spi_handle = NULL;
static uint8_t g_ctrl_reg3_before = 0xFFu;
static uint8_t g_ctrl_reg3_after = 0xFFu;

/* 私有函数声明（由上层 BSP 提供 SPI 读写与片选控制） */
extern uint8_t GYRO_SPI_ReadWrite(uint8_t data);
extern void GYRO_CS_Low(void);
extern void GYRO_CS_High(void);

/**
 * @brief  初始化 L3GD20
 * @param  spi_handle: SPI 句柄指针（上层 BSP 提供）
 * @retval L3GD20_OK 成功
 */
L3GD20_StatusTypeDef L3GD20_Init(void *spi_handle)
{
    g_spi_handle = spi_handle;
    uint8_t regData;

    /* 读取器件 ID，确认器件存在 */
    uint8_t id = 0;
    if (L3GD20_ReadID(&id) != L3GD20_OK)
    {
        return L3GD20_ERROR;
    }
    if (id != L3GD20_ID)
    {
        return L3GD20_ERROR;
    }

    /* CTRL_REG1:
     * ODR = 95 Hz
     * Bandwidth = 12.5 Hz
     * PD = 1
     * XYZ = 1
     */
    L3GD20_WriteReg(L3GD20_REG_CTRL_REG1, 0x0F);

    /* 读取写入前的 CTRL_REG3 原始值（用于诊断回显） */
    L3GD20_ReadReg(L3GD20_REG_CTRL_REG3, &g_ctrl_reg3_before);

    /* CTRL_REG3:
     * I2_DRDY (bit3) = 1，使能 DRDY/INT2 (PA2) 数据就绪中断输出
     */
    L3GD20_WriteReg(L3GD20_REG_CTRL_REG3, L3GD20_CTRL_REG3_I2_DRDY);

    /* CTRL_REG4:
     * BDU = 1
     * BLE = 0
     * FS = 00 (±250 dps)
     * SIM = 0
     */
    L3GD20_WriteReg(L3GD20_REG_CTRL_REG4, 0x80);

    /* CTRL_REG5:
     * 默认配置，不启用高通滤波器和 FIFO
     */
    L3GD20_WriteReg(L3GD20_REG_CTRL_REG5, 0x00);

    /* read then check the configuration */
    L3GD20_ReadReg(L3GD20_REG_CTRL_REG1, &regData);
    if (0x0F != regData)
    {
        return L3GD20_ERROR;
    }

    L3GD20_ReadReg(L3GD20_REG_CTRL_REG3, &g_ctrl_reg3_after);
    if (L3GD20_CTRL_REG3_I2_DRDY != g_ctrl_reg3_after)
    {
        return L3GD20_ERROR;
    }

    L3GD20_ReadReg(L3GD20_REG_CTRL_REG4, &regData);
    if (0x80 != regData)
    {
        return L3GD20_ERROR;
    }

    L3GD20_ReadReg(L3GD20_REG_CTRL_REG5, &regData);
    if (0x00 != regData)
    {
        return L3GD20_ERROR;
    }
    return L3GD20_OK;
}

/**
 * @brief  读取器件 ID
 * @param  id: 输出器件 ID
 * @retval L3GD20_OK 成功
 */
L3GD20_StatusTypeDef L3GD20_ReadID(uint8_t *id)
{
    uint8_t reg = L3GD20_REG_WHO_AM_I | 0x80; /* 读取位 + 自动增量 */

    GYRO_CS_Low();
    /* 发送寄存器地址 */
    GYRO_SPI_ReadWrite(reg);
    /* 读取数据 */
    *id = GYRO_SPI_ReadWrite(0x00);
    GYRO_CS_High();

    return L3GD20_OK;
}

/**
 * @brief  写入寄存器（由上层 BSP 实现）
 * @param  reg: 寄存器地址
 * @param  data: 写入数据
 * @retval L3GD20_OK
 */
L3GD20_StatusTypeDef L3GD20_WriteReg(uint8_t reg, uint8_t data)
{
    GYRO_CS_Low();
    /* 写入操作：地址位为 0，不带自动增量 */
    GYRO_SPI_ReadWrite(reg & 0x7F);
    GYRO_SPI_ReadWrite(data);
    GYRO_CS_High();

    return L3GD20_OK;
}

/**
 * @brief  读取寄存器（由上层 BSP 实现）
 * @param  reg: 寄存器地址
 * @param  data: 输出数据
 * @retval L3GD20_OK
 */
L3GD20_StatusTypeDef L3GD20_ReadReg(uint8_t reg, uint8_t *data)
{
    uint8_t cmd_response;
    uint8_t read_response;

    GYRO_CS_Low();
    cmd_response = GYRO_SPI_ReadWrite(reg | 0x80);
    read_response = GYRO_SPI_ReadWrite(0x00);
    GYRO_CS_High();

    *data = read_response;

    return L3GD20_OK;
}

/**
 * @brief  获取初始化期间 CTRL_REG3 的写入前/后回读值
 */
void L3GD20_GetCtrlReg3Diag(uint8_t *before, uint8_t *after)
{
    if (before != NULL)
    {
        *before = g_ctrl_reg3_before;
    }
    if (after != NULL)
    {
        *after = g_ctrl_reg3_after;
    }
}