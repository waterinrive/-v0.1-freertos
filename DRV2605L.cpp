/**
 * DRV2605L 触觉驱动管理器 - RTOS 优化版本
 * 
 * 优化要点：
 * 1. 批量触发策略：单调度任务集中触发三路 DRV
 * 2. I2C 互斥锁保护：所有 I2C 操作在锁内进行
 * 3. 精准节拍控制：使用 vTaskDelayUntil 避免累积误差
 */

#include "DRV2605L.h"
#include "RTOSConfig.h"
#include "main.h"

// ==================== 脉象配置表 ====================
// 浮脉：轻按强震，中按减弱，重按无/微震
// 沉脉：轻按无，中按微震，重按强震
// 迟脉：所有力度均匀震动，脉率减慢
const DRV2605LManager::PulseConfig DRV2605LManager::configs[3] = {
    // MODE_FLOATING - 浮脉 (70次/分钟, 857ms间隔)
    {
        "Floating: Light press",
        "Hint: Press lightly to feel",
        70,
        857,
        {
            {0x00, 0},      // PRESS_NONE - 无震动
            {0x0A, 100},    // PRESS_LIGHT - 强嗡嗡 (强震)
            {0x06, 80},     // PRESS_MEDIUM - 柔和 (减弱)
            {0x00, 0}       // PRESS_HEAVY - 无震动
        }
    },
    // MODE_DEEP - 沉脉 (70次/分钟, 857ms间隔)
    {
        "Deep: Heavy press",
        "Hint: Press heavy to bone",
        70,
        857,
        {
            {0x00, 0},      // PRESS_NONE - 无震动
            {0x00, 0},      // PRESS_LIGHT - 无震动
            {0x06, 80},     // PRESS_MEDIUM - 柔和 (微震)
            {0x01, 100}     // PRESS_HEAVY - 强冲击 (强震)
        }
    },
    // MODE_SLOW - 迟脉 (44次/分钟, 1364ms间隔)
    {
        "Slow: <4 beats/breath",
        "Hint: Slow rate, uniform",
        44,
        1364,
        {
            {0x00, 0},      // PRESS_NONE - 无震动
            {0x19, 100},    // PRESS_LIGHT - 心跳 (均匀)
            {0x19, 100},    // PRESS_MEDIUM - 心跳
            {0x19, 100}     // PRESS_HEAVY - 心跳
        }
    }
};

// ==================== TCA9548A 实现 ====================
TCA9548A::TCA9548A(uint8_t address) 
    : _address(address), _wire(nullptr), _currentChannels(0) {}

void TCA9548A::begin(TwoWire *wire) {
    _wire = wire;
    _currentChannels = 0;
    
    // 使用 I2C 互斥锁保护
    I2C_SAFE_OP({
        _wire->beginTransmission(_address);
        _wire->write(0x00);  // 关闭所有通道
        _wire->endTransmission();
    });
}

void TCA9548A::openChannel(uint8_t channel) {
    if (channel > 7 || _wire == nullptr) return;
    _currentChannels |= (1 << channel);
    
    I2C_SAFE_OP({
        _wire->beginTransmission(_address);
        _wire->write(_currentChannels);
        _wire->endTransmission();
    });
}

void TCA9548A::closeChannel(uint8_t channel) {
    if (channel > 7 || _wire == nullptr) return;
    _currentChannels &= ~(1 << channel);
    
    I2C_SAFE_OP({
        _wire->beginTransmission(_address);
        _wire->write(_currentChannels);
        _wire->endTransmission();
    });
}

void TCA9548A::selectChannel(uint8_t channel) {
    if (channel > 7 || _wire == nullptr) return;
    _currentChannels = (1 << channel);
    
    I2C_SAFE_OP({
        _wire->beginTransmission(_address);
        _wire->write(_currentChannels);
        uint8_t result = _wire->endTransmission();
        if (result != 0) {
            Serial.printf("[TCA] Select channel %d error: %d\n", channel, result);
        }
    });
}

// ==================== DRV2605LManager 实现 ====================
DRV2605LManager::DRV2605LManager() 
    : _wire(nullptr), _mux(nullptr), _currentMode(MODE_FLOATING), 
      _standby(false), _beatInterval(857), _beatIntervalTicks(pdMS_TO_TICKS(857)) {
    for (int i = 0; i < 3; i++) {
        _pressLevels[i] = PRESS_NONE;
    }
}

