/**
 * @file PressureSensor.cpp
 * @brief FSR pressure sensing implementation
 */

#include "PressureSensor.h"
#include <Preferences.h>
#include <math.h>

PressureSensor::PressureSensor(adc1_channel_t adcChannel1,
                               adc1_channel_t adcChannel2,
                               adc1_channel_t adcChannel3,
                               SemaphoreHandle_t i2cMutex)
    : m_adcChannels{adcChannel1, adcChannel2, adcChannel3}
    , m_baseline(0)
    , m_thresholdLight(0)
    , m_thresholdMedium(0)
    , m_thresholdHeavy(0)
    , m_calibrationValid(false)
    , m_initialized(false)
    , m_i2cMutex(i2cMutex)
    , m_lastUpdateTime(0)
    , m_calibrationCount(0)
{
    memset(m_rawValues, 0, sizeof(m_rawValues));
    memset(m_filteredValues, 0, sizeof(m_filteredValues));
    memset(m_levels, 0, sizeof(m_levels));
    memset(m_lastLevels, 0, sizeof(m_lastLevels));
    memset(m_medianBuffer, 0, sizeof(m_medianBuffer));
    memset(m_medianIndex, 0, sizeof(m_medianIndex));
    memset(m_medianCount, 0, sizeof(m_medianCount));
    memset(m_emaState, 0, sizeof(m_emaState));
    memset(m_filterPrimed, 0, sizeof(m_filterPrimed));
    memset(m_calibrationSum, 0, sizeof(m_calibrationSum));
}

PressureSensor::~PressureSensor() {
}

bool PressureSensor::begin() {
    if (m_initialized) {
        return true;
    }

    adc1_config_width(ADC_WIDTH_BIT_12);
    for (int i = 0; i < CHANNEL_COUNT; i++) {
        adc1_config_channel_atten(m_adcChannels[i], ADC_ATTEN_DB_11);
    }

    if (!loadCalibration()) {
        Serial.println("[PressureSensor] No valid calibration, using defaults");
        m_baseline = 2048;
        computeThresholds();
    }

    resetFilters();
    m_initialized = true;
    Serial.println("[PressureSensor] Initialized");
    return true;
}

void PressureSensor::update() {
    if (!m_initialized) {
        return;
    }

    for (int i = 0; i < CHANNEL_COUNT; i++) {
        SensorChannel ch = static_cast<SensorChannel>(i);
        m_rawValues[i] = readADC(ch);
        m_filteredValues[i] = applyLowPassFilter(ch, m_rawValues[i]);
        m_levels[i] = computeLevelWithHysteresis(ch, m_filteredValues[i]);
    }

    m_lastUpdateTime = millis();
}

PressLevel PressureSensor::getLevel(SensorChannel channel) {
    if (channel >= CHANNEL_COUNT) {
        return PRESS_NONE;
    }
    return m_levels[static_cast<int>(channel)];
}

int16_t PressureSensor::getRawValue(SensorChannel channel) {
    if (channel >= CHANNEL_COUNT) {
        return 0;
    }
    return m_rawValues[static_cast<int>(channel)];
}

int16_t PressureSensor::getFilteredValue(SensorChannel channel) {
    if (channel >= CHANNEL_COUNT) {
        return 0;
    }
    return m_filteredValues[static_cast<int>(channel)];
}

void PressureSensor::getAllLevels(PressLevel* levels) {
    if (levels == nullptr) {
        return;
    }
    for (int i = 0; i < CHANNEL_COUNT; i++) {
        levels[i] = m_levels[i];
    }
}

