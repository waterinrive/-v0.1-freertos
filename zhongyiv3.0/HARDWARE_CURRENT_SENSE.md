# Hardware Design: 3-Channel Motor Current Sensing for Vibration Cancellation

## 1. Overview

This document describes the circuit design for adding **3-channel bidirectional motor current sensing** to the zhongyiv2.0 TCM Pulse Trainer. The sensed current from each LRA motor (driven by DRV2605L) is fed to the ESP32-S3 ADC for real-time monitoring, enabling closed-loop vibration cancellation algorithms.

### 1.1 Design Goals

| Goal | Requirement |
|------|-------------|
| Current resolution | ≤ 0.2 mA/LSB |
| Bandwidth | DC – 500 Hz (capture LRA resonance 150–250 Hz) |
| ADC interface | ESP32-S3 ADC1 (12-bit, 0–3.3 V) |
| Channels | 3 (Cun, Guan, Chi) |
| Impact on existing circuit | Negligible (< 15 mV drop across shunt) |
| Noise immunity | PWM rejection for DRV2605L PWM drive |

### 1.2 System Block Diagram

```
DRV2605L_OUT1 ──┬── LRA1 ──┬── R_shunt_1 ── GND
                │           │
                │      INA240_1 ── RC filter ── ADC1_CH3 (GPIO4)
                │
DRV2605L_OUT2 ──┬── LRA2 ──┬── R_shunt_2 ── GND
                │           │
                │      INA240_2 ── RC filter ── ADC1_CH4 (GPIO5)
                │
DRV2605L_OUT3 ──┬── LRA3 ──┬── R_shunt_3 ── GND
                        │
                   INA240_3 ── RC filter ── ADC1_CH5 (GPIO6)
```

---

## 2. Circuit Topology

Each channel uses a **low-side shunt resistor** with a **dedicated INA240A2 current-sense amplifier** followed by a **single-pole RC anti-aliasing filter** to the ESP32-S3 ADC.

### 2.1 Why Low-Side Sensing?

- **Simple common-mode range**: The shunt is referenced to GND; the INA240's input common-mode is near 0 V, well within its −4 V to +80 V range.
- **No high-voltage concerns**: LRA motors are driven from a 3.3 V supply via DRV2605L's internal H-bridge.
- **Unidirectional current**: During active drive, current flows from DRV2605L output → LRA → shunt → GND. The INA240 REF pin is tied to GND for unidirectional positive output.
- **Does not interfere with DRV2605L auto-resonance tracking**: The DRV2605L measures back-EMF during the **coast (high-impedance) period** between drive pulses. The shunt is in series with the motor during the drive phase only; during coast, negligible current flows, so the shunt does not affect back-EMF sensing.

### 2.2 Signal Chain (Per Channel)

```
LRA motor current
       │
       ▼
  [R_shunt = 0.1 Ω]  ── voltage drop = I_motor × 0.1 Ω
       │
       ▼
  [INA240A2]  Gain = 50 V/V
       │  VOUT = VSENSE × 50
       ▼
  [1 kΩ resistor]
       │
       ▼
  [100 nF capacitor to GND]  ── fc ≈ 1.6 kHz (anti-aliasing)
       │
       ▼
  [ESP32-S3 ADC1 pin]  12-bit, 0–3.3 V
```

---

## 3. Shunt Resistor Selection

### 3.1 Value: 0.1 Ω

| Parameter | Value | Notes |
|-----------|-------|-------|
| Peak LRA current | ~150 mA | DRV2605L driving LRA at resonance |
| Voltage drop at peak | 15 mV | 0.1 Ω × 0.15 A |
| Power dissipation | 2.25 mW | (0.15 A)² × 0.1 Ω |
| 0805 power rating | 125 mW | > 50× margin |

**Why 0.1 Ω is safe for DRV2605L operation:**

The DRV2605L uses an **auto-resonance tracking** algorithm that measures LRA back-EMF during the **coast period** (when the H-bridge outputs are high-impedance). During this period, the LRA motor acts as a generator, and the back-EMF is sensed through the DRV2605L's internal feedback path — **not through the shunt resistor**. The shunt is only in the current path during the active drive phase. Therefore:

