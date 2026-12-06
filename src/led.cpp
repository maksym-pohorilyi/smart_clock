#include "led.h"
#include "settings.h"
#include <Adafruit_NeoPixel.h>

const int LED_PIN   = 20;
const int LED_COUNT = 12;   // кільце на макетці; для одного діода в корпусі постав 1

// Яскравість з 255. Обмежена навмисно: 12 діодів на повну білу — до ~0,7 А
const uint8_t BRIGHT_DAY   = 90;
const uint8_t BRIGHT_NIGHT = 15;
const uint32_t LED_DURATION_MS = 3000;   // скільки блимає світлодіод, мс

static Adafruit_NeoPixel strip(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);
static uint32_t blinkUntil = 0;
static uint32_t blinkColor = 0;
static bool isOn = false;

static void fill(uint32_t color) {
  for (int i = 0; i < LED_COUNT; i++) strip.setPixelColor(i, color);
  strip.show();
}

void ledBegin() {
  strip.begin();
  strip.setBrightness(BRIGHT_DAY);
  // Самоперевірка при старті: червоний, зелений, синій по 0,4 с, потім вимкнено.
  // Якщо кольори не ті або діоди не реагують — проблема в сигналі/підключенні
  const uint32_t test[3] = {strip.Color(255, 0, 0), strip.Color(0, 255, 0), strip.Color(0, 0, 255)};
  for (uint32_t c : test) { fill(c); delay(400); }
  strip.clear();
  strip.show();
}

void ledOff() {
  blinkUntil = 0;
  isOn = false;
  strip.clear();
  strip.show();
}

void ledAlert(AlertLevel lvl, bool night) {
  if (!settings.ledOn) return;
  strip.setBrightness(night ? BRIGHT_NIGHT : BRIGHT_DAY);
  blinkColor = lvl == ALERT_RED    ? strip.Color(255, 0, 0)
             : lvl == ALERT_YELLOW ? strip.Color(255, 150, 0)
                                   : strip.Color(0, 255, 0);
  blinkUntil = millis() + LED_DURATION_MS;
  isOn = false;
}

void ledLoop() {
  if (!blinkUntil) return;
  if (millis() >= blinkUntil) { ledOff(); return; }
  bool on = (millis() / 150) % 2 == 0;   // швидке блимання: 0,15 с світить, 0,15 с ні
  if (on != isOn) {
    isOn = on;
    fill(on ? blinkColor : 0);
  }
}
