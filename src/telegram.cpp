#include "telegram.h"
#include "settings.h"
#include "battery.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <time.h>

bool tgSend(const char* token, const char* chat, const String& text) {
  if (!token[0] || !chat[0] || WiFi.status() != WL_CONNECTED) return false;
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setTimeout(8000);
  http.begin(client, String("https://api.telegram.org/bot") + token + "/sendMessage");
  http.addHeader("Content-Type", "application/json");
  JsonDocument d;
  d["chat_id"] = chat;
  d["text"] = text;
  String body;
  serializeJson(d, body);
  int status = http.POST(body);
  if (status != 200) Serial.printf("Telegram: HTTP %d %s\n", status, http.getString().c_str());
  http.end();
  return status == 200;
}

uint8_t tgSendAll(const char* token, const char* chats, const String& text, uint8_t only) {
  uint8_t failed = 0;
  String list = chats;
  int i = 0;
  while (list.length() && i < 4) {
    int comma = list.indexOf(',');
    String id = comma < 0 ? list : list.substring(0, comma);
    list = comma < 0 ? "" : list.substring(comma + 1);
    id.trim();
    if (id.length() && (only & (1 << i)) && !tgSend(token, id.c_str(), text)) failed |= 1 << i;
    i++;
  }
  return failed;
}

// ---- Світло є / немає ----
// Стан вважаємо зміненим, лише якщо він тримається 10 с — щоб не реагувати на смикання кабелю.
static const uint32_t DEBOUNCE_MS = 10000;
static const uint32_t RETRY_MS = 30000;

static int powerState = -1;          // -1 невідомо, 0 немає, 1 є
static uint32_t candidateSince = 0;
static int candidate = -1;
static time_t changedAt = 0;         // коли стан змінився востаннє (час з NTP)
static String pending;               // повідомлення, яке ще не вдалося надіслати
static uint8_t pendingTo = 0;        // кому з отримувачів ще треба його надіслати
static uint32_t lastTry = 0;

const char* powerStateText() {
  if (!usbSenseWired()) return "невідомо";
  return powerState == 1 ? "є" : powerState == 0 ? "немає" : "невідомо";
}

static String hhmm(time_t t) {
  struct tm tm;
  localtime_r(&t, &tm);
  char b[8];
  strftime(b, sizeof(b), "%H:%M", &tm);
  return b;
}

static String duration(time_t from, time_t to) {
  long m = (to - from) / 60;
  if (m < 60) return String(m) + " хв";
  return String(m / 60) + " год " + String(m % 60) + " хв";
}

void powerMonitorLoop() {
  if (!usbSenseWired()) return;            // без дільника на GPIO5 світло не визначаємо
  int now = externalPower() ? 1 : 0;

  if (now != candidate) { candidate = now; candidateSince = millis(); }
  if (now != powerState && millis() - candidateSince >= DEBOUNCE_MS) {
    int prev = powerState;
    powerState = now;
    time_t t = time(nullptr);
    bool timeOk = t > 1700000000;
    // Перший стан після ввімкнення — без повідомлення, лише запамʼятовуємо
    if (prev != -1 && settings.tgOn) {
      String when = timeOk ? hhmm(t) : String("");
      if (now == 0) {
        pending = "🔌 Світло зникло" + (when.length() ? " о " + when : String(""));
        if (timeOk && changedAt) pending += "\nБуло " + duration(changedAt, t);
      } else {
        pending = "💡 Світло є" + (when.length() ? " з " + when : String(""));
        if (timeOk && changedAt) pending += "\nНе було " + duration(changedAt, t);
      }
      lastTry = 0;
      pendingTo = 0xFF;
      Serial.println("Світло: " + pending);
    }
    changedAt = timeOk ? t : 0;
  }

  // Надсилаємо (і повторюємо раз на 30 с, якщо не вийшло — наприклад, WiFi ще не підключився)
  if (pending.length() && (lastTry == 0 || millis() - lastTry > RETRY_MS)) {
    lastTry = millis();
    pendingTo = tgSendAll(settings.tgToken, settings.tgChat, pending, pendingTo);   // кому не вийшло — спробуємо ще
    if (!pendingTo) pending = "";
  }
}
