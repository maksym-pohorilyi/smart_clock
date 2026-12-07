#pragma once
#include <Arduino.h>

// Одна точка прогнозу по годинах
struct WeatherHour {
  char  label[6];   // "15:00"
  float temp;
  int   code;       // код погоди WMO
  int   pop;        // ймовірність опадів, %
  bool  isDay;
};

struct WeatherData {
  bool  ok = false;
  // Зараз
  float nowTemp;
  float nowFeels;   // "відчувається як"
  int   nowCode;
  bool  nowIsDay;
  // 3 точки: найближча повна година, далі з кроком settings.forecastStep годин
  WeatherHour hours[3];
  // Завтра
  float tomMin, tomMax;
  int   tomCode;
  int   tomPop;
};

// Завантажує погоду з Open-Meteo. true — успішно, дані в out.
bool fetchWeather(float lat, float lon, WeatherData& out);

// Короткий опис українською за кодом WMO
const char* weatherText(int code);
