# AGENTS.md — TCM Pulse Trainer (zhongyiv3.0)

## Project Identity
ESP32-S3 firmware for a TCM (Traditional Chinese Medicine) pulse diagnosis teaching device.
Simulates 7 pulse types via 3 haptic motors (DRV2605L), senses finger pressure (3× FSR),
displays on SH1106 OLED 128×64, BLE control via NimBLE.

**Arduino IDE project** — no platformio.ini, no CMake, no CLI build system.

## Build & Flash
- Open `zhongyiv3.0.ino` in Arduino IDE
- Board: ESP32-S3 Dev Module (or equivalent)
- Flash size: 16MB, PSRAM: OPI PSRAM, USB CDC on Boot: Enabled
- No special build flags — all configuration is in `CommonTypes.h` macros and `setup()`

## Architecture

### Execution Model (FreeRTOS)
```
setup() → creates globals → spawns HardwareTask (Core 0, priority max-1)
loop()  → SysCtrl::update() + OLEDManager::update() @ ~50Hz
HardwareTask → pressure → current → NLMS cancel → haptics @ 50Hz (20ms tick)
```

**Two tasks only**: `loop()` (on Core 1 by default) and `HardwareTask` (pinned Core 0).
`loop()` owns button processing, system state machine, display updates.
`HardwareTask` owns sensor reading, vibration cancellation, motor drive.

### Global Singletons (ALL accessed via extern pointers)
```cpp
TCA9548A*       g_mux;           // I2C mux at 0x70
PressureSensor* g_pressureSensor; // 3× FSR on ADC1_CH0-2
MotorCurrentSensor* g_currentSensor; // 3× INA240A2 on ADC1_CH3-5
DRV2605LManager* g_hapticManager; // 3× DRV2605L on mux CH0-2 (all 0x5A)
OLEDManager*    g_displayManager; // SH1106 on mux CH3 (0x3C)
BLEManager*     g_bleManager;     // NimBLE server
SysCtrl*        g_sysCtrl;        // System state machine
```

### Synchronization
- **`xI2C_Mutex`** — must take before any I2C transaction. Used by: TCA9548A, DRV2605LManager, OLEDManager, PressureSensor (for NVS via Preferences).
- **`xBLEQueue`** — FreeRTOS queue (10 slots × `QueueMessage`). BLE callbacks push commands here; `SysCtrl::processBLECommand()` pops them.
- `HardwareTask` and `loop()` must NOT touch the same peripheral without mutex/I2C guard.

### I2C Bus Layout
```
ESP32-S3 (GPIO8=SDA, GPIO9=SCL, 800kHz)
  └─ TCA9548A (0x70)
       CH0 → DRV2605L #1 (Cun, 0x5A)
       CH1 → DRV2605L #2 (Guan, 0x5A)
       CH2 → DRV2605L #3 (Chi, 0x5A)
       CH3 → SH1106 OLED (0x3C)
```

### Pin Map (from CommonTypes.h)
| Function | GPIO | Note |
|---|---|---|
| FSR_CUN (ADC) | GPIO1 | ADC1_CH0 |
| FSR_GUAN (ADC) | GPIO2 | ADC1_CH1 |
| FSR_CHI (ADC) | GPIO3 | ADC1_CH2 |
| INA_CUN (ADC) | GPIO4 | ADC1_CH3, motor current |
| INA_GUAN (ADC) | GPIO5 | ADC1_CH4 |
| INA_CHI (ADC) | GPIO6 | ADC1_CH5 |
| I2C SDA | GPIO8 | |
| I2C SCL | GPIO9 | |
| BUTTON | GPIO0 | INPUT_PULLUP, active LOW |

## Module Patterns
Every `.cpp`/`.h` pair follows the same pattern:
- Constructor takes dependencies (Wire*, mux*, mutex, queues)
- `bool begin()` — init hardware, return false on failure (never crash)
- `void update()` — periodic work called from a task
- No static singletons — globals declared in `.h` as `extern`, defined in `.ino`

## Key Constraints
- **Never use `delay()` in HardwareTask** — use `vTaskDelay()` only. The 20ms cadence must be stable.
- **Never access I2C without taking `xI2C_Mutex`** — the TCA9548A + all devices are shared.
- **Never call `esp_light_sleep_start()` outside SysCtrl** — standby is SysCtrl's responsibility.
- **Pin assignments are hard-coded in CommonTypes.h** — changing GPIO requires updating ADC channel defines too.
- **The `.ino` file has Chinese text in `Serial.println()`** — file encoding MUST be UTF-8.
- **`AdaptiveFilter` uses heap allocation (new/delete)** — ensure `MotorCurrentSensor` destructor runs before shutdown.

## External Library Dependencies
- **NimBLE-Arduino** (by h2zero) — BLE stack, not Bluedroid
- **U8g2** (by olikraus) — OLED via `U8G2_SH1106_128X64_NONAME_F_HW_I2C`
- **Adafruit DRV2605 Library** — haptic driver
- All ESP32 built-ins: Wire, Preferences, FreeRTOS, driver/adc, driver/gpio, esp_sleep

## Documentation Files (do not edit casually)
- `SCHEMATIC.md` — full schematic reverse-engineered from code (power, MCU, I2C, ADC, DRV, OLED, buttons)
- `TECHNICAL_DOCUMENT.md` — system overview, architecture diagrams, I2C addressing, BLE UUIDs
- `HARDWARE_CURRENT_SENSE.md` — INA240A2 current sensing circuit design (shunt, gain, filter, ADC)

## File Roles
| File | Role |
|---|---|
| `zhongyiv3.0.ino` | Entry point, globals, setup, HardwareTask, loop |
| `main.h` | Extern declarations of globals, forward declarations |
| `CommonTypes.h/.cpp` | Pin defines, enums, structs, BLE commands, haptic waveforms |
| `SysCtrl.h/.cpp` | System state machine, button handling, standby, mode/teaching toggle |
| `PressureSensor.h/.cpp` | FSR ADC reading, median+EMA filtering, calibration (NVS) |
| `DRV2605LManager.h/.cpp` | 3-channel haptic driver control via mux, waveform triggering |
| `OLEDManager.h/.cpp` | U8g2 display rendering (normal + teaching mode) |
| `BLEManager.h/.cpp` | NimBLE server, advertising, notify pressure/state |
| `TCA9548A.h/.cpp` | I2C mux driver (channel select, write/read register) |
| `MotorCurrentSensor.h/.cpp` | INA240 current ADC + NLMS vibration cancellation |
| `AdaptiveFilter.h/.cpp` | Pure-C++ NLMS adaptive filter (no Arduino deps) |

## Testing / Development Notes
- No test framework exists. Verify by flashing to hardware and watching Serial (115200 baud).
- Calibration results persist in NVS ("pressure-calib" namespace via Preferences).
- BLE device name: "TCM-Pulse", service UUID: 6E400001 (Nordic UART style).
- Standby: esp_light_sleep after 10s idle (60s if BLE advertising). Button on GPIO0 wakes.
