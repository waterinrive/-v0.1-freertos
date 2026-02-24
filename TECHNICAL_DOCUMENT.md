# 中医脉诊教学装置 - 技术文档

## 1. 项目概述

### 1.1 项目简介
中医脉诊教学装置（TCM Pulse Trainer）是一款基于 ESP32-S3 的嵌入式教学设备，通过触觉反馈技术模拟中医脉诊中的三种典型脉象：**浮脉**、**沉脉**、**迟脉**，帮助学习者通过实际触摸感受不同脉象的特征。

### 1.2 核心功能
- **三种脉象模拟**：浮脉、沉脉、迟脉
- **三部九候**：模拟寸、关、尺三部的脉搏触感
- **压力感应**：根据按压力度（轻/中/重）调整触觉反馈
- **教学模式**：提供脉象诊断提示和学习指导
- **自动待机**：无操作时自动进入省电模式

### 1.3 技术规格
| 项目 | 规格 |
|------|------|
| 主控芯片 | ESP32-S3 |
| 通信接口 | I2C (400kHz) |
| 显示屏 | 128x64 OLED (SH1106) |
| 触觉驱动 | DRV2605L x3 |
| 压力传感 | FSR 薄膜压力传感器 x3 |
| 供电 | USB 5V |
| 待机功耗 | < 10mA |

---

## 2. 系统架构

### 2.1 硬件架构

```
┌─────────────────────────────────────────────────────────┐
│                      ESP32-S3                           │
│  ┌─────────┐  ┌─────────┐  ┌─────────┐                 │
│  │  GPIO1  │  │  GPIO2  │  │  GPIO3  │  ← ADC (FSR)   │
│  │ (ADC0)  │  │ (ADC1)  │  │ (ADC2)  │                 │
│  └────┬────┘  └────┬────┘  └────┬────┘                 │
│       │            │            │                        │
│       └────────────┼────────────┘                        │
│                    │                                     │
│  ┌─────────────────┼─────────────────┐                  │
│  │            I2C Bus               │                  │
│  │    SDA: GPIO8    SCL: GPIO9      │                  │
│  └────────────┬────┴────┬───────────┘                  │
│               │         │                               │
│       ┌───────┴─────────┴───────┐                       │
│       │    TCA9548A MUX        │  (0x70)               │
│       │   I2C 多路复用器        │                       │
│       └───────┬───┬───┬───┬───┘                       │
│               │   │   │   │                              │
│            CH0 CH1 CH2 CH3                               │
│             │   │   │   │                                │
│           DRV DRV DRV  OLED                              │
│           x3       显示屏                                 │
└─────────────────────────────────────────────────────────┘
```

### 2.2 I2C 地址分配
| 设备 | 地址 | TCA9548A 通道 | 说明 |
|------|------|---------------|------|
| TCA9548A | 0x70 | - | I2C 多路复用器 |
| DRV2605L (寸) | 0x5A | CH0 | 触觉驱动 - 寸部 |
| DRV2605L (关) | 0x5A | CH1 | 触觉驱动 - 关部 |
| DRV2605L (尺) | 0x5A | CH2 | 触觉驱动 - 尺部 |
| OLED | 0x3C | CH3 | 128x64 显示屏 |

### 2.3 软件架构

```
┌────────────────────────────────────────┐
│            主程序 (zhongyi.ino)         │
│  - 系统初始化    - 主循环调度           │
│  - 按键处理      - 待机管理             │
│  - 校准流程                           │
├────────────────────────────────────────┤
│              硬件抽象层                 │
│  ┌─────────┐ ┌─────────┐ ┌──────────┐ │
│  │Pressure │ │ DRV2605 │ │   OLED   │ │
│  │ Sensor  │ │ Manager │ │ Manager  │ │
│  │压力传感器│ │触觉驱动 │ │ 显示管理  │ │
│  └─────────┘ └─────────┘ └──────────┘ │
├────────────────────────────────────────┤
│              硬件接口层                 │
│  ┌─────────┐ ┌─────────┐ ┌──────────┐ │
│  │   ADC   │ │   I2C   │ │  GPIO    │ │
│  └─────────┘ └─────────┘ └──────────┘ │
└────────────────────────────────────────┘
```

---

## 3. 模块详解

### 3.1 CommonTypes.h - 公共类型定义

定义系统共享的数据类型和硬件常量。

#### 3.1.1 力度等级枚举
```cpp
enum PressLevel {
    PRESS_NONE = 0,     // 未按下
    PRESS_LIGHT = 1,    // 轻按
    PRESS_MEDIUM = 2,   // 中按
    PRESS_HEAVY = 3     // 重按
};
```

