/**
 * ESP32-S3 + TCA9548A + 3×DRV2605L 单总线系统优化
 * FreeRTOS 优先级调度配置头文件
 * 
 * 优化目标：
 * - 三路 DRV 触发抖动 ≤ 5ms
 * - 保证三路同步触发
 * - 不修改 OLED 驱动模式
 * - 不增加硬件
 * 
 * 核心机制：
 * - FreeRTOS 抢占式调度
 * - 高优先级触觉调度任务 + 低优先级显示任务
 * - I2C 互斥锁保护
 * - 批量触发策略
 */

#ifndef RTOS_CONFIG_H
#define RTOS_CONFIG_H

#include <Arduino.h>
#include <Wire.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>

// ==================== 任务优先级配置 ====================
// 注意：ESP32 FreeRTOS 优先级范围 0-24，数值越大优先级越高
// 空闲任务优先级为 0

#define TASK_PRIORITY_HAPTIC    22      // 触觉调度任务 - 高优先级（实时性保障）
#define TASK_PRIORITY_INPUT     10      // 输入处理任务 - 中优先级
#define TASK_PRIORITY_OLED      5       // OLED显示任务 - 低优先级
#define TASK_PRIORITY_IDLE      1       // 后台任务 - 最低优先级

// ==================== 任务堆栈大小配置 ====================
#define STACK_SIZE_HAPTIC       4096    // 触觉任务堆栈
#define STACK_SIZE_OLED         8192    // OLED任务堆栈（含绘制缓冲区）
#define STACK_SIZE_INPUT        4096    // 输入任务堆栈

// ==================== 任务周期配置（毫秒）====================
#define HAPTIC_TASK_PERIOD_MS   10      // 触觉任务周期（10ms精度控制）
#define OLED_TASK_PERIOD_MS     100     // OLED刷新周期（10Hz）
#define INPUT_TASK_PERIOD_MS    20      // 输入采样周期（50Hz）

// ==================== I2C 互斥锁配置 ====================
// I2C 操作超时时间（节拍数，portTICK_PERIOD_MS 默认为 1ms）
#define I2C_MUTEX_TIMEOUT       pdMS_TO_TICKS(100)

// ==================== 全局互斥锁声明 ====================
// I2C 总线互斥锁 - 保护所有 I2C 操作
extern SemaphoreHandle_t i2cMutex;

// ==================== 宏定义：I2C 安全操作 ====================
/**
 * I2C 安全操作封装宏
 * 确保所有 I2C 操作在获取互斥锁后执行
 * 
 * 用法：
 * I2C_SAFE_OP({
 *     wire.beginTransmission(address);
 *     wire.write(data);
 *     wire.endTransmission();
 * });
 */
#define I2C_SAFE_OP(op) \
    do { \
        if (i2cMutex != nullptr && xSemaphoreTake(i2cMutex, I2C_MUTEX_TIMEOUT) == pdTRUE) { \
            op; \
            xSemaphoreGive(i2cMutex); \
        } else { \
            Serial.println("[I2C] Mutex take failed!"); \
        } \
    } while(0)

// ==================== 函数声明 ====================

/**
 * @brief 初始化 FreeRTOS 资源（互斥锁、任务等）
 * @return true 初始化成功
 */
bool initRTOS();

/**
 * @brief 获取 I2C 互斥锁（低级接口，一般使用 I2C_SAFE_OP 宏）
 * @param timeoutTicks 超时时间（节拍数）
 * @return true 获取成功
 */
bool acquireI2CMutex(TickType_t timeoutTicks = I2C_MUTEX_TIMEOUT);

/**
 * @brief 释放 I2C 互斥锁
 */
void releaseI2CMutex();

/**
 * @brief I2C 操作封装 - 选择 TCA9548A 通道
 * @param channel 通道号 0-7
 */
void tcaSelect(uint8_t channel);

// ==================== 外部任务声明 ====================
// 这些任务在各自模块中定义

/**
 * @brief 触觉调度任务 - 高优先级实时任务
 * @param pvParameters 任务参数
 * 
 * 职责：
 * - 节拍周期控制（vTaskDelayUntil）
 * - 三路 DRV 批量触发
 * - 时间基准维护
 */
void hapticSchedulerTask(void* pvParameters);

/**
 * @brief OLED 显示任务 - 低优先级后台任务
 * @param pvParameters 任务参数
 * 
 * 职责：
 * - UI 绘制
 * - 全缓冲刷新
 * - 可被抢占
 */
void oledTask(void* pvParameters);

/**
 * @brief 输入处理任务 - 中优先级任务
 * @param pvParameters 任务参数
 * 
 * 职责：
 * - 按键扫描与处理
 * - 压力传感器读取
 * - 活动检测
 */
void inputTask(void* pvParameters);

#endif // RTOS_CONFIG_H
