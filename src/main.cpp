// ============================================
//  Напів-розумний настільний годинник
//  ESP32-C3 super mini + ST7789 2" (320x240)
//
//  Час (NTP), погода (Open-Meteo), повітряні тривоги (alerts.in.ua),
//  нічний режим за розкладом, щогодинний сигнал, світлодіод, батарея,
//  сторінка налаштувань, перше підключення до WiFi з телефона, оновлення по WiFi.
//  Опис і схема підключення — у README.md
// ============================================
#include <Arduino.h>
#include <WiFi.h>
#include <time.h>
#include <TFT_eSPI.h>

#include "fonts/FontClock.h"   // Rubik Bold 60 — тільки цифри і двокрапка
#include "fonts/FontUI.h"      // Rubik Medium 16 — дата, підписи
#include "fonts/FontSmall.h"   // Rubik Medium 12 — статус-бар, підписи
#include "fonts/FontTemp.h"    // Rubik Bold 24 — температура "Зараз"
#include "fonts/FontNum.h"
#include "fonts/FontTiny.h"    // Rubik Medium 12 — години й відсотки в прогнозі     // Rubik Bold 14 — температури прогнозу
#include "fonts/FontBig.h"     // Rubik Bold 26 — повноекранне сповіщення
#include "alerts.h"
#include "battery.h"
#include "led.h"
#include <ArduinoOTA.h>
#include "weather.h"
#include "settings.h"
#include "web.h"
#include "telegram.h"
#include "outage.h"

// WiFi більше не задається в коді: мережа вибирається з телефона при першому ввімкненні
// і зберігається в пам'яті годинника (див. runSetupPortal нижче)

void fullRedraw();
void setupArduinoOta();

// Київ: зимовий/літній час перемикається автоматично
const char* TZ_KYIV = "EET-2EEST,M3.5.0/3,M10.5.0/4";
const char* NTP_1   = "pool.ntp.org";
const char* NTP_2   = "time.google.com";

const char* DAYS[]   = {"Неділя", "Понеділок", "Вівторок", "Середа", "Четвер", "Пʼятниця", "Субота"};
const char* MONTHS[] = {"січня", "лютого", "березня", "квітня", "травня", "червня",
                        "липня", "серпня", "вересня", "жовтня", "листопада", "грудня"};

// Налаштування (нічні години, сигнал, місто, поріг опадів) тепер
// змінюються на сторінці http://smartclock.local — див. settings.h і web.cpp

// ---------- Піни ----------
const int PIN_BUZZER = 1;         // пасивний базер: "+" сюди, "−" на GND
const int BUZZ_CH    = 0;         // канал ШІМ для базера

// ---------- Розкладка (320x240) ----------
const int PAD = 10;
const int STATUS_Y = 12;                       // центр статус-бару
const int CARDS_Y = 137, CARDS_H = 66;         // "Зараз" + прогноз по годинах
const int NOW_W = 96;
const int TOMORROW_Y = 209, TOMORROW_H = 25;   // рядок "Завтра"
const int TIME_W = 300, TIME_H = 72, TIME_Y = 30;
const int DATE_Y = 116;

TFT_eSPI tft;
TFT_eSprite timeSpr(&tft);   // час малюємо в спрайт — без мерехтіння

// ---------- Точне вертикальне центрування тексту ----------
// Бібліотека центрує рядок разом із місцем під "хвостики" (р, у) і надрядкові знаки (Ї, Й),
// тож слова без них сідають вище середини. Тут центруємо за висотою великої літери/цифри.
int curCap = 0;
void useFont(const uint8_t* font, int cap) { tft.loadFont(font); curCap = cap; }

int16_t ds(const String& text, int x, int y) {
  uint8_t d = tft.getTextDatum();
  if (curCap && (d == ML_DATUM || d == MC_DATUM || d == MR_DATUM)) {
    tft.setTextDatum(d == ML_DATUM ? L_BASELINE : d == MC_DATUM ? C_BASELINE : R_BASELINE);
    int16_t w = tft.drawString(text, x, y + curCap / 2);
    tft.setTextDatum(d);
    return w;
  }
  return tft.drawString(text, x, y);
}

uint16_t C_BG, C_CARD, C_INK, C_MUTED, C_DIM, C_TIME, C_SUN, C_BAD, C_RAIN, C_OK, C_YELLOW, C_CLOUD, C_SNOW;
uint16_t C_T[6];   // кольори температури: сильний мороз, мороз, (текст), прохолодно-тепло, тепло, спека
bool nightMode = false;

// День: "Темна графіт" (остаточну денну палітру оберемо пізніше)
// Ніч: чорне тло, все тьмяне — підсвітку цього екрана приглушити не можна
// Колір з HEX-числа, напр. 0xF6F4EF
uint16_t hex(uint32_t c) { return tft.color565(c >> 16, (c >> 8) & 0xFF, c & 0xFF); }

struct Palette { uint32_t bg, card, ink, muted, dim, time, sun, rain, cloud; };

// Денні палітри. Номер = settings.dayPalette (4 = випадкова)
const Palette DAY_PALETTES[4] = {
  // фон       картки    текст     підписи   тьмяне    час       сонце     опади     хмари
  {0xEAD9C6, 0xFFF8EF, 0x2B1E16, 0x6B5446, 0xCDB9A6, 0xC0502E, 0xE0900A, 0x1F5FD0, 0x9C8F84},  // 0 Пісок
  {0xCFE6DC, 0xF4FBF7, 0x0F2A22, 0x3E5E54, 0xA9C6BB, 0x16795B, 0xE0900A, 0x1F5FD0, 0x8AA39A},  // 1 Мʼята
  {0x0F1A2E, 0x18263F, 0xE6ECF5, 0x9DABC2, 0x34425C, 0xFFB547, 0xFFB547, 0x7AB8FF, 0xC3CDDC},  // 2 Нічне море
  {0x13201A, 0x1C2E25, 0xE5EEE8, 0x9DB3A6, 0x34473D, 0x8FD694, 0xF2B84B, 0x7AB8FF, 0xC5D3CA},  // 3 Ліс
};

// HSL (відтінок 0..360, насиченість і світлість 0..100) -> 0xRRGGBB
uint32_t hsl(float h, float sat, float l) {
  h = fmodf(h + 360.0f, 360.0f); sat /= 100.0f; l /= 100.0f;
  float c = (1 - fabsf(2 * l - 1)) * sat;
  float x = c * (1 - fabsf(fmodf(h / 60.0f, 2) - 1));
  float m = l - c / 2, r = 0, g = 0, b = 0;
  if (h < 60)       { r = c; g = x; }
  else if (h < 120) { r = x; g = c; }
  else if (h < 180) { g = c; b = x; }
  else if (h < 240) { g = x; b = c; }
  else if (h < 300) { r = x; b = c; }
  else              { r = c; b = x; }
  return ((uint32_t)((r + m) * 255) << 16) | ((uint32_t)((g + m) * 255) << 8) | (uint32_t)((b + m) * 255);
}

