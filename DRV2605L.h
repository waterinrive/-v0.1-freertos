#ifndef DRV2605L_MANAGER_H
#define DRV2605L_MANAGER_H

#include <Arduino.h>
#include <Wire.h>
#include "CommonTypes.h"

// 前向声明
class TCA9548A;

// 单次搏动参数
struct PulseBeat {
    uint8_t waveform;   // DRV2605L 波形索引（0 表示无震动）
    uint8_t intensity;  // 强度 0-127（用于实时播放模式）
};

// 触觉事件类型（用于RTOS任务间通信）
enum HapticEventType {
    HAPTIC_EVENT_NONE = 0,
    HAPTIC_EVENT_BEAT,      // 节拍触发
    HAPTIC_EVENT_STOP,      // 停止震动
    HAPTIC_EVENT_MODE_CHG,  // 模式切换
    HAPTIC_EVENT_STANDBY    // 待机控制
};

// 触觉事件结构
struct HapticEvent {
    HapticEventType type;
    int channel;            // -1 表示所有通道
    PulseMode mode;
    bool standbyOn;
};

// TCA9548A 多路复用器类（简化实现）
class TCA9548A {
public:
    TCA9548A(uint8_t address = ADDR_TCA9548A);
    void begin(TwoWire *wire = &Wire);
    void openChannel(uint8_t channel);
    void closeChannel(uint8_t channel);
    void selectChannel(uint8_t channel);
    
private:
    uint8_t _address;
    TwoWire *_wire;
    uint8_t _currentChannels;
};

class DRV2605LManager {
public:
    DRV2605LManager();

    // ==================== 初始化 ====================
    void begin(TwoWire* wire, TCA9548A* mux);
    
    // RTOS 任务入口函数
    void runSchedulerTask();

    // ==================== 模式设置 ====================
    void setMode(PulseMode mode);
    PulseMode getMode();

    // ==================== 压力等级设置 ====================
    void setPressLevel(int channel, PressLevel level);
    void setAllPressLevels(const PressLevel* levels);
    
    // 获取当前压力等级
    PressLevel getPressLevel(int channel) const;

    // ==================== 触发控制 ====================
    /**
     * @brief 批量触发三路 DRV（关键优化函数）
     * 使用 I2C 互斥锁保护，确保三路触发时间一致
     * 单次执行时间 < 5ms
     */
    void triggerAllBeats();
    
    /**
     * @brief 停止所有震动
     */
    void stopAll();

    // ==================== 状态获取 ====================
    const char* getFeatureText();
    const char* getDiagnosisHint();
    int getPulseRate();
    uint16_t getBeatInterval();

    // ==================== 待机管理 ====================
    void standby(bool enable);
    bool isStandby() const { return _standby; }

    // ==================== RTOS 接口 ====================
    /**
     * @brief 通知触觉任务立即执行一次触发
     * 用于非周期性的紧急触发
     */
    void notifyTrigger();

private:
    // ==================== 寄存器定义 ====================
    static const uint8_t REG_MODE = 0x01;
    static const uint8_t REG_RTPIN = 0x02;
    static const uint8_t REG_LIBRARY = 0x03;
    static const uint8_t REG_WAVESEQ1 = 0x04;
    static const uint8_t REG_WAVESEQ2 = 0x05;
    static const uint8_t REG_GO = 0x0C;
    static const uint8_t REG_OVERDRIVE = 0x0D;
    static const uint8_t REG_FEEDBACK = 0x1A;
    static const uint8_t REG_CONTROL3 = 0x1D;
    
    // 波形定义
    static const uint8_t WAVEFORM_STRONG_CLICK = 0x01;
    static const uint8_t WAVEFORM_SOFT_BUMP = 0x06;
    static const uint8_t WAVEFORM_STRONG_BUZZ = 0x0A;
    static const uint8_t WAVEFORM_HEARTBEAT = 0x19;

    // ==================== 私有方法 ====================
    void initDRV2605L(int channel);
    void selectChannel(int channel);
    
    /**
     * @brief 触发单个通道的搏动
     * @note 此函数内部不获取互斥锁，调用者需确保已持有锁
     */
    void triggerBeatInternal(int channel, const PulseBeat& beat);
    
    void stopChannel(int channel);
    void writeRegister(uint8_t reg, uint8_t val);
    uint8_t readRegister(uint8_t reg);

    // ==================== 成员变量 ====================
    TwoWire* _wire;
    TCA9548A* _mux;
    
    PulseMode _currentMode;
    PressLevel _pressLevels[3];
    bool _standby;
    
    // 定时相关（RTOS 使用）
    uint16_t _beatInterval;      // 搏动间隔（毫秒）
    TickType_t _beatIntervalTicks; // 搏动间隔（节拍数）
    
    // 脉象配置结构
    struct PulseConfig {
        const char* featureText;
        const char* hintText;
        int pulseRate;
        uint16_t beatInterval;
        PulseBeat beats[4];  // 按力度索引 [0..3]
    };
    
    static const PulseConfig configs[3];
};

#endif // DRV2605L_MANAGER_H
