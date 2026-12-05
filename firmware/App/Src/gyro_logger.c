/**
 * @file    gyro_logger.c
 * @brief   L3GD20 三轴陀螺仪读取、DRDY/EXTI2 事件驱动采集、上电零偏校准与一阶低通滤波
 *          无 .ioc 方案，手动调用 SPI 与 BSP 驱动
 */

/* 包含头文件 */
#include "gyro_logger.h"
#include "main.h"
#include "uart_comm.h"
#include "stm32f4xx_hal.h"
#include "stm32f429i_discovery_gyroscope.h"
#include "l3gd20.h"
#include <stddef.h>
#include <stdio.h>

/* 编译期结构体布局断言，确保与上位机 struct '<hhhxx3fI' (24 字节) 严格一致 */
_Static_assert(sizeof(gyro_sample_t) == 24u, "gyro_sample_t must remain 24 bytes (<hhhxx3fI)");
_Static_assert(offsetof(gyro_sample_t, dps_x) == 8u, "gyro_sample_t.dps_x offset must be 8");
_Static_assert(offsetof(gyro_sample_t, timestamp_ms) == 20u, "gyro_sample_t.timestamp_ms offset must be 20");

/* 来自 BSP 的溢出统计计数（在 stm32f429i_discovery_gyroscope.c 中定义） */
extern uint32_t g_overrunSample;

/* 日志缓存数组与索引 */
gyro_sample_t g_gyroSample[GYRO_LOGGER_MAX_SAMPLES];
uint32_t g_sampleCount = 0u;   /* 已写入的样本总数（不超过最大容量） */
uint32_t g_sampleIndex = 0u;   /* 当前环形缓冲写入索引 */
uint32_t g_noSampleCount = 0u; /* 读取时没有新数据 */

/* 私有常量定义 */
#define GYRO_SENSITIVITY_250DPS      0.00875f /* ±250 dps 量程灵敏度: 8.75 mdps/LSB */
#define GYRO_CAL_SAMPLES             200U     /* 零偏校准样本数 (95Hz 下约 2.1s) */
#define GYRO_CAL_MAX_RETRIES         3U       /* 检测到晃动时的最大重试次数 */
#define GYRO_CAL_MAX_SPAN_RAW        400      /* 静止判定阈值 (峰峰值 raw LSB, ~3.5 dps) */
#define GYRO_LPF_ALPHA               0.2f     /* 一阶低通滤波系数: y = 0.8*y + 0.2*x */

/* 私有变量 */
static bool g_is_initialized = false;
static bool g_uart_stream_enabled = true;
static bool g_done_reported = false;
static uint32_t g_drdy_count_at_reset = 0u;
static uint32_t g_overrun_at_reset = 0u;

/* 零偏校准与低通滤波状态 */
static float g_bias_raw[3] = {0.0f, 0.0f, 0.0f};
static bool g_lpf_enabled = true;
static bool g_lpf_primed = false;
static float g_lpf_dps[3] = {0.0f, 0.0f, 0.0f};

uint32_t g_sample_time[1002];

/**
 * @brief  清除可能处于高电平锁存态的 DRDY/INT2 (PA2)，确保下一次上升沿中断正常触发
 */
static void gyro_logger_prime_drdy(void)
{
    int16_t dummy[3];
    g_gyroDataReady = 0u;
    if (HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_2) == GPIO_PIN_SET)
    {
        (void)BSP_GYRO_GetXYZ(dummy);
        g_gyroDataReady = 0u;
    }
}

/**
 * @brief  消费一次 EXTI2 DRDY 中断事件（纯中断标志，避免与电平读取产生竞态）
 * @retval true: 收到新数据就绪中断; false: 尚无新数据
 */
static bool gyro_logger_consume_drdy(void)
{
    if (g_gyroDataReady != 0u)
    {
        g_gyroDataReady = 0u;
        return true;
    }

    return false;
}

