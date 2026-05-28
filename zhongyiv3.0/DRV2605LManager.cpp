/**
 * @file DRV2605LManager.cpp
 * @brief Haptic driver implementation
 */

#include "DRV2605LManager.h"
#include "TCA9548A.h"

#define MUX_ADDR I2C_ADDR_TCA9548A
#define CHANNEL_COUNT 3

static constexpr TickType_t I2C_LOCK_TIMEOUT_TICKS = pdMS_TO_TICKS(40);

DRV2605LManager::DRV2605LManager(TwoWire* wire, TCA9548A* mux, SemaphoreHandle_t i2cMutex) :
    m_wire(wire),
    m_mux(mux),
    m_i2cMutex(i2cMutex),
    m_currentMode(MODE_FLOATING),
    m_initialized(false),
    m_standby(false),
    m_lastUpdateTime(0),
    m_pulseInterval(857),
    m_lastPulseTime(0),
    m_pulseActive(false)
{
    for (int i = 0; i < CHANNEL_COUNT; i++) {
        m_levels[i] = PRESS_NONE;
        m_waveformLight[i] = 0x0A;
        m_waveformMedium[i] = 0x06;
        m_waveformHeavy[i] = 0x01;
    }
    m_commandQueue = xQueueCreate(10, sizeof(uint8_t));
}

DRV2605LManager::~DRV2605LManager() {
    stopAll();
    if (m_commandQueue != nullptr) {
        vQueueDelete(m_commandQueue);
    }
}

void DRV2605LManager::selectChannel(uint8_t channel) {
    if (m_mux != nullptr) {
        m_mux->selectChannel(channel);
    } else if (m_wire != nullptr) {
        m_wire->beginTransmission(MUX_ADDR);
        m_wire->write(1 << channel);
        m_wire->endTransmission();
    }
}

bool DRV2605LManager::begin() {
    bool allSuccess = true;

    for (uint8_t i = 0; i < CHANNEL_COUNT; i++) {
        selectChannel(i);
        if (!initDRV2605L(i)) {
            Serial.printf("[DRV2605L] Channel %d Init Failed!\n", i);
            allSuccess = false;
        } else {
            Serial.printf("[DRV2605L] Channel %d Initialized.\n", i);
        }
    }

    m_initialized = allSuccess;
    configureForMode(m_currentMode);
    return allSuccess;
}

void DRV2605LManager::setMode(PulseMode mode) {
    m_currentMode = mode;
    m_pulseInterval = calculatePulseInterval(mode);
    configureForMode(mode);
    m_lastPulseTime = millis();
}

void DRV2605LManager::setAllPressLevels(const PressLevel* levels) {
    if (levels == nullptr) {
        return;
    }

    for (int i = 0; i < CHANNEL_COUNT; i++) {
        m_levels[i] = levels[i];
    }
}

void DRV2605LManager::update() {
    m_lastUpdateTime = millis();
    runHapticLogic();
}

void DRV2605LManager::triggerWaveform(uint8_t channel, uint8_t effect) {
    if (m_i2cMutex == nullptr) {
        return;
    }

    selectChannel(channel);
    writeRegister(channel, REG_WAVESEQ1, effect);
    writeRegister(channel, REG_WAVESEQ2, 0);
    writeRegister(channel, REG_GO, 1);
}

void DRV2605LManager::stopAll() {
    for (uint8_t i = 0; i < CHANNEL_COUNT; i++) {
        selectChannel(i);
        writeRegister(i, REG_GO, 0);
    }
}

const char* DRV2605LManager::getFeatureText() {
    switch (m_currentMode) {
        case MODE_FLOATING:  return "Light touch active";
        case MODE_DEEP:      return "Deep press active";
        case MODE_SLOW:      return "Slow pulse rhythm";
        case MODE_RAPID:     return "Rapid pulse rhythm";
        case MODE_SLIPPERY:  return "Smooth flowing pulse";
        case MODE_CHOPPY:    return "Uneven pulse texture";
        case MODE_FLOODING:  return "Strong flooding pulse";
        default:             return "Pulse mode ready";
    }
}

