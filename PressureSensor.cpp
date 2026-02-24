#include "PressureSensor.h"

// ADC 引脚定义 (ESP32-S3 GPIO)
const int PressureSensor::adcPins[3] = {1, 2, 3};  // GPIO1, GPIO2, GPIO3

PressureSensor::PressureSensor() {
    // 初始化变量
    for (int i = 0; i < 3; i++) {
        baseline[i] = 4095;        // 默认未按下 ADC 值
        thresholdLight[i] = 3072;  // 默认阈值
        thresholdMedium[i] = 1400;
        thresholdHeavy[i] = 80;
        filterIndex[i] = 0;
        currentValue[i] = 4095;
        currentLevel[i] = PRESS_NONE;
        
        for (int j = 0; j < FILTER_SIZE; j++) {
            filterBuffer[i][j] = 4095;
        }
    }
}

void PressureSensor::begin() {
    // 配置 ADC 分辨率
    analogReadResolution(12);  // 12位 ADC (0-4095)
    
    // 尝试从 Preferences 加载校准值
    if (!loadCalibration()) {
        Serial.println("[PressureSensor] No calibration data found, using defaults");
    }
    
    // 初始化滤波器
    for (int i = 0; i < 3; i++) {
        int raw = analogRead(adcPins[i]);
        for (int j = 0; j < FILTER_SIZE; j++) {
            filterBuffer[i][j] = raw;
        }
        currentValue[i] = raw;
        currentLevel[i] = adcToLevel(raw, i);
    }
    
    Serial.println("[PressureSensor] Initialized");
}

void PressureSensor::update() {
    for (int i = 0; i < 3; i++) {
        // 读取滤波后的值
        int filtered = readFiltered(adcPins[i]);
        currentValue[i] = filtered;
        
        // 转换为力度等级（带滞回）
        PressLevel newLevel = adcToLevel(filtered, i);
        
        // 只有当等级变化时才更新
        if (newLevel != currentLevel[i]) {
            currentLevel[i] = newLevel;
        }
    }
}

PressLevel PressureSensor::getLevel(int index) {
    if (index < 0 || index >= 3) return PRESS_NONE;
    return currentLevel[index];
}

int PressureSensor::getRawValue(int index) {
    if (index < 0 || index >= 3) return 4095;
    return currentValue[index];
}

void PressureSensor::getAllLevels(PressLevel* levels) {
    if (levels == nullptr) return;
    for (int i = 0; i < 3; i++) {
        levels[i] = currentLevel[i];
    }
}

void PressureSensor::setThresholds(int lightThresh, int mediumThresh, int heavyThresh) {
    for (int i = 0; i < 3; i++) {
        thresholdLight[i] = lightThresh;
        thresholdMedium[i] = mediumThresh;
        thresholdHeavy[i] = heavyThresh;
    }
}

bool PressureSensor::calibrate() {
    Serial.println("[PressureSensor] Starting calibration...");
    
    // 读取每个通道多次取平均作为基准
    for (int i = 0; i < 3; i++) {
        long sum = 0;
        for (int j = 0; j < CALIBRATION_SAMPLES; j++) {
            sum += analogRead(adcPins[i]);
            delay(10);
        }
        baseline[i] = sum / CALIBRATION_SAMPLES;
        
        // 边界保护
        if (baseline[i] < 100) baseline[i] = 4095;  // 如果基准值异常小，可能是短路
        
        // 计算阈值（按比例）
        // light = baseline * 0.75 (约 3072 当 baseline=4095)
        // medium = baseline * 0.34 (约 1400)
        // heavy = baseline * 0.02 (约 80)
        thresholdLight[i] = (int)(baseline[i] * 0.75);
        thresholdMedium[i] = (int)(baseline[i] * 0.34);
        thresholdHeavy[i] = (int)(baseline[i] * 0.02);
        
        // 确保阈值有合理的差值
        if (thresholdLight[i] - thresholdMedium[i] < 200) {
            thresholdMedium[i] = thresholdLight[i] - 200;
        }
        if (thresholdMedium[i] - thresholdHeavy[i] < 200) {
            thresholdHeavy[i] = thresholdMedium[i] / 2;
            if (thresholdHeavy[i] < 50) thresholdHeavy[i] = 50;
        }
        
        Serial.printf("[PressureSensor] Ch%d baseline=%d, thresholds: L=%d M=%d H=%d\n",
                      i, baseline[i], thresholdLight[i], thresholdMedium[i], thresholdHeavy[i]);
    }
    
    return true;
}

