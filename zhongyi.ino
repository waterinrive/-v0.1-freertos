/**
 * 中医脉诊教学装置 - 主程序 (FreeRTOS 优化版)
 * 
 * 硬件平台: ESP32-S3
 * 功能: 通过触觉反馈模拟浮脉、沉脉、迟脉三种脉象
 * 
 * 优化架构:
 * - 高优先级触觉调度任务 (优先级 22): 批量触发三路 DRV，使用 vTaskDelayUntil
 * - 低优先级 OLED 显示任务 (优先级 5): 10Hz 刷新，可被抢占
 * - 中优先级输入处理任务 (优先级 10): 按键和压力传感器
 * - I2C 互斥锁保护: 避免总线冲突，支持优先级继承
 * 
 * 优化目标:
 * - 三路 DRV 触发抖动 ≤ 5ms
 * - 保证三路同步触发
 * - 不修改 OLED 驱动模式
 * - 架构可扩展
 */

#include "main.h"

// ==================== 全局对象定义 ====================
TwoWire& i2cBus = Wire;
TCA9548A multiplexer(ADDR_TCA9548A);
PressureSensor pressureSensor;
DRV2605LManager hapticManager;
OLEDManager display;
Preferences prefs;

// 系统状态
PulseMode currentMode = MODE_FLOATING;
bool teachingMode = false;
bool standbyMode = false;
unsigned long lastActivityTime = 0;

// 任务句柄
TaskHandle_t hapticTaskHandle = nullptr;
TaskHandle_t oledTaskHandle = nullptr;
TaskHandle_t inputTaskHandle = nullptr;

// 按键状态
volatile bool buttonPressed = false;

// ==================== 中断服务程序 ====================
void IRAM_ATTR onButtonInterrupt() {
    buttonPressed = true;
}

// ==================== 任务函数包装器 ====================
/**
 * @brief 触觉调度任务
 * 高优先级实时任务，负责节拍控制和批量触发
 */
void hapticTask(void* pvParameters) {
    // 设置任务优先级（确保正确设置）
    vTaskPrioritySet(nullptr, TASK_PRIORITY_HAPTIC);
    
    Serial.println("[HapticTask] Started with priority " + String(TASK_PRIORITY_HAPTIC));
    
    // 运行触觉管理器的调度循环
    hapticManager.runSchedulerTask();
}

/**
 * @brief OLED 显示任务包装器
 */
void oledTaskWrapper(void* pvParameters) {
    vTaskPrioritySet(nullptr, TASK_PRIORITY_OLED);
    
    Serial.println("[OLEDTask] Started with priority " + String(TASK_PRIORITY_OLED));
    
    display.runDisplayTask();
}

/**
 * @brief 输入处理任务
 * 处理按键扫描、压力传感器读取和活动检测
 */
