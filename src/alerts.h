#pragma once
#include <Arduino.h>

// Стан тривоги для однієї локації (громада/район/область) з API alerts.in.ua
enum AlertLevel {
  ALERT_UNKNOWN,   // ще не отримано / помилка
  ALERT_NONE,      // N — тривоги немає
  ALERT_YELLOW,    // Y — жовта (попередня) загроза
  ALERT_RED        // R (або A) — повітряна тривога
};

enum AlertError { ALERT_OK, ALERT_NO_TOKEN, ALERT_BAD_TOKEN, ALERT_RATE_LIMIT, ALERT_NET_ERROR };

// uid — ідентифікатор локації з повного списку alerts.in.ua (1473 = м. Черкаси та громада)
AlertLevel fetchAlert(const char* token, int uid, AlertError& err);