// Випадкова спокійна палітра: залежить від дня року і лічильника кнопки "Інша",
// тож протягом дня (і після перезавантаження) лишається тією самою
Palette randomPalette() {
  int day = 0;
  tm t;
  if (getLocalTime(&t, 0)) day = t.tm_yday;
  uint32_t seed = day * 7919u + settings.randOffset * 104729u + 12345u;
  float h = (seed * 2654435761u >> 8) % 360;          // основний відтінок
  float acc = h + 25 + (seed >> 3) % 40;              // акцент — сусідній відтінок
  bool light = ((seed >> 5) & 1) == 0;
  if (light)
    return { hsl(h, 32, 84), hsl(h, 40, 96), hsl(h, 35, 14), hsl(h, 18, 36), hsl(h, 20, 70),
             hsl(acc, 55, 36), 0xE0900A, 0x1F5FD0, hsl(h, 10, 60) };
  return   { hsl(h, 28, 11), hsl(h, 24, 17), hsl(h, 15, 91), hsl(h, 14, 66), hsl(h, 16, 28),
             hsl(acc, 65, 66), 0xF2B84B, 0x7AB8FF, hsl(h, 10, 78) };
}

// Нічна — чорне тло, все тьмяне (підсвітку цього екрана приглушити не можна)
const Palette NIGHT_PALETTE =
  {0x000000, 0x101113, 0x787C84, 0x60646C, 0x303237, 0x966C1E, 0x966C1E, 0x4669AA, 0x6A6E75};

// Кнопка "Залишити цю": поточна випадкова палітра стає постійною "Моя"
void keepRandomPalette() {
  static_assert(sizeof(Palette) == sizeof(settings.myPalette), "розмір палітри");
  Palette p = randomPalette();
  memcpy(settings.myPalette, &p, sizeof(p));
  settings.hasMyPalette = true;
  settings.dayPalette = 5;
  settingsSave();
}

void applyPalette(bool night) {
  nightMode = night;
  Palette p;
  if (night)                                                 p = NIGHT_PALETTE;
  else if (settings.dayPalette == 4)                         p = randomPalette();
  else if (settings.dayPalette == 5 && settings.hasMyPalette) memcpy(&p, settings.myPalette, sizeof(p));
  else                                                       p = DAY_PALETTES[constrain(settings.dayPalette, 0, 3)];
  C_BG = hex(p.bg); C_CARD = hex(p.card); C_INK = hex(p.ink); C_MUTED = hex(p.muted);
  C_DIM = hex(p.dim); C_TIME = hex(p.time); C_SUN = hex(p.sun); C_RAIN = hex(p.rain);
  C_CLOUD = hex(p.cloud);

  // Світла палітра чи темна — від цього залежать відтінки температури й снігу
  uint32_t b = p.bg;
  bool light = ((b >> 16) * 3 + ((b >> 8) & 0xFF) * 6 + (b & 0xFF)) / 10 > 128;
  float k = night ? 0.6f : 1.0f;   // уночі все тьмяніше
  auto dimmed = [&](uint32_t c) {
    return tft.color565(((c >> 16) & 0xFF) * k, ((c >> 8) & 0xFF) * k, (c & 0xFF) * k);
  };
  const uint32_t TL[6] = {0x1D4ED8, 0x2F7BD8, 0, 0x2E8B57, 0xD97706, 0xDC2626};   // для світлих
  const uint32_t TD[6] = {0x7AA7FF, 0x9CC8FF, 0, 0x7ED69A, 0xFFB547, 0xFF6B6B};   // для темних
  for (int i = 0; i < 6; i++) C_T[i] = i == 2 ? C_INK : dimmed(light ? TL[i] : TD[i]);
  C_SNOW = dimmed(light ? 0x4A90D9 : 0xA9D4FF);
  if (!night) {
    C_BAD    = tft.color565(229, 56, 59);
    C_OK     = tft.color565(46, 158, 91);
    C_YELLOW = tft.color565(224, 176, 0);
  } else {
    C_BAD    = tft.color565(170, 40, 42);
    C_OK     = tft.color565(30, 105, 60);
    C_YELLOW = tft.color565(150, 118, 0);
  }
}

// Чи зараз ніч. Рядок дня D описує ніч з вечора D до ранку D+1, тому перевіряємо
// і вчорашній рядок (його ніч може тривати зараз, зранку), і сьогоднішній (ввечері).
bool isNightNow(const tm& t) {
  int h = t.tm_hour;
  int today = dayIndex(t.tm_wday);
  int yday  = (today + 6) % 7;

  // Вчорашня ніч, що триває сьогодні зранку
  uint8_t yf = settings.nightFrom[yday], yu = settings.nightUntil[yday];
  if (yf != NIGHT_OFF) {
    if (yf >= 12 && h < yu) return true;               // почалась учора ввечері
    if (yf < 12 && h >= yf && h < yu) return true;     // почалась уже після півночі
  }
  // Сьогоднішня ніч, що починається ввечері
  uint8_t tf = settings.nightFrom[today];
  if (tf != NIGHT_OFF && tf >= 12 && h >= tf) return true;
  return false;
}

bool chimeToday(const tm& t) {
  return settings.chimeDays >> dayIndex(t.tm_wday) & 1;
}

// ---------- Базер ----------
// Гучність 1..10 -> шпаруватість ШІМ (з 1023). Пасивний базер гучнішає нелінійно.
const int VOLUME_DUTY[10] = {4, 8, 15, 25, 40, 60, 85, 115, 150, 200};

// Звук грає "у фоні": мелодія — це черга нот, яку soundLoop() програє по черзі,
// не зупиняючи решту годинника (екран, світлодіод, веб-сторінку)
struct Note { uint16_t freq; uint16_t ms; uint8_t vol; };   // freq = 0 — пауза
Note soundQueue[24];
int soundLen = 0, soundPos = 0;
uint32_t noteEnd = 0;

void playNotes(const Note* notes, int n) {
  soundLen = min(n, 24);
  memcpy(soundQueue, notes, soundLen * sizeof(Note));
  soundPos = 0;
  noteEnd = 0;   // перша нота стартує одразу
}

void soundLoop() {
  if (soundPos > soundLen || millis() < noteEnd) return;
  if (soundPos == soundLen) {          // мелодія закінчилась
    ledcWrite(BUZZ_CH, 0);
    soundPos++;
    return;
  }
  const Note& n = soundQueue[soundPos++];
  if (n.freq) {
    ledcWriteTone(BUZZ_CH, n.freq);
    ledcWrite(BUZZ_CH, VOLUME_DUTY[constrain(n.vol, 1, 10) - 1]);
  } else {
    ledcWrite(BUZZ_CH, 0);
  }
  noteEnd = millis() + n.ms;
}

void playChime(int volume) {
  uint8_t v = volume;
  const Note m[] = {{1568, 70, v}, {0, 30, 0}, {2093, 110, v}};   // G6, C7
  playNotes(m, 3);
}

void chime() { playChime(settings.chimeVolume); }

// Сирена тривоги: ~3 секунди, на 3 кроки гучніше за щогодинний сигнал
void alertSound() {   // сирена ~3 с
  uint8_t v = min(10, settings.chimeVolume + 3);
  Note m[10];
  for (int i = 0; i < 5; i++) { m[2 * i] = {880, 280, v}; m[2 * i + 1] = {660, 280, v}; }
  playNotes(m, 10);
}

WeatherData weather;

// ---------- Статус-бар ----------

int wifiBars() {
  if (WiFi.status() != WL_CONNECTED) return 0;
  int rssi = WiFi.RSSI();
  if (rssi > -55) return 4;
  if (rssi > -65) return 3;
  if (rssi > -75) return 2;
  return 1;
}

