// ============================================
//  Напів-розумний годинник — крок 7
//  Повітряні тривоги (alerts.in.ua) для своєї громади
//  (погода, час, WiFi, нічний режим, сигнал — з попередніх кроків)
// ============================================
#include <Arduino.h>
#include <WiFi.h>
#include <time.h>
#include <TFT_eSPI.h>

#include "fonts/FontClock.h"   // Rubik Bold 60 — тільки цифри і двокрапка
#include "fonts/FontUI.h"      // Rubik Medium 16 — дата, підписи
#include "fonts/FontSmall.h"   // Rubik Medium 12 — статус-бар, підписи
#include "fonts/FontTemp.h"    // Rubik Bold 24 — температура "Зараз"
#include "fonts/FontNum.h"     // Rubik Bold 14 — температури прогнозу
#include "fonts/FontBig.h"     // Rubik Bold 26 — повноекранне сповіщення
#include "alerts.h"
#include "weather.h"
#include "settings.h"
#include "web.h"

#if __has_include("secrets.h")
  #include "secrets.h"
#else
  #error "Немає include/secrets.h: скопіюй include/secrets.example.h у secrets.h і впиши свої дані WiFi"
#endif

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
const int CARDS_Y = 140, CARDS_H = 64;         // "Зараз" + прогноз по годинах
const int NOW_W = 92;
const int TOMORROW_Y = 210, TOMORROW_H = 24;   // рядок "Завтра"
const int TIME_W = 300, TIME_H = 64, TIME_Y = 34;
const int DATE_Y = 112;

TFT_eSPI tft;
TFT_eSprite timeSpr(&tft);   // час малюємо в спрайт — без мерехтіння

uint16_t C_BG, C_CARD, C_INK, C_MUTED, C_DIM, C_TIME, C_BAD, C_RAIN, C_OK, C_YELLOW;
bool nightMode = false;

// День: "Темна графіт" (остаточну денну палітру оберемо пізніше)
// Ніч: чорне тло, все тьмяне — підсвітку цього екрана приглушити не можна
void applyPalette(bool night) {
  nightMode = night;
  if (!night) {
    C_BG    = tft.color565(21, 24, 29);
    C_CARD  = tft.color565(34, 38, 45);
    C_INK   = tft.color565(232, 234, 237);
    C_MUTED = tft.color565(163, 169, 179);
    C_DIM   = tft.color565(70, 74, 82);
    C_TIME  = tft.color565(242, 184, 75);
    C_RAIN  = tft.color565(110, 168, 254);
  } else {
    C_BG    = TFT_BLACK;
    C_CARD  = tft.color565(16, 17, 19);
    C_INK   = tft.color565(120, 124, 132);
    C_MUTED = tft.color565(96, 100, 108);
    C_DIM   = tft.color565(48, 50, 55);
    C_TIME  = tft.color565(150, 108, 30);
    C_RAIN  = tft.color565(70, 105, 170);
  }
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

void tone2(int freq, int ms, int volume) {
  ledcWriteTone(BUZZ_CH, freq);
  ledcWrite(BUZZ_CH, VOLUME_DUTY[constrain(volume, 1, 10) - 1]);
  delay(ms);
  ledcWrite(BUZZ_CH, 0);
}

void playChime(int volume) {
  tone2(1568, 70, volume);    // G6
  delay(30);
  tone2(2093, 110, volume);   // C7
}

void chime() { playChime(settings.chimeVolume); }

// Сирена тривоги: ~3 секунди, на 3 кроки гучніше за щогодинний сигнал
void alertSound() {
  int vol = min(10, settings.chimeVolume + 3);
  for (int i = 0; i < 5; i++) {
    tone2(880, 280, vol);
    tone2(660, 280, vol);
  }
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

bool timeIsSet() {
  return time(nullptr) > 1700000000;   // будь-що після листопада 2023 = час уже отримано
}

uint32_t showIpUntil = 0;   // перші 60 с після підключення показуємо адресу сторінки

// ---------- Тривоги: стан ----------
AlertLevel alertLevel = ALERT_UNKNOWN;
AlertError alertErr = ALERT_OK;

// Перемальовуємо лише коли напис чи колір змінились — інакше він мерехтить
String statusShown;
uint16_t statusDotShown = 0;
bool statusForce = true;

void showStatus(const String& text, uint16_t textCol, bool withDot, uint16_t dot) {
  if (!statusForce && text == statusShown && dot == statusDotShown) return;
  statusForce = false;
  statusShown = text;
  statusDotShown = dot;
  const int right = 320 - PAD;
  tft.fillRect(110, STATUS_Y - 8, right - 110, 17, C_BG);
  tft.setTextDatum(MR_DATUM);
  tft.setTextColor(textCol, C_BG);
  tft.drawString(text, right, STATUS_Y);
  if (withDot) tft.fillSmoothCircle(right - tft.textWidth(text) - 9, STATUS_Y, 4, dot, C_BG);
}

void drawSyncStatus() {
  tft.loadFont(FontSmall);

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
      case ALERT_YELLOW:  dot = C_YELLOW; text = "Загроза"; break;
      case ALERT_RED:     dot = C_BAD;    text = "Повітряна тривога"; break;
      default:
        if (alertErr == ALERT_NO_TOKEN)   text = "Тривоги: немає токена";
        if (alertErr == ALERT_BAD_TOKEN)  text = "Тривоги: невірний токен";
        if (alertErr == ALERT_RATE_LIMIT) text = "Тривоги: забагато запитів";
        if (alertErr == ALERT_NET_ERROR)  text = "Тривоги: немає звʼязку";
    }
    showStatus(text, alertLevel == ALERT_UNKNOWN ? C_MUTED : C_INK, true, dot);
  }
  tft.unloadFont();
}