const char* DRV2605LManager::getDiagnosisHint() {
    switch (m_currentMode) {
        case MODE_FLOATING:  return "Press lightly to feel the surface pulse.";
        case MODE_DEEP:      return "Increase pressure to reach the deeper pulse.";
        case MODE_SLOW:      return "Notice the longer interval between beats.";
        case MODE_RAPID:     return "Observe the fast and frequent pulse beats.";
        case MODE_SLIPPERY:  return "Feel for a rounded and smooth sensation.";
        case MODE_CHOPPY:    return "Watch for a hesitant uneven rhythm.";
        case MODE_FLOODING:  return "Strong force appears across a wide range.";
        default:             return "Follow the pressure guidance on screen.";
    }
}

void DRV2605LManager::standby(bool enable) {
    m_standby = enable;
    if (enable) {
        stopAll();
    }
}

bool DRV2605LManager::writeRegister(uint8_t channel, uint8_t reg, uint8_t value) {
    if (m_wire == nullptr) {
        return false;
    }

    selectChannel(channel);
    m_wire->beginTransmission(I2C_ADDR_DRV2605L);
    m_wire->write(reg);
    m_wire->write(value);
    return m_wire->endTransmission() == 0;
}

uint8_t DRV2605LManager::readRegister(uint8_t channel, uint8_t reg) {
    if (m_wire == nullptr) {
        return 0xFF;
    }

    selectChannel(channel);
    m_wire->beginTransmission(I2C_ADDR_DRV2605L);
    m_wire->write(reg);
    if (m_wire->endTransmission(false) != 0) {
        return 0xFF;
    }

    if (m_wire->requestFrom(I2C_ADDR_DRV2605L, static_cast<uint8_t>(1)) != 1) {
        return 0xFF;
    }

    return m_wire->read();
}

bool DRV2605LManager::initDRV2605L(uint8_t channel) {
    return writeRegister(channel, REG_MODE, DRV2605_MODE_INTTRIG) &&
           writeRegister(channel, DRV2605_REG_LIBRARY, 1) &&
           writeRegister(channel, REG_WAVESEQ1, 0) &&
           writeRegister(channel, REG_WAVESEQ2, 0);
}

void DRV2605LManager::stopWaveform(uint8_t channel) {
    writeRegister(channel, REG_GO, 0);
}

void DRV2605LManager::configureForMode(PulseMode mode) {
    m_pulseInterval = calculatePulseInterval(mode);
}

uint32_t DRV2605LManager::calculatePulseInterval(PulseMode mode) {
    switch (mode) {
        case MODE_SLOW:      return 1363;
        case MODE_RAPID:     return 600;
        case MODE_CHOPPY:    return 1000;
        case MODE_FLOODING:  return 666;
        case MODE_FLOATING:
        case MODE_DEEP:
        case MODE_SLIPPERY:
        default:             return 857;
    }
}

void DRV2605LManager::runHapticLogic() {
    if (!m_initialized || m_standby) {
        return;
    }

    uint32_t now = millis();
    if (now - m_lastPulseTime < m_pulseInterval) {
        return;
    }
    m_lastPulseTime = now;

    for (uint8_t channel = 0; channel < CHANNEL_COUNT; channel++) {
        uint8_t effect = getEffectByLevel(m_levels[channel]);
        if (effect == 0) {
            stopWaveform(channel);
        } else {
            triggerWaveform(channel, effect);
        }
    }
}

uint32_t DRV2605LManager::getIntervalMs() {
    return m_pulseInterval;
}

uint8_t DRV2605LManager::getEffectByLevel(PressLevel level) {
    if (level == PRESS_NONE) {
        return 0;
    }

    switch (m_currentMode) {
        case MODE_FLOATING:
            if (level == PRESS_LIGHT) return 0x0A;
            if (level == PRESS_MEDIUM) return 0x06;
            return 0;

        case MODE_DEEP:
            if (level == PRESS_HEAVY) return 0x01;
            if (level == PRESS_MEDIUM) return 0x06;
            return 0;

        case MODE_SLOW:
        case MODE_RAPID:
            return 0x19;

        case MODE_SLIPPERY:
            if (level == PRESS_HEAVY) return 0x01;
            return 0x06;

        case MODE_CHOPPY:
            if (level == PRESS_LIGHT) return 0x0A;
            if (level == PRESS_MEDIUM) return 0x06;
            return 0x01;

        case MODE_FLOODING:
            if (level == PRESS_HEAVY) return 0x01;
            if (level == PRESS_MEDIUM) return 0x01;
            return 0x0A;

        default:
            return 0x01;
    }
}
