#pragma once
#include <Arduino.h>
#include <vector>

// Стан тривоги для своєї громади. Два джерела на вибір (налаштування "Джерело тривог"):
//  - alerts.in.ua    — один запит повертає готовий стан громади;
//  - ukrainealarm.com — список усіх активних тривог; годинник сам перевіряє громаду,
//                       її район і область, а решту області — для "тривоги в області".
enum AlertLevel {
  ALERT_UNKNOWN,   // ще не отримано / помилка
  ALERT_NONE,      // тривоги немає
  ALERT_YELLOW,    // alerts.in.ua: загроза; ukrainealarm: тривога в іншій частині області
  ALERT_RED        // тривога в громаді (або оголошена на весь район/область)
};

// Тип тривоги (ukrainealarm розрізняє; alerts.in.ua — завжди повітряна)
enum AlertKind { KIND_AIR, KIND_ARTILLERY, KIND_URBAN, KIND_CHEMICAL, KIND_NUCLEAR };

enum AlertError { ALERT_OK, ALERT_NO_TOKEN, ALERT_BAD_TOKEN, ALERT_RATE_LIMIT, ALERT_NET_ERROR,
                  ALERT_BAD_REGION };

// ---- alerts.in.ua ----
// uid — ідентифікатор локації (1473 = м. Черкаси та громада)
AlertLevel fetchAlert(const char* token, int uid, AlertError& err);

// Тип загрози (БпЛА, балістика, КАБи…) з /v1/alerts/active.json — для підпису.
// Береться з тривог, оголошених на громаду, її район або область, рівня lvl.
// out — короткий підпис ("БпЛА") або порожній рядок, якщо тип невідомий.
bool fetchThreat(const char* token, int community, int raion, int oblast, AlertLevel lvl,
                 char* out, size_t n, AlertError& err);

// ---- ukrainealarm.com ----
// Де знаходиться громада: її район, область і всі ID цієї області (для "тривоги в області").
// Береться один раз з /api/v3/regions і зберігається в памʼяті годинника.
struct UaRegion {
  int community = 0, district = 0, state = 0;
  std::vector<uint16_t> oblast;   // усі райони й громади області
};

bool uaRegionLoadCached(int community, UaRegion& r);              // з NVS; false — треба завантажити
bool uaRegionFetch(const char* token, int community, UaRegion& r, AlertError& err);
AlertLevel uaFetchAlert(const char* token, const UaRegion& r, AlertKind& kind, AlertError& err);
