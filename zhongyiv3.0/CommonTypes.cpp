#include "CommonTypes.h"

const char* getPulseModeNameCN(PulseMode mode) {
    switch (mode) {
        case MODE_FLOATING:  return "浮脉";
        case MODE_DEEP:      return "沉脉";
        case MODE_SLOW:      return "迟脉";
        case MODE_RAPID:     return "数脉";
        case MODE_SLIPPERY:  return "滑脉";
        case MODE_CHOPPY:    return "涩脉";
        case MODE_FLOODING:  return "洪脉";
        default:             return "未知";
    }
}

uint8_t getHapticWaveform(PulseMode mode, PressLevel level) {
    switch (mode) {
        case MODE_FLOATING:
            switch (level) {
                case PRESS_LIGHT:  return HapticWaveforms::STRONG_BUZZ;
                case PRESS_MEDIUM: return HapticWaveforms::Soft_Bump;
                default:           return HapticWaveforms::NONE;
            }
        case MODE_DEEP:
            switch (level) {
                case PRESS_LIGHT:  return HapticWaveforms::NONE;
                case PRESS_MEDIUM: return HapticWaveforms::Soft_Bump;
                case PRESS_HEAVY:  return HapticWaveforms::STRONG_CLICK;
                default:           return HapticWaveforms::NONE;
            }
        case MODE_SLOW:
            return HapticWaveforms::Heartbeat;
        case MODE_RAPID:
            return HapticWaveforms::Heartbeat;
        case MODE_SLIPPERY:
            switch (level) {
                case PRESS_LIGHT:
                case PRESS_MEDIUM: return HapticWaveforms::Soft_Bump;
                case PRESS_HEAVY:  return HapticWaveforms::STRONG_CLICK;
                default:           return HapticWaveforms::NONE;
            }
        case MODE_CHOPPY:
            switch (level) {
                case PRESS_LIGHT:  return HapticWaveforms::STRONG_BUZZ;
                case PRESS_MEDIUM: return HapticWaveforms::Soft_Bump;
                case PRESS_HEAVY:  return HapticWaveforms::STRONG_CLICK;
                default:           return HapticWaveforms::NONE;
            }
        case MODE_FLOODING:
            switch (level) {
                case PRESS_LIGHT:  return HapticWaveforms::STRONG_BUZZ;
                case PRESS_MEDIUM: return HapticWaveforms::STRONG_CLICK;
                case PRESS_HEAVY:  return HapticWaveforms::STRONG_BUZZ;
                default:           return HapticWaveforms::NONE;
            }
        default:
            return HapticWaveforms::NONE;
    }
}

PressLevel computePressLevel(int16_t rawValue, int16_t baseline) {
    int16_t diff = rawValue - baseline;
    int16_t thLight = static_cast<int16_t>(baseline * THRESHOLD_LIGHT);
    int16_t thMedium = static_cast<int16_t>(baseline * THRESHOLD_MEDIUM);
    int16_t thHeavy = static_cast<int16_t>(baseline * THRESHOLD_HEAVY);

    if (diff >= thHeavy) return PRESS_HEAVY;
    if (diff >= thMedium) return PRESS_MEDIUM;
    if (diff >= thLight) return PRESS_LIGHT;
    return PRESS_NONE;
}