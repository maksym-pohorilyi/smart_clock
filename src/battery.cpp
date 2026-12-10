#include "battery.h"

const int   PIN_BAT     = 0;      // ADC1, GPIO0
const float DIVIDER     = 2.0f;   // 100k/100k ділить навпіл
// Похибку резисторів і АЦП можна підправити тут: виміряй мультиметром напругу
// на батареї, порівняй з тим, що показує сторінка налаштувань, і зміни коефіцієнт
const float CALIBRATION = 1.01f;

// Визначення зарядки.
//  PIN_USB = -1 — без пайки, за поведінкою напруги (з затримкою ~10–20 с, див. guessUsb()).
//  PIN_USB = 5  — точно: другий дільник від 5 В USB зарядної плати (схема в README).
const int   PIN_USB     = -1;
const float FULL_VOLTS  = 4.17f;  // від цієї напруги на зарядці показуємо "заряджена"
const float FULL_RESET  = 4.12f;  // нижче — знову "заряджається" (запас, щоб значок не блимав)


static float vSmooth = 0;
static uint32_t lastRead = 0;
static bool usbOn = false, full = false;

// ---- Варіант без пайки ----
// Підключили зарядку — напруга за кілька секунд стрибає вгору; відключили — падає.
// Щоб не ловити шум (WiFi смикає напругу, особливо на розрядженій батареї), порівнюємо
// не окремі виміри, а середні: останні 10 с проти 10 с хвилину тому.
// На повній батареї зарядник тримає рівно ~4,2 В, а сама батарея під навантаженням годинника
// так високо не стоїть — тому <4,16 В при "зарядженій" означає, що кабель витягли.
const float JUMP_ON     = 0.06f;   // В: настільки середнє має вирости, щоб вважати "кабель підключили"
const float JUMP_OFF    = 0.04f;   // В: настільки впасти — "кабель витягли"
const float ON_CHARGER  = 4.19f;   // так високо напруга буває лише під зарядником
const float OFF_CHARGER = 4.16f;
const int   HIST        = 30;      // 30 вимірів раз на 2 с = 60 с
static float hist[HIST];
static int   histN = 0, histI = 0;
static float riseRef = 0;          // напруга, від якої міряємо ріст під час зарядки
static uint32_t riseAt = 0;

static float avgAgo(int from, int count) {   // середнє count вимірів, починаючи з from тому
  float sum = 0;
  for (int k = 0; k < count; k++) sum += hist[(histI - 1 - from - k + HIST * 2) % HIST];
  return sum / count;
}

static bool guessUsb(bool was) {
  hist[histI] = vSmooth; histI = (histI + 1) % HIST;
  if (histN < HIST) { histN++; return was || vSmooth >= ON_CHARGER; }
  float d = avgAgo(0, 5) - avgAgo(HIST - 5, 5);    // останні 10 с проти 10 с хвилину тому
  bool on = was;
  if (vSmooth >= ON_CHARGER)  on = true;
  else if (d >= JUMP_ON)      on = true;
  else if (d <= -JUMP_OFF)    on = false;
  else if (was && full)       on = vSmooth >= OFF_CHARGER;   // зарядник тримає 4,2 В — нижче значить кабель витягли
  if (on && !was) { riseRef = vSmooth; riseAt = millis(); }
  if (on && !full) {
    // під час зарядки напруга повільно, але росте; 3 хв без росту на 0,01 В — кабелю вже немає
    if (vSmooth > riseRef + 0.01f) { riseRef = vSmooth; riseAt = millis(); }
    if (millis() - riseAt > 180000) on = false;
  }
  return on;
}

static float readOnce() {
  uint32_t sum = 0;
  for (int i = 0; i < 16; i++) sum += analogReadMilliVolts(PIN_BAT);   // мВ з калібруванням АЦП
  return sum / 16.0f / 1000.0f * DIVIDER * CALIBRATION;
}

void batteryBegin() {
  analogReadResolution(12);
  vSmooth = readOnce();
  lastRead = millis();
  if (PIN_USB >= 0) pinMode(PIN_USB, INPUT);
}

void batteryUpdate() {
  if (millis() - lastRead < 2000) return;
  lastRead = millis();
  float v = readOnce();
  // Згладжування: напруга під навантаженням (WiFi) "стрибає"
  if (fabsf(v - vSmooth) > 0.5f) vSmooth = v;          // підключили/відключили батарею — без затримки
  else vSmooth = vSmooth * 0.8f + v * 0.2f;

  usbOn = PIN_USB >= 0 ? digitalRead(PIN_USB) == HIGH : guessUsb(usbOn);
  if (!usbOn)                        full = false;
  else if (vSmooth >= FULL_VOLTS)    full = true;
  else if (vSmooth < FULL_RESET)     full = false;
}

bool usbSenseWired() { return PIN_USB >= 0; }
bool externalPower() { return PIN_USB >= 0 ? digitalRead(PIN_USB) == HIGH : usbOn; }

ChargeState batteryCharge() {
  if (!usbOn || !batteryPresent()) return CHG_NONE;
  return full ? CHG_FULL : CHG_CHARGING;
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
