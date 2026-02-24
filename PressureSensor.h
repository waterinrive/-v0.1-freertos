#ifndef PRESSURE_SENSOR_H
#define PRESSURE_SENSOR_H

#include <Arduino.h>
#include <Preferences.h>
#include "CommonTypes.h"

// 滤波缓冲区大小
#define FILTER_SIZE 4
// 滞回值
#define HYSTERESIS 50
// 校准采样次数
#define CALIBRATION_SAMPLES 10
// Preferences 命名空间
#define PREFS_NAMESPACE "fsr_cal"

class PressureSensor {
public:
    // 构造函数
    PressureSensor();
    
    // 初始化 ADC 引脚，从 Preferences 加载校准值（若存在）
    void begin();

    // 更新所有传感器状态（应在主循环中周期性调用，建议频率 >=50Hz）
    void update();

    // 获取指定通道的力度等级（0-3）
    PressLevel getLevel(int index);  // index: 0-2

    // 获取指定通道的原始 ADC 值（滤波后）
    int getRawValue(int index);

    // 批量获取所有通道的力度等级
    void getAllLevels(PressLevel* levels);  // levels 数组长度至少3

    // 设置阈值（手动，一般用于调试）
    void setThresholds(int lightThresh, int mediumThresh, int heavyThresh);

    // 校准：读取当前 ADC 作为基准，并计算阈值
    // 返回是否成功（应确保所有 FSR 无压力）
    bool calibrate();

    // 保存校准值到 Preferences
    void saveCalibration();

    // 调试打印
    void printStatus();

    // 获取基准值
    int getBaseline(int index);

private:
    // ADC 引脚定义
    static const int adcPins[3];
    
    // 基准值和阈值
    int baseline[3];           // 未按下时的 ADC 值
    int thresholdLight[3];     // 轻按阈值
    int thresholdMedium[3];    // 中按阈值
    int thresholdHeavy[3];     // 重按阈值
    
    // 滤波缓冲区
    int filterBuffer[3][FILTER_SIZE];
    int filterIndex[3];
    
    // 当前滤波后的 ADC 值
    int currentValue[3];
    
    // 当前力度等级
    PressLevel currentLevel[3];
    
    // 私有方法：滤波、分级
    int readFiltered(int pin);
    PressLevel adcToLevel(int adc, int index);
    
    // 从 Preferences 加载校准值
    bool loadCalibration();
};

#endif // PRESSURE_SENSOR_H
