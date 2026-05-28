#ifndef MOTOR_CURRENT_SENSOR_H
#define MOTOR_CURRENT_SENSOR_H

#include <Arduino.h>
#include <driver/adc.h>
#include <cstdint>
#include "CommonTypes.h"
#include "AdaptiveFilter.h"

class MotorCurrentSensor {
public:
    MotorCurrentSensor(
        adc1_channel_t adcCurrent1,  // ADC1_CH3 (CUN motor current)
        adc1_channel_t adcCurrent2,  // ADC1_CH4 (GUAN motor current)
        adc1_channel_t adcCurrent3   // ADC1_CH5 (CHI motor current)
    );

    ~MotorCurrentSensor();

    bool begin();

    /**
     * Read motor current ADCs, compute RMS per channel.
     * Must be called at each HardwareTask cycle (20ms).
     */
    void update();

    /**
     * Run NLMS cancellation: returns clean pressure for the given channel.
     * @param channel  SensorChannel (CHANNEL_CUN=0, GUAN=1, CHI=2)
     * @param rawFsr   Raw FSR ADC reading with vibration noise
     * @return float   Cleaned pressure value (vibration canceled)
     */
    float cancelVibration(SensorChannel channel, int16_t rawFsr);

    /**
     * Get the latest current RMS for a channel (normalized 0.0-1.0)
     */
    float getCurrentRMS(SensorChannel channel) const;

    /**
     * Get the raw current ADC value for a channel
     */
    int16_t getRawCurrent(SensorChannel channel) const;

    /**
     * Reset all filters
     */
    void resetFilters();

    /**
     * Enable/disable cancellation (default: enabled)
     */
    void setCancellationEnabled(bool enabled);
    bool isCancellationEnabled() const;

    /**
     * Set filter learning rate (default 0.1)
     */
    void setLearningRate(float mu);

    /**
     * Get filter learning rate
     */
    float getLearningRate() const;

private:
    static constexpr uint8_t RMS_WINDOW_SIZE = 4;  // RMS over 4 samples (80ms @50Hz)

    adc1_channel_t m_adcChannels[CHANNEL_COUNT];

    int16_t m_rawValues[CHANNEL_COUNT];             // Latest raw ADC reading
    float m_currentRMS[CHANNEL_COUNT];              // RMS current (0.0-1.0 normalized)
    int16_t m_rmsBuffer[CHANNEL_COUNT][RMS_WINDOW_SIZE]; // Ring buffer for RMS
    uint8_t m_rmsIndex[CHANNEL_COUNT];              // Current position in ring buffer
    uint8_t m_rmsCount[CHANNEL_COUNT];              // Samples collected

    mutable float m_peakCurrent[CHANNEL_COUNT];     // Running peak for normalization

    AdaptiveFilter* m_filters[CHANNEL_COUNT];       // One NLMS filter per channel

    bool m_initialized;
    bool m_cancellationEnabled;

    int16_t readADC(uint8_t channelIndex);
};

extern MotorCurrentSensor* g_currentSensor;

#endif // MOTOR_CURRENT_SENSOR_H
