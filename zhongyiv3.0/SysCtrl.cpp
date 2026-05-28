#include "SysCtrl.h"
#include "PressureSensor.h"
#include "DRV2605LManager.h"
#include "OLEDManager.h"
#include "BLEManager.h"
#include "main.h"
#include <driver/gpio.h>
#include <esp_sleep.h>

SysCtrl::SysCtrl(QueueHandle_t bleQueue, SemaphoreHandle_t i2cMutex)
    : m_bleQueue(bleQueue)
    , m_i2cMutex(i2cMutex)
    , m_systemState(STATE_INIT)
    , m_currentMode(MODE_FLOATING)
    , m_teachingMode(false)
    , m_initialized(false)
    , m_buttonState(BTN_IDLE)
    , m_buttonPressTime(0)
    , m_buttonPinState(HIGH)
    , m_lastActivityTime(0)
    , m_standbyTimeout(STANDBY_TIMEOUT_MS)
    , m_bleEnabled(false)
    , m_bleConnected(false)
{
}

SysCtrl::~SysCtrl() {
}

bool SysCtrl::begin() {
    if (m_initialized) {
        return true;
    }

    pinMode(PIN_BUTTON, INPUT_PULLUP);
    m_buttonPinState = digitalRead(PIN_BUTTON);

    m_lastActivityTime = millis();
    m_systemState = STATE_IDLE;
    m_initialized = true;

    Serial.println("[SysCtrl] Initialized");
    return true;
}

void SysCtrl::update() {
    if (!m_initialized) {
        return;
    }

    processButton();
    processPressureData();
    processBLECommand();
    updateState();

    if (checkStandbyCondition()) {
        enterStandby();
    }
}

void SysCtrl::processButton() {
    bool currentState = digitalRead(PIN_BUTTON);

    if (currentState != m_buttonPinState) {
        m_buttonPinState = currentState;

        if (currentState == LOW) {
            m_buttonState = BTN_PRESSED;
            m_buttonPressTime = millis();
        } else {
            m_buttonState = BTN_RELEASED;
            uint32_t pressDuration = millis() - m_buttonPressTime;
            handleButtonPress(pressDuration);
        }
    }
}

void SysCtrl::handleButtonPress(uint32_t duration) {
    recordActivity();

    if (duration < BUTTON_SHORT_MS) {
        Serial.println("[SysCtrl] Button short press");
        switchToNextMode();
    } else if (duration < BUTTON_LONG_MS) {
        Serial.println("[SysCtrl] Button long press");
        toggleTeachingMode();
    } else if (duration < BUTTON_EXTRA_LONG_MS) {
        Serial.println("[SysCtrl] Button extra long press");
        startCalibration();
    } else {
        Serial.println("[SysCtrl] Button hold");
        toggleBLE();
    }
}

void SysCtrl::processPressureData() {
    if (g_pressureSensor == nullptr) {
        return;
    }

    PressureDataAll data;
    g_pressureSensor->getAllData(data);

    bool anyPressure = (data.cun.level != PRESS_NONE ||
                        data.guan.level != PRESS_NONE ||
                        data.chi.level != PRESS_NONE);

    if (anyPressure && m_systemState == STATE_IDLE) {
        m_systemState = STATE_MEASURING;
    } else if (!anyPressure && m_systemState == STATE_MEASURING) {
        m_systemState = STATE_IDLE;
    }

    if (anyPressure) {
        recordActivity();
    }
}

void SysCtrl::processBLECommand() {
    if (m_bleQueue == nullptr) {
        return;
    }

    QueueMessage msg;
    BaseType_t result = xQueueReceive(m_bleQueue, &msg, 0);

    if (result == pdTRUE && msg.type == QueueMessage::MSG_BLE_COMMAND) {
        recordActivity();

        uint8_t cmd = msg.data.ble.command;
        switch (cmd) {
            case BLE_CMD_MODE_FLOAT:
                m_currentMode = MODE_FLOATING;
                break;
            case BLE_CMD_MODE_DEEP:
                m_currentMode = MODE_DEEP;
                break;
            case BLE_CMD_MODE_SLOW:
                m_currentMode = MODE_SLOW;
                break;
            case BLE_CMD_MODE_RAPID:
                m_currentMode = MODE_RAPID;
                break;
            case BLE_CMD_MODE_SLIPPERY:
                m_currentMode = MODE_SLIPPERY;
                break;
            case BLE_CMD_MODE_CHOPPY:
                m_currentMode = MODE_CHOPPY;
                break;
            case BLE_CMD_MODE_FLOODING:
                m_currentMode = MODE_FLOODING;
                break;
            case BLE_CMD_TEACHING_ON:
                m_teachingMode = true;
                m_systemState = STATE_TEACHING;
                break;
            case BLE_CMD_TEACHING_OFF:
                m_teachingMode = false;
                m_systemState = STATE_IDLE;
                break;
            case BLE_CMD_CALIBRATE:
                startCalibration();
                break;
        }

        if (g_hapticManager != nullptr) {
            g_hapticManager->setMode(m_currentMode);
        }
    }
}

