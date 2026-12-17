#include "outage.h"
#include "settings.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <vector>
#include <time.h>

static const char* URL =
  "https://raw.githubusercontent.com/eugenethefanciest/svitlo-cherkasy/main/schedule.json";
static const uint32_t REFRESH_MS = 10UL * 60 * 1000;
static const uint32_t RETRY_MS   = 60UL * 1000;

struct Iv { int a, b; };                    // хвилини від початку доби, [a, b)
static std::vector<Iv> day[2];              // 0 — сьогодні, 1 — завтра
static char dayDate[2][11] = {"", ""};      // для яких дат вони завантажені
static bool have[2] = {false, false};       // чи є графік на цю дату
static uint32_t lastFetch = 0;
static bool fetchedOk = false;

void outageReset() { lastFetch = 0; fetchedOk = false; have[0] = have[1] = false; }

static int hm(const char* s) {               // "14:30" -> 870, "24:00" -> 1440
  int h = atoi(s), m = 0;
  const char* c = strchr(s, ':');
  if (c) m = atoi(c + 1);
  return h * 60 + m;
}

// Рядок "3.1 02:00 - 04:00, 08:00 - 10:00" або "3.1 без відключень"
static bool parseQueue(const char* text, const char* queue, std::vector<Iv>& out) {
  out.clear();
  size_t ql = strlen(queue);
  const char* p = text;
  while (p && *p) {
    if (!strncmp(p, queue, ql) && p[ql] == ' ') {
      const char* e = strchr(p, '\n');
      String line = e ? String(p).substring(0, e - p) : String(p);
      int i = ql;
      while (true) {
        int d = line.indexOf(':', i);
        if (d < 2) break;
        int a = hm(line.c_str() + d - 2);
        int dash = line.indexOf('-', d);
        if (dash < 0) break;
        int d2 = line.indexOf(':', dash);
        if (d2 < 2) break;
        int b = hm(line.c_str() + d2 - 2);
        if (b > a) out.push_back({a, b});
        i = d2 + 3;
      }
      return true;
    }
    p = strchr(p, '\n');
    if (p) p++;
  }
  return false;
}

static void fetch() {
  if (!settings.outQueue[0] || WiFi.status() != WL_CONNECTED) return;
  time_t t = time(nullptr);
  if (t < 1700000000) return;                 // ще немає точного часу — не знаємо, яка сьогодні дата
  char dates[2][11];
  for (int k = 0; k < 2; k++) {
    time_t tt = t + k * 86400;
    struct tm tm;
    localtime_r(&tt, &tm);
    strftime(dates[k], sizeof(dates[k]), "%Y-%m-%d", &tm);
  }

  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setTimeout(10000);
  http.useHTTP10(true);
  http.begin(client, URL);
  int status = http.GET();
  if (status != 200) {
    Serial.printf("Графік відключень: HTTP %d\n", status);
    http.end();
    return;
  }
  JsonDocument doc;
  DeserializationError de = deserializeJson(doc, http.getStream());
  http.end();
  if (de) { Serial.printf("Графік відключень: JSON %s\n", de.c_str()); return; }

  for (int k = 0; k < 2; k++) {
    const char* text = doc["days"][dates[k]]["text"] | (const char*)nullptr;
    strlcpy(dayDate[k], dates[k], sizeof(dayDate[k]));
    have[k] = text && parseQueue(text, settings.outQueue, day[k]);
    if (!have[k]) day[k].clear();
  }
  fetchedOk = true;
  Serial.printf("Графік відключень %s: сьогодні %u, завтра %s\n", settings.outQueue,
                (unsigned)day[0].size(), have[1] ? String(day[1].size()).c_str() : "ще немає");
}

void outageLoop() {
  if (!settings.outQueue[0]) return;
  uint32_t wait = fetchedOk ? REFRESH_MS : RETRY_MS;
  if (lastFetch == 0 || millis() - lastFetch > wait) {
    lastFetch = millis();
    if (lastFetch == 0) lastFetch = 1;
    fetch();
  }
}

static void fmt(int m, char* out, size_t n) {
  m %= 1440;
  snprintf(out, n, "%02d:%02d", m / 60, m % 60);
}

int outageStatus(char* hhmm, size_t n) {
  if (!settings.outQueue[0] || !fetchedOk) return -1;
  time_t t = time(nullptr);
  struct tm tm;
  localtime_r(&t, &tm);
  char today[11];
  strftime(today, sizeof(today), "%Y-%m-%d", &tm);
  // Якщо доба змінилась, а графік ще не перезавантажили — "завтра" стало "сьогодні"
  int ti = !strcmp(today, dayDate[0]) ? 0 : !strcmp(today, dayDate[1]) ? 1 : -1;
  if (ti < 0 || !have[ti]) return -1;
  const std::vector<Iv>& d0 = day[ti];
  const std::vector<Iv>* d1 = (ti == 0 && have[1]) ? &day[1] : nullptr;
  int now = tm.tm_hour * 60 + tm.tm_min;

  for (const Iv& v : d0) {
    if (now >= v.a && now < v.b) {           // зараз відключення
      int end = v.b;
      if (end >= 1440 && d1 && !d1->empty() && (*d1)[0].a == 0) end = (*d1)[0].b;   // триває після півночі
      fmt(end, hhmm, n);
      return 0;
    }
  }
  for (const Iv& v : d0)
    if (v.a > now) { fmt(v.a, hhmm, n); return 1; }
  if (d1 && !d1->empty()) { fmt((*d1)[0].a, hhmm, n); return 1; }
  return -1;
}