- The 15 mV drop across the shunt during drive is negligible compared to the 3.3 V supply.
- The DRV2605L's back-EMF measurement during coast is unaffected.
- Auto-resonance frequency tracking continues to work correctly.

### 3.2 Tolerance: 0.1%

A 0.1% tolerance ensures consistent gain across all three channels. With 0.1% resistors, the maximum gain mismatch between any two channels is:

```
ΔGain = (R_actual1 − R_actual2) / R_nominal
      = (0.1001 − 0.0999) / 0.1
      = 0.2%
```

This is well below the INA240A2's own gain error (±0.2% typical, ±0.5% max).

### 3.3 Recommended Part

| Manufacturer | Part Number | Package | Tolerance | TCR |
|-------------|-------------|---------|-----------|-----|
| Susumu | KRL0805E-M-R100-F-T5 | 0805 | ±0.1% | ±50 ppm/°C |
| Panasonic | ERA-6AEB101V | 0805 | ±0.1% | ±25 ppm/°C |
| Yageo | RC0805FR-07100RL | 0805 | ±1% (fallback) | ±100 ppm/°C |

> **Note**: If 0.1% 0.1 Ω parts are difficult to source, 1% tolerance is acceptable with per-channel software calibration. The 0.1% is preferred for hardware-matched channels.

---

## 4. INA240A2 Configuration

### 4.1 Why INA240A2

| Feature | Benefit |
|---------|---------|
| **PWM rejection** | Rejects switching noise from DRV2605L's PWM drive (important for clean DC measurement) |
| **Fixed gain = 50 V/V** | No external gain-setting resistors needed; eliminates resistor mismatch errors |
| **Wide common-mode: −4 V to +80 V** | Handles any transient on motor lines |
| **Offset voltage: ±150 µV max** | Equivalent to ±1.5 mA input-referred offset — negligible |
| **Bandwidth: 400 kHz** | Far exceeds our 500 Hz requirement |
| **Supply: 2.7 V to 5.5 V** | Compatible with 3.3 V rail |

### 4.2 Pin Connections

| Pin | Name | Connection |
|-----|------|------------|
| 1 | VCC | 3.3 V (with 100 nF decoupling to GND within 2 mm) |
| 2 | OUT | To RC filter → ADC pin |
| 3 | GND | GND (analog ground plane) |
| 4 | REF | GND (unidirectional sensing) |
| 5 | VIN− | Shunt resistor (motor side) |
| 6 | VIN+ | Shunt resistor (GND side) |
| 7 | NC | No connect |
| 8 | NC | No connect |

### 4.3 Output Voltage Range

| Condition | VSENSE | VOUT | ADC Code |
|-----------|--------|------|----------|
| No motor current | 0 V | 0 V | 0 |
| Peak forward (150 mA) | 15 mV | 750 mV | 930 |
| Max measurable (660 mA) | 66 mV | 3.3 V | 4095 |

The output voltage stays well within the 0–3.3 V ADC range with 75% headroom at peak operating current.

### 4.4 Resolution Analysis

| Parameter | Value |
|-----------|-------|
| ADC full scale | 3.3 V |
| ADC resolution | 12-bit (4096 counts) |
| LSB voltage | 3.3 V / 4096 = 0.806 mV |
| INA240 gain | 50 V/V |
| Shunt resistance | 0.1 Ω |
| **Current per LSB** | 0.806 mV / (50 × 0.1 Ω) = **0.161 mA** |

This provides excellent resolution for detecting the ~150 mA peak LRA current — approximately 930 ADC counts across the operating range.

### 4.5 REF Pin Configuration

The REF pin is connected to GND for **unidirectional positive output**. This is correct because:

- Current always flows from DRV2605L output → LRA motor → shunt → GND during active drive.
- The INA240 output is 0 V at zero current and positive for forward current.
- No negative current sensing is needed (the DRV2605L H-bridge drives unipolar for LRA).

