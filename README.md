# Portable Automated Spectrophotometer

A standalone, low-cost, and portable spectrophotometer built using an **Arduino Uno R3** and a **TCS34725 RGB color sensor**. The device autonomously detects sample changes, stabilizes readings, and calculates liquid absorbance, transmittance, and concentration based on the **Beer-Lambert Law**—no PC required.

---

## Project Preview

![Portable Spectrophotometer Enclosure](project_photo.jpg)

---

## Features

- **Fully Autonomous Operation:** Runs independently on an Arduino Uno with real-time results displayed on a 16x2 I2C LCD.
- **Auto Zero Calibration:** Automatically calibrates the blank (water) reference ($C_0$) during startup.
- **Trimmed Mean Signal Filtering:** Captures 25 readings per sample, sorts them, discards the highest and lowest extreme outliers, and averages the core 15 values for noise-free stability.
- **Automated Sample Change Detection:** Continuously monitors optical changes and triggers an 8-second countdown window to swap samples and close the testing chamber before measuring.
- **Beer-Lambert Law Implementation:** Computes Transmittance ($T\%$), Absorbance ($A$), and relative Concentration ($\%$) in real time:
  $$A = \log_{10}\left(\frac{C_0}{C_{\text{sample}}}\right)$$
  $$\text{Concentration (\%)} = \left(\frac{A}{A_{100\%}}\right) \times 100$$

---

## Hardware Components

- **Microcontroller:** Arduino Uno R3
- **Optical Sensor:** TCS34725 RGB Color Sensor (I2C Address: `0x29`)
- **Display:** 16x2 LCD with I2C Backpack (I2C Address: `0x27`)
- **Light Source:** External RGB LED Light Source (Green channel)
- **Enclosure:** Custom 3D-printed light-proof testing chamber

---

## Wiring Diagram & Connections

![Wiring Diagram](wiring_diagram.png)

| Component | Pin | Arduino Uno Pin |
| :--- | :--- | :--- |
| **16x2 I2C LCD** | `VCC` | `5V` |
| **16x2 I2C LCD** | `GND` | `GND` |
| **16x2 I2C LCD** | `SDA` | `A4` |
| **16x2 I2C LCD** | `SCL` | `A5` |
| **TCS34725 Sensor** | `VIN` | `5V` |
| **TCS34725 Sensor** | `GND` | `GND` |
| **TCS34725 Sensor** | `SDA` | `SDA` (near `AREF`) |
| **TCS34725 Sensor** | `SCL` | `SCL` (near `AREF`) |

> **Note:** On the Arduino Uno R3, the `SDA`/`SCL` pins near `AREF` are internally connected to `A4`/`A5` on the same I2C bus.

---

## Arduino Source Code

```cpp
#include <Wire.h>
#include <Adafruit_TCS34725.h>
#include <LiquidCrystal_I2C.h>

LiquidCrystal_I2C lcd(0x27, 16, 2);
Adafruit_TCS34725 tcs = Adafruit_TCS34725(TCS34725_INTEGRATIONTIME_154MS, TCS34725_GAIN_1X);

// --- Calibration Constants ---
const float ABS_100_PERCENT = 1.680;   // Absorbance corresponding to 100% concentration
const int NUM_SAMPLES = 25;            // Total samples for Trimmed Mean filter
// -----------------------------

float c0Water = 0;
float lastMeasuredC = 0;

// 1. Trimmed Mean Filter (removes top 5 and bottom 5 outliers)
float readFilteredClear() {
  uint16_t r, g, b, c;
  float readings[NUM_SAMPLES];

  for (int i = 0; i < NUM_SAMPLES; i++) {
    tcs.getRawData(&r, &g, &b, &c);
    readings[i] = (float)c;
    delay(80);
  }

  for (int i = 0; i < NUM_SAMPLES - 1; i++) {
    for (int j = 0; j < NUM_SAMPLES - i - 1; j++) {
      if (readings[j] > readings[j + 1]) {
        float temp = readings[j];
        readings[j] = readings[j + 1];
        readings[j + 1] = temp;
      }
    }
  }

  float sum = 0;
  for (int i = 5; i < NUM_SAMPLES - 5; i++) {
    sum += readings[i];
  }
  return sum / (NUM_SAMPLES - 10.0);
}

// 2. Countdown window to swap sample and close chamber
void waitUntilBoxClosedAndStable() {
  for (int i = 8; i > 0; i--) {
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Change & Close!");
    lcd.setCursor(0, 1);
    lcd.print("Measuring in: ");
    lcd.print(i);
    lcd.print("s");
    delay(1000);
  }
}

// 3. Measurement, Calculation, and LCD Display
void performMeasurement() {
  lcd.clear();
  lcd.print("Sampling (25x)..");

  float cSample = readFilteredClear();
  if (cSample < 1.0) cSample = 1.0;

  float transmittance = (cSample / c0Water) * 100.0;
  if (transmittance > 100.0) transmittance = 100.0;

  float absSample = log10(c0Water / cSample);
  float concentration = 0.0;

  if (absSample <= 0.015) {
    absSample = 0.0;
    concentration = 0.0;
    transmittance = 100.0;
  } else if (absSample >= ABS_100_PERCENT) {
    concentration = 100.0;
  } else {
    concentration = (absSample / ABS_100_PERCENT) * 100.0;
  }

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Conc: ");
  lcd.print(concentration, 1);
  lcd.print("%");

  lcd.setCursor(0, 1);
  lcd.print("A:");
  lcd.print(absSample, 2);
  lcd.print(" T:");
  lcd.print(transmittance, 0);
  lcd.print("%");

  lastMeasuredC = cSample;
}

void setup() {
  lcd.init();
  lcd.backlight();

  if (!tcs.begin()) {
    lcd.print("Sensor Error!");
    while (1);
  }

  // 5-second window to close the chamber with blank water sample (0%)
  for (int i = 5; i > 0; i--) {
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Put Water (0%)");
    lcd.setCursor(0, 1);
    lcd.print("Zeroing in: ");
    lcd.print(i);
    lcd.print("s");
    delay(1000);
  }

  lcd.clear();
  lcd.print("Calibrating 0%..");
  c0Water = readFilteredClear();
  if (c0Water < 1.0) c0Water = 1.0;

  performMeasurement();
}

void loop() {
  uint16_t r, g, b, currentC;
  tcs.getRawData(&r, &g, &b, &currentC);

  // Trigger measurement cycle if optical reading shifts significantly (>10% or >30 units)
  float diff = abs((float)currentC - lastMeasuredC);
  float threshold = max(lastMeasuredC * 0.10, 30.0);

  if (diff > threshold) {
    waitUntilBoxClosedAndStable();
    performMeasurement();
  }

  delay(300);
}
```

---

## How to Use

1. Place the blank reference sample (**water, 0%**) inside the chamber and close the lid tightly.
2. Power on the Arduino Uno. It will give you a 5-second countdown, calibrate `0%`, and display `Conc: 0.0%`.
3. To test a new sample, open the box, replace the cup with your solution, and close the lid.
4. The device automatically detects the change, runs an 8-second countdown, filters 25 optical samples, and displays the final `Conc%`, `Absorbance (A)`, and `Transmittance (T%)`.