#ifndef GYRO_LOGGER_H
#define GYRO_LOGGER_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>

/* 陀螺仪原始三轴数据 */
typedef struct {
    int16_t x;
    int16_t y;
    int16_t z;
} gyro_axis_t;

/* 陀螺仪采样数据（含转换后角速度和时间戳） */
typedef struct {
    gyro_axis_t raw;          /* 原始寄存器值 */
    float        dps_x;       /* X 轴角速度 (deg/s) */
    float        dps_y;       /* Y 轴角速度 (deg/s) */
    float        dps_z;       /* Z 轴角速度 (deg/s) */
    uint32_t     timestamp_ms;/* 采样时间戳 (ms) */
} gyro_sample_t;

/* 日志缓存最大容量（可在工程中通过 -DGYRO_LOGGER_MAX_SAMPLES=... 覆盖） */
#ifndef GYRO_LOGGER_MAX_SAMPLES
#define GYRO_LOGGER_MAX_SAMPLES 1000u
#endif

/* 日志缓存数组与索引（由 gyro_logger.c 定义，此处 extern 声明供其他模块访问） */
extern gyro_sample_t g_gyroSample[GYRO_LOGGER_MAX_SAMPLES];
extern uint32_t      g_sampleCount;  /* 已写入的样本总数（不超过最大容量） */
extern uint32_t      g_sampleIndex;  /* 当前环形缓冲写入索引 */

/* 初始化陀螺仪传感器与日志模块 */
bool gyro_logger_init(void);

/* 静止上电零偏校准（采集 200 帧求均值，含静止检测） */
bool gyro_logger_calibrate(void);

/* 开关一阶低通滤波（true=开启, false=关闭） */
void gyro_logger_set_lpf_enabled(bool enabled);

/* 查询一阶低通滤波开关状态 */
bool gyro_logger_is_lpf_enabled(void);

/* 获取当前校准零偏（单位：raw LSB） */
void gyro_logger_get_bias_raw(float bias_raw[3]);

/* 读取一次陀螺仪样本 */
bool gyro_logger_read_sample(gyro_sample_t *sample);

/* 记录一条日志：将样本写入结构体数组（环形缓冲，满后从头覆盖） */
void gyro_logger_log(const gyro_sample_t *sample);

/* 应用层周期任务（在 main 循环中调用） */
void gyro_logger_task(void);

/* 复位日志缓存并重新开始采集 */
void gyro_logger_reset(void);

/* 通过串口导出 RAM 中当前已记录的全部样本 */
void gyro_logger_dump_uart(void);

/* 获取系统滴答计数（ms） */
uint32_t gyro_logger_get_tick_ms(void);

/* 获取当前已存储的样本数量 */
uint32_t gyro_logger_get_count(void);

/* 获取样本数组指针 */
const gyro_sample_t *gyro_logger_get_samples(void);

/* 获取最大样本容量 */
uint32_t gyro_logger_get_max_samples(void);

#ifdef __cplusplus
}
#endif

#endif /* GYRO_LOGGER_H */