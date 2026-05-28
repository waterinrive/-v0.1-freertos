#ifndef TCA9548A_H
#define TCA9548A_H

#include <Arduino.h>
#include <Wire.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

class TCA9548A {
public:
    TCA9548A(TwoWire* wire, uint8_t address, SemaphoreHandle_t i2cMutex = nullptr);
    ~TCA9548A();

    bool begin();
    void selectChannel(uint8_t channel);
    void selectChannels(uint8_t channels);
    void deselectAll();
    uint8_t getCurrentChannel() const { return m_currentChannels; }
    bool isChannelActive(uint8_t channel) const;

    bool writeRegister(uint8_t reg, uint8_t value);
    uint8_t readRegister(uint8_t reg);

private:
    TwoWire* m_wire;
    uint8_t m_address;
    SemaphoreHandle_t m_i2cMutex;
    uint8_t m_currentChannels;
    bool m_initialized;
};

#endif