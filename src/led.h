#pragma once
#include "alerts.h"

// Адресні світлодіоди WS2812B (кільце на 12 для тестів або один діод у корпусі).
// Підключення: 5V -> 5V, GND -> GND, DIN -> GPIO20 (бажано через резистор 220–470 Ом)

void ledBegin();
void ledAlert(AlertLevel lvl, bool night);   // почати блимання кольором стану на 10 с
void ledLoop();                              // викликати в loop()
void ledOff();