#### 3.1.2 脉象模式枚举
```cpp
enum PulseMode {
    MODE_FLOATING = 0,  // 浮脉
    MODE_DEEP,          // 沉脉
    MODE_SLOW           // 迟脉
};
```

### 3.2 PressureSensor - 压力传感器模块

负责采集三个 FSR 压力传感器的信号，并进行滤波和分级处理。

#### 3.2.1 主要功能
| 功能 | 说明 |
|------|------|
| ADC 采集 | 12位分辨率 (0-4095)，支持 3 通道 |
| 移动平均滤波 | 4 点滑动平均，抑制噪声 |
| 滞回分级 | 防止力度在临界值附近抖动 |
| 自动校准 | 记录基准值，自动计算阈值 |
| 数据持久化 | 使用 ESP32 Preferences 保存校准数据 |

#### 3.2.2 校准算法
```
baseline = 未按压时的 ADC 平均值
thresholdLight  = baseline * 0.75   (轻按阈值)
thresholdMedium = baseline * 0.34   (中按阈值)
thresholdHeavy  = baseline * 0.02   (重按阈值)
```

#### 3.2.3 API 接口
```cpp
void begin();                          // 初始化，加载校准值
void update();                         // 更新传感器状态
PressLevel getLevel(int index);        // 获取指定通道力度等级
int getRawValue(int index);            // 获取原始 ADC 值
void getAllLevels(PressLevel* levels); // 批量获取所有通道等级
bool calibrate();                      // 执行校准
void saveCalibration();                // 保存校准值
```

### 3.3 DRV2605LManager - 触觉驱动管理模块

管理三个 DRV2605L 触觉驱动器，根据当前脉象模式和按压力度输出相应的触觉波形。

#### 3.3.1 脉象配置表

| 脉象 | 特征 | 脉率 | 轻按 | 中按 | 重按 |
|------|------|------|------|------|------|
| **浮脉** | 轻取即得 | 70/min | 强震 | 减弱 | 无 |
| **沉脉** | 重按始得 | 70/min | 无 | 微震 | 强震 |
| **迟脉** | 一息不足四至 | 44/min | 均匀 | 均匀 | 均匀 |

#### 3.3.2 波形库
| 波形 ID | 名称 | 说明 |
|---------|------|------|
| 0x01 | Strong Click | 强冲击 |
| 0x06 | Soft Bump | 柔和震动 |
| 0x0A | Strong Buzz | 强嗡嗡 |
| 0x19 | Heartbeat | 心跳感 |

#### 3.3.3 API 接口
```cpp
void begin(TwoWire* wire, TCA9548A* mux);     // 初始化
void setMode(PulseMode mode);                  // 设置脉象模式
void setAllPressLevels(const PressLevel* lvls); // 设置力度等级
void update();                                 // 主循环更新
void stopAll();                                // 停止所有震动
const char* getFeatureText();                  // 获取脉象特征描述
const char* getDiagnosisHint();                // 获取诊断提示
void standby(bool enable);                     // 待机控制
```

### 3.4 OLEDManager - 显示管理模块

使用 U8g2 库管理 128x64 OLED 显示屏，提供两种显示模式。

#### 3.4.1 正常模式显示内容
```
┌──────────────────────────────┐
│ Floating 70/min             │  <- 模式 + 脉率
│──────────────────────────────│
│ Cun:  [██░░░░░░░░░░░░] Light │  <- 寸部力度
│ Guan: [████░░░░░░░░░░] Med   │  <- 关部力度
│ Chi:  [██████░░░░░░░░] Heavy │  <- 尺部力度
│──────────────────────────────│
│ 浮脉: 轻取即得               │  <- 脉象特征
└──────────────────────────────┘
```

#### 3.4.2 教学模式显示内容
```
┌──────────────────────────────┐
│ [TEACH] Floating            │  <- 教学模式标识
│──────────────────────────────│
│ Diagnosis Guide:             │
│ 轻按寸关尺感受明显搏动       │  <- 诊断提示
│                              │
│                              │
└──────────────────────────────┘
```

#### 3.4.3 API 接口
```cpp
void begin(TwoWire* wire, TCA9548A* mux);  // 初始化
void setMode(int mode);                    // 设置显示模式
void setPressureLevels(PressLevel* lvls);  // 更新力度显示
void setFeatureText(const char* text);     // 设置特征文本
void setDiagnosisHint(const char* text);   // 设置提示文本
void setPulseRate(int rate);               // 设置脉率显示
void update();                             // 刷新显示
void enterTeachingMode();                  // 进入教学模式
void exitTeachingMode();                   // 退出教学模式
void sleep();                              // 进入省电模式
void wake();                               // 唤醒
```

