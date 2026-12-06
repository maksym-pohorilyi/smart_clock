#pragma once
#include <Arduino.h>

// Вимір напруги 18650 через дільник 100k/100k на GPIO0.
// BAT+ ── 100k ──┬── 100k ── GND
//                └── GPIO0
// (мінус батареї — на GND плати)

void  batteryBegin();
void  batteryUpdate();       // викликати в loop(); сама міряє раз на 2 с
bool  batteryPresent();      // false — батарея не підключена (напруга < 2.5 В)
float batteryVolts();        // згладжена напруга, В
int   batteryPercent();      // 0..100, орієнтовно — за типовою кривою розряду Li-ion
