// ============================================
//  Напів-розумний годинник — крок 2
//  WiFi + точний час (NTP, київський час)
// ============================================
#include <Arduino.h>
#include <WiFi.h>
#include <time.h>
#include <TFT_eSPI.h>

#if __has_include("secrets.h")
  #include "secrets.h"
#else
  #error "Немає include/secrets.h: скопіюй include/secrets.example.h у secrets.h і впиши свої дані WiFi"
#endif

// Київ: зимовий/літній час перемикається автоматично
const char* TZ_KYIV = "EET-2EEST,M3.5.0/3,M10.5.0/4";
const char* NTP_1   = "pool.ntp.org";
const char* NTP_2   = "time.google.com";

TFT_eSPI tft;

// Тимчасові кольори (палітру підберемо пізніше)
uint16_t C_BG, C_INK, C_MUTED, C_DIM, C_OK, C_BAD;

// ---------- Статус-бар ----------

// 4 палички рівня сигналу WiFi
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
  const int x0 = 10, yBottom = 20;
  for (int i = 0; i < 4; i++) {
    int h = 3 + i * 3;
    uint16_t c = (i < bars) ? C_INK : C_DIM;
    tft.fillRect(x0 + i * 5, yBottom - h, 3, h, c);
  }
  if (bars == 0) {   // немає підключення — червоний хрестик поруч
    tft.drawLine(x0 + 22, 9, x0 + 28, 15, C_BAD);
    tft.drawLine(x0 + 28, 9, x0 + 22, 15, C_BAD);
  } else {
    tft.fillRect(x0 + 22, 9, 7, 7, C_BG);
  }
}

bool timeIsSet() {
  return time(nullptr) > 1700000000;   // будь-що після листопада 2023 = час уже отримано
}

void drawSyncStatus() {
  tft.setTextDatum(TR_DATUM);
  tft.setTextPadding(90);
  if (timeIsSet()) {
    tft.setTextColor(C_MUTED, C_BG);
    tft.drawString("NTP ok", 310, 7, 2);
  } else {
    tft.setTextColor(C_BAD, C_BG);
    tft.drawString("chas...", 310, 7, 2);
  }
  tft.setTextPadding(0);
}

// ---------- Годинник ----------

void drawClock(const tm& t) {
  char hhmm[6];
  snprintf(hhmm, sizeof(hhmm), "%02d:%02d", t.tm_hour, t.tm_min);
  tft.setTextColor(C_INK, C_BG);
  tft.setTextDatum(MC_DATUM);
  tft.setTextPadding(tft.textWidth("88:88", 7));
  tft.drawString(hhmm, 160, 105, 7);

  char date[12];
  snprintf(date, sizeof(date), "%02d.%02d.%04d", t.tm_mday, t.tm_mon + 1, t.tm_year + 1900);
  tft.setTextColor(C_MUTED, C_BG);
  tft.setTextPadding(tft.textWidth("88.88.8888", 4));
  tft.drawString(date, 160, 160, 4);
  tft.setTextPadding(0);
}

void drawNoTime() {
  tft.setTextColor(C_DIM, C_BG);
  tft.setTextDatum(MC_DATUM);
  tft.setTextPadding(tft.textWidth("88:88", 7));
  tft.drawString("--:--", 160, 105, 7);
  tft.setTextPadding(0);
}

// ---------- Старт ----------

void connectWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);   // сам перепідключиться, якщо мережа зникне

  // Діагностика: які мережі бачить плата (тільки 2,4 ГГц)
  Serial.println("Скан мереж...");
  int n = WiFi.scanNetworks();
  for (int i = 0; i < n; i++) {
    Serial.printf("  %-32s  %4d dBm  канал %2d\n",
                  WiFi.SSID(i).c_str(), WiFi.RSSI(i), WiFi.channel(i));
  }
  if (n <= 0) Serial.println("  нічого не знайдено");
  WiFi.scanDelete();

  Serial.printf("WiFi: підключаюсь до \"%s\"...\n", WIFI_SSID);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  // Відома проблема C3 super mini: на повній потужності передавача
  // плата часто не може підключитися. 8.5 dBm — перевірене робоче значення.
  WiFi.setTxPower(WIFI_POWER_8_5dBm);

  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) {
    delay(1000);
    Serial.printf("  статус %d\n", WiFi.status());
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("WiFi OK, IP %s, сигнал %d dBm\n",
                  WiFi.localIP().toString().c_str(), WiFi.RSSI());
  } else {
    Serial.println("WiFi не підключився за 20 с — пробуватиму далі у фоні");
  }
}

void setup() {
  Serial.begin(115200);
  delay(800);
  Serial.println("\n=== Годинник: крок 2, WiFi + час ===");

  tft.init();
  tft.setRotation(1);
  C_BG    = tft.color565(21, 24, 29);
  C_INK   = tft.color565(232, 234, 237);
  C_MUTED = tft.color565(163, 169, 179);
  C_DIM   = tft.color565(70, 74, 82);
  C_OK    = tft.color565(46, 158, 91);
  C_BAD   = tft.color565(229, 56, 59);
  tft.fillScreen(C_BG);

  drawNoTime();
  drawWifi();
  drawSyncStatus();

  connectWifi();
  drawWifi();

  // Запускаємо синхронізацію часу; далі ESP32 сам періодично її повторює
  configTzTime(TZ_KYIV, NTP_1, NTP_2);
}

void loop() {
  static int lastMinute = -1;
  static uint32_t lastStatus = 0;

  if (timeIsSet()) {
    tm t;
    getLocalTime(&t, 0);
    if (t.tm_min != lastMinute) {
      lastMinute = t.tm_min;
      drawClock(t);
      Serial.printf("Час: %02d:%02d:%02d\n", t.tm_hour, t.tm_min, t.tm_sec);
    }
  }

  // Статус-бар раз на 5 секунд
  if (millis() - lastStatus > 5000) {
    lastStatus = millis();
    drawWifi();
    drawSyncStatus();
  }

  delay(200);
}