void drawWifi() {
  int bars = wifiBars();
  const int x0 = PAD, yBottom = STATUS_Y + 6;
  for (int i = 0; i < 4; i++) {
    int h = 3 + i * 3;
    tft.fillRect(x0 + i * 5, yBottom - h, 3, h, (i < bars) ? C_INK : C_DIM);
  }
  tft.fillRect(x0 + 22, STATUS_Y - 4, 8, 8, C_BG);
  if (bars == 0) {   // немає підключення — червоний хрестик
    tft.drawLine(x0 + 22, STATUS_Y - 3, x0 + 28, STATUS_Y + 3, C_BAD);
    tft.drawLine(x0 + 28, STATUS_Y - 3, x0 + 22, STATUS_Y + 3, C_BAD);
  }
}

// Значок батареї поруч із WiFi. Перемальовується лише коли змінився стан
bool batForce = true;

void drawBattery() {
  static int shownLit = -1;
  static bool shownPresent = false, shownLow = false;
  static ChargeState shownChg = CHG_NONE;
  bool present = batteryPresent();
  int pct = batteryPercent();
  // 0..4 сегменти. Біля межі (25/50/75 %) напруга "гуляє" на кілька сотих вольта,
  // тому поділку міняємо, лише коли відсоток відійшов від межі більш ніж на 3 %
  static int stableLit = -1;
  int raw = present ? (pct + 24) / 25 : 0;
  if (stableLit < 0 || !present || pct < (stableLit - 1) * 25 + 1 - 3 || pct > stableLit * 25 + 3)
    stableLit = raw;
  int lit = stableLit;
  ChargeState chg = batteryCharge();
  if (chg == CHG_CHARGING) {
    // Заряджається: сегменти по черзі "доливаються" від поточного рівня до повного
    int base = min(lit, 3);
    lit = base + (millis() / 600) % (5 - base);
  }
  if (chg == CHG_FULL) lit = 4;
  bool low = present && pct <= 20 && chg == CHG_NONE;
  if (!batForce && present == shownPresent && lit == shownLit && low == shownLow && chg == shownChg) return;
  batForce = false;
  shownPresent = present; shownLit = lit; shownLow = low; shownChg = chg;

  const int x = PAD + 34, y = STATUS_Y - 5;     // 23x11 + "носик"
  tft.fillRect(x, y - 1, 28, 13, C_BG);
  if (!present) return;                         // без батареї (живлення від USB) — значок не показуємо
  uint16_t frame = low ? C_BAD : chg == CHG_FULL ? C_OK : C_INK;   // заряджена — зелена
  tft.drawRoundRect(x, y, 23, 11, 2, frame);    // 23 px: однаковий проміжок 1 px зліва і справа від сегментів
  tft.fillRect(x + 23, y + 3, 2, 5, frame);
  for (int i = 0; i < 4; i++)
    if (i < lit) tft.fillRect(x + 2 + i * 5, y + 2, 4, 7, frame);
}

bool timeIsSet() {
  return time(nullptr) > 1700000000;   // будь-що після листопада 2023 = час уже отримано
}

uint32_t showIpUntil = 0;   // перші 60 с після підключення показуємо адресу сторінки

// ---------- Тривоги: стан ----------
AlertLevel alertLevel = ALERT_UNKNOWN;
AlertError alertErr = ALERT_OK;
AlertKind alertKind = KIND_AIR;
char threatLabel[32] = "";   // тип загрози з alerts.in.ua ("БпЛА", "Балістика"…), порожньо — невідомо

// Підписи залежать від джерела: у ukrainealarm жовтий означає тривогу в іншій частині області
const char* redText(AlertKind k, bool caps) {
  switch (k) {
    case KIND_ARTILLERY: return caps ? "АРТОБСТРІЛ" : "Загроза артобстрілу";
    case KIND_URBAN:     return caps ? "ВУЛИЧНІ БОЇ" : "Вуличні бої";
    case KIND_CHEMICAL:  return caps ? "ХІМІЧНА ЗАГРОЗА" : "Хімічна загроза";
    case KIND_NUCLEAR:   return caps ? "РАДІАЦІЙНА ЗАГРОЗА" : "Радіаційна загроза";
    default:             return caps ? "ПОВІТРЯНА ТРИВОГА" : "Повітряна тривога";
  }
}
const char* yellowText(bool caps) {
  if (settings.alertSource == 1) return caps ? "ТРИВОГА В ОБЛАСТІ" : "Тривога в області";
  return caps ? "ЗАГРОЗА" : "Загроза";
}

// Перемальовуємо лише коли напис чи колір змінились — інакше він мерехтить
String statusShown;
uint16_t statusDotShown = 0;
bool statusForce = true;

// Лампочка графіка відключень: on — світло є (зелена), інакше — немає (червона, закреслена)
void drawBulb(int cx, bool on) {
  uint16_t c = on ? C_OK : C_BAD;
  tft.fillSmoothCircle(cx, STATUS_Y - 2, 4, c, C_BG);
  tft.fillRect(cx - 2, STATUS_Y + 3, 5, 2, c);        // цоколь
  tft.fillRect(cx - 1, STATUS_Y + 6, 3, 1, c);
  if (!on) {
    tft.drawLine(cx - 6, STATUS_Y + 6, cx + 5, STATUS_Y - 7, C_BG);
    tft.drawLine(cx - 5, STATUS_Y + 6, cx + 6, STATUS_Y - 7, c);
  }
}

String outShown;   // що показано посередині рядка статусу (для перемальовування лише при змінах)

void showStatus(const String& text, uint16_t textCol, bool withDot, uint16_t dot) {
  char hhmm[8];
  int out = outageStatus(hhmm, sizeof(hhmm));
  String mid = out < 0 ? String("") : String(out) + hhmm;
  if (!statusForce && text == statusShown && dot == statusDotShown && mid == outShown) return;
  statusForce = false;
  statusShown = text;
  statusDotShown = dot;
  outShown = mid;
  const int right = 320 - PAD;
  tft.fillRect(72, STATUS_Y - 9, right - 72, 19, C_BG);
  tft.setTextDatum(MR_DATUM);
  tft.setTextColor(textCol, C_BG);
  ds(text, right, STATUS_Y);
  int tw = tft.textWidth(text);
  if (withDot) tft.fillSmoothCircle(right - tw - 9, STATUS_Y, 4, dot, C_BG);

  // Посередині — графік відключень: лампочка + час, коли стан зміниться
  if (out >= 0) {
    int leftEdge = 76, rightEdge = right - tw - (withDot ? 18 : 0) - 10;
    int w = 14 + tft.textWidth(hhmm);
    int x = 160 - w / 2;                                  // по центру екрана, якщо є місце
    if (x + w > rightEdge) x = rightEdge - w;
    if (x >= leftEdge) {
      drawBulb(x + 5, out == 1);
      tft.setTextDatum(ML_DATUM);
      tft.setTextColor(C_INK, C_BG);
      ds(hhmm, x + 14, STATUS_Y);
    }
  }
}

