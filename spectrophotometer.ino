#include <Wire.h>
#include <Adafruit_TCS34725.h>
#include <LiquidCrystal_I2C.h>

LiquidCrystal_I2C lcd(0x27, 16, 2);
Adafruit_TCS34725 tcs = Adafruit_TCS34725(TCS34725_INTEGRATIONTIME_154MS, TCS34725_GAIN_1X);

// --- ثوابت المعايرة ---
const float ABS_100_PERCENT = 1.680;   // قيمة Abs اللي بتمثل تركيز 100% (وأي رقم أعلاها يظهر 100%)
const int NUM_SAMPLES = 25;            // عدد القراءات للفلتر
// ----------------------

float c0Water = 0;
float lastMeasuredC = 0;

// 1. فلتر استبعاد القيم الشاذة (Trimmed Mean)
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

// 2. عد تنازلي مضمون يديك 8 ثواني تبدل الكوباية وتقفل الصندوق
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

// 3. دالة القياس والعرض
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

  // 5 ثواني تكون قفلت الصندوق على المية الفاضية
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

  // يبدأ العد التنازلي لو حصل تغيير واضح (أكتر من 10% أو 30 وحدة)
  float diff = abs((float)currentC - lastMeasuredC);
  float threshold = max(lastMeasuredC * 0.10, 30.0);

  if (diff > threshold) {
    waitUntilBoxClosedAndStable();
    performMeasurement();
  }

  delay(300);
}