void PressureSensor::saveCalibration() {
    Preferences prefs;
    if (!prefs.begin(PREFS_NAMESPACE, false)) {
        Serial.println("[PressureSensor] Failed to open preferences for writing");
        return;
    }
    
    prefs.putInt("baseline0", baseline[0]);
    prefs.putInt("baseline1", baseline[1]);
    prefs.putInt("baseline2", baseline[2]);
    
    prefs.putInt("threshL0", thresholdLight[0]);
    prefs.putInt("threshL1", thresholdLight[1]);
    prefs.putInt("threshL2", thresholdLight[2]);
    
    prefs.putInt("threshM0", thresholdMedium[0]);
    prefs.putInt("threshM1", thresholdMedium[1]);
    prefs.putInt("threshM2", thresholdMedium[2]);
    
    prefs.putInt("threshH0", thresholdHeavy[0]);
    prefs.putInt("threshH1", thresholdHeavy[1]);
    prefs.putInt("threshH2", thresholdHeavy[2]);
    
    prefs.end();
    
    Serial.println("[PressureSensor] Calibration saved to Preferences");
}

bool PressureSensor::loadCalibration() {
    Preferences prefs;
    if (!prefs.begin(PREFS_NAMESPACE, true)) {
        return false;  // 命名空间不存在
    }
    
    // 检查是否存在校准数据
    if (!prefs.isKey("baseline0")) {
        prefs.end();
        return false;
    }
    
    baseline[0] = prefs.getInt("baseline0", 4095);
    baseline[1] = prefs.getInt("baseline1", 4095);
    baseline[2] = prefs.getInt("baseline2", 4095);
    
    thresholdLight[0] = prefs.getInt("threshL0", 3072);
    thresholdLight[1] = prefs.getInt("threshL1", 3072);
    thresholdLight[2] = prefs.getInt("threshL2", 3072);
    
    thresholdMedium[0] = prefs.getInt("threshM0", 1400);
    thresholdMedium[1] = prefs.getInt("threshM1", 1400);
    thresholdMedium[2] = prefs.getInt("threshM2", 1400);
    
    thresholdHeavy[0] = prefs.getInt("threshH0", 80);
    thresholdHeavy[1] = prefs.getInt("threshH1", 80);
    thresholdHeavy[2] = prefs.getInt("threshH2", 80);
    
    prefs.end();
    
    Serial.println("[PressureSensor] Calibration loaded from Preferences");
    return true;
}

void PressureSensor::printStatus() {
    Serial.print("[Pressure] ");
    for (int i = 0; i < 3; i++) {
        Serial.printf("Ch%d:%d L%d ", i, currentValue[i], currentLevel[i]);
    }
    Serial.println();
}

int PressureSensor::getBaseline(int index) {
    if (index < 0 || index >= 3) return 4095;
    return baseline[index];
}

int PressureSensor::readFiltered(int pin) {
    // 获取通道索引
    int index = -1;
    for (int i = 0; i < 3; i++) {
        if (adcPins[i] == pin) {
            index = i;
            break;
        }
    }
    if (index < 0) return analogRead(pin);
    
    // 读取当前值并存入缓冲区
    int raw = analogRead(pin);
    filterBuffer[index][filterIndex[index]] = raw;
    filterIndex[index] = (filterIndex[index] + 1) % FILTER_SIZE;
    
    // 计算移动平均
    long sum = 0;
    for (int i = 0; i < FILTER_SIZE; i++) {
        sum += filterBuffer[index][i];
    }
    
    return (int)(sum / FILTER_SIZE);
}

PressLevel PressureSensor::adcToLevel(int adc, int index) {
    // 获取当前等级
    PressLevel current = currentLevel[index];
    
    // 滞回判断
    // 从 NONE 进入 LIGHT: adc <= lightThresh
    // 从 LIGHT 退回 NONE: adc > lightThresh + HYSTERESIS
    switch (current) {
        case PRESS_NONE:
            if (adc <= thresholdHeavy[index]) return PRESS_HEAVY;
            if (adc <= thresholdMedium[index]) return PRESS_MEDIUM;
            if (adc <= thresholdLight[index]) return PRESS_LIGHT;
            return PRESS_NONE;
            
        case PRESS_LIGHT:
            if (adc <= thresholdHeavy[index]) return PRESS_HEAVY;
            if (adc <= thresholdMedium[index]) return PRESS_MEDIUM;
            if (adc > thresholdLight[index] + HYSTERESIS) return PRESS_NONE;
            return PRESS_LIGHT;
            
        case PRESS_MEDIUM:
            if (adc <= thresholdHeavy[index]) return PRESS_HEAVY;
            if (adc > thresholdMedium[index] + HYSTERESIS) {
                // 退回到 LIGHT 或 NONE
                if (adc > thresholdLight[index] + HYSTERESIS) return PRESS_NONE;
                return PRESS_LIGHT;
            }
            return PRESS_MEDIUM;
            
        case PRESS_HEAVY:
            if (adc > thresholdHeavy[index] + HYSTERESIS) {
                // 判断退回到哪一级
                if (adc > thresholdMedium[index] + HYSTERESIS) {
                    if (adc > thresholdLight[index] + HYSTERESIS) return PRESS_NONE;
                    return PRESS_LIGHT;
                }
                return PRESS_MEDIUM;
            }
            return PRESS_HEAVY;
    }
    
    return PRESS_NONE;
}