void drawSyncStatus() {
  useFont(FontSmall, FontSmall_CAP);

  if (millis() < showIpUntil && WiFi.status() == WL_CONNECTED) {
    showStatus("Налаштування: " + WiFi.localIP().toString(), C_MUTED, false, 0);
  } else if (!timeIsSet()) {
    showStatus("Синхронізація…", C_BAD, false, 0);
  } else if (!settings.alertsOn) {
    showStatus("Час синхронізовано", C_MUTED, false, 0);
  } else {
    // Кружечок стану тривоги + підпис
    uint16_t dot = C_DIM;
    const char* text = "Тривоги: перевіряю…";
    switch (alertLevel) {
      case ALERT_NONE:    dot = C_OK;     text = "Тривоги немає"; break;
      case ALERT_YELLOW:  dot = C_YELLOW; text = yellowText(false); break;
      case ALERT_RED:     dot = C_BAD;    text = redText(alertKind, false); break;
      default:
        if (alertErr == ALERT_NO_TOKEN)   text = "Тривоги: немає токена";
        if (alertErr == ALERT_BAD_TOKEN)  text = "Тривоги: невірний токен";
        if (alertErr == ALERT_RATE_LIMIT) text = "Тривоги: забагато запитів";
        if (alertErr == ALERT_NET_ERROR)  text = "Тривоги: немає звʼязку";
        if (alertErr == ALERT_BAD_REGION) text = "Тривоги: громаду не знайдено";
    }
    String full = text;
    if (threatLabel[0] && (alertLevel == ALERT_RED || alertLevel == ALERT_YELLOW))
      full = String(alertLevel == ALERT_RED ? "Тривога" : "Загроза") + " · " + threatLabel;   // коротко, щоб влізло
    showStatus(full, alertLevel == ALERT_UNKNOWN ? C_MUTED : C_INK, true, dot);
  }
  tft.unloadFont();
}

// ---------- Годинник і дата ----------

void drawTime(const char* text, uint16_t color) {
  timeSpr.fillSprite(C_BG);
  timeSpr.setTextColor(color, C_BG);
  timeSpr.setTextDatum(C_BASELINE);   // центр за висотою цифр, а не всього рядка
  timeSpr.drawString(text, TIME_W / 2, TIME_H / 2 + FontClock_CAP / 2);
  timeSpr.pushSprite((320 - TIME_W) / 2, TIME_Y);
}

void drawDate(const tm& t) {
  char buf[48];
  snprintf(buf, sizeof(buf), "%s, %d %s", DAYS[t.tm_wday], t.tm_mday, MONTHS[t.tm_mon]);
  useFont(FontUI, FontUI_CAP);
  tft.setTextColor(C_MUTED, C_BG);
  tft.setTextDatum(MC_DATUM);
  tft.setTextPadding(280);
  ds(buf, 160, DATE_Y);
  tft.setTextPadding(0);
  tft.unloadFont();
}

// ---------- Іконки погоди (малюються кодом, без картинок) ----------

void iconCloud(int cx, int cy, int s, uint16_t col, uint16_t bg) {
  tft.fillSmoothCircle(cx - s * 25 / 100, cy + s * 5 / 100, s * 22 / 100, col, bg);
  tft.fillSmoothCircle(cx + s * 5 / 100,  cy - s * 10 / 100, s * 30 / 100, col, bg);
  tft.fillSmoothCircle(cx + s * 30 / 100, cy + s * 8 / 100,  s * 20 / 100, col, bg);
  tft.fillRect(cx - s * 25 / 100, cy + s * 5 / 100, s * 55 / 100, s * 22 / 100 + 1, col);
}

void iconSun(int cx, int cy, int s, uint16_t col, uint16_t bg) {
  tft.fillSmoothCircle(cx, cy, s * 20 / 100, col, bg);
  for (int a = 0; a < 360; a += 45) {
    float r = a * DEG_TO_RAD;
    tft.drawWideLine(cx + cos(r) * s * 30 / 100, cy + sin(r) * s * 30 / 100,
                     cx + cos(r) * s * 44 / 100, cy + sin(r) * s * 44 / 100,
                     max(2, s / 12), col, bg);
  }
}

void iconMoon(int cx, int cy, int s, uint16_t col, uint16_t bg) {
  tft.fillSmoothCircle(cx, cy, s * 30 / 100, col, bg);
  tft.fillSmoothCircle(cx + s * 15 / 100, cy - s * 12 / 100, s * 26 / 100, bg, bg);
}

// Крапля — позначка ймовірності опадів. x — лівий край, cy — центр, h — висота.
// Коло внизу + трикутник, дотичний до кола, з вершиною вгорі.
int drawDrop(int x, int cy, int h, uint16_t col, uint16_t bg) {
  float rad = h * 0.34f;
  float cx = x + rad;
  float cc = cy + h * 0.5f - rad;            // центр кола
  float apexY = cy - h * 0.5f;
  float d = cc - apexY;                       // від вершини до центру кола
  float th = asinf(rad / d);
  float px = rad * cosf(th), py = rad * sinf(th);
  tft.fillTriangle(cx, apexY, cx - px, cc - py, cx + px, cc - py, col);
  tft.fillSmoothCircle(cx, cc, rad, col, bg);
  return (int)(2 * rad + 1);   // ширина
}

// Іконка за кодом WMO; s — розмір у пікселях, bg — колір тла під нею
void drawWeatherIcon(int code, bool isDay, int cx, int cy, int s, uint16_t bg) {
  int w = max(2, s / 10);
  if (code == 0) {
    if (isDay) iconSun(cx, cy, s, C_SUN, bg); else iconMoon(cx, cy, s, C_CLOUD, bg);
  } else if (code <= 2) {
    if (isDay) iconSun(cx - s * 18 / 100, cy - s * 15 / 100, s * 75 / 100, C_SUN, bg);
    else       iconMoon(cx - s * 15 / 100, cy - s * 15 / 100, s * 75 / 100, C_MUTED, bg);
    iconCloud(cx + s * 8 / 100, cy + s * 10 / 100, s * 80 / 100, C_CLOUD, bg);
  } else if (code == 3) {
    iconCloud(cx, cy, s, C_CLOUD, bg);
  } else if (code <= 48) {   // туман — три смуги
    for (int i = -1; i <= 1; i++)
      tft.drawWideLine(cx - s * 35 / 100, cy + i * s * 22 / 100, cx + s * 35 / 100, cy + i * s * 22 / 100, w, C_CLOUD, bg);
  } else if (code >= 71 && code <= 77 || code == 85 || code == 86) {   // сніг
    iconCloud(cx, cy - s * 15 / 100, s, C_CLOUD, bg);
    for (int i = -1; i <= 1; i++)
      tft.fillSmoothCircle(cx + i * s * 25 / 100, cy + s * 33 / 100 + (i == 0 ? s / 10 : 0), max(2, s / 11), C_SNOW, bg);
  } else if (code >= 95) {   // гроза
    iconCloud(cx, cy - s * 15 / 100, s, C_CLOUD, bg);
    tft.drawWideLine(cx + s * 5 / 100, cy + s * 18 / 100, cx - s * 8 / 100, cy + s * 34 / 100, w, C_SUN, bg);
    tft.drawWideLine(cx - s * 8 / 100, cy + s * 34 / 100, cx + s * 8 / 100, cy + s * 34 / 100, w, C_SUN, bg);
    tft.drawWideLine(cx + s * 8 / 100, cy + s * 34 / 100, cx - s * 5 / 100, cy + s * 50 / 100, w, C_SUN, bg);
  } else {   // мряка, дощ, злива
    iconCloud(cx, cy - s * 15 / 100, s, C_CLOUD, bg);
    for (int i = -1; i <= 1; i++)
      tft.drawWideLine(cx + i * s * 22 / 100 + s / 12, cy + s * 22 / 100, cx + i * s * 22 / 100 - s / 12, cy + s * 44 / 100, w, C_RAIN, bg);
  }
}