void SysCtrl::updateState() {
    if (g_displayManager == nullptr) {
        return;
    }

    if (m_teachingMode) {
        g_displayManager->enterTeachingMode();
        if (g_hapticManager != nullptr) {
            g_displayManager->setDiagnosisHint(g_hapticManager->getDiagnosisHint());
        }
    } else {
        g_displayManager->exitTeachingMode();
    }

    g_displayManager->setMode(static_cast<int>(m_currentMode));

    if (g_pressureSensor != nullptr) {
        PressLevel levels[CHANNEL_COUNT];
        g_pressureSensor->getAllLevels(levels);
        g_displayManager->setPressureLevels(levels);
    }

    if (g_hapticManager != nullptr) {
        g_displayManager->setFeatureText(g_hapticManager->getFeatureText());
    }
}

void SysCtrl::enterStandby() {
    if (m_systemState == STATE_STANDBY) {
        return;
    }

    Serial.println("[SysCtrl] Entering standby");
    m_systemState = STATE_STANDBY;

    if (g_hapticManager != nullptr) {
        g_hapticManager->standby(true);
    }

    if (g_displayManager != nullptr) {
        g_displayManager->sleep();
    }

    gpio_wakeup_enable(static_cast<gpio_num_t>(PIN_BUTTON), GPIO_INTR_LOW_LEVEL);
    esp_sleep_enable_gpio_wakeup();

    Serial.println("[SysCtrl] Light sleep armed, waiting for button wakeup");
    esp_light_sleep_start();

    gpio_wakeup_disable(static_cast<gpio_num_t>(PIN_BUTTON));
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_GPIO);

    Serial.println("[SysCtrl] Woke from light sleep");
    m_buttonState = BTN_IDLE;
    m_buttonPinState = digitalRead(PIN_BUTTON);
    exitStandby();
}

void SysCtrl::exitStandby() {
    if (m_systemState != STATE_STANDBY) {
        return;
    }

    Serial.println("[SysCtrl] Exiting standby");
    m_systemState = STATE_IDLE;
    m_lastActivityTime = millis();

    if (g_hapticManager != nullptr) {
        g_hapticManager->standby(false);
    }

    if (g_displayManager != nullptr) {
        g_displayManager->wake();
    }
}

void SysCtrl::switchToNextMode() {
    int current = static_cast<int>(m_currentMode);
    int next = (current + 1) % MODE_COUNT;
    m_currentMode = static_cast<PulseMode>(next);

    if (g_hapticManager != nullptr) {
        g_hapticManager->setMode(m_currentMode);
    }

    Serial.printf("[SysCtrl] Mode changed to: %s\n", getPulseModeNameCN(m_currentMode));
}

void SysCtrl::toggleTeachingMode() {
    m_teachingMode = !m_teachingMode;

    if (m_teachingMode) {
        m_systemState = STATE_TEACHING;
    } else {
        m_systemState = STATE_IDLE;
    }

    Serial.printf("[SysCtrl] Teaching mode: %s\n", m_teachingMode ? "ON" : "OFF");
}

void SysCtrl::startCalibration() {
    Serial.println("[SysCtrl] Starting calibration");
    m_systemState = STATE_CALIBRATING;

    if (g_pressureSensor != nullptr) {
        bool success = g_pressureSensor->calibrate();
        Serial.printf("[SysCtrl] Calibration %s\n", success ? "success" : "failed");
    }

    m_systemState = STATE_IDLE;
    recordActivity();
}

void SysCtrl::toggleBLE() {
    m_bleEnabled = !m_bleEnabled;

    if (g_bleManager != nullptr) {
        if (m_bleEnabled) {
            g_bleManager->startAdvertising();
            m_standbyTimeout = STANDBY_BLE_TIMEOUT_MS;
        } else {
            g_bleManager->stopAdvertising();
            m_standbyTimeout = STANDBY_TIMEOUT_MS;
        }
    }

    Serial.printf("[SysCtrl] BLE: %s\n", m_bleEnabled ? "enabled" : "disabled");
    recordActivity();
}

bool SysCtrl::checkStandbyCondition() {
    if (m_systemState == STATE_STANDBY || m_systemState == STATE_CALIBRATING) {
        return false;
    }

    uint32_t inactiveTime = millis() - m_lastActivityTime;

    if (g_pressureSensor != nullptr) {
        PressureDataAll data;
        g_pressureSensor->getAllData(data);

        bool anyPressure = (data.cun.level != PRESS_NONE ||
                            data.guan.level != PRESS_NONE ||
                            data.chi.level != PRESS_NONE);

        if (anyPressure) {
            return false;
        }
    }

    return inactiveTime > m_standbyTimeout;
}

void SysCtrl::recordActivity() {
    m_lastActivityTime = millis();

    if (m_systemState == STATE_STANDBY) {
        exitStandby();
    }
}