// ---------- Годинник і дата ----------

void drawTime(const char* text, uint16_t color) {
  timeSpr.fillSprite(C_BG);
  timeSpr.setTextColor(color, C_BG);
  timeSpr.setTextDatum(MC_DATUM);
  timeSpr.drawString(text, TIME_W / 2, TIME_H / 2);
  timeSpr.pushSprite((320 - TIME_W) / 2, TIME_Y);
}

void drawDate(const tm& t) {
  char buf[48];
  snprintf(buf, sizeof(buf), "%s, %d %s", DAYS[t.tm_wday], t.tm_mday, MONTHS[t.tm_mon]);
  tft.loadFont(FontUI);
  tft.setTextColor(C_MUTED, C_BG);
  tft.setTextDatum(MC_DATUM);
  tft.setTextPadding(280);
  tft.drawString(buf, 160, DATE_Y);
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
    if (isDay) iconSun(cx, cy, s, C_TIME, bg); else iconMoon(cx, cy, s, C_INK, bg);
  } else if (code <= 2) {
    if (isDay) iconSun(cx - s * 18 / 100, cy - s * 15 / 100, s * 75 / 100, C_TIME, bg);
    else       iconMoon(cx - s * 15 / 100, cy - s * 15 / 100, s * 75 / 100, C_MUTED, bg);
    iconCloud(cx + s * 8 / 100, cy + s * 10 / 100, s * 80 / 100, C_INK, bg);
  } else if (code == 3) {
    iconCloud(cx, cy, s, C_INK, bg);
  } else if (code <= 48) {   // туман — три смуги
    for (int i = -1; i <= 1; i++)
      tft.drawWideLine(cx - s * 35 / 100, cy + i * s * 22 / 100, cx + s * 35 / 100, cy + i * s * 22 / 100, w, C_MUTED, bg);
  } else if (code >= 71 && code <= 77 || code == 85 || code == 86) {   // сніг
    iconCloud(cx, cy - s * 15 / 100, s, C_INK, bg);
    for (int i = -1; i <= 1; i++)
      tft.fillSmoothCircle(cx + i * s * 25 / 100, cy + s * 35 / 100 + (i == 0 ? s / 10 : 0), max(1, s / 14), C_INK, bg);
  } else if (code >= 95) {   // гроза
    iconCloud(cx, cy - s * 15 / 100, s, C_INK, bg);
    tft.drawWideLine(cx + s * 5 / 100, cy + s * 18 / 100, cx - s * 8 / 100, cy + s * 34 / 100, w, C_TIME, bg);
    tft.drawWideLine(cx - s * 8 / 100, cy + s * 34 / 100, cx + s * 8 / 100, cy + s * 34 / 100, w, C_TIME, bg);
    tft.drawWideLine(cx + s * 8 / 100, cy + s * 34 / 100, cx - s * 5 / 100, cy + s * 50 / 100, w, C_TIME, bg);
  } else {   // мряка, дощ, злива
    iconCloud(cx, cy - s * 15 / 100, s, C_INK, bg);
    for (int i = -1; i <= 1; i++)
      tft.drawWideLine(cx + i * s * 22 / 100 + s / 12, cy + s * 22 / 100, cx + i * s * 22 / 100 - s / 12, cy + s * 44 / 100, w, C_RAIN, bg);
  }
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
  tft.loadFont(FontSmall);
  tft.setTextColor(C_MUTED, C_CARD);
  tft.setTextDatum(ML_DATUM);
  tft.drawString("ЗАРАЗ", PAD + 8, CARDS_Y + 10);
  tft.drawString("ЗАВТРА", PAD + 8, TOMORROW_Y + TOMORROW_H / 2);
  if (!weather.ok) {
    tft.setTextDatum(MC_DATUM);
    tft.drawString("Завантаження погоди…", hoursX + hoursW / 2, CARDS_Y + CARDS_H / 2);
    tft.unloadFont();
    return;
  }
  tft.drawString(weatherText(weather.nowCode), PAD + 8, CARDS_Y + 53);
  tft.unloadFont();

  drawWeatherIcon(weather.nowCode, weather.nowIsDay, PAD + 20, CARDS_Y + 31, 24, C_CARD);
  tft.loadFont(FontTemp);
  tft.setTextColor(C_INK, C_CARD);
  tft.setTextDatum(ML_DATUM);
  tft.drawString(fmtTemp(weather.nowTemp), PAD + 36, CARDS_Y + 32);
  tft.unloadFont();

  // --- Прогноз по годинах: 4 колонки ---
  const int colW = hoursW / 4;
  tft.loadFont(FontSmall);
  for (int k = 0; k < 4; k++) {
    const WeatherHour& h = weather.hours[k];
    int cx = hoursX + colW * k + colW / 2;
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(C_MUTED, C_CARD);
    tft.drawString(h.label, cx, CARDS_Y + 9);
    if (h.pop >= settings.popMin) {
      uint16_t col = h.pop >= 50 ? C_RAIN : C_MUTED;
      String txt = String(h.pop) + "%";
      int w = 8 + 2 + tft.textWidth(txt);          // крапля + відступ + текст
      int x = cx - w / 2;
      x += drawDrop(x, CARDS_Y + 56, 11, col, C_CARD) + 2;
      tft.setTextColor(col, C_CARD);
      tft.setTextDatum(ML_DATUM);
      tft.drawString(txt, x, CARDS_Y + 56);
    }
  }
  tft.unloadFont();
  for (int k = 0; k < 4; k++) {
    int cx = hoursX + colW * k + colW / 2;
    drawWeatherIcon(weather.hours[k].code, weather.hours[k].isDay, cx, CARDS_Y + 26, 21, C_CARD);
  }
  tft.loadFont(FontNum);
  tft.setTextColor(C_INK, C_CARD);
  tft.setTextDatum(MC_DATUM);
  for (int k = 0; k < 4; k++) {
    int cx = hoursX + colW * k + colW / 2;
    tft.drawString(fmtTemp(weather.hours[k].temp), cx, CARDS_Y + 44);
  }
  tft.unloadFont();

  // --- Завтра: значок і температури зліва, опис + опади — по центру решти рядка ---
  const int ty = TOMORROW_Y + TOMORROW_H / 2;
  String range = fmtTemp(weather.tomMin) + " … " + fmtTemp(weather.tomMax);
  String desc  = weatherText(weather.tomCode);
  String pop   = String(weather.tomPop) + "%";
  bool showPop = weather.tomPop >= settings.popMin;

  tft.loadFont(FontSmall);
  int x = PAD + 8 + tft.textWidth("ЗАВТРА") + 10;
  tft.unloadFont();

  drawWeatherIcon(weather.tomCode, true, x + 8, ty, 16, C_CARD);
  x += 16 + 6;
  tft.loadFont(FontNum);
  tft.setTextColor(C_INK, C_CARD);
  tft.setTextDatum(ML_DATUM);
  tft.drawString(range, x, ty);
  x += tft.textWidth(range);
  tft.unloadFont();

  // Права частина рядка: від температур до краю картки
  int areaL = x + 8, areaR = 320 - PAD - 8;
  tft.loadFont(FontSmall);
  int descW = tft.textWidth(desc);
  int popW  = showPop ? 8 + 2 + tft.textWidth(pop) : 0;
  int groupW = descW + (showPop ? 6 + popW : 0);
  x = areaL + max(0, (areaR - areaL - groupW) / 2);

  tft.setTextColor(C_MUTED, C_CARD);
  tft.setTextDatum(ML_DATUM);
  tft.drawString(desc, x, ty);
  x += descW + 6;
  if (showPop) {
    uint16_t col = weather.tomPop >= 50 ? C_RAIN : C_MUTED;
    x += drawDrop(x, ty, 11, col, C_CARD) + 2;
    tft.setTextColor(col, C_CARD);
    tft.drawString(pop, x, ty);
  }
  tft.unloadFont();
}

