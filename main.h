#ifndef MAIN_H
#define MAIN_H

#include <Arduino.h>
#include <Wire.h>
#include <Preferences.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "CommonTypes.h"
#include "RTOSConfig.h"
#include "PressureSensor.h"
#include "DRV2605L.h"
#include "OLED.h"

// ==================== 常量定义 ====================
// 待机超时时间（毫秒）
#define STANDBY_TIMEOUT     10000   // 10秒

// 按键时间阈值（毫秒）
#define BUTTON_DEBOUNCE     50      // 防抖
#define BUTTON_LONG_PRESS   1000    // 长按
#define BUTTON_ULTRA_LONG   3000    // 超长按

// 调试开关
// #define DEBUG_MODE

// ==================== 全局对象声明 ====================
extern TwoWire& i2cBus;
extern TCA9548A multiplexer;
extern PressureSensor pressureSensor;
extern DRV2605LManager hapticManager;
extern OLEDManager display;
extern Preferences prefs;

// ==================== 系统状态 ====================
extern PulseMode currentMode;
extern bool teachingMode;
extern bool standbyMode;
extern unsigned long lastActivityTime;

// ==================== 任务句柄声明 ====================
extern TaskHandle_t hapticTaskHandle;
extern TaskHandle_t oledTaskHandle;
extern TaskHandle_t inputTaskHandle;

// ==================== 函数声明 ====================

// 初始化函数
void setupSystem();
void initI2C();
void initButton();
bool initFreeRTOSTasks();

// 任务函数
void hapticTask(void* pvParameters);
void oledTaskWrapper(void* pvParameters);
void inputTask(void* pvParameters);

// 按键处理
void handleButton();
void onShortPress();
void onLongPress();
void onUltraLongPress();

// 待机管理
void enterStandby();
void exitStandby();
void updateActivity();
bool checkActivity();

// 校准
void runCalibration();

// 调试输出
#ifdef DEBUG_MODE
    #define DEBUG_PRINT(x) Serial.print(x)
    #define DEBUG_PRINTLN(x) Serial.println(x)
    #define DEBUG_PRINTF(...) Serial.printf(__VA_ARGS__)
#else
    #define DEBUG_PRINT(x)
    #define DEBUG_PRINTLN(x)
    #define DEBUG_PRINTF(...)
#endif

#endif // MAIN_H
