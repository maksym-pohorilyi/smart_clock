// ============================================
//  Напів-розумний годинник — крок 3
//  Шрифт Rubik + розкладка головного екрана
// ============================================
#include <Arduino.h>
#include <WiFi.h>
#include <time.h>
#include <TFT_eSPI.h>

#include "fonts/FontClock.h"   // Rubik Bold 60 — тільки цифри і двокрапка
#include "fonts/FontUI.h"      // Rubik Medium 16 — дата, підписи
#include "fonts/FontSmall.h"   // Rubik Medium 12 — статус-бар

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

// Робоча палітра "Темна графіт" (остаточну оберемо пізніше)
uint16_t C_BG, C_CARD, C_INK, C_MUTED, C_DIM, C_TIME, C_BAD;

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

void drawSyncStatus() {
  tft.loadFont(FontSmall);
  tft.setTextDatum(MR_DATUM);
  tft.setTextPadding(150);
  if (timeIsSet()) {
    tft.setTextColor(C_MUTED, C_BG);
    tft.drawString("Час синхронізовано", 320 - PAD, STATUS_Y);
  } else {
    tft.setTextColor(C_BAD, C_BG);
    tft.drawString("Синхронізація…", 320 - PAD, STATUS_Y);
  }
  tft.setTextPadding(0);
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

// ---------- Заготовки під погоду ----------

void drawWeatherPlaceholders() {
  tft.fillRoundRect(PAD, CARDS_Y, NOW_W, CARDS_H, 10, C_CARD);
  tft.fillRoundRect(PAD + NOW_W + 6, CARDS_Y, 320 - 2 * PAD - NOW_W - 6, CARDS_H, 10, C_CARD);
  tft.fillRoundRect(PAD, TOMORROW_Y, 320 - 2 * PAD, TOMORROW_H, 8, C_CARD);

  tft.loadFont(FontSmall);
  tft.setTextColor(C_MUTED, C_CARD);
  tft.setTextDatum(MC_DATUM);
  tft.drawString("ЗАРАЗ", PAD + NOW_W / 2, CARDS_Y + CARDS_H / 2);
  tft.drawString("Прогноз по годинах — наступний крок", PAD + NOW_W + 6 + (320 - 2 * PAD - NOW_W - 6) / 2, CARDS_Y + CARDS_H / 2);
  tft.setTextDatum(ML_DATUM);
  tft.drawString("ЗАВТРА", PAD + 8, TOMORROW_Y + TOMORROW_H / 2);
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
  Serial.println("\n=== Годинник: крок 3, Rubik + розкладка ===");

  tft.init();
  tft.setRotation(1);
  C_BG    = tft.color565(21, 24, 29);
  C_CARD  = tft.color565(34, 38, 45);
  C_INK   = tft.color565(232, 234, 237);
  C_MUTED = tft.color565(163, 169, 179);
  C_DIM   = tft.color565(70, 74, 82);
  C_TIME  = tft.color565(242, 184, 75);
  C_BAD   = tft.color565(229, 56, 59);
  tft.fillScreen(C_BG);

  timeSpr.setColorDepth(16);
  timeSpr.createSprite(TIME_W, TIME_H);
  timeSpr.loadFont(FontClock);   // шрифт годинника тримаємо в спрайті постійно

  drawTime("--:--", C_DIM);
  drawWifi();
  drawSyncStatus();
  drawWeatherPlaceholders();

  connectWifi();
  drawWifi();
  configTzTime(TZ_KYIV, NTP_1, NTP_2);   // далі ESP32 сам періодично пересинхронізовує
}

void loop() {
  static int lastMinute = -1, lastDay = -1;
  static uint32_t lastStatus = 0;

  if (timeIsSet()) {
    tm t;
    getLocalTime(&t, 0);
    if (t.tm_min != lastMinute) {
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
  }

  if (millis() - lastStatus > 5000) {
    lastStatus = millis();
    drawWifi();
    drawSyncStatus();
  }

  delay(200);
}