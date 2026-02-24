#ifndef COMMON_TYPES_H
#define COMMON_TYPES_H

#include <Arduino.h>

// ==================== 力度等级枚举 ====================
// 用于压力传感器和触觉驱动模块之间共享
enum PressLevel {
    PRESS_NONE = 0,     // 未按下
    PRESS_LIGHT = 1,    // 轻按
    PRESS_MEDIUM = 2,   // 中按
    PRESS_HEAVY = 3     // 重按
};

// ==================== 脉象模式枚举 ====================
enum PulseMode {
    MODE_FLOATING = 0,  // 浮脉
    MODE_DEEP,          // 沉脉
    MODE_SLOW           // 迟脉
};

// ==================== 硬件常量 ====================
// I2C 地址
#define ADDR_TCA9548A   0x70    // I2C 多路复用器
#define ADDR_DRV2605L   0x5A    // 触觉驱动器
#define ADDR_OLED       0x3C    // OLED 显示屏

// TCA9548A 通道分配
#define CH_DRV1         0       // 寸部 DRV2605L
#define CH_DRV2         1       // 关部 DRV2605L
#define CH_DRV3         2       // 尺部 DRV2605L
#define CH_OLED         3       // OLED 显示屏

// FSR 压力传感器 ADC 引脚 (ESP32-S3)
#define PIN_FSR1        1       // GPIO1 (ADC1_CH0) - 寸部
#define PIN_FSR2        2       // GPIO2 (ADC1_CH1) - 关部
#define PIN_FSR3        3       // GPIO3 (ADC1_CH2) - 尺部

// 按键引脚
#define PIN_BUTTON      4       // GPIO4，内部上拉

// I2C 引脚
#define PIN_SDA         8       // GPIO8
#define PIN_SCL         9       // GPIO9

#endif // COMMON_TYPES_H
