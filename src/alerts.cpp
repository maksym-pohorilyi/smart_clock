#include "alerts.h"
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <algorithm>

static AlertError httpErr(int status) {
  if (status == 401 || status == 403) return ALERT_BAD_TOKEN;
  if (status == 429) return ALERT_RATE_LIMIT;
  return ALERT_NET_ERROR;
}

// ============ alerts.in.ua ============

AlertLevel fetchAlert(const char* token, int uid, AlertError& err) {
  if (!token || !token[0]) { err = ALERT_NO_TOKEN; return ALERT_UNKNOWN; }

  WiFiClientSecure client;
  client.setInsecure();   // сертифікат сервера не перевіряємо (простіше для саморобного пристрою)
  HTTPClient http;
  http.setTimeout(8000);
  String url = "https://api.alerts.in.ua/v2/iot/active_air_raid_alerts/" + String(uid) + ".json";
  http.begin(client, url);
  http.addHeader("Authorization", String("Bearer ") + token);
  int status = http.GET();

  if (status != 200) {
    http.end();
    Serial.printf("Тривоги: HTTP %d\n", status);
    err = httpErr(status);
    return ALERT_UNKNOWN;
  }
  String body = http.getString();   // один символ у лапках: "R", "Y", "P" або "N"
  http.end();
  body.replace("\"", "");
  body.trim();
  if (body.length() < 1) { err = ALERT_NET_ERROR; return ALERT_UNKNOWN; }

  err = ALERT_OK;
  switch (body[0]) {
    case 'R': case 'A': return ALERT_RED;
    case 'Y': case 'P': return ALERT_YELLOW;   // P (частина території) для громади — теж "загроза"
    default:            return ALERT_NONE;
  }
}

// Тип загрози: від найнебезпечнішого до найменш небезпечного (якщо загроз кілька — беремо першу)
static const struct { const char* type; const char* label; } THREATS[] = {
  {"ballistic_missiles",          "Балістика"},
  {"cruise_missiles",             "Крилаті ракети"},
  {"unspecified_missiles",        "Ракети"},
  {"guided_aerial_bombs",         "КАБи"},
  {"mig31k_departure",            "Зліт МіГ-31К"},
  {"strategic_aircraft_activity", "Стратегічна авіація"},
  {"tactic_aircraft_activity",    "Тактична авіація"},
  {"drones",                      "БпЛА"},
  {"air_defense",                 "Робота ППО"},
};
static const int THREATS_N = sizeof(THREATS) / sizeof(THREATS[0]);

static int threatRank(const char* type) {
  for (int i = 0; i < THREATS_N; i++) if (!strcmp(type, THREATS[i].type)) return i;
  return -1;   // unknown або щось нове — без підпису
}

bool fetchThreat(const char* token, int community, int raion, int oblast, AlertLevel lvl,
                 char* out, size_t n, AlertError& err) {
  out[0] = 0;
  if (!token || !token[0]) { err = ALERT_NO_TOKEN; return false; }
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setTimeout(10000);
  http.useHTTP10(true);   // без chunked — читаємо прямо з потоку
  http.begin(client, "https://api.alerts.in.ua/v1/alerts/active.json");
  http.addHeader("Authorization", String("Bearer ") + token);
  int status = http.GET();
  if (status != 200) {
    http.end();
    Serial.printf("Тип загрози: HTTP %d\n", status);
    err = httpErr(status);
    return false;
  }

  JsonDocument filter;
  filter["alerts"][0]["location_uid"] = true;
  filter["alerts"][0]["threats"][0]["threat_type"] = true;
  filter["alerts"][0]["threats"][0]["level"] = true;
  JsonDocument doc;
  DeserializationError de = deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
  if (de) {
    Serial.printf("Тип загрози: JSON %s\n", de.c_str());
    err = ALERT_NET_ERROR;
    return false;
  }

  const char* want = lvl == ALERT_RED ? "red" : "yellow";
  int bestSame = THREATS_N, bestAny = THREATS_N;   // спершу загрози того ж рівня, що й тривога
  for (JsonObject a : doc["alerts"].as<JsonArray>()) {
    int uid = atoi(a["location_uid"] | "0");
    if (uid != community && uid != raion && uid != oblast) continue;
    for (JsonObject t : a["threats"].as<JsonArray>()) {
      int r = threatRank(t["threat_type"] | "");
      if (r < 0) continue;
      if (!strcmp(t["level"] | "", want)) bestSame = min(bestSame, r);
      bestAny = min(bestAny, r);
    }
  }
  int best = bestSame < THREATS_N ? bestSame : bestAny;
  if (best < THREATS_N) strlcpy(out, THREATS[best].label, n);
  err = ALERT_OK;
  return true;
}

