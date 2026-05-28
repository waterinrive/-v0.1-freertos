#include "MotorCurrentSensor.h"
#include <cmath>

MotorCurrentSensor::MotorCurrentSensor(
    adc1_channel_t adcCurrent1,
    adc1_channel_t adcCurrent2,
    adc1_channel_t adcCurrent3
) : m_adcChannels{adcCurrent1, adcCurrent2, adcCurrent3}
    , m_initialized(false)
    , m_cancellationEnabled(true)
{
    memset(m_rawValues, 0, sizeof(m_rawValues));
    memset(m_currentRMS, 0, sizeof(m_currentRMS));
    memset(m_rmsBuffer, 0, sizeof(m_rmsBuffer));
    memset(m_rmsIndex, 0, sizeof(m_rmsIndex));
    memset(m_rmsCount, 0, sizeof(m_rmsCount));
    memset(m_peakCurrent, 0, sizeof(m_peakCurrent));

    for (int i = 0; i < CHANNEL_COUNT; i++) {
        m_filters[i] = new (std::nothrow) AdaptiveFilter(16, 0.1f);
    }
}

MotorCurrentSensor::~MotorCurrentSensor() {
    for (int i = 0; i < CHANNEL_COUNT; i++) {
        delete m_filters[i];
    }
}

bool MotorCurrentSensor::begin() {
    if (m_initialized) return true;

    for (int i = 0; i < CHANNEL_COUNT; i++) {
        adc1_config_channel_atten(m_adcChannels[i], ADC_ATTEN_DB_11);
    }

    for (int ch = 0; ch < CHANNEL_COUNT; ch++) {
        m_peakCurrent[ch] = 1.0f;
    }

    m_initialized = true;
    Serial.println("[MotorCurrentSensor] Initialized (ADC1_CH3/4/5)");
    return true;
}

void MotorCurrentSensor::update() {
    if (!m_initialized) return;

    for (int ch = 0; ch < CHANNEL_COUNT; ch++) {
        m_rawValues[ch] = readADC(ch);

        float acComponent = static_cast<float>(m_rawValues[ch]) - 2048.0f;
        if (acComponent < 0.0f) acComponent = 0.0f;

        m_rmsBuffer[ch][m_rmsIndex[ch]] = static_cast<int16_t>(acComponent);
        m_rmsIndex[ch] = (m_rmsIndex[ch] + 1) % RMS_WINDOW_SIZE;
        if (m_rmsCount[ch] < RMS_WINDOW_SIZE) {
            m_rmsCount[ch]++;
        }

        float sumSq = 0.0f;
        for (uint8_t i = 0; i < m_rmsCount[ch]; i++) {
            float val = static_cast<float>(m_rmsBuffer[ch][i]);
            sumSq += val * val;
        }
        float rms = sqrtf(sumSq / m_rmsCount[ch]);

        m_currentRMS[ch] = rms / 1000.0f;
        if (m_currentRMS[ch] > 1.0f) {
            m_currentRMS[ch] = 1.0f;
        }

        if (rms > m_peakCurrent[ch]) {
            m_peakCurrent[ch] = rms;
        }
        m_peakCurrent[ch] *= 0.999f;
        if (m_peakCurrent[ch] < 1.0f) {
            m_peakCurrent[ch] = 1.0f;
        }
    }
}

float MotorCurrentSensor::cancelVibration(SensorChannel channel, int16_t rawFsr) {
    if (!m_initialized) {
        return static_cast<float>(rawFsr);
    }

    int ch = static_cast<int>(channel);
    if (ch < 0 || ch >= CHANNEL_COUNT) {
        return static_cast<float>(rawFsr);
    }

    if (!m_cancellationEnabled || m_currentRMS[ch] < 0.01f) {
        return static_cast<float>(rawFsr);
    }

    float fsrNormalized = (static_cast<float>(rawFsr) - 2048.0f) / 2047.0f;
    if (fsrNormalized < 0.0f) fsrNormalized = 0.0f;

    float cleanNormalized = m_filters[ch]->update(m_currentRMS[ch], fsrNormalized);

    float cleanValue = cleanNormalized * 2047.0f + 2048.0f;

    if (cleanValue < 0.0f) cleanValue = 0.0f;
    if (cleanValue > 4095.0f) cleanValue = 4095.0f;

    return cleanValue;
}

float MotorCurrentSensor::getCurrentRMS(SensorChannel channel) const {
    int ch = static_cast<int>(channel);
    if (ch < 0 || ch >= CHANNEL_COUNT) return 0.0f;
    return m_currentRMS[ch];
}

int16_t MotorCurrentSensor::getRawCurrent(SensorChannel channel) const {
    int ch = static_cast<int>(channel);
    if (ch < 0 || ch >= CHANNEL_COUNT) return 0;
    return m_rawValues[ch];
}

void MotorCurrentSensor::resetFilters() {
    for (int ch = 0; ch < CHANNEL_COUNT; ch++) {
        if (m_filters[ch] != nullptr) {
            m_filters[ch]->reset();
        }
        m_rmsIndex[ch] = 0;
        m_rmsCount[ch] = 0;
        m_currentRMS[ch] = 0.0f;
    }
}

void MotorCurrentSensor::setCancellationEnabled(bool enabled) {
    m_cancellationEnabled = enabled;
}

bool MotorCurrentSensor::isCancellationEnabled() const {
    return m_cancellationEnabled;
}

void MotorCurrentSensor::setLearningRate(float mu) {
    for (int ch = 0; ch < CHANNEL_COUNT; ch++) {
        if (m_filters[ch] != nullptr) {
            m_filters[ch]->setMu(mu);
        }
    }
}

float MotorCurrentSensor::getLearningRate() const {
    if (m_filters[0] != nullptr) {
        return m_filters[0]->getMu();
    }
    return 0.1f;
}

int16_t MotorCurrentSensor::readADC(uint8_t channelIndex) {
    if (channelIndex >= CHANNEL_COUNT) return 0;
    return adc1_get_raw(m_adcChannels[channelIndex]);
}
