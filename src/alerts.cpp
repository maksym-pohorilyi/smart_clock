#include "alerts.h"
#include <WiFiClientSecure.h>
#include <HTTPClient.h>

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
    err = (status == 401) ? ALERT_BAD_TOKEN : (status == 429) ? ALERT_RATE_LIMIT : ALERT_NET_ERROR;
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