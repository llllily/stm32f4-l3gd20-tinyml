#ifndef STM32F429I_DISCOVERY_GYROSCOPE_H
#define STM32F429I_DISCOVERY_GYROSCOPE_H

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdint.h>

    /* 陀螺仪状态返回值 */
    typedef enum
    {
        GYRO_OK = 0x00,
        GYRO_ERROR = 0x01,
        GYRO_TIMEOUT = 0x02,
        GYRO_HAL_ERROR = 0x03,
        GYRO_GET_FAILED = 0x04,
        GYRO_GET_OVER_DATA = 0x05,
    } GYRO_StatusTypeDef;

    /* 陀螺仪初始化 */
    GYRO_StatusTypeDef BSP_GYRO_Init(void);

    /* 读取三轴原始数据 (LSB) */
    GYRO_StatusTypeDef BSP_GYRO_GetXYZ(int16_t *xyz);

    /* 获取陀螺图 ID */
    uint8_t BSP_GYRO_ReadID(void);

    /* SPI 读写（供 L3GD20 驱动调用） */
    uint8_t GYRO_SPI_ReadWrite(uint8_t data);

    /* 片选控制（供 L3GD20 器件驱动调用） */
    void GYRO_CS_Low(void);
    void GYRO_CS_High(void);

#ifdef __cplusplus
}
#endif

#endif /* STM32F429I_DISCOVERY_GYROSCOPE_H */