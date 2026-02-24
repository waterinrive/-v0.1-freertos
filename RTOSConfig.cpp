/**
 * ESP32-S3 + TCA9548A + 3×DRV2605L 单总线系统优化
 * FreeRTOS 配置实现文件
 */

#include "RTOSConfig.h"
#include "main.h"

// ==================== 全局互斥锁定义 ====================
SemaphoreHandle_t i2cMutex = nullptr;

// ==================== 初始化函数 ====================
bool initRTOS() {
    Serial.println("[RTOS] Initializing FreeRTOS resources...");
    
    // 创建 I2C 互斥锁
    i2cMutex = xSemaphoreCreateMutex();
    if (i2cMutex == nullptr) {
        Serial.println("[RTOS] Error: Failed to create I2C mutex!");
        return false;
    }
    
    // 使能优先级继承
    // ESP32 FreeRTOS 的互斥锁默认启用优先级继承
    
    Serial.println("[RTOS] I2C mutex created");
    
    return true;
}

// ==================== I2C 互斥锁操作 ====================
bool acquireI2CMutex(TickType_t timeoutTicks) {
    if (i2cMutex == nullptr) {
        return false;
    }
    return xSemaphoreTake(i2cMutex, timeoutTicks) == pdTRUE;
}

void releaseI2CMutex() {
    if (i2cMutex != nullptr) {
        xSemaphoreGive(i2cMutex);
    }
}

// ==================== TCA9548A 通道选择 ====================
void tcaSelect(uint8_t channel) {
    if (channel > 7) return;
    
    // 使用全局 I2C 总线引用
    extern TwoWire& i2cBus;
    
    // TCA9548A 地址固定为 0x70
    const uint8_t tcaAddress = 0x70;
    
    // 在互斥锁保护下执行
    if (i2cMutex != nullptr && xSemaphoreTake(i2cMutex, I2C_MUTEX_TIMEOUT) == pdTRUE) {
        i2cBus.beginTransmission(tcaAddress);
        i2cBus.write(1 << channel);
        uint8_t result = i2cBus.endTransmission();
        
        xSemaphoreGive(i2cMutex);
        
        if (result != 0) {
            Serial.printf("[TCA] Channel %d select error: %d\n", channel, result);
        }
    } else {
        Serial.println("[TCA] Mutex take failed!");
    }
    
    // 短暂的延时确保通道切换完成（约 100us）
    delayMicroseconds(100);
}
