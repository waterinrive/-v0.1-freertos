#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <Wire.h>
#include <driver/adc.h>
#include <Preferences.h>
#include <U8g2lib.h>
#include <NimBLEServer.h>
#include <NimBLEDevice.h>
#include <NimBLEUtils.h>
#include <NimBLEAdvertising.h>

#include "CommonTypes.h"
#include "PressureSensor.h"
#include "DRV2605LManager.h"
#include "OLEDManager.h"
#include "BLEManager.h"
#include "TCA9548A.h"
#include "SysCtrl.h"
#include "MotorCurrentSensor.h"

TCA9548A* g_mux = nullptr;
PressureSensor* g_pressureSensor = nullptr;
DRV2605LManager* g_hapticManager = nullptr;
OLEDManager* g_displayManager = nullptr;
BLEManager* g_bleManager = nullptr;
SysCtrl* g_sysCtrl = nullptr;
MotorCurrentSensor* g_currentSensor = nullptr;

TaskHandle_t xHardwareTaskHandle = nullptr;

QueueHandle_t xBLEQueue = nullptr;
SemaphoreHandle_t xI2C_Mutex = nullptr;

void HardwareTask(void* parameter);

void setup() {
    Serial.begin(115200);
    delay(500);

    Serial.println("======================================");
    Serial.println("  涓尰鑴夎瘖鏁欏瑁呯疆 - TCM Pulse Trainer");
    Serial.println("======================================");

    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
    Wire.setClock(I2C_BUS_CLOCK_HZ);

    xI2C_Mutex = xSemaphoreCreateMutex();
    if (xI2C_Mutex == nullptr) {
        Serial.println("[System] Failed to create I2C mutex");
        while (1) delay(1000);
    }
    Serial.println("[System] I2C mutex created");

    xBLEQueue = xQueueCreate(10, sizeof(QueueMessage));
    if (xBLEQueue == nullptr) {
        Serial.println("[System] Failed to create BLE queue");
        while (1) delay(1000);
    }
    Serial.println("[System] BLE queue created");

    g_mux = new TCA9548A(&Wire, I2C_ADDR_TCA9548A, xI2C_Mutex);
    if (!g_mux->begin()) {
        Serial.println("[System] TCA9548A multiplexer initialization FAILED");
    } else {
        Serial.println("[System] TCA9548A multiplexer initialized");
    }

    g_pressureSensor = new PressureSensor(
        ADC1_CHANNEL_0,
        ADC1_CHANNEL_1,
        ADC1_CHANNEL_2,
        xI2C_Mutex
    );
    if (!g_pressureSensor->begin()) {
        Serial.println("[System] Pressure sensor initialization FAILED");
    } else {
        Serial.println("[System] PressureSensor initialized");
    }

    g_currentSensor = new MotorCurrentSensor(
        ADC1_CHANNEL_3,
        ADC1_CHANNEL_4,
        ADC1_CHANNEL_5
    );
    if (!g_currentSensor->begin()) {
        Serial.println("[System] MotorCurrentSensor initialization FAILED");
    } else {
        Serial.println("[System] MotorCurrentSensor initialized");
    }

    g_hapticManager = new DRV2605LManager(&Wire, g_mux, xI2C_Mutex);
    if (!g_hapticManager->begin()) {
        Serial.println("[System] DRV2605L initialization FAILED");
    } else {
        Serial.println("[System] DRV2605L initialized");
    }

    g_displayManager = new OLEDManager(&Wire, g_mux, xI2C_Mutex);
    if (!g_displayManager->begin()) {
        Serial.println("[System] OLED initialization FAILED");
    } else {
        Serial.println("[System] OLED U8g2 initialized");
    }

    g_bleManager = new BLEManager(&Serial, xBLEQueue, xI2C_Mutex);
    if (!g_bleManager->begin()) {
        Serial.println("[System] BLE initialization FAILED");
    } else {
        Serial.println("[System] BLE NimBLE initialized");
    }

    g_sysCtrl = new SysCtrl(xBLEQueue, xI2C_Mutex);
    if (!g_sysCtrl->begin()) {
        Serial.println("[System] SysCtrl initialization FAILED");
    } else {
        Serial.println("[System] SysCtrl initialized");
    }

    xTaskCreatePinnedToCore(
        HardwareTask,
        "Hardware_Task",
        3072,
        nullptr,
        configMAX_PRIORITIES - 1,
        &xHardwareTaskHandle,
        0
    );
    Serial.println("[System] Hardware_Task created");

    Serial.println("[System] Setup complete");
    Serial.println("======================================");
}

void loop() {
    if (g_sysCtrl != nullptr) {
        g_sysCtrl->update();
    }

    if (g_displayManager != nullptr) {
        g_displayManager->update();
    }

    delay(50);
}

void HardwareTask(void* parameter) {
    (void)parameter;
    Serial.println("[HardwareTask] Started");

    PressLevel levels[CHANNEL_COUNT];
    memset(levels, 0, sizeof(levels));

    while (true) {
        // Step 1: Read FSR pressure
        if (g_pressureSensor != nullptr) {
            g_pressureSensor->update();
        }

        // Step 2: Read motor current
        if (g_currentSensor != nullptr) {
            g_currentSensor->update();
        }

        // Step 3: Compute pressure levels with vibration cancellation
        int16_t baseline = (g_pressureSensor != nullptr) ?
                           g_pressureSensor->getBaseline() : 2048;

        for (int ch = 0; ch < CHANNEL_COUNT; ch++) {
            SensorChannel chan = static_cast<SensorChannel>(ch);
            int16_t rawFsr = g_pressureSensor->getRawValue(chan);

            if (g_currentSensor != nullptr) {
                float cleanFsr = g_currentSensor->cancelVibration(chan, rawFsr);
                levels[ch] = computePressLevel(
                    static_cast<int16_t>(cleanFsr), baseline);
            } else {
                levels[ch] = g_pressureSensor->getLevel(chan);
            }
        }

        // Step 4: Drive haptic motors with clean pressure levels
        if (g_hapticManager != nullptr) {
            g_hapticManager->setAllPressLevels(levels);
            g_hapticManager->runHapticLogic();
        }

        vTaskDelay(pdMS_TO_TICKS(20));
    }
}