// Колір температури: синій мороз, нейтральний біля нуля, зелений, помаранчевий, червоний
uint16_t tempColor(float t) {
  int v = lround(t);
  if (v <= -10) return C_T[0];
  if (v < 0)    return C_T[1];
  if (v < 10)   return C_T[2];
  if (v < 20)   return C_T[3];
  if (v < 28)   return C_T[4];
  return C_T[5];
}

// "+3°", "0°", "−5°" (справжній мінус)
String fmtTemp(float t) {
  int v = lround(t);
  if (v > 0) return "+" + String(v) + "°";
  if (v < 0) return "−" + String(-v) + "°";
  return "0°";
}

// ---------- Погода на екрані ----------

void drawWeather() {
  const int hoursX = PAD + NOW_W + 6, hoursW = 320 - 2 * PAD - NOW_W - 6;
  tft.fillRoundRect(PAD, CARDS_Y, NOW_W, CARDS_H, 10, C_CARD);
  tft.fillRoundRect(hoursX, CARDS_Y, hoursW, CARDS_H, 10, C_CARD);
  tft.fillRoundRect(PAD, TOMORROW_Y, 320 - 2 * PAD, TOMORROW_H, 8, C_CARD);

  // --- Зараз ---
  useFont(FontSmall, FontSmall_CAP);
  tft.setTextColor(C_MUTED, C_CARD);
  tft.setTextDatum(ML_DATUM);
  ds("ЗАВТРА", PAD + 8, TOMORROW_Y + TOMORROW_H / 2);
  if (!weather.ok) {
    tft.setTextDatum(MC_DATUM);
    ds("Завантаження погоди…", hoursX + hoursW / 2, CARDS_Y + CARDS_H / 2);
    tft.unloadFont();
    return;
  }
  // Картка "Зараз": значок + температура, опис, "відчувається як"
  ds(weatherText(weather.nowCode), PAD + 8, CARDS_Y + 42);
  ds("Відч. " + fmtTemp(weather.nowFeels), PAD + 8, CARDS_Y + 56);
  tft.unloadFont();

  drawWeatherIcon(weather.nowCode, weather.nowIsDay, PAD + 16, CARDS_Y + 18, 22, C_CARD);
  useFont(FontTemp, FontTemp_CAP);
  tft.setTextColor(tempColor(weather.nowTemp), C_CARD);
  tft.setTextDatum(ML_DATUM);
  ds(fmtTemp(weather.nowTemp), PAD + 30, CARDS_Y + 19);
  tft.unloadFont();

  // --- Прогноз по годинах: 2 широкі колонки ---
  // У кожній: час угорі, значок ліворуч, велика температура праворуч,
  // під нею ймовірність опадів або "сухо"
  const int colW = hoursW / 2;
  tft.drawFastVLine(hoursX + colW, CARDS_Y + 10, CARDS_H - 20, C_BG);   // тонкий розділювач
  for (int k = 0; k < 2; k++) {
    const WeatherHour& h = weather.hours[k];
    int x0 = hoursX + colW * k;

    useFont(FontTiny, FontTiny_CAP);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(C_MUTED, C_CARD);
    ds(h.label, x0 + colW / 2, CARDS_Y + 10);
    tft.unloadFont();

    // Група "значок + температура" — по центру колонки
    useFont(FontTemp, FontTemp_CAP);
    String t = fmtTemp(h.temp);
    int tw = tft.textWidth(t);
    const int iconW = 24, gap = 4;
    int gx = x0 + (colW - (iconW + gap + tw)) / 2;
    drawWeatherIcon(h.code, h.isDay, gx + iconW / 2, CARDS_Y + 35, iconW, C_CARD);
    tft.setTextDatum(ML_DATUM);
    tft.setTextColor(tempColor(h.temp), C_CARD);
    ds(t, gx + iconW + gap, CARDS_Y + 34);
    tft.unloadFont();

    // Під нею, теж по центру колонки: ймовірність опадів або "Сухо"
    int cx = x0 + colW / 2;
    if (h.pop >= settings.popMin) {
      useFont(FontTiny, FontTiny_CAP);
      uint16_t col = h.pop >= 50 ? C_RAIN : C_MUTED;
      String txt = String(h.pop) + "%";
      int x = cx - (8 + 2 + tft.textWidth(txt)) / 2;
      x += drawDrop(x, CARDS_Y + 55, 10, col, C_CARD) + 2;
      tft.setTextColor(col, C_CARD);
      tft.setTextDatum(ML_DATUM);
      ds(txt, x, CARDS_Y + 55);
    } else {
      useFont(FontSmall, FontSmall_CAP);
      tft.setTextColor(C_MUTED, C_CARD);
      tft.setTextDatum(MC_DATUM);
      ds("Сухо", cx, CARDS_Y + 55);
    }
    tft.unloadFont();
  }

  // --- Завтра: значок і температури зліва, опис + опади — по центру решти рядка ---
  const int ty = TOMORROW_Y + TOMORROW_H / 2;
  String desc  = weatherText(weather.tomCode);
  String pop   = String(weather.tomPop) + "%";
  bool showPop = true;   // у рядку "Завтра" відсоток показуємо завжди

  useFont(FontSmall, FontSmall_CAP);
  int x = PAD + 8 + tft.textWidth("ЗАВТРА") + 10;
  tft.unloadFont();

  drawWeatherIcon(weather.tomCode, true, x + 8, ty, 16, C_CARD);
  x += 16 + 6;
  useFont(FontNum, FontNum_CAP);
  tft.setTextDatum(ML_DATUM);
  String tMin = fmtTemp(weather.tomMin), tMax = fmtTemp(weather.tomMax);
  tft.setTextColor(tempColor(weather.tomMin), C_CARD);
  ds(tMin, x, ty);
  x += tft.textWidth(tMin);
  tft.setTextColor(C_MUTED, C_CARD);
  ds(" … ", x, ty);
  x += tft.textWidth(" … ");
  tft.setTextColor(tempColor(weather.tomMax), C_CARD);
  ds(tMax, x, ty);
  x += tft.textWidth(tMax);
  tft.unloadFont();

  // Права частина рядка: від температур до краю картки
  int areaL = x + 8, areaR = 320 - PAD - 8;
  useFont(FontSmall, FontSmall_CAP);
  int descW = tft.textWidth(desc);
  int popW  = showPop ? 8 + 2 + tft.textWidth(pop) : 0;
  int groupW = descW + (showPop ? 6 + popW : 0);
  x = areaL + max(0, (areaR - areaL - groupW) / 2);

  tft.setTextColor(C_MUTED, C_CARD);
  tft.setTextDatum(ML_DATUM);
  ds(desc, x, ty);
  x += descW + 6;
  if (showPop) {
    uint16_t col = weather.tomPop >= 50 ? C_RAIN : weather.tomPop >= settings.popMin ? C_MUTED : C_DIM;
    x += drawDrop(x, ty, 11, col, C_CARD) + 2;
    tft.setTextColor(col, C_CARD);
    ds(pop, x, ty);
  }
  tft.unloadFont();
}

// ---------- WiFi ----------

WifiCreds wifiCreds;          // копія для повторних підключень з loop()
uint8_t wifiLastReason = 0;   // причина останнього відключення (коди esp_wifi: 200+ — немає мережі/маяків тощо)