void PressureSensor::getAllData(PressureDataAll& data) {
    data.cun.rawValue = m_rawValues[CHANNEL_CUN];
    data.cun.filteredValue = m_filteredValues[CHANNEL_CUN];
    data.cun.level = m_levels[CHANNEL_CUN];
    data.cun.lastUpdate = m_lastUpdateTime;

    data.guan.rawValue = m_rawValues[CHANNEL_GUAN];
    data.guan.filteredValue = m_filteredValues[CHANNEL_GUAN];
    data.guan.level = m_levels[CHANNEL_GUAN];
    data.guan.lastUpdate = m_lastUpdateTime;

    data.chi.rawValue = m_rawValues[CHANNEL_CHI];
    data.chi.filteredValue = m_filteredValues[CHANNEL_CHI];
    data.chi.level = m_levels[CHANNEL_CHI];
    data.chi.lastUpdate = m_lastUpdateTime;
}

bool PressureSensor::calibrate() {
    if (!m_initialized) {
        return false;
    }

    Serial.println("[PressureSensor] Starting calibration...");
    memset(m_calibrationSum, 0, sizeof(m_calibrationSum));
    m_calibrationCount = 0;

    for (int i = 0; i < CALIBRATION_SAMPLES; i++) {
        for (int ch = 0; ch < CHANNEL_COUNT; ch++) {
            m_calibrationSum[ch] += readADC(static_cast<SensorChannel>(ch));
        }
        m_calibrationCount++;
        delay(10);
    }

    int32_t newBaseline = 0;
    for (int ch = 0; ch < CHANNEL_COUNT; ch++) {
        newBaseline += m_calibrationSum[ch] / m_calibrationCount;
    }
    newBaseline /= CHANNEL_COUNT;

    if (newBaseline < 500 || newBaseline > 4000) {
        Serial.println("[PressureSensor] Calibration failed: invalid baseline");
        return false;
    }

    m_baseline = static_cast<int16_t>(newBaseline);
    computeThresholds();
    resetFilters();
    m_calibrationValid = true;

    bool saved = saveCalibration();
    Serial.printf("[PressureSensor] Calibration complete: baseline=%d\n", m_baseline);
    return saved;
}

bool PressureSensor::saveCalibration() {
    if (m_i2cMutex != nullptr) {
        xSemaphoreTake(m_i2cMutex, portMAX_DELAY);
    }

    Preferences prefs;
    bool success = prefs.begin("pressure", false);
    if (!success) {
        Serial.println("[PressureSensor] Failed to open NVS");
        if (m_i2cMutex != nullptr) {
            xSemaphoreGive(m_i2cMutex);
        }
        return false;
    }

    prefs.putInt("baseline", m_baseline);
    prefs.putInt("th_light", m_thresholdLight);
    prefs.putInt("th_medium", m_thresholdMedium);
    prefs.putInt("th_heavy", m_thresholdHeavy);
    prefs.putBool("valid", m_calibrationValid);
    prefs.end();

    if (m_i2cMutex != nullptr) {
        xSemaphoreGive(m_i2cMutex);
    }

    Serial.println("[PressureSensor] Calibration saved");
    return true;
}

bool PressureSensor::loadCalibration() {
    if (m_i2cMutex != nullptr) {
        xSemaphoreTake(m_i2cMutex, portMAX_DELAY);
    }

    Preferences prefs;
    bool success = prefs.begin("pressure", true);
    if (!success) {
        if (m_i2cMutex != nullptr) {
            xSemaphoreGive(m_i2cMutex);
        }
        return false;
    }

    m_baseline = prefs.getInt("baseline", 0);
    m_thresholdLight = prefs.getInt("th_light", 0);
    m_thresholdMedium = prefs.getInt("th_medium", 0);
    m_thresholdHeavy = prefs.getInt("th_heavy", 0);
    m_calibrationValid = prefs.getBool("valid", false);
    prefs.end();

    if (m_i2cMutex != nullptr) {
        xSemaphoreGive(m_i2cMutex);
    }

    if (m_calibrationValid && m_baseline > 0) {
        Serial.printf("[PressureSensor] Calibration loaded: baseline=%d\n", m_baseline);
        return true;
    }

    return false;
}

int16_t PressureSensor::readADC(SensorChannel channel) {
    int ch = static_cast<int>(channel);
    if (ch < 0 || ch >= CHANNEL_COUNT) {
        return 0;
    }
    return adc1_get_raw(m_adcChannels[ch]);
}