void DRV2605LManager::begin(TwoWire* wire, TCA9548A* mux) {
    _wire = wire;
    _mux = mux;
    
    if (_mux == nullptr || _wire == nullptr) {
        Serial.println("[DRV2605L] Error: Invalid I2C or MUX pointer");
        return;
    }
    
    Serial.println("[DRV2605L] Initializing...");
    
    // 初始化三个 DRV2605L
    for (int i = 0; i < 3; i++) {
        initDRV2605L(i);
        vTaskDelay(pdMS_TO_TICKS(10));  // RTOS 延时
    }
    
    // 设置默认模式
    setMode(MODE_FLOATING);
    
    Serial.println("[DRV2605L] Initialized");
}

void DRV2605LManager::initDRV2605L(int channel) {
    if (_mux == nullptr || _wire == nullptr) return;
    
    Serial.printf("[DRV2605L] Initializing channel %d...\n", channel);
    
    // 在互斥锁保护下初始化
    if (acquireI2CMutex(I2C_MUTEX_TIMEOUT)) {
        // 选择通道
        selectChannel(channel);
        vTaskDelay(pdMS_TO_TICKS(5));
        
        // 进入待机模式
        writeRegister(REG_MODE, 0x00);
        vTaskDelay(pdMS_TO_TICKS(5));
        
        // 设置内部触发模式
        writeRegister(REG_MODE, 0x00);
        
        // 选择库5 (ERM 开环)
        writeRegister(REG_LIBRARY, 0x05);
        
        // 设置反馈控制寄存器
        writeRegister(REG_FEEDBACK, 0x24);
        
        // 设置控制寄存器3
        writeRegister(REG_CONTROL3, 0x20);
        
        // 清除波形序列
        writeRegister(REG_WAVESEQ1, 0x00);
        writeRegister(REG_WAVESEQ2, 0x00);
        
        // 验证设备是否响应
        uint8_t status = readRegister(0x00);
        Serial.printf("[DRV2605L] Ch%d status: 0x%02X\n", channel, status);
        
        releaseI2CMutex();
    } else {
        Serial.println("[DRV2605L] Init: Mutex take failed!");
    }
}

// ==================== RTOS 任务入口 ====================
void DRV2605LManager::runSchedulerTask() {
    Serial.println("[HapticTask] Scheduler started");
    
    TickType_t xLastWakeTime = xTaskGetTickCount();
    
    // 主循环 - 使用 vTaskDelayUntil 保证精准节拍
    while (true) {
        if (!_standby) {
            // 检查是否到达搏动时间点
            // 使用批量触发策略，确保三路同步
            triggerAllBeats();
        }
        
        // 精准延时到下一个周期
        // vTaskDelayUntil 会自动补偿执行时间，避免累积误差
        vTaskDelayUntil(&xLastWakeTime, _beatIntervalTicks);
    }
}

// ==================== 批量触发策略（核心优化） ====================
void DRV2605LManager::triggerAllBeats() {
    if (_standby || _mux == nullptr) return;
    
    // 获取 I2C 互斥锁 - 保护整个批量触发过程
    if (!acquireI2CMutex(I2C_MUTEX_TIMEOUT)) {
        Serial.println("[DRV2605L] Trigger: Mutex take failed!");
        return;
    }
    
    // 批量触发三路 DRV
    // 执行流程：
    // 1. 依次切换通道
    // 2. 执行三路 trigger()
    // 3. 释放 Mutex
    
    for (int i = 0; i < 3; i++) {
        PressLevel level = _pressLevels[i];
        const PulseBeat& beat = configs[_currentMode].beats[level];
        
        if (beat.waveform != 0x00) {
            triggerBeatInternal(i, beat);
        }
    }
    
    // 释放 I2C 互斥锁
    releaseI2CMutex();
    
    // 总执行时间 < 5ms
    // TCA 切换时间：约 0.3ms x 3 = 0.9ms
    // 单 DRV 触发时间：约 1ms x 3 = 3ms
    // 总计：约 4ms
}

/**
 * @brief 内部触发函数（无锁版本）
 * @note 调用者必须已持有 I2C 互斥锁
 */
void DRV2605LManager::triggerBeatInternal(int channel, const PulseBeat& beat) {
    if (channel < 0 || channel >= 3 || _mux == nullptr) return;
    
    // 选择对应通道
    selectChannel(channel);
    delayMicroseconds(500);  // 短暂延时确保通道切换完成
    
    // 设置波形序列
    writeRegister(REG_WAVESEQ1, beat.waveform);
    writeRegister(REG_WAVESEQ2, 0x00);
    
    // 触发 GO 位开始播放
    writeRegister(REG_GO, 0x01);
}

