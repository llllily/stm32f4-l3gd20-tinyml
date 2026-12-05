#ifndef UART_COMM_H
#define UART_COMM_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "stm32f4xx_hal.h"
#include "gyro_logger.h"

/* 初始化应用层串口模块，绑定 HAL UART 句柄（例如 &huart1） */
void uart_comm_init(UART_HandleTypeDef *huart);

/* 发送原始字节流 */
bool uart_comm_write(const uint8_t *data, size_t len);

/* 发送以 '\0' 结尾的字符串 */
bool uart_comm_write_str(const char *str);

/* 发送启动横幅与 L3GD20 初始化结果 */
void uart_comm_send_banner(bool gyro_ok);

/* 发送零偏校准结果 */
void uart_comm_send_cal_result(uint32_t samples, const float bias_raw[3], const float bias_dps[3], bool stationary_ok);

/* 发送 CSV 表头 */
void uart_comm_send_csv_header(void);

/* 发送单条陀螺仪样本（CSV 格式） */
void uart_comm_send_gyro_sample(uint32_t idx, const gyro_sample_t *sample);

/* 发送采样完成汇总信息 */
void uart_comm_send_summary(uint32_t total_samples, uint32_t no_sample_count);

/* 非阻塞读取 1 字节命令；有数据返回 true，无数据返回 false */
bool uart_comm_try_read_char(char *ch);

#ifdef __cplusplus
}
#endif

#endif /* UART_COMM_H */