// ============ ukrainealarm.com ============

static const char* UA_API = "https://api.ukrainealarm.com/api/v3/";

// Відкриває запит. HTTP/1.0 — щоб сервер віддав відповідь одним шматком (без chunked),
// тоді її можна читати прямо з потоку, не тримаючи всю в памʼяті
static int uaGet(HTTPClient& http, WiFiClientSecure& client, const char* token, const char* path) {
  client.setInsecure();
  http.setTimeout(10000);
  http.useHTTP10(true);
  http.begin(client, String(UA_API) + path);
  http.addHeader("Authorization", token);   // ключ без слова Bearer
  return http.GET();
}

// Читає символи до лапки (значення рядка в JSON)
static bool readQuoted(Stream& s, char* out, size_t n, uint32_t deadline) {
  size_t i = 0;
  while (millis() < deadline) {
    int c = s.read();
    if (c < 0) { delay(1); continue; }
    if (c == '"') { out[i] = 0; return true; }
    if (i + 1 < n) out[i++] = (char)c;
  }
  return false;
}

// Посимвольний пошук ключа в потоці
struct KeyMatch {
  const char* key; size_t pos = 0;
  explicit KeyMatch(const char* k) : key(k) {}
  bool feed(char c) {
    pos = (c == key[pos]) ? pos + 1 : (c == key[0] ? 1 : 0);
    if (key[pos] == 0) { pos = 0; return true; }
    return false;
  }
};

bool uaRegionLoadCached(int community, UaRegion& r) {
  Preferences p;
  p.begin("uareg", true);
  bool ok = p.getInt("c", 0) == community;
  if (ok) {
    r.community = community;
    r.district = p.getInt("d", 0);
    r.state = p.getInt("s", 0);
    size_t n = p.getBytesLength("ids") / 2;
    r.oblast.resize(n);
    if (n) p.getBytes("ids", r.oblast.data(), n * 2);
  }
  p.end();
  return ok && r.state;
}

// /api/v3/regions — дерево "область → район → громада" (~200 КБ). Цілком у памʼять ESP32-C3
// воно не влазить, тому читаємо потоком і виловлюємо лише пари regionId / regionType:
// у відповіді вони йдуть по порядку обходу дерева, тож видно, хто кому підпорядкований.
bool uaRegionFetch(const char* token, int community, UaRegion& r, AlertError& err) {
  if (!token || !token[0]) { err = ALERT_NO_TOKEN; return false; }
  WiFiClientSecure client;
  HTTPClient http;
  int status = uaGet(http, client, token, "regions");
  if (status != 200) {
    http.end();
    Serial.printf("ukrainealarm regions: HTTP %d\n", status);
    err = httpErr(status);
    return false;
  }

  Stream& s = http.getStream();
  KeyMatch kId("\"regionId\":\""), kType("\"regionType\":\"");
  char buf[16];
  int lastId = 0, curState = 0, curDistrict = 0;
  bool found = false;
  std::vector<uint16_t> cur;
  uint32_t deadline = millis() + 30000;

  while (millis() < deadline && (http.connected() || s.available())) {
    int c = s.read();
    if (c < 0) { delay(1); continue; }
    if (kId.feed((char)c)) {
      if (!readQuoted(s, buf, sizeof(buf), deadline)) break;
      lastId = atoi(buf);
    } else if (kType.feed((char)c)) {
      if (!readQuoted(s, buf, sizeof(buf), deadline)) break;
      if (!strcmp(buf, "State")) {
        if (found) break;                 // область з нашою громадою вже повністю прочитана
        curState = lastId; curDistrict = 0; cur.clear();
      } else if (!strcmp(buf, "District")) {
        curDistrict = lastId; cur.push_back(lastId);
      } else if (!strcmp(buf, "Community")) {
        cur.push_back(lastId);
        if (lastId == community) { found = true; r.district = curDistrict; r.state = curState; }
      }
    }
  }
  http.end();

  if (!found) {
    Serial.printf("ukrainealarm: громаду %d не знайдено\n", community);
    err = ALERT_BAD_REGION;
    return false;
  }
  r.community = community;
  r.oblast = cur;
  std::sort(r.oblast.begin(), r.oblast.end());
  Serial.printf("ukrainealarm: громада %d, район %d, область %d, у області %u ID\n",
                community, r.district, r.state, (unsigned)r.oblast.size());

  Preferences p;
  p.begin("uareg", false);
  p.putInt("c", community);
  p.putInt("d", r.district);
  p.putInt("s", r.state);
  p.putBytes("ids", r.oblast.data(), r.oblast.size() * 2);
  p.end();
  err = ALERT_OK;
  return true;
}