> **If bidirectional sensing were needed** (e.g., for ERM motors or full-bridge monitoring), REF would be biased to VCC/2 = 1.65 V using a resistor divider. This is **not required** for this design.

---

## 5. Anti-Aliasing Filter

### 5.1 Design Rationale

The ESP32-S3 ADC samples at a rate determined by software (target: 50 Hz per channel for the control loop). The Nyquist frequency is 25 Hz. However, the LRA operates at 150–250 Hz, and the DRV2605L PWM switching frequency is much higher.

A simple **single-pole RC low-pass filter** is sufficient because:

1. The INA240A2's 400 kHz bandwidth already limits high-frequency content.
2. The DRV2605L PWM frequency (~20 kHz) is far above the filter cutoff.
3. The 50 Hz sampling rate means we are intentionally sub-sampling; the RC filter prevents aliasing of high-frequency noise into the baseband.

### 5.2 Component Values

```
R = 1 kΩ
C = 100 nF (X7R, 0603)

fc = 1 / (2π × R × C) = 1 / (2π × 1000 × 100e-9) ≈ 1.59 kHz
```

| Frequency | Attenuation |
|-----------|-------------|
| 150 Hz (LRA min) | −0.4 dB |
| 250 Hz (LRA max) | −1.1 dB |
| 1 kHz | −6.0 dB |
| 20 kHz (PWM) | −42 dB |

The LRA signal passes with negligible attenuation, while PWM noise is heavily suppressed.

### 5.3 Alternative: 2nd-Order Sallen-Key (If Board Space Permits)

If tighter anti-aliasing is desired, a 2nd-order Sallen-Key low-pass filter can be added using a TLV9062 dual op-amp:

```
fc ≈ 1 / (2π × √(R1 × R2 × C1 × C2))

R1 = R2 = 10 kΩ
C1 = 22 nF
C2 = 47 nF

fc ≈ 1 / (2π × 10k × √(22n × 47n)) ≈ 495 Hz
```

This provides −40 dB/decade rolloff after 500 Hz. However, this adds cost and board area. The **single-pole RC filter is recommended** for this application.

---

## 6. Channel Mapping

### 6.1 ADC Pin Assignment

| Channel | Motor | DRV2605L Output | Shunt | INA240 | RC Filter | ADC1 Pin | GPIO |
|---------|-------|-----------------|-------|--------|-----------|----------|------|
| FSR_CUN (CH0) | LRA1 (寸) | OUT1 | R_shunt_1 | INA240_1 | 1kΩ + 100nF | ADC1_CH3 | GPIO4 |
| FSR_GUAN (CH1) | LRA2 (关) | OUT2 | R_shunt_2 | INA240_2 | 1kΩ + 100nF | ADC1_CH4 | GPIO5 |
| FSR_CHI (CH2) | LRA3 (尺) | OUT3 | R_shunt_3 | INA240_3 | 1kΩ + 100nF | ADC1_CH5 | GPIO6 |

### 6.2 ADC1 Channel Allocation

| ADC1 Channel | GPIO | Used By | Purpose |
|-------------|------|---------|---------|
| ADC1_CH0 | GPIO1 | PressureSensor | FSR Cun |
| ADC1_CH1 | GPIO2 | PressureSensor | FSR Guan |
| ADC1_CH2 | GPIO3 | PressureSensor | FSR Chi |
| **ADC1_CH3** | **GPIO4** | **This design** | **Motor current Cun** |
| **ADC1_CH4** | **GPIO5** | **This design** | **Motor current Guan** |
| **ADC1_CH5** | **GPIO6** | **This design** | **Motor current Chi** |
| ADC1_CH6 | GPIO7 | Free | Available |
| ADC1_CH7 | GPIO8 | I2C SDA | Not available for ADC |
| ADC1_CH8 | GPIO9 | I2C SCL | Not available for ADC |
| ADC1_CH9 | GPIO10 | Free | Available |

