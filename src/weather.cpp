#include "weather.h"
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <time.h>
#include "settings.h"

const char* weatherText(int code) {
  if (code == 0)  return "Ясно";
  if (code <= 2)  return "Мінливо";
  if (code == 3)  return "Хмарно";
  if (code <= 48) return "Туман";
  if (code <= 57) return "Мряка";
  if (code <= 67) return "Дощ";
  if (code <= 77) return "Сніг";
  if (code <= 82) return "Злива";
  if (code <= 86) return "Снігопад";
  return "Гроза";
}

bool fetchWeather(float lat, float lon, WeatherData& out) {
  char url[400];
  snprintf(url, sizeof(url),
    "http://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
    "&current=temperature_2m,apparent_temperature,weather_code,is_day"
    "&hourly=temperature_2m,weather_code,precipitation_probability,is_day"
    "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max"
    "&timezone=Europe%%2FKyiv&forecast_days=2",
    lat, lon);

  HTTPClient http;
  http.setTimeout(10000);
  http.begin(url);
  int status = http.GET();
  if (status != 200) {
    Serial.printf("Погода: помилка HTTP %d\n", status);
    http.end();
    return false;
  }
  String body = http.getString();
  http.end();

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, body);
  if (err) {
    Serial.printf("Погода: не розібрав JSON (%s)\n", err.c_str());
    return false;
  }

  out.nowTemp  = doc["current"]["temperature_2m"];
  out.nowFeels = doc["current"]["apparent_temperature"];
  out.nowCode  = doc["current"]["weather_code"];
  out.nowIsDay = doc["current"]["is_day"].as<int>() == 1;

  // Перша година прогнозу — найближча повна година після поточного часу
  tm t;
  if (!getLocalTime(&t, 0)) return false;
  char nowStr[20];
  strftime(nowStr, sizeof(nowStr), "%Y-%m-%dT%H:%M", &t);

  JsonArray times = doc["hourly"]["time"];
  int first = -1;
  for (size_t i = 0; i < times.size(); i++) {
    if (strcmp(times[i].as<const char*>(), nowStr) > 0) { first = i; break; }
  }
  if (first < 0) {
    Serial.println("Погода: не знайшов найближчу годину");
    return false;
  }

  int step = constrain(settings.forecastStep, 1, 3);
  for (int k = 0; k < 3; k++) {
    int i = first + k * step;
    WeatherHour& h = out.hours[k];
    const char* ts = times[i] | "";
    snprintf(h.label, sizeof(h.label), "%.5s", strlen(ts) >= 16 ? ts + 11 : "--:--");
    h.temp  = doc["hourly"]["temperature_2m"][i];
    h.code  = doc["hourly"]["weather_code"][i];
    h.pop   = doc["hourly"]["precipitation_probability"][i] | 0;
    h.isDay = doc["hourly"]["is_day"][i].as<int>() == 1;
  }

  out.tomMin  = doc["daily"]["temperature_2m_min"][1];
  out.tomMax  = doc["daily"]["temperature_2m_max"][1];
  out.tomCode = doc["daily"]["weather_code"][1];
  out.tomPop  = doc["daily"]["precipitation_probability_max"][1] | 0;

  out.ok = true;
  Serial.printf("Погода OK: зараз %.1f° (%s), завтра %.0f…%.0f°\n",
                out.nowTemp, weatherText(out.nowCode), out.tomMin, out.tomMax);
  return true;
}
