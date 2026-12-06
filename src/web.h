#pragma once
#include <Arduino.h>

// Сторінка налаштувань у домашній мережі: http://smartclock.local або http://<IP>
void webBegin();
void webLoop();     // викликати в loop()

// Режим першого налаштування: власна мережа годинника + сторінка вибору WiFi
void webBeginPortal();
bool webPortalSubmitted(String& ssid, String& pass);   // true один раз після "Підключити"
void webSetPortalStatus(const String& status);         // "idle" / "connecting" / "ok:<IP>" / "fail"

// Реалізовані в main.cpp — веб-сторінка повідомляє годинник про зміни
void onSettingsChanged(bool locationChanged);
void playChime(int volume);
void keepRandomPalette();   // зберегти поточну випадкову палітру як "Мою"
void testAlert(int kind);

// Екран оновлення прошивки (реалізовані в main.cpp; спільні для PlatformIO і завантаження зі сторінки)
void otaScreenStart();
void otaScreenProgress(int percent);
void otaScreenEnd(bool ok, const char* error);   // тестове сповіщення: 2 — тривога, 1 — загроза, 0 — відбій