// ---------- WiFi ----------

void connectWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  Serial.printf("WiFi: підключаюсь до \"%s\"...\n", WIFI_SSID);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  // Відома проблема C3 super mini: на повній потужності передавача
  // плата часто не може підключитися. 8.5 dBm — перевірене робоче значення.
  WiFi.setTxPower(WIFI_POWER_8_5dBm);

  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) {
    delay(500);
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("WiFi OK, IP %s, сигнал %d dBm\n",
                  WiFi.localIP().toString().c_str(), WiFi.RSSI());
  } else {
    Serial.println("WiFi не підключився за 20 с — пробуватиму далі у фоні");
  }
}

// ---------- Старт ----------

void setup() {
  Serial.begin(115200);
  delay(800);
  Serial.println("\n=== Годинник: крок 6, сторінка налаштувань ===");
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
  ledcWrite(BUZZ_CH, 0);

  drawTime("--:--", C_DIM);
  drawWifi();
  drawSyncStatus();
  drawWeather();

  connectWifi();
  drawWifi();
  webBegin();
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
  uint16_t bg, band, fg;
  const char* title;
  if (lvl == ALERT_RED) {
    bg = nightMode ? tft.color565(150, 30, 32) : tft.color565(229, 56, 59);
    band = tft.color565(120, 22, 24);
    fg = nightMode ? tft.color565(220, 220, 220) : TFT_WHITE;
    title = "ПОВІТРЯНА ТРИВОГА";
  } else if (lvl == ALERT_YELLOW) {
    bg = nightMode ? tft.color565(150, 118, 0) : tft.color565(240, 190, 20);
    band = nightMode ? tft.color565(110, 86, 0) : tft.color565(200, 150, 0);
    fg = TFT_BLACK;   // на жовтому білий текст погано читається
    title = "ЗАГРОЗА";
  } else {
    bg = nightMode ? tft.color565(25, 90, 50) : tft.color565(46, 158, 91);
    band = tft.color565(20, 75, 42);
    fg = nightMode ? tft.color565(220, 220, 220) : TFT_WHITE;
    title = "ВІДБІЙ ТРИВОГИ";
  }
  tft.fillScreen(bg);
  tft.fillRect(0, 240 - 30, 320, 30, band);

  tft.loadFont(FontBig);
  tft.setTextColor(fg, bg);
  tft.setTextDatum(MC_DATUM);
  tft.drawString(title, 160, 80);
  tft.unloadFont();

  tft.loadFont(FontUI);
  tft.setTextColor(fg, bg);
  tft.drawString(settings.locName, 160, 118);
  tm t;
  if (getLocalTime(&t, 0)) {
    char buf[24];
    snprintf(buf, sizeof(buf), lvl == ALERT_NONE ? "о %02d:%02d" : "з %02d:%02d", t.tm_hour, t.tm_min);
    tft.drawString(buf, 160, 146);
  }
  tft.unloadFont();

  tft.loadFont(FontSmall);
  tft.setTextColor(fg, band);
  tft.drawString("Повернення до годинника через 10 с", 160, 240 - 15);
  tft.unloadFont();

  overlayUntil = millis() + 10000;
}