static void gyro_logger_handle_uart_commands(void)
{
    char cmd = 0;
    while (uart_comm_try_read_char(&cmd))
    {
        if ((cmd == 'r') || (cmd == 'R'))
        {
            uart_comm_write_str("# RESTART\r\n");
            uart_comm_send_csv_header();
            gyro_logger_reset();
        }
        else if ((cmd == 'c') || (cmd == 'C'))
        {
            (void)gyro_logger_calibrate();
            uart_comm_write_str("# RESTART\r\n");
            uart_comm_send_csv_header();
            gyro_logger_reset();
        }
        else if ((cmd == 'f') || (cmd == 'F'))
        {
            gyro_logger_set_lpf_enabled(!g_lpf_enabled);
            uart_comm_write_str(g_lpf_enabled ? "# LPF: ON (alpha=0.20)\r\n" : "# LPF: OFF\r\n");
        }
        else if ((cmd == 'd') || (cmd == 'D'))
        {
            gyro_logger_dump_uart();
        }
        else if ((cmd == 'p') || (cmd == 'P'))
        {
            g_uart_stream_enabled = !g_uart_stream_enabled;
            uart_comm_write_str(g_uart_stream_enabled ? "# STREAM: ON\r\n" : "# STREAM: OFF\r\n");
        }
    }
}

void gyro_logger_set_lpf_enabled(bool enabled)
{
    g_lpf_enabled = enabled;
    g_lpf_primed = false;
}

bool gyro_logger_is_lpf_enabled(void)
{
    return g_lpf_enabled;
}

void gyro_logger_get_bias_raw(float bias_raw[3])
{
    if (bias_raw == NULL)
    {
        return;
    }
    bias_raw[0] = g_bias_raw[0];
    bias_raw[1] = g_bias_raw[1];
    bias_raw[2] = g_bias_raw[2];
}

void gyro_logger_reset(void)
{
    g_sampleIndex = 0u;
    g_sampleCount = 0u;
    g_noSampleCount = 0u;
    g_done_reported = false;
    g_lpf_primed = false;
    if (g_is_initialized)
    {
        gyro_logger_prime_drdy();
    }
    g_drdy_count_at_reset = g_gyroDataReadyCount;
    g_overrun_at_reset = g_overrunSample;
}

void gyro_logger_dump_uart(void)
{
    char header[64];
    int len = snprintf(header, sizeof(header), "# DUMP_BEGIN count=%lu\r\n", (unsigned long)g_sampleCount);
    if (len > 0)
    {
        uart_comm_write((const uint8_t *)header, (size_t)len);
    }

    uart_comm_send_csv_header();
    for (uint32_t i = 0u; i < g_sampleCount; i++)
    {
        uart_comm_send_gyro_sample(i, &g_gyroSample[i]);
    }
    uart_comm_write_str("# DUMP_END\r\n");
}

/**
 * @brief  初始化陀螺仪传感器与日志模块
 * @retval true: 初始化成功, false: 初始化失败
 */
bool gyro_logger_init(void)
{
    /* 1. 初始化板载陀螺仪 BSP（L3GD20，STM32F429I-Discovery） */
    if (BSP_GYRO_Init() != GYRO_OK)
    {
        return false;
    }

    /* 2. 复位零偏、滤波与日志缓存状态，并清零 DRDY 锁存 */
    g_bias_raw[0] = 0.0f;
    g_bias_raw[1] = 0.0f;
    g_bias_raw[2] = 0.0f;
    g_lpf_enabled = true;
    g_is_initialized = true;
    gyro_logger_reset();
    return true;
}

/**
 * @brief  静止上电零偏校准（由 DRDY/EXTI2 事件驱动采集 200 帧求均值，含静止检测）
 * @retval true: 静止校准成功, false: 未初始化或多次检测到晃动（已回退为最后一次均值）
 */