void inputTask(void* pvParameters) {
    vTaskPrioritySet(nullptr, TASK_PRIORITY_INPUT);
    
    Serial.println("[InputTask] Started with priority " + String(TASK_PRIORITY_INPUT));
    
    TickType_t xLastWakeTime = xTaskGetTickCount();
    const TickType_t xFrequency = pdMS_TO_TICKS(INPUT_TASK_PERIOD_MS);
    
    while (true) {
        // 1. 处理按键
        handleButton();
        
        // 2. 更新压力传感器
        pressureSensor.update();
        
        // 3. 检测活动
        bool hasActivity = checkActivity();
        if (hasActivity) {
            updateActivity();
            if (standbyMode) {
                exitStandby();
            }
        }
        
        // 4. 检查待机超时
        if (!standbyMode && (millis() - lastActivityTime > STANDBY_TIMEOUT)) {
            Serial.println("[System] Entering standby mode");
            enterStandby();
        }
        
        // 5. 待机模式处理
        if (standbyMode) {
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        
        // 6. 获取压力等级并传递给触觉管理器
        PressLevel levels[3];
        pressureSensor.getAllLevels(levels);
        hapticManager.setAllPressLevels(levels);
        
        // 7. 更新显示数据（不直接刷新，由 OLED 任务处理）
        display.setPressureLevels(levels);
        
        // 精准周期控制
        vTaskDelayUntil(&xLastWakeTime, xFrequency);
    }
}

// ==================== 初始化函数 ====================
void setup() {
    Serial.begin(115200);
    delay(1000);
    Serial.println("\n======================================");
    Serial.println("  中医脉诊教学装置 - TCM Pulse Trainer");
    Serial.println("  FreeRTOS Optimized Version");
    Serial.println("======================================");
    
    setupSystem();
}

void setupSystem() {
    // 初始化 I2C
    initI2C();
    
    // 初始化 RTOS 资源（互斥锁等）
    if (!initRTOS()) {
        Serial.println("[System] RTOS init failed!");
        return;
    }
    
    // 初始化多路复用器
    multiplexer.begin(&i2cBus);
    Serial.println("[System] TCA9548A multiplexer initialized");
    
    // 初始化各模块
    pressureSensor.begin();
    hapticManager.begin(&i2cBus, &multiplexer);
    display.begin(&i2cBus, &multiplexer);
    
    // 初始化按键
    initButton();
    
    // 初始化显示内容
    hapticManager.setMode(currentMode);
    display.setMode(currentMode);
    display.setFeatureText(hapticManager.getFeatureText());
    display.setDiagnosisHint(hapticManager.getDiagnosisHint());
    display.setPulseRate(hapticManager.getPulseRate());
    
    lastActivityTime = millis();
    
    // 创建 FreeRTOS 任务
    if (!initFreeRTOSTasks()) {
        Serial.println("[System] Task creation failed!");
        return;
    }
    
    Serial.println("[System] Setup complete");
    Serial.println("======================================");
}

void initI2C() {
    i2cBus.begin(PIN_SDA, PIN_SCL);
    i2cBus.setClock(400000);
    Serial.printf("[System] I2C initialized: SDA=GPIO%d, SCL=GPIO%d\n", PIN_SDA, PIN_SCL);
}

void initButton() {
    pinMode(PIN_BUTTON, INPUT_PULLUP);
    attachInterrupt(digitalPinToInterrupt(PIN_BUTTON), onButtonInterrupt, FALLING);
    Serial.printf("[System] Button initialized: GPIO%d\n", PIN_BUTTON);
}

/**
 * @brief 创建 FreeRTOS 任务
 * @return true 成功创建所有任务
 */
bool initFreeRTOSTasks() {
    BaseType_t result;
    
    // 1. 创建触觉调度任务（高优先级）
    result = xTaskCreatePinnedToCore(
        hapticTask,              // 任务函数
        "HapticTask",            // 任务名称
        STACK_SIZE_HAPTIC,       // 堆栈大小
        nullptr,                 // 参数
        TASK_PRIORITY_HAPTIC,    // 优先级
        &hapticTaskHandle,       // 任务句柄
        1                        // 运行在 Core 1
    );
    if (result != pdPASS) {
        Serial.println("[System] Failed to create HapticTask");
        return false;
    }
    
    // 2. 创建 OLED 显示任务（低优先级）
    result = xTaskCreatePinnedToCore(
        oledTaskWrapper,
        "OLEDTask",
        STACK_SIZE_OLED,
        nullptr,
        TASK_PRIORITY_OLED,
        &oledTaskHandle,
        1                        // 运行在 Core 1
    );
    if (result != pdPASS) {
        Serial.println("[System] Failed to create OLEDTask");
        return false;
    }
    
    // 3. 创建输入处理任务（中优先级）
    result = xTaskCreatePinnedToCore(
        inputTask,
        "InputTask",
        STACK_SIZE_INPUT,
        nullptr,
        TASK_PRIORITY_INPUT,
        &inputTaskHandle,
        0                        // 运行在 Core 0（与应用任务分离）
    );
    if (result != pdPASS) {
        Serial.println("[System] Failed to create InputTask");
        return false;
    }
    
    Serial.println("[System] All FreeRTOS tasks created successfully");
    Serial.printf("  - HapticTask: Priority %d, Core 1\n", TASK_PRIORITY_HAPTIC);
    Serial.printf("  - OLEDTask:   Priority %d, Core 1\n", TASK_PRIORITY_OLED);
    Serial.printf("  - InputTask:  Priority %d, Core 0\n", TASK_PRIORITY_INPUT);
    
    return true;
}

// ==================== 主循环 ====================
void loop() {
    // 在 FreeRTOS 架构下，主循环可以：
    // 1. 监控系统状态
    // 2. 处理非实时任务
    // 3. 进入低功耗模式
    
    // 简单的状态监控
    static unsigned long lastStatusTime = 0;
    unsigned long now = millis();
    
    if (now - lastStatusTime > 30000) {  // 每 30 秒输出一次状态
        lastStatusTime = now;
        
        // 输出任务状态
        TaskStatus_t xTaskDetails;
        
        if (hapticTaskHandle != nullptr) {
            vTaskGetInfo(hapticTaskHandle, &xTaskDetails, pdTRUE, eInvalid);
            Serial.printf("[Status] HapticTask: State=%d, Stack=%d\n", 
                xTaskDetails.eCurrentState, xTaskDetails.usStackHighWaterMark);
        }
        
        if (oledTaskHandle != nullptr) {
            vTaskGetInfo(oledTaskHandle, &xTaskDetails, pdTRUE, eInvalid);
            Serial.printf("[Status] OLEDTask: State=%d, Stack=%d\n", 
                xTaskDetails.eCurrentState, xTaskDetails.usStackHighWaterMark);
        }
        
        if (inputTaskHandle != nullptr) {
            vTaskGetInfo(inputTaskHandle, &xTaskDetails, pdTRUE, eInvalid);
            Serial.printf("[Status] InputTask: State=%d, Stack=%d\n", 
                xTaskDetails.eCurrentState, xTaskDetails.usStackHighWaterMark);
        }
    }
    
    // 让出 CPU，让其他任务运行
    vTaskDelay(pdMS_TO_TICKS(100));
}

// ==================== 按键处理 ====================
void handleButton() {
    static bool wasPressed = false;
    static unsigned long pressStartTime = 0;
    static bool longPressTriggered = false;
    static bool ultraLongPressTriggered = false;
    
    bool isPressed = (digitalRead(PIN_BUTTON) == LOW);
    unsigned long now = millis();
    
    if (buttonPressed) {
        buttonPressed = false;
        delayMicroseconds(1000);
        if (digitalRead(PIN_BUTTON) == LOW) {
            updateActivity();
        }
    }
    
    if (isPressed && !wasPressed) {
        pressStartTime = now;
        wasPressed = true;
        longPressTriggered = false;
        ultraLongPressTriggered = false;
        
    } else if (isPressed && wasPressed) {
        unsigned long holdTime = now - pressStartTime;
        
        if (!ultraLongPressTriggered && holdTime >= BUTTON_ULTRA_LONG) {
            ultraLongPressTriggered = true;
            onUltraLongPress();
            wasPressed = false;
            return;
        }
        
        if (!longPressTriggered && !ultraLongPressTriggered && holdTime >= BUTTON_LONG_PRESS) {
            longPressTriggered = true;
            onLongPress();
        }
        
    } else if (!isPressed && wasPressed) {
        unsigned long holdTime = now - pressStartTime;
        
        if (!longPressTriggered && !ultraLongPressTriggered && holdTime >= BUTTON_DEBOUNCE) {
            onShortPress();
        }
        
        wasPressed = false;
        longPressTriggered = false;
        ultraLongPressTriggered = false;
    }
}

void onShortPress() {
    Serial.println("[Button] Short press");
    
    int nextMode = (currentMode + 1) % 3;
    currentMode = (PulseMode)nextMode;
    
    hapticManager.setMode(currentMode);
    display.setMode(currentMode);
    display.setFeatureText(hapticManager.getFeatureText());
    display.setDiagnosisHint(hapticManager.getDiagnosisHint());
    display.setPulseRate(hapticManager.getPulseRate());
    
    Serial.printf("[System] Mode: %s\n", hapticManager.getFeatureText());
}

void onLongPress() {
    Serial.println("[Button] Long press");
    
    teachingMode = !teachingMode;
    
    if (teachingMode) {
        display.enterTeachingMode();
        Serial.println("[System] Teaching mode ON");
    } else {
        display.exitTeachingMode();
        Serial.println("[System] Teaching mode OFF");
    }
}

void onUltraLongPress() {
    Serial.println("[Button] Ultra long press");
    runCalibration();
}

// ==================== 活动检测 ====================
bool checkActivity() {
    PressLevel levels[3];
    pressureSensor.getAllLevels(levels);
    
    for (int i = 0; i < 3; i++) {
        if (levels[i] != PRESS_NONE) {
            return true;
        }
    }
    return false;
}

void updateActivity() {
    lastActivityTime = millis();
}

// ==================== 待机管理 ====================
void enterStandby() {
    if (standbyMode) return;
    
    standbyMode = true;
    hapticManager.standby(true);
    display.sleep();
    Serial.println("[System] Standby ON");
}

void exitStandby() {
    if (!standbyMode) return;
    
    standbyMode = false;
    hapticManager.standby(false);
    display.wake();
    
    display.setMode(currentMode);
    display.setFeatureText(hapticManager.getFeatureText());
    display.setDiagnosisHint(hapticManager.getDiagnosisHint());
    display.setPulseRate(hapticManager.getPulseRate());
    
    updateActivity();
    Serial.println("[System] Standby OFF");
}

// ==================== 校准 ====================
void runCalibration() {
    Serial.println("[Calibration] Starting...");
    
    hapticManager.stopAll();
    
    // 使用立即刷新模式显示校准界面
    display.clear();
    display.drawString(0, 0, "CALIBRATION");
    display.drawString(0, 16, "Release all");
    display.drawString(0, 24, "pressure!");
    display.drawString(0, 40, "Starting in 3s...");
    display.updateImmediate();
    
    vTaskDelay(pdMS_TO_TICKS(3000));
    
    display.clear();
    display.drawString(0, 0, "CALIBRATING...");
    display.updateImmediate();
    
    bool success = pressureSensor.calibrate();
    
    if (success) {
        pressureSensor.saveCalibration();
        
        display.clear();
        display.drawString(0, 0, "CALIBRATION OK");
        
        char buf[32];
        for (int i = 0; i < 3; i++) {
            snprintf(buf, sizeof(buf), "Ch%d: %d", i, pressureSensor.getBaseline(i));
            display.drawString(0, 24 + i * 8, buf);
        }
        
        Serial.println("[Calibration] Success");
    } else {
        display.clear();
        display.drawString(0, 0, "CALIBRATION FAIL");
        display.drawString(0, 24, "Using defaults");
        Serial.println("[Calibration] Failed");
    }
    
    display.updateImmediate();
    vTaskDelay(pdMS_TO_TICKS(3000));
    
    display.setMode(currentMode);
    display.setFeatureText(hapticManager.getFeatureText());
    display.setDiagnosisHint(hapticManager.getDiagnosisHint());
    display.setPulseRate(hapticManager.getPulseRate());
    
    updateActivity();
    Serial.println("[Calibration] Done");
}