// Підключення до збереженої мережі. true — успішно
bool connectWifi(const WifiCreds& c) {
  wifiCreds = c;
  static bool evt = false;
  if (!evt) {
    evt = true;
    WiFi.onEvent([](WiFiEvent_t, WiFiEventInfo_t info) {
      wifiLastReason = info.wifi_sta_disconnected.reason;
      Serial.printf("WiFi: відключено, причина %u\n", wifiLastReason);
    }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  }
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  Serial.printf("WiFi: підключаюсь до \"%s\"...\n", c.ssid);
  WiFi.begin(c.ssid, c.pass);
  // Відома проблема C3 super mini: на повній потужності передавача
  // плата часто не може підключитися. 8.5 dBm — перевірене робоче значення.
  WiFi.setTxPower(WIFI_POWER_8_5dBm);

  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) delay(250);
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("WiFi OK, IP %s, сигнал %d dBm\n",
                  WiFi.localIP().toString().c_str(), WiFi.RSSI());
    return true;
  }
  Serial.println("WiFi не підключився за 20 с");
  return false;
}

// Сторож WiFi. Вбудоване автоперепідключення ESP32 після деяких обривів "застрягає"
// і більше не пробує — тоді перепідключаємось самі (з тією ж зниженою потужністю),
// а якщо мережі немає 10 хв — перезапускаємо плату.
void wifiWatchdog() {
  static uint32_t lostAt = 0, lastKick = 0;
  if (WiFi.getMode() != WIFI_STA || !wifiCreds.ssid[0]) return;   // портал налаштування — не втручаємось
  if (WiFi.status() == WL_CONNECTED) { lostAt = 0; return; }
  uint32_t now = millis();
  if (!lostAt) { lostAt = now; lastKick = now; return; }
  if (now - lostAt > 600000) {
    Serial.println("WiFi: 10 хв без мережі — перезапуск");
    delay(100);
    ESP.restart();
  }
  if (now - lastKick > 30000) {
    lastKick = now;
    Serial.printf("WiFi: перепідключаюсь (причина обриву %u)\n", wifiLastReason);
    WiFi.disconnect();
    WiFi.begin(wifiCreds.ssid, wifiCreds.pass);
    WiFi.setTxPower(WIFI_POWER_8_5dBm);
  }
}

// ---------- Перше налаштування WiFi ----------

void drawSetupScreen(const String& apName, const String& note, uint16_t noteColor) {
  tft.fillScreen(C_BG);
  useFont(FontBig, FontBig_CAP);
  tft.setTextColor(C_TIME, C_BG);
  tft.setTextDatum(TL_DATUM);
  ds("Налаштування WiFi", PAD + 4, 14);
  tft.unloadFont();

  useFont(FontUI, FontUI_CAP);
  tft.setTextColor(C_MUTED, C_BG);
  ds("1. Підключіть телефон до WiFi", PAD + 4, 54);
  tft.setTextColor(C_INK, C_BG);
  ds(apName, PAD + 22, 76);
  tft.setTextColor(C_MUTED, C_BG);
  ds("2. Сторінка відкриється сама,", PAD + 4, 104);
  ds("або відкрийте", PAD + 22, 126);
  tft.setTextColor(C_INK, C_BG);
  ds("192.168.4.1", PAD + 22 + tft.textWidth("або відкрийте "), 126);
  tft.setTextColor(C_MUTED, C_BG);
  ds("3. Виберіть свою мережу", PAD + 4, 154);
  ds("і введіть пароль", PAD + 22, 176);
  tft.unloadFont();

  if (note.length()) {
    useFont(FontSmall, FontSmall_CAP);
    tft.setTextColor(noteColor, C_BG);
    tft.setTextDatum(MC_DATUM);
    ds(note, 160, 218);
    tft.unloadFont();
  }
}

void drawSetupDone(const String& ip) {
  tft.fillScreen(C_BG);
  tft.setTextDatum(MC_DATUM);
  useFont(FontBig, FontBig_CAP);
  tft.setTextColor(C_OK, C_BG);
  ds("Підключено!", 160, 60);
  tft.unloadFont();
  useFont(FontUI, FontUI_CAP);
  tft.setTextColor(C_MUTED, C_BG);
  ds("Налаштування годинника:", 160, 110);
  tft.setTextColor(C_INK, C_BG);
  ds("http://" + ip, 160, 136);
  tft.setTextColor(C_MUTED, C_BG);
  ds("Перезапуск…", 160, 190);
  tft.unloadFont();
}

// Годинник створює свою мережу і чекає, поки з телефона виберуть домашню.
// Звідси повертаються лише перезапуском.
void runSetupPortal(bool hadCreds) {
  uint8_t mac[6];
  WiFi.macAddress(mac);
  char apName[24];
  snprintf(apName, sizeof(apName), "SmartClock-%02X%02X", mac[4], mac[5]);

  WiFi.disconnect(true);
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(apName);
  WiFi.setTxPower(WIFI_POWER_8_5dBm);
  Serial.printf("Режим налаштування: мережа %s, адреса 192.168.4.1\n", apName);

  webBeginPortal();
  drawSetupScreen(apName, hadCreds ? "Мережа недоступна. Повторю спробу за 5 хв" : "", C_MUTED);

  uint32_t idleSince = millis();
  for (;;) {
    webLoop();
    soundLoop();
    ledLoop();

    // Мережу вже колись налаштовували (напр., вимикали світло і роутер ще не піднявся) —
    // якщо 5 хв ніхто нічого не робить, перезапускаємось і пробуємо знову
    if (hadCreds && millis() - idleSince > 5UL * 60 * 1000) ESP.restart();

    String ssid, pass;
    if (webPortalSubmitted(ssid, pass)) {
      idleSince = millis();
      drawSetupScreen(apName, "Підключаюсь до «" + ssid + "»…", C_INK);
      WiFi.begin(ssid.c_str(), pass.c_str());
      WiFi.setTxPower(WIFI_POWER_8_5dBm);
      uint32_t t0 = millis();
      while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) { webLoop(); delay(10); }

      if (WiFi.status() == WL_CONNECTED) {
        wifiCredsSave(ssid.c_str(), pass.c_str());
        String ip = WiFi.localIP().toString();
        Serial.printf("Підключено, IP %s. Перезапуск\n", ip.c_str());
        webSetPortalStatus("ok:" + ip);
        drawSetupDone(ip);
        uint32_t t1 = millis();
        while (millis() - t1 < 8000) { webLoop(); delay(10); }   // даємо сторінці показати адресу
        ESP.restart();
      }
      WiFi.disconnect(false);   // лише клієнтське підключення; своя мережа годинника лишається
      webSetPortalStatus("fail");
      drawSetupScreen(apName, "Не вдалося підключитись. Перевірте пароль", C_BAD);
    }
    delay(5);
  }
}

// ---------- Старт ----------

void setup() {
  Serial.begin(115200);
  delay(800);
  Serial.println("\n=== Годинник ===");
  settingsLoad();

  tft.init();
  tft.setRotation(1);
  applyPalette(false);
  tft.fillScreen(C_BG);

  timeSpr.setColorDepth(16);
  timeSpr.createSprite(TIME_W, TIME_H);
  timeSpr.loadFont(FontClock);   // шрифт годинника тримаємо в спрайті постійно

  ledcSetup(BUZZ_CH, 2000, 10);
  ledcAttachPin(PIN_BUZZER, BUZZ_CH);
  batteryBegin();
  ledBegin();
  ledcWrite(BUZZ_CH, 0);

  drawTime("--:--", C_DIM);
  drawWifi();
  drawBattery();
  drawSyncStatus();
  drawWeather();

  WifiCreds creds;
  bool hasCreds = wifiCredsLoad(creds);
  if (!hasCreds || !connectWifi(creds)) runSetupPortal(hasCreds);   // звідти — лише перезапуск

  drawWifi();
  webBegin();
  setupArduinoOta();
  if (WiFi.status() == WL_CONNECTED) showIpUntil = millis() + 60000;
  drawSyncStatus();
  configTzTime(TZ_KYIV, NTP_1, NTP_2);   // далі ESP32 сам періодично пересинхронізовує
}