---

## 4. 主程序逻辑

### 4.1 主循环流程

```
┌─────────────────────────────────────┐
│              loop()                 │
│                                     │
│  1. handleButton()    处理按键      │
│  2. pressureSensor.update()         │
│  3. checkActivity()   检测活动      │
│  4. 待机超时检查                    │
│  5. 待机模式处理                    │
│  6. 获取压力等级                    │
│  7. hapticManager.update()          │
│  8. display.update()                │
│                                     │
└─────────────────────────────────────┘
```

### 4.2 按键功能

| 按键方式 | 持续时间 | 功能 |
|----------|----------|------|
| 短按 | < 1秒 | 切换脉象模式 (浮→沉→迟→浮) |
| 长按 | 1~3秒 | 切换教学模式 (开/关) |
| 超长按 | > 3秒 | 进入校准模式 |

### 4.3 待机管理

- **进入待机**: 10秒无操作自动进入待机
- **退出待机**: 检测到压力时自动唤醒
- **待机状态**: 关闭触觉驱动和显示屏，降低功耗

---

## 5. 脉象模拟原理

### 5.1 浮脉 (Floating Pulse)

**中医特征**: 轻取即得，重按反减

**模拟实现**:
| 按压力度 | 触觉反馈 | 波形 |
|----------|----------|------|
| 轻按 | 强烈震动 | 0x0A (Strong Buzz) |
| 中按 | 减弱震动 | 0x06 (Soft Bump) |
| 重按 | 无震动 | 0x00 |

### 5.2 沉脉 (Deep Pulse)

**中医特征**: 重按始得，轻取不应

**模拟实现**:
| 按压力度 | 触觉反馈 | 波形 |
|----------|----------|------|
| 轻按 | 无震动 | 0x00 |
| 中按 | 微弱震动 | 0x06 (Soft Bump) |
| 重按 | 强烈震动 | 0x01 (Strong Click) |

### 5.3 迟脉 (Slow Pulse)

**中医特征**: 一息不足四至，脉来迟缓

**模拟实现**:
| 按压力度 | 触觉反馈 | 脉率 |
|----------|----------|------|
| 所有力度 | 均匀心跳感 | 44次/分钟 |

---

## 6. 依赖库

| 库名 | 版本 | 用途 |
|------|------|------|
| Arduino Core | >=2.0 | ESP32-S3 基础支持 |
| Wire | 内置 | I2C 通信 |
| Preferences | 内置 | NVS 数据存储 |
| U8g2 | >=2.34 | OLED 显示驱动 |

---

## 7. 编译与烧录

### 7.1 开发环境
- **推荐 IDE**: Arduino IDE 2.x 或 PlatformIO
- **开发板选择**: ESP32S3 Dev Module
- **分区方案**: Default 4MB with spiffs

### 7.2 编译配置
```
Board: "ESP32S3 Dev Module"
Flash Mode: QIO 80MHz
Flash Size: 4MB
Partition Scheme: Default 4MB with spiffs
```

### 7.3 烧录步骤
1. 连接 USB 线到 ESP32-S3
2. 按住 BOOT 键，点击 RESET 进入下载模式
3. 选择正确的串口
4. 点击上传

---

## 8. 调试信息

系统通过串口 (115200 baud) 输出调试信息：

```
======================================
  中医脉诊教学装置 - TCM Pulse Trainer
======================================
[System] TCA9548A multiplexer initialized
[PressureSensor] Initialized
[DRV2605L] Initializing...
[DRV2605L] Initialized
[OLED] U8g2 initialized
[System] Setup complete
======================================
```

---

## 9. 文件结构

```
zhongyi/
├── zhongyi.ino           # 主程序入口
├── main.h                # 主程序头文件
├── CommonTypes.h         # 公共类型定义
├── PressureSensor.h/cpp  # 压力传感器模块
├── DRV2605L.h/cpp        # 触觉驱动模块
├── OLED.h/cpp            # 显示管理模块
└── TECHNICAL_DOCUMENT.md # 本文档
```

---

## 10. 版本历史

| 版本 | 日期 | 说明 |
|------|------|------|
| v1.0 | - | 初始版本，支持三种脉象模拟 |

---

## 11. 参考资料

1. DRV2605L 数据手册: https://www.ti.com/product/DRV2605L
2. TCA9548A 数据手册: https://www.ti.com/product/TCA9548A
3. ESP32-S3 技术规格书: https://www.espressif.com/sites/default/files/documentation/esp32-s3_datasheet_cn.pdf
4. U8g2 库文档: https://github.com/olikraus/u8g2/wiki
