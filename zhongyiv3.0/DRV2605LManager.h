#ifndef DRV2605L_MANAGER_H
#define DRV2605L_MANAGER_H

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_DRV2605.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "CommonTypes.h"

class TCA9548A;

class DRV2605LManager {
public:
    DRV2605LManager(TwoWire* wire, TCA9548A* mux, SemaphoreHandle_t i2cMutex);
    ~DRV2605LManager();

    bool begin();
    void setMode(PulseMode mode);
    void setAllPressLevels(const PressLevel* levels);
    void update();
    void stopAll();
    const char* getFeatureText();
    const char* getDiagnosisHint();
    void standby(bool enable);
    void runHapticLogic();

    QueueHandle_t getQueueHandle() const { return m_commandQueue; }

private:
    enum DRV2605LReg {
        REG_STATUS = 0x01,
        REG_MODE = 0x03,
        REG_RTP_INPUT = 0x02,
        REG_WAVESEQ1 = 0x04,
        REG_WAVESEQ2 = 0x05,
        REG_GO = 0x0C,
        REG_RATED_VOLTAGE = 0x16,
        REG_OD_CLAMP = 0x18,
        REG_FEEDBACK = 0x1A,
        REG_CONTROL1 = 0x1B,
        REG_CONTROL2 = 0x1C,
        REG_CONTROL3 = 0x1D,
        REG_CONTROL4 = 0x1E,
        REG_EMODE = 0x1F
    };

    enum DRV2605LMode {
        MODE_STANDBY = 0x00,
        MODE_READY = 0x01,
        MODE_RTP = 0x05,
        MODE_WAVE = 0x02
    };

    TwoWire* m_wire;
    TCA9548A* m_mux;
    SemaphoreHandle_t m_i2cMutex;

    PulseMode m_currentMode;
    PressLevel m_levels[CHANNEL_COUNT];
    bool m_initialized;
    bool m_standby;

    uint8_t m_waveformLight[CHANNEL_COUNT];
    uint8_t m_waveformMedium[CHANNEL_COUNT];
    uint8_t m_waveformHeavy[CHANNEL_COUNT];

    QueueHandle_t m_commandQueue;
    uint32_t m_lastUpdateTime;
    uint32_t m_pulseInterval;
    uint32_t m_lastPulseTime;
    bool m_pulseActive;

    void selectChannel(uint8_t channel);
    bool writeRegister(uint8_t channel, uint8_t reg, uint8_t value);
    uint8_t readRegister(uint8_t channel, uint8_t reg);
    bool initDRV2605L(uint8_t channel);
    void triggerWaveform(uint8_t channel, uint8_t waveform);
    void stopWaveform(uint8_t channel);
    void configureForMode(PulseMode mode);
    uint32_t calculatePulseInterval(PulseMode mode);
    uint32_t getIntervalMs();
    uint8_t getEffectByLevel(PressLevel level);
};

extern DRV2605LManager* g_hapticManager;

#endif