// ---------- Зміни зі сторінки налаштувань ----------
volatile bool needWeatherFetch = false;
volatile bool needRedraw = false;

void onSettingsChanged(bool locationChanged) {
  needRedraw = true;                    // поріг опадів, нічні години
  if (locationChanged) needWeatherFetch = true;
}

// ---------- Повноекранне сповіщення (10 с) ----------
uint32_t overlayUntil = 0;

// lvl: ALERT_RED — тривога, ALERT_YELLOW — загроза, ALERT_NONE — відбій
void drawAlertOverlay(AlertLevel lvl) {
  ledAlert(lvl, nightMode);   // світлодіод вмикаємо одразу, ще до малювання екрана
  ledLoop();
  uint16_t bg, band, fg;
  const char* title;
  if (lvl == ALERT_RED) {
    bg = nightMode ? tft.color565(150, 30, 32) : tft.color565(229, 56, 59);
    band = tft.color565(120, 22, 24);
    fg = nightMode ? tft.color565(220, 220, 220) : TFT_WHITE;
    title = redText(alertKind, true);
  } else if (lvl == ALERT_YELLOW) {
    bg = nightMode ? tft.color565(150, 118, 0) : tft.color565(240, 190, 20);
    band = nightMode ? tft.color565(110, 86, 0) : tft.color565(200, 150, 0);
    fg = TFT_BLACK;   // на жовтому білий текст погано читається
    title = yellowText(true);
  } else {
    bg = nightMode ? tft.color565(25, 90, 50) : tft.color565(46, 158, 91);
    band = tft.color565(20, 75, 42);
    fg = nightMode ? tft.color565(220, 220, 220) : TFT_WHITE;
    title = "ВІДБІЙ ТРИВОГИ";
  }
  tft.fillScreen(bg);
  tft.fillRect(0, 240 - 30, 320, 30, band);

  useFont(FontBig, FontBig_CAP);
  tft.setTextColor(fg, bg);
  tft.setTextDatum(MC_DATUM);
  ds(title, 160, 80);
  tft.unloadFont();

  useFont(FontUI, FontUI_CAP);
  tft.setTextColor(fg, bg);
  ds(settings.locName, 160, 118);
  tm t;
  if (getLocalTime(&t, 0)) {
    char buf[24];
    snprintf(buf, sizeof(buf), lvl == ALERT_NONE ? "о %02d:%02d" : "з %02d:%02d", t.tm_hour, t.tm_min);
    ds(buf, 160, 146);
  }
  if (threatLabel[0] && lvl != ALERT_NONE) ds(threatLabel, 160, 176);   // тип загрози: БпЛА, балістика…
  tft.unloadFont();

  useFont(FontSmall, FontSmall_CAP);
  tft.setTextColor(fg, band);
  ds("Повернення до годинника через 10 с", 160, 240 - 15);
  tft.unloadFont();

  overlayUntil = millis() + 10000;
}

// Звук до сповіщення. Вночі — лише якщо дозволено "Звук тривоги навіть уночі"
void alertSoundFor(AlertLevel lvl) {
  if (nightMode && !settings.alertSoundNight) return;
  if (lvl == ALERT_RED) {
    alertSound();
  } else if (lvl == ALERT_YELLOW) {
    uint8_t v = min(10, settings.chimeVolume + 2);
    const Note m[] = {{1200, 150, v}, {0, 120, 0}, {1200, 150, v}, {0, 120, 0}, {1200, 150, v}};
    playNotes(m, 5);
  } else {
    playChime(settings.chimeVolume);
  }
}

void testAlert(int kind) {   // 2 — тривога, 1 — загроза, 0 — відбій
  AlertLevel lvl = kind == 2 ? ALERT_RED : kind == 1 ? ALERT_YELLOW : ALERT_NONE;
  drawAlertOverlay(lvl);
  alertSoundFor(lvl);
}


// ---------- Оновлення прошивки (екран) ----------

void otaScreenStart() {
  ledOff();
  ledcWrite(BUZZ_CH, 0);
  tft.fillScreen(C_BG);
  useFont(FontBig, FontBig_CAP);
  tft.setTextColor(C_TIME, C_BG);
  tft.setTextDatum(MC_DATUM);
  ds("Оновлення прошивки", 160, 80);
  tft.unloadFont();
  tft.drawRoundRect(40, 120, 240, 20, 6, C_MUTED);
  useFont(FontSmall, FontSmall_CAP);
  tft.setTextColor(C_MUTED, C_BG);
  ds("Не вимикайте живлення", 160, 170);
  tft.unloadFont();
}

void otaScreenProgress(int percent) {
  static int shown = -1;
  if (percent == shown) return;
  shown = percent;
  int w = 236 * constrain(percent, 0, 100) / 100;
  tft.fillRoundRect(42, 122, max(4, w), 16, 5, C_TIME);
}

void otaScreenEnd(bool ok, const char* error) {
  tft.fillRect(0, 155, 320, 40, C_BG);
  useFont(FontUI, FontUI_CAP);
  tft.setTextDatum(MC_DATUM);
  if (ok) {
    otaScreenProgress(100);
    tft.setTextColor(C_OK, C_BG);
    ds("Готово, перезапуск…", 160, 172);
  } else {
    tft.setTextColor(C_BAD, C_BG);
    ds(String("Помилка: ") + error, 160, 172);
  }
  tft.unloadFont();
  if (!ok) { delay(4000); fullRedraw(); }
}

// Оновлення з PlatformIO (espota). Працює лише якщо на сторінці задано пароль
bool otaStarted = false;

void setupArduinoOta() {
  if (otaStarted) { ArduinoOTA.setPassword(settings.otaPass); return; }   // пароль могли змінити на сторінці
  if (!settings.otaPass[0]) {
    Serial.println("OTA вимкнено: пароль для оновлень не задано");
    return;
  }
  otaStarted = true;
  ArduinoOTA.setHostname("smartclock");
  ArduinoOTA.setPassword(settings.otaPass);
  ArduinoOTA.setMdnsEnabled(false);   // mDNS уже запущений у webBegin()
  ArduinoOTA.onStart([] { Serial.println("OTA: старт"); otaScreenStart(); });
  ArduinoOTA.onProgress([](unsigned int done, unsigned int total) { otaScreenProgress(done * 100 / max(1u, total)); });
  ArduinoOTA.onEnd([] { otaScreenEnd(true, ""); });
  ArduinoOTA.onError([](ota_error_t e) {
    const char* msg = e == OTA_AUTH_ERROR ? "пароль" : e == OTA_BEGIN_ERROR ? "старт"
                    : e == OTA_CONNECT_ERROR ? "з'єднання" : e == OTA_RECEIVE_ERROR ? "передача" : "запис";
    Serial.printf("OTA помилка: %s\n", msg);
    otaScreenEnd(false, msg);
  });
  ArduinoOTA.begin();
  Serial.println("OTA увімкнено: smartclock, порт 3232");
}

// ---------- Основний цикл ----------
int lastMinute = -1, lastDay = -1;