bool gyro_logger_calibrate(void)
{
    if (!g_is_initialized)
    {
        return false;
    }

    uart_comm_write_str("# CAL_START: keep board still (~2.1s, 200 DRDY samples)...\r\n");

    bool stationary_ok = false;
    uint32_t valid_count = 0u;

    for (uint32_t attempt = 0u; attempt < GYRO_CAL_MAX_RETRIES; attempt++)
    {
        int32_t sum[3] = {0, 0, 0};
        int16_t min_v[3] = {32767, 32767, 32767};
        int16_t max_v[3] = {-32768, -32768, -32768};
        uint32_t collected = 0u;
        uint32_t start_tick = gyro_logger_get_tick_ms();

        gyro_logger_prime_drdy();

        while (collected < GYRO_CAL_SAMPLES)
        {
            uint32_t now = gyro_logger_get_tick_ms();
            if ((now - start_tick) > 5000U)
            {
                break; /* 保护性超时，防止传感器无响应时卡死 */
            }

            if (gyro_logger_consume_drdy())
            {
                int16_t raw_data[3] = {0};
                if (BSP_GYRO_GetXYZ(raw_data) == GYRO_OK)
                {
                    for (int i = 0; i < 3; i++)
                    {
                        sum[i] += raw_data[i];
                        if (raw_data[i] < min_v[i])
                        {
                            min_v[i] = raw_data[i];
                        }
                        if (raw_data[i] > max_v[i])
                        {
                            max_v[i] = raw_data[i];
                        }
                    }
                    collected++;
                }
            }
        }

        if (collected == 0u)
        {
            continue;
        }

        valid_count = collected;
        for (int i = 0; i < 3; i++)
        {
            g_bias_raw[i] = (float)sum[i] / (float)collected;
        }

        int32_t span_x = (int32_t)max_v[0] - (int32_t)min_v[0];
        int32_t span_y = (int32_t)max_v[1] - (int32_t)min_v[1];
        int32_t span_z = (int32_t)max_v[2] - (int32_t)min_v[2];

        if ((span_x <= GYRO_CAL_MAX_SPAN_RAW) &&
            (span_y <= GYRO_CAL_MAX_SPAN_RAW) &&
            (span_z <= GYRO_CAL_MAX_SPAN_RAW))
        {
            stationary_ok = true;
            break;
        }

        if ((attempt + 1u) < GYRO_CAL_MAX_RETRIES)
        {
            char warn[96];
            int len = snprintf(warn, sizeof(warn),
                               "# CAL_WARN: motion detected (span=%ld,%ld,%ld), retrying...\r\n",
                               (long)span_x, (long)span_y, (long)span_z);
            if (len > 0)
            {
                uart_comm_write((const uint8_t *)warn, (size_t)len);
            }
        }
    }

    float bias_dps[3] = {
        g_bias_raw[0] * GYRO_SENSITIVITY_250DPS,
        g_bias_raw[1] * GYRO_SENSITIVITY_250DPS,
        g_bias_raw[2] * GYRO_SENSITIVITY_250DPS
    };
    uart_comm_send_cal_result(valid_count, g_bias_raw, bias_dps, stationary_ok);
    uart_comm_write_str(g_lpf_enabled ? "# LPF: ON (alpha=0.20)\r\n" : "# LPF: OFF\r\n");

    gyro_logger_reset();
    return stationary_ok;
}

/**
 * @brief  读取一次陀螺仪样本（应用零偏校准与可选一阶低通滤波）
 * @param  sample: 输出样本结构体指针
 * @retval true: 读取成功, false: 读取失败或未初始化
 */
bool gyro_logger_read_sample(gyro_sample_t *sample)
{
    int16_t raw_data[3] = {0};
    float dps_data[3] = {0.0f};

    if (!g_is_initialized || sample == NULL)
    {
        return false;
    }

    /* 1. 读取原始数据（通过 BSP 访问 L3GD20） */
    if (BSP_GYRO_GetXYZ(raw_data) != GYRO_OK)
    {
        return false;
    }

    /* 2. 扣除零偏并转换为角速度 (deg/s) */
    for (int i = 0; i < 3; i++)
    {
        dps_data[i] = ((float)raw_data[i] - g_bias_raw[i]) * GYRO_SENSITIVITY_250DPS;
    }

    /* 3. 可选一阶低通滤波（指数滑动平均: 0.8 * prev + 0.2 * curr） */
    if (g_lpf_enabled)
    {
        if (!g_lpf_primed)
        {
            g_lpf_dps[0] = dps_data[0];
            g_lpf_dps[1] = dps_data[1];
            g_lpf_dps[2] = dps_data[2];
            g_lpf_primed = true;
        }
        else
        {
            const float one_minus_alpha = 1.0f - GYRO_LPF_ALPHA;
            g_lpf_dps[0] = one_minus_alpha * g_lpf_dps[0] + GYRO_LPF_ALPHA * dps_data[0];
            g_lpf_dps[1] = one_minus_alpha * g_lpf_dps[1] + GYRO_LPF_ALPHA * dps_data[1];
            g_lpf_dps[2] = one_minus_alpha * g_lpf_dps[2] + GYRO_LPF_ALPHA * dps_data[2];
        }
        dps_data[0] = g_lpf_dps[0];
        dps_data[1] = g_lpf_dps[1];
        dps_data[2] = g_lpf_dps[2];
    }

    /* 4. 填充样本结构体（保留原始 raw 寄存器值，dps 为校准/滤波后输出） */
    sample->raw.x = raw_data[0];
    sample->raw.y = raw_data[1];
    sample->raw.z = raw_data[2];
    sample->dps_x = dps_data[0];
    sample->dps_y = dps_data[1];
    sample->dps_z = dps_data[2];
    sample->timestamp_ms = gyro_logger_get_tick_ms();

    return true;
}

