#ifndef L3GD20_H
#define L3GD20_H

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdint.h>

    /* L3GD20 状态返回值 */
    typedef enum
    {
        L3GD20_OK = 0x00,
        L3GD20_ERROR = 0x01,
        L3GD20_TIMEOUT = 0x02
    } L3GD20_StatusTypeDef;

/* L3GD20 寄存器地址 */
#define L3GD20_REG_WHO_AM_I 0x0F
#define L3GD20_REG_CTRL_REG1 0x20
#define L3GD20_REG_CTRL_REG2 0x21
#define L3GD20_REG_CTRL_REG3 0x22
#define L3GD20_REG_CTRL_REG4 0x23
#define L3GD20_REG_CTRL_REG5 0x24
#define L3GD20_REG_REFERENCE 0x25
#define L3GD20_REG_OUT_TEMP 0x26
#define L3GD20_REG_STATUS_REG 0x27
#define L3GD20_REG_OUT_X_L 0x28
#define L3GD20_REG_OUT_X_H 0x29
#define L3GD20_REG_OUT_Y_L 0x2A
#define L3GD20_REG_OUT_Y_H 0x2B
#define L3GD20_REG_OUT_Z_L 0x2C
#define L3GD20_REG_OUT_Z_H 0x2D
#define L3GD20_REG_FIFO_CTRL_REG 0x2E
#define L3GD20_REG_FIFO_SRC_REG 0x2F
#define L3GD20_REG_INT1_CFG 0x30
#define L3GD20_REG_INT1_SRC 0x31
#define L3GD20_REG_INT1_TSH_XH 0x32
#define L3GD20_REG_INT1_TSH_XL 0x33
#define L3GD20_REG_INT1_TSH_YH 0x34
#define L3GD20_REG_INT1_TSH_YL 0x35
#define L3GD20_REG_INT1_TSH_ZH 0x36
#define L3GD20_REG_INT1_TSH_ZL 0x37
#define L3GD20_REG_INT1_DURATION 0x38

/* 状态寄存器值 */
#define L3GD20_STATUS_OVERWRITE 0x80u
#define L3GD20_STATUS_NEWDATA 0x08u

/* CTRL_REG3 位定义 */
#define L3GD20_CTRL_REG3_I2_DRDY 0x08u

/* L3GD20 器件 ID */
#define L3GD20_ID 0xD4

    /* 初始化 L3GD20（由上层 BSP 调用，传入 SPI 句柄） */
    typedef struct
    {
        void *spi_handle; /* SPI 句柄指针（由上层提供） */
    } L3GD20_HandleTypeDef;

    L3GD20_StatusTypeDef L3GD20_Init(void *spi_handle);
    L3GD20_StatusTypeDef L3GD20_ReadID(uint8_t *id);
    L3GD20_StatusTypeDef L3GD20_WriteReg(uint8_t reg, uint8_t data);
    L3GD20_StatusTypeDef L3GD20_ReadReg(uint8_t reg, uint8_t *data);
    void L3GD20_GetCtrlReg3Diag(uint8_t *before, uint8_t *after);

#ifdef __cplusplus
}
#endif

#endif /* L3GD20_H */