Total ADC1 channels used: **6 of 10** — well within the ESP32-S3's limit.

> **Important**: ADC2 is intentionally avoided because it conflicts with WiFi operation. All current-sense channels use ADC1 only.

---

## 7. ADC Configuration (ESP32-S3)

### 7.1 Firmware Configuration (Reference Only)

The ADC should be configured identically to the existing PressureSensor setup:

```cpp
adc1_config_width(ADC_WIDTH_BIT_12);
adc1_config_channel_atten(ADC1_CHANNEL_3, ADC_ATTEN_DB_11);  // GPIO4 - Cun current
adc1_config_channel_atten(ADC1_CHANNEL_4, ADC_ATTEN_DB_11);  // GPIO5 - Guan current
adc1_config_channel_atten(ADC1_CHANNEL_5, ADC_ATTEN_DB_11);  // GPIO6 - Chi current
```

| Parameter | Value | Notes |
|-----------|-------|-------|
| Width | 12-bit | 0–4095 range |
| Attenuation | 11 dB | Full 0–3.3 V input range |
| Sampling rate | ~50 Hz per channel | Software-timed in control loop |

### 7.2 Reading ADC Values

```cpp
uint32_t raw_cun = adc1_get_raw(ADC1_CHANNEL_3);
uint32_t raw_guan = adc1_get_raw(ADC1_CHANNEL_4);
uint32_t raw_chi = adc1_get_raw(ADC1_CHANNEL_5);

// Convert to current (mA)
float current_cun_mA = (raw_cun * 3.3f / 4095.0f) / (50.0f * 0.1f) * 1000.0f;
```

---

## 8. Power Supply and Decoupling

### 8.1 Power Rail

All INA240A2 amplifiers are powered from the **3.3 V rail** — the same rail used by the ESP32-S3 and DRV2605L. No additional voltage regulator is needed.

### 8.2 Decoupling Requirements

| Component | Value | Package | Placement |
|-----------|-------|---------|-----------|
| Per INA240 | 100 nF, X7R, 16 V | 0603 | Within 2 mm of VCC pin |
| Per 2–3 INA240s | 10 µF, X7R, 16 V | 1206 | Near power entry point |

### 8.3 Current Consumption

| Device | Quiescent Current | Qty | Total |
|--------|-------------------|-----|-------|
| INA240A2 | 1.8 mA (typ) | 3 | 5.4 mA |
| RC filter | Negligible | 3 | ~0 mA |
| **Total additional load** | | | **~5.4 mA** |

The existing 3.3 V regulator can easily supply this additional 5.4 mA.

---

## 9. PCB Layout Guidance

### 9.1 Critical Layout Rules

1. **Kelvin connection for shunt resistors**: Route the INA240 VIN+ and VIN− sense traces directly to the shunt resistor's solder pads. Do **not** route through the ground plane or through high-current traces. The sense traces should be a separate pair of tracks that meet exactly at the shunt resistor pads.

   ```
   Correct (Kelvin):
   LRA ──┬── [R_shunt] ──┬── GND plane
         │                │
         ├── VIN− ────────┼── VIN+  (separate sense traces)
         │                │
         └── INA240 ──────┘

   Wrong:
   LRA ── [R_shunt] ── GND plane ── INA240 VIN+ (through plane resistance)
   ```

2. **INA240 proximity to shunt**: Place each INA240 within **10 mm** of its corresponding shunt resistor. Longer traces pick up more noise.

3. **Separate ground planes**:
   - **Power ground (PGND)**: Motor current return path, shunt resistor ground side, DRV2605L GND.
   - **Analog ground (AGND)**: INA240 GND, RC filter capacitor GND, ADC reference.
   - Connect PGND and AGND at a **single star point** near the power supply input.

4. **Keep INA240 away from EMI sources**:
   - Maintain at least 5 mm distance from the DRV2605L inductor.
   - Keep at least 10 mm from motor connector pins.
   - Do not route sense traces parallel to motor drive traces.

