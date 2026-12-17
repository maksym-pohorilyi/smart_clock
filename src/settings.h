#pragma once
#include <Arduino.h>

// Усе, що змінюється зі сторінки налаштувань.
// Зберігається у вбудованій пам'яті ESP32 (NVS) і не губиться після вимкнення.
const uint8_t NIGHT_OFF = 255;

struct Settings {
  char  city[48];      // назва міста для показу на сторінці
  float lat, lon;      // координати для погоди
  // Розклад по днях тижня, індекс 0 = понеділок ... 6 = неділя.
  // Рядок дня D — це ніч, що починається того вечора і закінчується зранку D+1.
  uint8_t nightFrom[7];   // початок: 12..23 — того ж вечора, 0..11 — вже після півночі; NIGHT_OFF — ночі немає
  uint8_t nightUntil[7];  // кінець: година ранку наступного дня (0..12)
  uint8_t chimeDays;      // біт на день: сигнал у цей день (біт 0 = понеділок)
  int   chimeVolume;   // гучність 1..10
  int   popMin;        // поріг показу ймовірності опадів, %
  int   forecastStep;  // крок прогнозу по годинах: 1, 2 або 3 години
  int   dayPalette;    // денна палітра: 0 Пісок, 1 Мʼята, 2 Нічне море, 3 Ліс, 4 випадкова, 5 моя
  int   randOffset;    // лічильник кнопки "Інша" для випадкової палітри
  uint32_t myPalette[9];   // збережена випадкова палітра (dayPalette = 5)
  bool  hasMyPalette;
  // Тривоги
  bool  alertsOn;          // відстежувати тривоги
  int   alertSource;       // 0 — alerts.in.ua, 1 — ukrainealarm.com
  char  alertToken[128];   // токен API alerts.in.ua
  char  uaToken[128];      // ключ API ukrainealarm.com
  int   locUid;            // ID громади (у alerts.in.ua і ukrainealarm номери збігаються, 1473 — м. Черкаси)
  int   raionUid;          // ID району громади (для підпису типу загрози з alerts.in.ua)
  int   oblastUid;         // ID області громади
  char  locName[64];       // назва для екрана сповіщення
  bool  alertSoundNight;   // звук тривоги навіть уночі
  bool  ledOn;             // блимати світлодіодом під час сповіщень
  char  outQueue[6];       // підчерга графіка відключень ("3.1"); порожньо — не показувати
  bool  tgOn;              // сповіщення про світло в Telegram
  char  tgToken[64];       // токен бота від @BotFather
  char  tgChat[80];        // chat_id через кому (до 4): особисті чати, група (від'ємний) або канал
  char  otaPass[33];       // пароль для оновлення прошивки по WiFi (порожній — оновлення вимкнено)
};

extern Settings settings;

// Дані WiFi зберігаються окремо від решти налаштувань
struct WifiCreds { char ssid[33]; char pass[65]; };
bool wifiCredsLoad(WifiCreds& c);   // false — мережу ще не налаштовано
void wifiCredsSave(const char* ssid, const char* pass);
void wifiCredsClear();

void settingsLoad();   // прочитати з пам'яті (або значення за замовчуванням)
void settingsSave();   // записати в пам'ять

// tm_wday (0 = неділя) -> наш індекс (0 = понеділок)
inline int dayIndex(int tmWday) { return (tmWday + 6) % 7; }
