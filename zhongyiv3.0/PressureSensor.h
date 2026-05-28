/**
 * @file PressureSensor.h
 * @brief FSR pressure sensing and filtering for TCM Pulse
 */

#ifndef PRESSURE_SENSOR_H
#define PRESSURE_SENSOR_H

#include <Arduino.h>
#include <driver/adc.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "CommonTypes.h"

class PressureSensor {
public:
    PressureSensor(adc1_channel_t adcChannel1,
                   adc1_channel_t adcChannel2,
                   adc1_channel_t adcChannel3,
                   SemaphoreHandle_t i2cMutex = nullptr);
    ~PressureSensor();

    bool begin();
    void update();

    PressLevel getLevel(SensorChannel channel);
    int16_t getRawValue(SensorChannel channel);
    int16_t getFilteredValue(SensorChannel channel);
    void getAllLevels(PressLevel* levels);
    void getAllData(PressureDataAll& data);

    bool calibrate();
    bool saveCalibration();
    bool loadCalibration();

    bool isCalibrated() const { return m_calibrationValid; }
    int16_t getBaseline() const { return m_baseline; }

private:
    static constexpr uint8_t MEDIAN_WINDOW_SIZE = 3;
    static constexpr float EMA_ALPHA = 0.25f;
    static constexpr int CALIBRATION_SAMPLES = 64;

    adc1_channel_t m_adcChannels[CHANNEL_COUNT];
    int16_t m_rawValues[CHANNEL_COUNT];
    int16_t m_filteredValues[CHANNEL_COUNT];
    PressLevel m_levels[CHANNEL_COUNT];
    PressLevel m_lastLevels[CHANNEL_COUNT];

    int16_t m_medianBuffer[CHANNEL_COUNT][MEDIAN_WINDOW_SIZE];
    uint8_t m_medianIndex[CHANNEL_COUNT];
    uint8_t m_medianCount[CHANNEL_COUNT];
    float m_emaState[CHANNEL_COUNT];
    bool m_filterPrimed[CHANNEL_COUNT];

    int16_t m_baseline;
    int16_t m_thresholdLight;
    int16_t m_thresholdMedium;
    int16_t m_thresholdHeavy;
    bool m_calibrationValid;
    bool m_initialized;

    SemaphoreHandle_t m_i2cMutex;
    uint32_t m_lastUpdateTime;
    int32_t m_calibrationSum[CHANNEL_COUNT];
    uint8_t m_calibrationCount;

    int16_t readADC(SensorChannel channel);
    int16_t applyLowPassFilter(SensorChannel channel, int16_t newValue);
    int16_t computeMedian(int16_t a, int16_t b, int16_t c) const;
    PressLevel computeLevelWithHysteresis(SensorChannel channel, int16_t filteredValue);
    void computeThresholds();
    void resetFilters();
};

extern PressureSensor* g_pressureSensor;

#endif