5. **Decoupling capacitor placement**: The 100 nF capacitor must be placed within **2 mm** of the INA240 VCC pin, with a short direct via to the AGND plane.

### 9.2 Recommended PCB Stackup (4-Layer)

| Layer | Function | Notes |
|-------|----------|-------|
| Top | Components + signals | INA240, shunt, RC filter, ADC traces |
| Inner 1 | AGND plane | Solid ground under INA240 and filter |
| Inner 2 | 3.3 V power plane | Distribute to all INA240 VCC pins |
| Bottom | PGND + motor traces | Motor drive lines, shunt ground returns |

### 9.3 Trace Widths

| Signal | Width | Notes |
|--------|-------|-------|
| Motor drive (DRV2605L → LRA) | 0.5 mm (20 mil) | Carries up to 150 mA |
| Shunt sense (to INA240) | 0.25 mm (10 mil) | Kelvin pair, matched length |
| INA240 output to RC filter | 0.25 mm (10 mil) | Short, direct |
| RC filter to ADC pin | 0.25 mm (10 mil) | Keep < 30 mm |

---

## 10. Bill of Materials (BOM)

### 10.1 Per-Channel BOM (×3 Channels)

| Ref | Component | Value | Package | Rating | Qty | Notes |
|-----|-----------|-------|---------|--------|-----|-------|
| R_shunt_n | Shunt resistor | 0.1 Ω, 0.1% | 0805 | 125 mW | 3 | Susumu KRL or Panasonic ERA |
| U_n | Current-sense amplifier | INA240A2 | SOIC-8 | 2.7–5.5 V | 3 | Gain = 50 V/V |
| R_filter_n | Filter resistor | 1 kΩ, 1% | 0603 | 100 mW | 3 | Thick film |
| C_filter_n | Filter capacitor | 100 nF, X7R | 0603 | 16 V | 3 | MLCC |
| C_decoup_n | Decoupling capacitor | 100 nF, X7R | 0603 | 16 V | 3 | One per INA240 |

### 10.2 Shared BOM

| Ref | Component | Value | Package | Rating | Qty | Notes |
|-----|-----------|-------|---------|--------|-----|-------|
| C_bulk | Bulk capacitor | 10 µF, X7R | 1206 | 16 V | 1 | Shared across all 3 channels |

### 10.3 Total BOM

| Item | Qty | Unit Cost (1–10) | Extended |
|------|-----|------------------|----------|
| 0.1 Ω shunt, 0.1% | 3 | $0.50 | $1.50 |
| INA240A2 | 3 | $1.20 | $3.60 |
| 1 kΩ resistor | 3 | $0.02 | $0.06 |
| 100 nF capacitor | 6 | $0.03 | $0.18 |
| 10 µF capacitor | 1 | $0.10 | $0.10 |
| **Total** | | | **~$5.44** |

Estimated total cost: **$5–7** for all 3 channels at prototype quantities.

---

## 11. Alternative Design: TLV9062 (If INA240 Unavailable)

If the INA240A2 is unavailable or out of stock, a discrete differential amplifier using the **TLV9062 dual op-amp** can be used as a fallback.

### 11.1 TLV9062 Key Specs

| Parameter | Value |
|-----------|-------|
| Supply voltage | 1.8 V to 5.5 V (3.3 V compatible) |
| GBW | 10 MHz |
| Rail-to-rail | Input and output |
| Quiescent current | 0.5 mA per channel |
| Package | SOIC-8 (2 op-amps per package) |

### 11.2 Circuit (Per Channel, Uses 2 Op-Amps)

**Stage 1: Differential amplifier (gain = 1)**

```
VIN+ (shunt GND side) ── R1=10k ──┬── (−) op-amp
                                   │
VIN− (shunt motor side) ── R2=10k ─┼── (+) op-amp
                                   │
R3 = R4 = 10k (feedback and bias)
Gain = R4 / R3 = 1
```

**Stage 2: Non-inverting amplifier (gain = 50)**