// Звук до сповіщення. Вночі — лише якщо дозволено "Звук тривоги навіть уночі"
void alertSoundFor(AlertLevel lvl) {
  if (nightMode && !settings.alertSoundNight) return;
  if (lvl == ALERT_RED) {
    alertSound();
  } else if (lvl == ALERT_YELLOW) {
    int vol = min(10, settings.chimeVolume + 2);
    for (int i = 0; i < 3; i++) { tone2(1200, 150, vol); delay(120); }
  } else {
    playChime(settings.chimeVolume);
  }
}

void testAlert(int kind) {   // 2 — тривога, 1 — загроза, 0 — відбій
  AlertLevel lvl = kind == 2 ? ALERT_RED : kind == 1 ? ALERT_YELLOW : ALERT_NONE;
  drawAlertOverlay(lvl);
  alertSoundFor(lvl);
}

// ---------- Основний цикл ----------
int lastMinute = -1, lastDay = -1;

void fullRedraw() {
  tft.fillScreen(C_BG);
  statusForce = true;
  lastMinute = -1;
  lastDay = -1;
  drawWifi();
  drawSyncStatus();
  drawWeather();
}

void pollAlerts() {
  static uint32_t lastPoll = 0;
  static bool first = true;
  if (!settings.alertsOn) { alertLevel = ALERT_UNKNOWN; return; }
  if (WiFi.status() != WL_CONNECTED) return;
  // Не частіше ніж раз на 20 с (3 запити на хвилину — в межах лімітів API),
  // навіть якщо попередній запит був невдалим
  if (lastPoll != 0 && millis() - lastPoll < 20000) return;
  lastPoll = millis();

  AlertError err;
  AlertLevel lvl = fetchAlert(settings.alertToken, settings.locUid, err);
  alertErr = err;
  if (err != ALERT_OK) {
    if (err == ALERT_NO_TOKEN || err == ALERT_BAD_TOKEN) alertLevel = ALERT_UNKNOWN;
    // при збої мережі лишаємо останній відомий стан
  } else {
    AlertLevel prev = alertLevel;
    alertLevel = lvl;
    // Повноекранне сповіщення на кожну зміну стану (не при першому отриманні після старту)
    if (!first && prev != ALERT_UNKNOWN && lvl != prev) {
      Serial.printf("Тривоги: стан %d -> %d\n", prev, lvl);
      drawAlertOverlay(lvl);
      alertSoundFor(lvl);
    }
    if (err == ALERT_OK) first = false;
  }
  if (overlayUntil == 0) drawSyncStatus();
}

void loop() {
  webLoop();

  static int lastWeatherHour = -1;
  static uint32_t lastWeatherTry = 0;
  static bool weatherFailed = false;
  static uint32_t lastStatus = 0;

  pollAlerts();

  // Поки показується сповіщення — головний екран не малюємо
  if (overlayUntil) {
    if (millis() < overlayUntil) { delay(50); return; }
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
    // Погода: на початку кожної години (точки прогнозу зсуваються),
    // а якщо не вдалося — повтор раз на 5 хвилин
    if (needWeatherFetch) {   // нове місто — завантажуємо погоду одразу
      needWeatherFetch = false;
      lastWeatherHour = -1;
    }
    if (needRedraw) {
      needRedraw = false;
      statusForce = true;
      drawSyncStatus();
      if (isNightNow(t) == nightMode) drawWeather();   // інакше перемалює перемикач день/ніч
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

  delay(200);
}