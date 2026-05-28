#ifndef OLED_MANAGER_H
#define OLED_MANAGER_H

#include <Arduino.h>
#include <U8g2lib.h>
#include <Wire.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "CommonTypes.h"

class TCA9548A;

class OLEDManager {
public:
    OLEDManager(TwoWire* wire, TCA9548A* mux, SemaphoreHandle_t i2cMutex);
    ~OLEDManager();

    bool begin();
    void setMode(int mode);
    void setPressureLevels(const PressLevel* levels);
    void setFeatureText(const char* text);
    void setDiagnosisHint(const char* text);
    void setPulseRate(int rate);
    void update();
    void enterTeachingMode();
    void exitTeachingMode();
    void sleep();
    void wake();
    bool isAwake() const { return m_awake; }

private:
    enum DisplayMode {
        MODE_NORMAL,
        MODE_TEACHING
    };

    TwoWire* m_wire;
    TCA9548A* m_mux;
    SemaphoreHandle_t m_i2cMutex;

    U8G2_SH1106_128X64_NONAME_F_HW_I2C* m_display;

    DisplayMode m_displayMode;
    PulseMode m_pulseMode;
    PressLevel m_levels[CHANNEL_COUNT];
    char m_featureText[64];
    char m_diagnosisHint[64];
    int m_pulseRate;

    bool m_initialized;
    bool m_awake;
    bool m_teachingMode;
    uint32_t m_lastUpdateTime;

    void selectChannel();
    void renderNormalMode();
    void renderTeachingMode();
    const char* getLevelText(PressLevel level);
    const char* getModeName(PulseMode mode);
};

extern OLEDManager* g_displayManager;

#endif