```
Output of stage 1 ── Rg=10k ──┬── (+) op-amp
                              │
                              ├── Rf=490k ── output
                              │
                              └── (−) to GND through Rg
Gain = 1 + Rf/Rg = 1 + 490k/10k = 50
```

### 11.3 Comparison: INA240 vs. TLV9062

| Aspect | INA240A2 | TLV9062 (Discrete) |
|--------|----------|-------------------|
| PCB area | 1 × SOIC-8 | 1 × SOIC-8 (2 ch) |
| External resistors | 0 | 4 per channel (0.1% matched) |
| CMRR | > 120 dB | ~80 dB (resistor-limited) |
| PWM rejection | Built-in | None (needs input filter) |
| Gain accuracy | ±0.2% typ | Resistor-dependent |
| Cost per channel | $1.20 | ~$0.60 (op-amp share + resistors) |

**Conclusion**: The INA240A2 is strongly preferred for its superior CMRR, built-in PWM rejection, and minimal external component count. Use the TLV9062 only if INA240 is unavailable.

---

## 12. Design Verification

### 12.1 Signal Integrity Checklist

- [ ] Shunt voltage drop at peak current: 15 mV — negligible for DRV2605L
- [ ] INA240 output at peak current: 750 mV — within ADC range
- [ ] ADC resolution: 0.161 mA/LSB — sufficient for control loop
- [ ] RC filter fc: 1.59 kHz — adequate anti-aliasing for 50 Hz sampling
- [ ] PWM rejection: INA240 rejects DRV2605L PWM noise
- [ ] Power consumption: +5.4 mA — within regulator budget
- [ ] ADC1 channel count: 6 of 10 — no conflict with ADC2/WiFi

### 12.2 Pin Conflict Check

| GPIO | Function | Conflict? |
|------|----------|-----------|
| GPIO4 | ADC1_CH3 (Cun current) | Free — not used by any existing function |
| GPIO5 | ADC1_CH4 (Guan current) | Free — not used by any existing function |
| GPIO6 | ADC1_CH5 (Chi current) | Free — not used by any existing function |

No pin conflicts with existing assignments (GPIO0=button, GPIO1/2/3=FSR ADC, GPIO8/9=I2C).

---

## 13. Schematic Integration Notes

### 13.1 New Components to Add

For each of the 3 channels, add to the schematic:

1. **Shunt resistor** (R_shunt_n): Between LRA motor cathode and GND.
2. **INA240A2** (U_n): VIN+ to GND side of shunt, VIN− to motor side of shunt.
3. **RC filter** (R_filter_n + C_filter_n): INA240 OUT → R_filter → C_filter → GND + ADC pin.
4. **Decoupling capacitor** (C_decoup_n): Between INA240 VCC and GND.

### 13.2 Net Labels

| Net | Connection |
|-----|------------|
| `MOTOR_CUN_SENSE+` | Shunt GND side → INA240_1 VIN+ |
| `MOTOR_CUN_SENSE−` | Shunt motor side → INA240_1 VIN− |
| `MOTOR_CUN_CURRENT` | INA240_1 OUT → RC filter → GPIO4 |
| `MOTOR_GUAN_SENSE+` | Shunt GND side → INA240_2 VIN+ |
| `MOTOR_GUAN_SENSE−` | Shunt motor side → INA240_2 VIN− |
| `MOTOR_GUAN_CURRENT` | INA240_2 OUT → RC filter → GPIO5 |
| `MOTOR_CHI_SENSE+` | Shunt GND side → INA240_3 VIN+ |
| `MOTOR_CHI_SENSE−` | Shunt motor side → INA240_3 VIN− |
| `MOTOR_CHI_CURRENT` | INA240_3 OUT → RC filter → GPIO6 |

---

## 14. References

1. **INA240 datasheet**: Texas Instruments SBOS651A
2. **DRV2605L datasheet**: Texas Instruments SLOS758D
3. **ESP32-S3 Technical Reference Manual**: Espressif Systems
4. **TLV9062 datasheet**: Texas Instruments SBOS916A
5. Susumu KRL series shunt resistors: https://www.susumu.co.jp
