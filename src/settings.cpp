#include "settings.h"
#include <Preferences.h>

#if __has_include("secrets.h")
  #include "secrets.h"
#endif
// Координати за замовчуванням: з secrets.h, якщо є, інакше Київ
#ifndef WEATHER_LAT
  #define WEATHER_LAT 50.4501
#endif
#ifndef WEATHER_LON
  #define WEATHER_LON 30.5234
#endif

Settings settings;
static Preferences prefs;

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
  settings.dayPalette  = prefs.getInt("dayPal", 2);
  settings.randOffset  = prefs.getInt("randOff", 0);
  settings.hasMyPalette = prefs.getBytes("myPal", settings.myPalette, sizeof(settings.myPalette)) == sizeof(settings.myPalette);
  settings.alertsOn    = prefs.getBool("alOn", true);
  String tok = prefs.getString("alTok", "");
  strlcpy(settings.alertToken, tok.c_str(), sizeof(settings.alertToken));
  settings.locUid      = prefs.getInt("locUid", 1473);   // м. Черкаси та Черкаська громада
  String ln = prefs.getString("locName", "м. Черкаси");
  strlcpy(settings.locName, ln.c_str(), sizeof(settings.locName));
  settings.alertSoundNight = prefs.getBool("alNight", true);
  settings.ledOn       = prefs.getBool("ledOn", true);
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
  prefs.putInt("dayPal", settings.dayPalette);
  prefs.putInt("randOff", settings.randOffset);
  if (settings.hasMyPalette) prefs.putBytes("myPal", settings.myPalette, sizeof(settings.myPalette));
  prefs.putBool("alOn", settings.alertsOn);
  prefs.putString("alTok", settings.alertToken);
  prefs.putInt("locUid", settings.locUid);
  prefs.putString("locName", settings.locName);
  prefs.putBool("alNight", settings.alertSoundNight);
  prefs.putBool("ledOn", settings.ledOn);
  prefs.end();
}
