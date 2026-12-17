#include "settings.h"
#include <Preferences.h>

// Місто за замовчуванням до першого збереження налаштувань — Київ
#define WEATHER_LAT 50.4501
#define WEATHER_LON 30.5234

Settings settings;
static Preferences prefs;

bool wifiCredsLoad(WifiCreds& c) {
  prefs.begin("wifi", true);
  String s = prefs.getString("ssid", ""), p = prefs.getString("pass", "");
  prefs.end();
  strlcpy(c.ssid, s.c_str(), sizeof(c.ssid));
  strlcpy(c.pass, p.c_str(), sizeof(c.pass));
  return c.ssid[0] != 0;
}

void wifiCredsSave(const char* ssid, const char* pass) {
  prefs.begin("wifi", false);
  prefs.putString("ssid", ssid);
  prefs.putString("pass", pass);
  prefs.end();
}

void wifiCredsClear() {
  prefs.begin("wifi", false);
  prefs.clear();
  prefs.end();
}

void settingsLoad() {
  prefs.begin("clock", true);   // true = тільки читання
  String city = prefs.getString("city", "");
  strlcpy(settings.city, city.c_str(), sizeof(settings.city));
  settings.lat         = prefs.getFloat("lat", WEATHER_LAT);
  settings.lon         = prefs.getFloat("lon", WEATHER_LON);
  for (int i = 0; i < 7; i++) { settings.nightUntil[i] = 7; settings.nightFrom[i] = 22; }
  prefs.getBytes("nUntil2", settings.nightUntil, 7);   // якщо ще не збережено — лишаються 7 і 22
  prefs.getBytes("nFrom2", settings.nightFrom, 7);
  settings.chimeDays   = prefs.getUChar("chDays", 0x7F);   // за замовчуванням усі дні
  settings.chimeVolume = prefs.getInt("vol", 3);
  settings.popMin      = prefs.getInt("popMin", 20);
  settings.forecastStep = prefs.getInt("fcStep", 3);
  settings.dayPalette  = prefs.getInt("dayPal", 2);
  settings.randOffset  = prefs.getInt("randOff", 0);
  settings.hasMyPalette = prefs.getBytes("myPal", settings.myPalette, sizeof(settings.myPalette)) == sizeof(settings.myPalette);
  settings.alertsOn    = prefs.getBool("alOn", true);
  String tok = prefs.getString("alTok", "");
  strlcpy(settings.alertToken, tok.c_str(), sizeof(settings.alertToken));
  settings.alertSource = prefs.getInt("alSrc", 0);
  String uat = prefs.getString("uaTok", "");
  strlcpy(settings.uaToken, uat.c_str(), sizeof(settings.uaToken));
  settings.locUid      = prefs.getInt("locUid", 1473);   // м. Черкаси та Черкаська громада
  settings.raionUid    = prefs.getInt("raUid", 152);     // Черкаський район
  settings.oblastUid   = prefs.getInt("obUid", 24);      // Черкаська область
  String ln = prefs.getString("locName", "м. Черкаси");
  strlcpy(settings.locName, ln.c_str(), sizeof(settings.locName));
  settings.alertSoundNight = prefs.getBool("alNight", true);
  settings.ledOn       = prefs.getBool("ledOn", true);
  strlcpy(settings.outQueue, prefs.getString("outQ", "").c_str(), sizeof(settings.outQueue));
  settings.tgOn = prefs.getBool("tgOn", false);
  strlcpy(settings.tgToken, prefs.getString("tgTok", "").c_str(), sizeof(settings.tgToken));
  strlcpy(settings.tgChat, prefs.getString("tgChat", "").c_str(), sizeof(settings.tgChat));
  String op = prefs.getString("otaPass", "");
  strlcpy(settings.otaPass, op.c_str(), sizeof(settings.otaPass));
  prefs.end();
}

void settingsSave() {
  prefs.begin("clock", false);
  prefs.putString("city", settings.city);
  prefs.putFloat("lat", settings.lat);
  prefs.putFloat("lon", settings.lon);
  prefs.putBytes("nUntil2", settings.nightUntil, 7);
  prefs.putBytes("nFrom2", settings.nightFrom, 7);
  prefs.putUChar("chDays", settings.chimeDays);
  prefs.putInt("vol", settings.chimeVolume);
  prefs.putInt("popMin", settings.popMin);
  prefs.putInt("fcStep", settings.forecastStep);
  prefs.putInt("dayPal", settings.dayPalette);
  prefs.putInt("randOff", settings.randOffset);
  if (settings.hasMyPalette) prefs.putBytes("myPal", settings.myPalette, sizeof(settings.myPalette));
  prefs.putBool("alOn", settings.alertsOn);
  prefs.putString("alTok", settings.alertToken);
  prefs.putInt("alSrc", settings.alertSource);
  prefs.putString("uaTok", settings.uaToken);
  prefs.putInt("locUid", settings.locUid);
  prefs.putInt("raUid", settings.raionUid);
  prefs.putInt("obUid", settings.oblastUid);
  prefs.putString("locName", settings.locName);
  prefs.putBool("alNight", settings.alertSoundNight);
  prefs.putBool("ledOn", settings.ledOn);
  prefs.putString("otaPass", settings.otaPass);
  prefs.putString("outQ", settings.outQueue);
  prefs.putBool("tgOn", settings.tgOn);
  prefs.putString("tgTok", settings.tgToken);
  prefs.putString("tgChat", settings.tgChat);
  prefs.end();
}
