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

// Зарядка. Годинник бачить, що до зарядної плати підключено USB, через другий дільник:
// VBUS зарядної плати (5 В) ── 100k ──┬── 150k (або 2×100k) ── GND
//                                     └── GPIO5
enum ChargeState { CHG_NONE, CHG_CHARGING, CHG_FULL };
ChargeState batteryCharge();

bool usbSenseWired();        // true — дільник на GPIO5 є (PIN_USB >= 0), живлення від мережі видно точно
bool externalPower();        // є 5 В від USB-зарядки (тобто є світло)
