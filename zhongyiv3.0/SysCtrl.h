#ifndef SYS_CTRL_H
#define SYS_CTRL_H

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include "CommonTypes.h"

class SysCtrl {
public:
    SysCtrl(QueueHandle_t bleQueue, SemaphoreHandle_t i2cMutex);
    ~SysCtrl();

    bool begin();

    void update();
    void handleButtonPress(uint32_t duration);
    SystemState getState() const { return m_systemState; }
    PulseMode getCurrentMode() const { return m_currentMode; }
    bool isTeachingMode() const { return m_teachingMode; }
    void recordActivity();

private:
    enum ButtonState {
        BTN_IDLE,
        BTN_PRESSED,
        BTN_RELEASED
    };

    QueueHandle_t m_bleQueue;
    SemaphoreHandle_t m_i2cMutex;

    SystemState m_systemState;
    PulseMode m_currentMode;
    bool m_teachingMode;
    bool m_initialized;

    ButtonState m_buttonState;
    uint32_t m_buttonPressTime;
    bool m_buttonPinState;
    uint32_t m_lastActivityTime;
    uint32_t m_standbyTimeout;

    bool m_bleEnabled;
    bool m_bleConnected;

    void processButton();
    void processPressureData();
    void processBLECommand();
    void updateState();
    void enterStandby();
    void exitStandby();
    void switchToNextMode();
    void toggleTeachingMode();
    void startCalibration();
    void toggleBLE();
    bool checkStandbyCondition();
};

#endif