void fullRedraw() {
  tft.fillScreen(C_BG);
  statusForce = true;
  batForce = true;
  lastMinute = -1;
  lastDay = -1;
  drawWifi();
  drawBattery();
  drawSyncStatus();
  drawWeather();
}

void pollAlerts() {
  static uint32_t lastPoll = 0;
  static bool first = true;
  static int lastSource = -1;
  static UaRegion uaReg;
  if (!settings.alertsOn) { alertLevel = ALERT_UNKNOWN; return; }
  if (WiFi.status() != WL_CONNECTED) return;
  bool ua = settings.alertSource == 1;
  if (settings.alertSource != lastSource) {          // змінили джерело — стан з нуля, без сповіщення
    lastSource = settings.alertSource;
    alertLevel = ALERT_UNKNOWN; first = true; lastPoll = 0; threatLabel[0] = 0;
  }
  // alerts.in.ua: раз на 20 с (ліміт 8–12 запитів/хв з IP).
  // ukrainealarm: раз на хвилину (ліміт на ключ, близько 1 запиту/хв).
  // Інтервал тримаємо і після невдалого запиту
  uint32_t interval = ua ? 60000 : 20000;
  if (lastPoll != 0 && millis() - lastPoll < interval) return;
  lastPoll = millis();

  AlertError err;
  AlertLevel lvl;
  AlertKind kind = KIND_AIR;
  if (ua) {
    if (uaReg.community != settings.locUid && !uaRegionLoadCached(settings.locUid, uaReg)) {
      // Де громада (район, область) — один раз з /regions; сам стан — наступним запитом через хвилину
      uaReg = UaRegion();
      uaRegionFetch(settings.uaToken, settings.locUid, uaReg, err);
      alertErr = err;
      if (err != ALERT_OK) { uaReg = UaRegion(); alertLevel = ALERT_UNKNOWN; }
      if (overlayUntil == 0) drawSyncStatus();
      return;
    }
    lvl = uaFetchAlert(settings.uaToken, uaReg, kind, err);
  } else {
    lvl = fetchAlert(settings.alertToken, settings.locUid, err);
    // Тип загрози — окремим запитом, лише коли тривога є: одразу при зміні рівня і далі раз на хвилину
    static uint32_t lastThreat = 0;
    static AlertLevel threatFor = ALERT_UNKNOWN;
    if (err == ALERT_OK && (lvl == ALERT_RED || lvl == ALERT_YELLOW)) {
      if (lvl != threatFor || millis() - lastThreat > 60000) {
        AlertError terr;
        char lbl[32];
        if (fetchThreat(settings.alertToken, settings.locUid, settings.raionUid, settings.oblastUid,
                        lvl, lbl, sizeof(lbl), terr)) {
          if (strcmp(lbl, threatLabel)) { strlcpy(threatLabel, lbl, sizeof(threatLabel)); statusForce = true; }
        }
        lastThreat = millis();
        threatFor = lvl;
      }
    } else if (err == ALERT_OK) {
      threatLabel[0] = 0; threatFor = ALERT_UNKNOWN;
    }
  }
  alertErr = err;
  if (err != ALERT_OK) {
    if (err == ALERT_NO_TOKEN || err == ALERT_BAD_TOKEN) alertLevel = ALERT_UNKNOWN;
    // при збої мережі лишаємо останній відомий стан
  } else {
    AlertLevel prev = alertLevel;
    AlertKind prevKind = alertKind;
    alertLevel = lvl;
    alertKind = kind;
    // Повноекранне сповіщення на кожну зміну стану (не при першому отриманні після старту)
    bool changed = lvl != prev || (lvl == ALERT_RED && kind != prevKind);
    if (!first && prev != ALERT_UNKNOWN && changed) {
      Serial.printf("Тривоги: стан %d -> %d\n", prev, lvl);
      drawAlertOverlay(lvl);
      alertSoundFor(lvl);
    }
    first = false;
  }
  if (overlayUntil == 0) drawSyncStatus();
}

void loop() {
  webLoop();
  if (otaStarted) ArduinoOTA.handle();
  soundLoop();

  static int lastWeatherHour = -1;
  static uint32_t lastWeatherTry = 0;
  static bool weatherFailed = false;
  static uint32_t lastStatus = 0;

  wifiWatchdog();
  pollAlerts();
  batteryUpdate();
  powerMonitorLoop();
  outageLoop();
  ledLoop();

  // Поки показується сповіщення — головний екран не малюємо
  if (overlayUntil) {
    if (millis() < overlayUntil) { delay(5); return; }
    overlayUntil = 0;
    fullRedraw();
  }

  if (timeIsSet()) {
    tm t;
    getLocalTime(&t, 0);

    // Перемикання день/ніч — повністю перемальовуємо екран
    bool night = isNightNow(t);
    if (night != nightMode) {
      applyPalette(night);
      fullRedraw();
      Serial.println(night ? "Нічний режим" : "Денний режим");
    }

    if (t.tm_min != lastMinute) {
      // Щогодинний сигнал (не при старті і не вночі)
      if (chimeToday(t) && t.tm_min == 0 && lastMinute != -1 && !nightMode) chime();
      lastMinute = t.tm_min;
      char hhmm[6];
      snprintf(hhmm, sizeof(hhmm), "%02d:%02d", t.tm_hour, t.tm_min);
      drawTime(hhmm, C_TIME);
      Serial.printf("Час: %s\n", hhmm);
    }
    if (t.tm_mday != lastDay) {
      lastDay = t.tm_mday;
      drawDate(t);
    }
    // Випадкова палітра: новий день — нові кольори
    static int paletteDay = -1;
    if (settings.dayPalette == 4 && !nightMode && t.tm_yday != paletteDay) {
      bool firstTime = paletteDay == -1;
      paletteDay = t.tm_yday;
      if (!firstTime) { applyPalette(false); fullRedraw(); }
    }
    // Погода: на початку кожної години (точки прогнозу зсуваються),
    // а якщо не вдалося — повтор раз на 5 хвилин
    if (needWeatherFetch) {   // нове місто — завантажуємо погоду одразу
      needWeatherFetch = false;
      lastWeatherHour = -1;
    }
    if (needRedraw) {   // змінились налаштування: палітра, поріг опадів, тривоги...
      needRedraw = false;
      setupArduinoOta();   // увімкнути або оновити пароль OTA без перезапуску
      if (isNightNow(t) == nightMode) {   // інакше все перемалює перемикач день/ніч
        applyPalette(nightMode);
        fullRedraw();
      }
    }
    bool newHour = t.tm_hour != lastWeatherHour;
    bool retry = weatherFailed && millis() - lastWeatherTry > 5UL * 60 * 1000;
    if ((newHour || retry) && WiFi.status() == WL_CONNECTED) {
      lastWeatherHour = t.tm_hour;
      lastWeatherTry = millis();
      WeatherData fresh;
      if (fetchWeather(settings.lat, settings.lon, fresh)) {
        weather = fresh;
        weatherFailed = false;
        drawWeather();
      } else {
        weatherFailed = true;   // старі дані лишаються на екрані
      }
    }
  }

  if (millis() - lastStatus > 5000) {
    lastStatus = millis();
    drawWifi();
    drawSyncStatus();
  }
  static uint32_t lastBat = 0;
  if (millis() - lastBat > 200) { lastBat = millis(); drawBattery(); }   // часто — заради анімації зарядки; малює лише при змінах

  delay(10);   // коротка пауза: звук і світлодіод мають оновлюватись часто
}