static bool kindOf(const char* type, AlertKind& k) {
  if (!strcmp(type, "AIR"))          { k = KIND_AIR; return true; }
  if (!strcmp(type, "ARTILLERY"))    { k = KIND_ARTILLERY; return true; }
  if (!strcmp(type, "URBAN_FIGHTS")) { k = KIND_URBAN; return true; }
  if (!strcmp(type, "CHEMICAL"))     { k = KIND_CHEMICAL; return true; }
  if (!strcmp(type, "NUCLEAR"))      { k = KIND_NUCLEAR; return true; }
  if (!strcmp(type, "INFO"))         return false;   // інформаційні — не тривога
  k = KIND_AIR; return true;                          // невідомий тип — краще перестрахуватись
}

// /api/v3/alerts — усі регіони, де зараз є тривога. Один запит на цикл.
AlertLevel uaFetchAlert(const char* token, const UaRegion& r, AlertKind& kind, AlertError& err) {
  if (!token || !token[0]) { err = ALERT_NO_TOKEN; return ALERT_UNKNOWN; }
  WiFiClientSecure client;
  HTTPClient http;
  int status = uaGet(http, client, token, "alerts");
  if (status != 200) {
    http.end();
    Serial.printf("ukrainealarm alerts: HTTP %d\n", status);
    err = httpErr(status);
    return ALERT_UNKNOWN;
  }

  JsonDocument filter;
  filter[0]["regionId"] = true;
  filter[0]["activeAlerts"][0]["type"] = true;
  JsonDocument doc;
  DeserializationError de = deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
  if (de) {
    Serial.printf("ukrainealarm alerts: JSON %s\n", de.c_str());
    err = ALERT_NET_ERROR;
    return ALERT_UNKNOWN;
  }

  bool red = false, yellow = false, haveKind = false;
  for (JsonObject reg : doc.as<JsonArray>()) {
    int id = atoi(reg["regionId"] | "0");
    AlertKind k = KIND_AIR, best = KIND_AIR;
    bool any = false;
    for (JsonObject a : reg["activeAlerts"].as<JsonArray>()) {
      if (!kindOf(a["type"] | "", k)) continue;
      if (!any || k == KIND_AIR) best = k;   // якщо серед кількох є повітряна — показуємо її
      any = true;
    }
    if (!any) continue;
    if (id == r.community || id == r.district || id == r.state) {
      if (!haveKind || best == KIND_AIR) kind = best;
      haveKind = true;
      red = true;
    } else if (std::binary_search(r.oblast.begin(), r.oblast.end(), (uint16_t)id)) {
      yellow = true;
    }
  }
  err = ALERT_OK;
  if (red) return ALERT_RED;
  return yellow ? ALERT_YELLOW : ALERT_NONE;
}
