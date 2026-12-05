/**
 * @file    uart_comm.c
 * @brief   USART1 串口通信与 printf 重定向（应用层）
 */

#include "uart_comm.h"
#include "l3gd20.h"
#include <stdio.h>
#include <string.h>

#define UART_COMM_TX_TIMEOUT_MS 100U

static UART_HandleTypeDef *g_huart = NULL;

static void format_dps(float dps, char *buf, size_t buf_size)
{
    int32_t mdps = (int32_t)(dps * 1000.0f + (dps >= 0.0f ? 0.5f : -0.5f));
    const char *sign = "";
    uint32_t mag;

    if (mdps < 0)
    {
        sign = "-";
        mag = (uint32_t)(-mdps);
    }
    else
    {
        mag = (uint32_t)mdps;
    }

    (void)snprintf(buf, buf_size, "%s%lu.%03lu",
                   sign,
                   (unsigned long)(mag / 1000u),
                   (unsigned long)(mag % 1000u));
}

void uart_comm_init(UART_HandleTypeDef *huart)
{
    g_huart = huart;
}

bool uart_comm_write(const uint8_t *data, size_t len)
{
    if ((g_huart == NULL) || (data == NULL) || (len == 0u))
    {
        return false;
    }

    return (HAL_UART_Transmit(g_huart, (uint8_t *)data, (uint16_t)len, UART_COMM_TX_TIMEOUT_MS) == HAL_OK);
}

bool uart_comm_write_str(const char *str)
{
    if (str == NULL)
    {
        return false;
    }

    return uart_comm_write((const uint8_t *)str, strlen(str));
}

void uart_comm_send_csv_header(void)
{
    uart_comm_write_str("idx,timestamp_ms,raw_x,raw_y,raw_z,dps_x,dps_y,dps_z\r\n");
}

void uart_comm_send_banner(bool gyro_ok)
{
    uart_comm_write_str("\r\n# STM32F429_GyroLogger UART Ready (USART1 PA9/PA10, 115200 8N1)\r\n");
    uart_comm_write_str("# FW_BUILD: " __DATE__ " " __TIME__ "\r\n");
    uart_comm_write_str(gyro_ok ? "# L3GD20 Init: OK\r\n" : "# L3GD20 Init: FAIL\r\n");
    if (gyro_ok)
    {
        uint8_t reg3_before = 0u;
        uint8_t reg3_after = 0u;
        char line[96];
        L3GD20_GetCtrlReg3Diag(&reg3_before, &reg3_after);
        int len = snprintf(line, sizeof(line),
                           "# L3GD20 CTRL_REG3: 0x%02X -> 0x%02X\r\n",
                           (unsigned int)reg3_before,
                           (unsigned int)reg3_after);
        if (len > 0)
        {
            size_t tx_len = (size_t)len < sizeof(line) ? (size_t)len : (sizeof(line) - 1u);
            uart_comm_write((const uint8_t *)line, tx_len);
        }
    }
    uart_comm_write_str("# Commands: [r] restart  [c] recalibrate  [f] toggle LPF  [d] dump RAM  [p] toggle stream\r\n");
}

void uart_comm_send_cal_result(uint32_t samples, const float bias_raw[3], const float bias_dps[3], bool stationary_ok)
{
    char brx[16], bry[16], brz[16];
    char bdx[16], bdy[16], bdz[16];
    char line[192];

    format_dps(bias_raw[0], brx, sizeof(brx));
    format_dps(bias_raw[1], bry, sizeof(bry));
    format_dps(bias_raw[2], brz, sizeof(brz));
    format_dps(bias_dps[0], bdx, sizeof(bdx));
    format_dps(bias_dps[1], bdy, sizeof(bdy));
    format_dps(bias_dps[2], bdz, sizeof(bdz));

    int len = snprintf(line, sizeof(line),
                       "# %s: samples=%lu, bias_raw=(%s,%s,%s), bias_dps=(%s,%s,%s)\r\n",
                       stationary_ok ? "CAL_OK" : "CAL_FALLBACK",
                       (unsigned long)samples,
                       brx, bry, brz, bdx, bdy, bdz);
    if (len > 0)
    {
        size_t tx_len = (size_t)len < sizeof(line) ? (size_t)len : (sizeof(line) - 1u);
        uart_comm_write((const uint8_t *)line, tx_len);
    }
}

void uart_comm_send_gyro_sample(uint32_t idx, const gyro_sample_t *sample)
{
    char sx[16];
    char sy[16];
    char sz[16];
    char line[128];

    if (sample == NULL)
    {
        return;
    }

    format_dps(sample->dps_x, sx, sizeof(sx));
    format_dps(sample->dps_y, sy, sizeof(sy));
    format_dps(sample->dps_z, sz, sizeof(sz));

    int len = snprintf(line, sizeof(line), "%lu,%lu,%d,%d,%d,%s,%s,%s\r\n",
                       (unsigned long)idx,
                       (unsigned long)sample->timestamp_ms,
                       (int)sample->raw.x,
                       (int)sample->raw.y,
                       (int)sample->raw.z,
                       sx, sy, sz);

    if (len > 0)
    {
        size_t tx_len = (size_t)len < sizeof(line) ? (size_t)len : (sizeof(line) - 1u);
        uart_comm_write((const uint8_t *)line, tx_len);
    }
}

void uart_comm_send_summary(uint32_t total_samples, uint32_t no_sample_count)
{
    char line[96];
    int len = snprintf(line, sizeof(line),
                       "# DONE: samples=%lu, no_sample_errors=%lu\r\n",
                       (unsigned long)total_samples,
                       (unsigned long)no_sample_count);
    if (len > 0)
    {
        size_t tx_len = (size_t)len < sizeof(line) ? (size_t)len : (sizeof(line) - 1u);
        uart_comm_write((const uint8_t *)line, tx_len);
    }
}

bool uart_comm_try_read_char(char *ch)
{
    if ((g_huart == NULL) || (ch == NULL))
    {
        return false;
    }

    /* 清除可能存在的溢出错误标志，防止 RX 卡死 */
    if (__HAL_UART_GET_FLAG(g_huart, UART_FLAG_ORE) != RESET)
    {
        __HAL_UART_CLEAR_OREFLAG(g_huart);
    }

    if (__HAL_UART_GET_FLAG(g_huart, UART_FLAG_RXNE) != RESET)
    {
        *ch = (char)(g_huart->Instance->DR & 0xFFU);
        return true;
    }

    return false;
}

/* Retarget standard C I/O (syscalls.c weak hooks) to USART1 */
int __io_putchar(int ch)
{
    uint8_t byte = (uint8_t)ch;
    (void)uart_comm_write(&byte, 1u);
    return ch;
}

int _write(int file, char *ptr, int len)
{
    (void)file;
    if ((ptr == NULL) || (len <= 0))
    {
        return 0;
    }
    (void)uart_comm_write((const uint8_t *)ptr, (size_t)len);
    return len;
}
