#ifndef OLED_MANAGER_H
#define OLED_MANAGER_H

#include <Arduino.h>
#include <Wire.h>
#include <U8g2lib.h>
#include "CommonTypes.h"

// 前向声明
class TCA9548A;

/**
 * OLED 显示管理器 - RTOS 优化版本
 * 
 * 优化要点：
 * 1. 低优先级任务运行（可被触觉任务抢占）
 * 2. 刷新频率控制在 5-10Hz
 * 3. 每次刷新前获取 I2C 互斥锁
 */
class OLEDManager {
public:
    OLEDManager();

    // ==================== 初始化 ====================
    void begin(TwoWire* wire, TCA9548A* mux);
    
    // RTOS 任务入口函数
    void runDisplayTask();

    // ==================== 设置接口 ====================
    void setMode(int mode);
    void setPressureLevels(const PressLevel* levels);
    void setFeatureText(const char* text);
    void setDiagnosisHint(const char* text);
    void setPulseRate(int rate);

    // ==================== 显示控制 ====================
    /**
     * @brief 刷新显示（非RTOS环境使用）
     * 在 RTOS 环境下，显示由独立任务处理
     */
    void update();
    
    /**
     * @brief 立即刷新显示（获取互斥锁）
     * 用于校准等需要立即显示的场景
     */
    void updateImmediate();

    // ==================== 绘制接口 ====================
    void clear();
    void display() {}
    void drawString(int x, int y, const char* str);
    void drawUTF8String(int x, int y, const char* str);
    void drawBar(int x, int y, int width, int height, int value, int maxValue);

    // ==================== 模式控制 ====================
    void enterTeachingMode();
    void exitTeachingMode();

    // ==================== 电源管理 ====================
    void sleep();
    void wake();
    bool isSleeping() const { return _sleeping; }

    // ==================== 状态标记 ====================
    void markNeedsUpdate() { _needsUpdate = true; }

private:
    // ==================== 常量配置 ====================
    // OLED 刷新间隔（毫秒）- 控制在 5-10Hz
    static const unsigned long UPDATE_INTERVAL_MS = 100;  // 100ms = 10Hz
    
    // U8G2 对象 - 使用 SH1106 128x64 I2C 构造函数
    U8G2_SH1106_128X64_NONAME_F_HW_I2C* _u8g2;
    
    // I2C 和多路复用器
    TwoWire* _wire;
    TCA9548A* _mux;
    
    // 当前状态
    int _mode;
    PressLevel _levels[3];
    char _featureText[32];
    char _hintText[64];
    int _pulseRate;
    bool _teachingMode;
    bool _sleeping;
    
    // 刷新控制
    unsigned long _lastUpdateTime;
    bool _needsUpdate;
    
    // ==================== 私有方法 ====================
    void drawFrame();
    void drawNormalMode();
    void drawTeachingMode();
    void selectOLEDChannel();
    int levelToBarHeight(PressLevel level);
    const char* levelToString(PressLevel level);
    const char* modeToString(int mode);
};

#endif // OLED_MANAGER_H