int16_t PressureSensor::applyLowPassFilter(SensorChannel channel, int16_t newValue) {
    int ch = static_cast<int>(channel);

    m_medianBuffer[ch][m_medianIndex[ch]] = newValue;
    m_medianIndex[ch] = (m_medianIndex[ch] + 1) % MEDIAN_WINDOW_SIZE;
    if (m_medianCount[ch] < MEDIAN_WINDOW_SIZE) {
        m_medianCount[ch]++;
    }

    int16_t medianValue = newValue;
    if (m_medianCount[ch] == MEDIAN_WINDOW_SIZE) {
        medianValue = computeMedian(
            m_medianBuffer[ch][0],
            m_medianBuffer[ch][1],
            m_medianBuffer[ch][2]
        );
    }

    if (!m_filterPrimed[ch]) {
        m_emaState[ch] = static_cast<float>(medianValue);
        m_filterPrimed[ch] = true;
    } else {
        m_emaState[ch] = (EMA_ALPHA * static_cast<float>(medianValue)) +
                         ((1.0f - EMA_ALPHA) * m_emaState[ch]);
    }

    return static_cast<int16_t>(lroundf(m_emaState[ch]));
}

int16_t PressureSensor::computeMedian(int16_t a, int16_t b, int16_t c) const {
    if ((a <= b && b <= c) || (c <= b && b <= a)) {
        return b;
    }
    if ((b <= a && a <= c) || (c <= a && a <= b)) {
        return a;
    }
    return c;
}

PressLevel PressureSensor::computeLevelWithHysteresis(SensorChannel channel, int16_t filteredValue) {
    int ch = static_cast<int>(channel);
    PressLevel lastLevel = m_lastLevels[ch];

    int16_t diff = filteredValue - m_baseline;
    int16_t thresholdLightAbs = m_baseline * THRESHOLD_LIGHT;
    int16_t thresholdMediumAbs = m_baseline * THRESHOLD_MEDIUM;
    int16_t thresholdHeavyAbs = m_baseline * THRESHOLD_HEAVY;

    PressLevel newLevel;

    if (diff >= thresholdHeavyAbs) {
        newLevel = PRESS_HEAVY;
    } else if (diff >= thresholdMediumAbs) {
        newLevel = PRESS_MEDIUM;
    } else if (diff >= thresholdLightAbs) {
        newLevel = PRESS_LIGHT;
    } else {
        newLevel = PRESS_NONE;
    }

    if (newLevel != lastLevel) {
        if (newLevel > lastLevel) {
            m_lastLevels[ch] = newLevel;
        } else {
            int hysteresis = 1;
            if (lastLevel - newLevel >= hysteresis) {
                m_lastLevels[ch] = newLevel;
            }
        }
    }

    return m_lastLevels[ch];
}

void PressureSensor::computeThresholds() {
    m_thresholdLight = static_cast<int16_t>(m_baseline * THRESHOLD_LIGHT);
    m_thresholdMedium = static_cast<int16_t>(m_baseline * THRESHOLD_MEDIUM);
    m_thresholdHeavy = static_cast<int16_t>(m_baseline * THRESHOLD_HEAVY);
}

void PressureSensor::resetFilters() {
    for (int ch = 0; ch < CHANNEL_COUNT; ch++) {
        m_medianIndex[ch] = 0;
        m_medianCount[ch] = MEDIAN_WINDOW_SIZE;
        for (int i = 0; i < MEDIAN_WINDOW_SIZE; i++) {
            m_medianBuffer[ch][i] = m_baseline;
        }
        m_emaState[ch] = static_cast<float>(m_baseline);
        m_filterPrimed[ch] = true;
        m_filteredValues[ch] = m_baseline;
        m_levels[ch] = PRESS_NONE;
        m_lastLevels[ch] = PRESS_NONE;
    }
}
