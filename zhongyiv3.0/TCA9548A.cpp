#include "TCA9548A.h"

TCA9548A::TCA9548A(TwoWire* wire, uint8_t address, SemaphoreHandle_t i2cMutex)
    : m_wire(wire)
    , m_address(address)
    , m_i2cMutex(i2cMutex)
    , m_currentChannels(0)
    , m_initialized(false)
{
}

TCA9548A::~TCA9548A() {
}

bool TCA9548A::begin() {
    if (m_i2cMutex != nullptr) {
        xSemaphoreTake(m_i2cMutex, portMAX_DELAY);
    }

    m_wire->beginTransmission(m_address);
    uint8_t error = m_wire->endTransmission();

    if (m_i2cMutex != nullptr) {
        xSemaphoreGive(m_i2cMutex);
    }

    if (error != 0) {
        Serial.printf("[TCA9548A] Device not found at 0x%02X\n", m_address);
        return false;
    }

    m_initialized = true;
    deselectAll();
    Serial.printf("[TCA9548A] Initialized at 0x%02X\n", m_address);
    return true;
}

void TCA9548A::selectChannel(uint8_t channel) {
    selectChannels(channel);
}

void TCA9548A::selectChannels(uint8_t channels) {
    if (!m_initialized) {
        return;
    }

    if (m_i2cMutex != nullptr) {
        xSemaphoreTake(m_i2cMutex, portMAX_DELAY);
    }

    m_wire->beginTransmission(m_address);
    m_wire->write(channels);
    uint8_t error = m_wire->endTransmission();

    if (m_i2cMutex != nullptr) {
        xSemaphoreGive(m_i2cMutex);
    }

    if (error != 0) {
        Serial.printf("[TCA9548A] Failed to select channels: 0x%02X\n", channels);
        return;
    }

    m_currentChannels = channels;
}

void TCA9548A::deselectAll() {
    selectChannels(0x00);
}

bool TCA9548A::isChannelActive(uint8_t channel) const {
    return (m_currentChannels & channel) != 0;
}

bool TCA9548A::writeRegister(uint8_t reg, uint8_t value) {
    if (!m_initialized) {
        return false;
    }

    if (m_i2cMutex != nullptr) {
        xSemaphoreTake(m_i2cMutex, portMAX_DELAY);
    }

    m_wire->beginTransmission(m_address);
    m_wire->write(reg);
    m_wire->write(value);
    uint8_t error = m_wire->endTransmission();

    if (m_i2cMutex != nullptr) {
        xSemaphoreGive(m_i2cMutex);
    }

    return error == 0;
}

uint8_t TCA9548A::readRegister(uint8_t reg) {
    if (!m_initialized) {
        return 0xFF;
    }

    if (m_i2cMutex != nullptr) {
        xSemaphoreTake(m_i2cMutex, portMAX_DELAY);
    }

    m_wire->beginTransmission(m_address);
    m_wire->write(reg);
    m_wire->endTransmission(false);
    m_wire->requestFrom(m_address, (uint8_t)1);
    uint8_t value = m_wire->read();

    if (m_i2cMutex != nullptr) {
        xSemaphoreGive(m_i2cMutex);
    }

    return value;
}