// ==================== 模式和设置 ====================
void DRV2605LManager::setMode(PulseMode mode) {
    if (mode < 0 || mode > 2) return;
    
    _currentMode = mode;
    _beatInterval = configs[mode].beatInterval;
    _beatIntervalTicks = pdMS_TO_TICKS(_beatInterval);
    
    Serial.printf("[DRV2605L] Mode set to %d, interval=%d ms\n", mode, _beatInterval);
}

PulseMode DRV2605LManager::getMode() {
    return _currentMode;
}

void DRV2605LManager::setPressLevel(int channel, PressLevel level) {
    if (channel < 0 || channel >= 3) return;
    _pressLevels[channel] = level;
}

void DRV2605LManager::setAllPressLevels(const PressLevel* levels) {
    if (levels == nullptr) return;
    for (int i = 0; i < 3; i++) {
        _pressLevels[i] = levels[i];
    }
}

PressLevel DRV2605LManager::getPressLevel(int channel) const {
    if (channel < 0 || channel >= 3) return PRESS_NONE;
    return _pressLevels[channel];
}

// ==================== 停止控制 ====================
void DRV2605LManager::stopAll() {
    if (!acquireI2CMutex(I2C_MUTEX_TIMEOUT)) {
        Serial.println("[DRV2605L] StopAll: Mutex take failed!");
        return;
    }
    
    for (int i = 0; i < 3; i++) {
        stopChannel(i);
    }
    
    releaseI2CMutex();
}

void DRV2605LManager::stopChannel(int channel) {
    if (channel < 0 || channel >= 3 || _mux == nullptr) return;
    
    selectChannel(channel);
    vTaskDelay(pdMS_TO_TICKS(1));
    
    // 清除 GO 位
    writeRegister(REG_GO, 0x00);
    
    // 进入待机模式
    writeRegister(REG_MODE, 0x00);
}

// ==================== 状态获取 ====================
const char* DRV2605LManager::getFeatureText() {
    return configs[_currentMode].featureText;
}

const char* DRV2605LManager::getDiagnosisHint() {
    return configs[_currentMode].hintText;
}

int DRV2605LManager::getPulseRate() {
    return configs[_currentMode].pulseRate;
}

uint16_t DRV2605LManager::getBeatInterval() {
    return configs[_currentMode].beatInterval;
}

// ==================== 待机管理 ====================
void DRV2605LManager::standby(bool enable) {
    _standby = enable;
    if (enable) {
        stopAll();
        Serial.println("[DRV2605L] Entered standby");
    } else {
        // 重新初始化所有通道
        for (int i = 0; i < 3; i++) {
            initDRV2605L(i);
            vTaskDelay(pdMS_TO_TICKS(5));
        }
        Serial.println("[DRV2605L] Exited standby");
    }
}

void DRV2605LManager::notifyTrigger() {
    // 如果需要非周期性触发，可以在这里实现通知机制
    // 当前使用周期性调度，此函数保留用于扩展
}

// ==================== 私有辅助方法 ====================
void DRV2605LManager::selectChannel(int channel) {
    if (_mux == nullptr) return;
    
    uint8_t muxChannel;
    switch (channel) {
        case 0: muxChannel = CH_DRV1; break;
        case 1: muxChannel = CH_DRV2; break;
        case 2: muxChannel = CH_DRV3; break;
        default: return;
    }
    
    _mux->selectChannel(muxChannel);
}

void DRV2605LManager::writeRegister(uint8_t reg, uint8_t val) {
    if (_wire == nullptr) return;
    
    _wire->beginTransmission(ADDR_DRV2605L);
    _wire->write(reg);
    _wire->write(val);
    uint8_t result = _wire->endTransmission();
    
    if (result != 0) {
        Serial.printf("[DRV2605L] I2C write error: %d\n", result);
    }
}

uint8_t DRV2605LManager::readRegister(uint8_t reg) {
    if (_wire == nullptr) return 0;
    
    _wire->beginTransmission(ADDR_DRV2605L);
    _wire->write(reg);
    _wire->endTransmission();
    
    _wire->requestFrom((uint8_t)ADDR_DRV2605L, (uint8_t)1);
    if (_wire->available()) {
        return _wire->read();
    }
    return 0;
}