/**
 * @brief  记录一条陀螺仪日志：将样本写入结构体数组
 * @param  sample: 样本指针
 * @retval 无
 * @note   采用环形缓冲，数组满后从头开始覆盖最旧数据
 */
void gyro_logger_log(const gyro_sample_t *sample)
{
    if (sample == NULL)
    {
        return;
    }

    /* 写入 RAM 数组 */
    g_gyroSample[g_sampleIndex] = *sample;
    g_sampleIndex++;

    /* 环形缓冲：索引回绕 */
    if (g_sampleIndex >= GYRO_LOGGER_MAX_SAMPLES)
    {
        g_sampleIndex = 0u;
    }

    /* 统计已写入总数（不超过最大容量） */
    if (g_sampleCount < GYRO_LOGGER_MAX_SAMPLES)
    {
        g_sampleCount++;
    }
}

/**
 * @brief  应用层周期任务（在 main 循环中调用，由 PA2/EXTI2 DRDY 中断事件驱动）
 * @retval 无
 */
void gyro_logger_task(void)
{
    /* 始终响应串口交互命令（重启/重校准/开关滤波/导出/开关实时流） */
    gyro_logger_handle_uart_commands();

    if (!g_is_initialized)
    {
        return;
    }

    /* 数据采满后停止采集，保留 RAM 中的数据并发送一次完成汇总 */
    if (g_sampleCount >= GYRO_LOGGER_MAX_SAMPLES)
    {
        if (!g_done_reported)
        {
            uint8_t reg3_before = 0u;
            uint8_t reg3_after = 0u;
            uint32_t irq_total = g_gyroDataReadyCount;
            uint32_t irq_run = irq_total - g_drdy_count_at_reset;
            uint32_t overrun_run = g_overrunSample - g_overrun_at_reset;
            unsigned int pa2_level = (HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_2) == GPIO_PIN_SET) ? 1u : 0u;
            char diag[160];

            L3GD20_GetCtrlReg3Diag(&reg3_before, &reg3_after);
            int len = snprintf(diag, sizeof(diag),
                               "# DRDY_DIAG: mode=EXTI2_DRDY, ctrl_reg3=0x%02X->0x%02X, drdy_irq_run=%lu, overrun=%lu, pa2=%u\r\n",
                               (unsigned int)reg3_before,
                               (unsigned int)reg3_after,
                               (unsigned long)irq_run,
                               (unsigned long)overrun_run,
                               pa2_level);
            if (len > 0)
            {
                size_t tx_len = (size_t)len < sizeof(diag) ? (size_t)len : (sizeof(diag) - 1u);
                uart_comm_write((const uint8_t *)diag, tx_len);
            }
            uart_comm_send_summary(g_sampleCount, g_noSampleCount);
            g_done_reported = true;
        }
        return;
    }

    /* 等待 L3GD20 DRDY/INT2 (PA2 -> EXTI2) 数据就绪事件后再执行 SPI 读取 */
    if (gyro_logger_consume_drdy())
    {
        gyro_sample_t sample;
        if (gyro_logger_read_sample(&sample))
        {
            uint32_t idx = g_sampleCount;
            g_sample_time[idx] = sample.timestamp_ms;
            gyro_logger_log(&sample);
            if (g_uart_stream_enabled)
            {
                uart_comm_send_gyro_sample(idx, &sample);
            }
        }
        else
        {
            g_noSampleCount++;
        }
    }
}

/**
 * @brief  获取系统滴答计数（ms）
 * @retval 当前滴答计数
 */
uint32_t gyro_logger_get_tick_ms(void)
{
    return HAL_GetTick();
}

/**
 * @brief  获取当前已存储的样本数量
 * @retval 已存储样本数
 */
uint32_t gyro_logger_get_count(void)
{
    return g_sampleCount;
}

/**
 * @brief  获取样本数组指针
 * @retval 样本数组首地址
 */
const gyro_sample_t *gyro_logger_get_samples(void)
{
    return g_gyroSample;
}

/**
 * @brief  获取最大样本容量
 * @retval 最大样本容量
 */
uint32_t gyro_logger_get_max_samples(void)
{
    return GYRO_LOGGER_MAX_SAMPLES;
}
