#ifndef COMMON_TYPES_H
#define COMMON_TYPES_H

#include <stdint.h>
#include <stdbool.h>

#define PIN_FSR_CUN     1
#define PIN_FSR_GUAN    2
#define PIN_FSR_CHI     3
#define PIN_I2C_SDA     8
#define PIN_I2C_SCL     9
#define PIN_BUTTON      0

#define I2C_ADDR_TCA9548A   0x70
#define I2C_ADDR_DRV2605L   0x5A
#define I2C_ADDR_OLED       0x3C

#define I2C_BUS_CLOCK_HZ    800000UL

#define TCA9548A_CH0        0x01
#define TCA9548A_CH1        0x02
#define TCA9548A_CH2        0x04
#define TCA9548A_CH3        0x08

#define ADC_RESOLUTION      12
#define ADC_FILTER_SIZE     4

#define THRESHOLD_LIGHT     0.75f
#define THRESHOLD_MEDIUM    0.34f
#define THRESHOLD_HEAVY     0.02f

#define STANDBY_TIMEOUT_MS      10000
#define STANDBY_BLE_TIMEOUT_MS  60000
#define BUTTON_SHORT_MS         1000
#define BUTTON_LONG_MS          3000
#define BUTTON_EXTRA_LONG_MS    5000

enum PressLevel {
    PRESS_NONE = 0,
    PRESS_LIGHT = 1,
    PRESS_MEDIUM = 2,
    PRESS_HEAVY = 3
};

enum PulseMode {
    MODE_FLOATING = 0,
    MODE_DEEP,
    MODE_SLOW,
    MODE_RAPID,
    MODE_SLIPPERY,
    MODE_CHOPPY,
    MODE_FLOODING,
    MODE_COUNT
};

enum SystemState {
    STATE_INIT = 0,
    STATE_IDLE,
    STATE_MEASURING,
    STATE_TEACHING,
    STATE_CALIBRATING,
    STATE_STANDBY,
    STATE_ERROR
};

enum SensorChannel {
    CHANNEL_CUN = 0,
    CHANNEL_GUAN = 1,
    CHANNEL_CHI = 2,
    CHANNEL_COUNT = 3
};

enum ButtonEvent {
    BUTTON_NONE = 0,
    BUTTON_SHORT_PRESS,
    BUTTON_LONG_PRESS,
    BUTTON_EXTRA_LONG_PRESS,
    BUTTON_HOLD
};

struct PressureData {
    int16_t rawValue;
    int16_t filteredValue;
    PressLevel level;
    uint32_t lastUpdate;
};

struct PressureDataAll {
    PressureData cun;
    PressureData guan;
    PressureData chi;
};

struct PulseConfig {
    const char* name;
    const char* nameCN;
    const char* featureText;
    const char* diagnosisHint;
    uint8_t pulseRate;
    uint8_t waveformLight;
    uint8_t waveformMedium;
    uint8_t waveformHeavy;
};

struct SystemConfig {
    PulseMode currentMode;
    SystemState systemState;
    bool teachingMode;
    bool bleEnabled;
    bool bleConnected;
    uint32_t lastActivityTime;
    bool calibrationValid;
};

struct QueueMessage {
    enum MessageType {
        MSG_PRESSURE_DATA = 0,
        MSG_BLE_COMMAND,
        MSG_SYSTEM_EVENT,
        MSG_BUTTON_EVENT
    } type;
    
    uint32_t timestamp;
    
    union MessageData {
        PressureDataAll pressure;
        struct {
            uint8_t command;
            uint8_t value;
        } ble;
        struct {
            uint8_t event;
            uint32_t param;
        } system;
        struct {
            ButtonEvent event;
            uint32_t duration;
        } button;
    } data;
};

enum BLECommand {
    BLE_CMD_MODE_FLOAT = 1,
    BLE_CMD_MODE_DEEP = 2,
    BLE_CMD_MODE_SLOW = 3,
    BLE_CMD_MODE_RAPID = 4,
    BLE_CMD_MODE_SLIPPERY = 5,
    BLE_CMD_MODE_CHOPPY = 6,
    BLE_CMD_MODE_FLOODING = 7,
    BLE_CMD_TEACHING_ON = 8,
    BLE_CMD_TEACHING_OFF = 9,
    BLE_CMD_CALIBRATE = 10,
    BLE_CMD_GET_STATUS = 11
};

namespace HapticWaveforms {
    constexpr uint8_t NONE             = 0x00;
    constexpr uint8_t STRONG_CLICK     = 0x01;
    constexpr uint8_t Sharp_Click      = 0x02;
    constexpr uint8_t Soft_Bump        = 0x06;
    constexpr uint8_t Double_Click     = 0x08;
    constexpr uint8_t STRONG_BUZZ      = 0x0A;
    constexpr uint8_t RAMP_UP          = 0x0B;
    constexpr uint8_t RAMP_DOWN        = 0x0C;
    constexpr uint8_t Heartbeat        = 0x19;
    constexpr uint8_t ST_STRONG_CLICK  = 0x23;
    constexpr uint8_t ST_SOFT_BUMP     = 0x25;
}

const char* getPulseModeNameCN(PulseMode mode);
uint8_t getHapticWaveform(PulseMode mode, PressLevel level);
PressLevel computePressLevel(int16_t rawValue, int16_t baseline);

#endif
