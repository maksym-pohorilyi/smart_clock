#include "battery.h"

const int   PIN_BAT     = 0;      // ADC1, GPIO0
const float DIVIDER     = 2.0f;   // 100k/100k ділить навпіл
// Похибку резисторів і АЦП можна підправити тут: виміряй мультиметром напругу
// на батареї, порівняй з тим, що показує сторінка налаштувань, і зміни коефіцієнт
const float CALIBRATION = 1.00f;

static float vSmooth = 0;
static uint32_t lastRead = 0;

static float readOnce() {
  uint32_t sum = 0;
  for (int i = 0; i < 16; i++) sum += analogReadMilliVolts(PIN_BAT);   // мВ з калібруванням АЦП
  return sum / 16.0f / 1000.0f * DIVIDER * CALIBRATION;
}

void batteryBegin() {
  analogReadResolution(12);
  vSmooth = readOnce();
  lastRead = millis();
}

void batteryUpdate() {
  if (millis() - lastRead < 2000) return;
  lastRead = millis();
  float v = readOnce();
  // Згладжування: напруга під навантаженням (WiFi) "стрибає"
  if (fabsf(v - vSmooth) > 0.5f) vSmooth = v;          // підключили/відключили батарею — без затримки
  else vSmooth = vSmooth * 0.8f + v * 0.2f;
}

bool  batteryPresent() { return vSmooth > 2.5f; }
float batteryVolts()   { return vSmooth; }

// Типова крива розряду Li-ion (напруга -> %). Орієнтовна: реальна залежить від банки й навантаження
static const float CURVE_V[] = {3.30, 3.60, 3.69, 3.73, 3.77, 3.80, 3.84, 3.87, 3.91, 3.98, 4.08, 4.20};
static const int   CURVE_P[] = {   0,    5,   10,   20,   30,   40,   50,   60,   70,   80,   90,  100};

int batteryPercent() {
  float v = vSmooth;
  const int n = sizeof(CURVE_P) / sizeof(CURVE_P[0]);
  if (v <= CURVE_V[0]) return 0;
  if (v >= CURVE_V[n - 1]) return 100;
  for (int i = 1; i < n; i++) {
    if (v < CURVE_V[i]) {
      float k = (v - CURVE_V[i - 1]) / (CURVE_V[i] - CURVE_V[i - 1]);
      return CURVE_P[i - 1] + (int)lroundf(k * (CURVE_P[i] - CURVE_P[i - 1]));
    }
  }
  return 100;
}
