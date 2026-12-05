// ============================================
//  Напів-розумний годинник — крок 1
//  Перевірка екрана GMT020-02 (ST7789, 240x320)
// ============================================
#include <Arduino.h>
#include <TFT_eSPI.h>

TFT_eSPI tft;

// Показує суцільний колір з підписом — щоб перевірити, що кольори не переплутані
void showColor(uint16_t bg, uint16_t fg, const char* name) {
  tft.fillScreen(bg);
  tft.setTextColor(fg, bg);
  tft.setTextDatum(MC_DATUM);
  tft.drawString(name, tft.width() / 2, tft.height() / 2, 4);
  Serial.printf("Колір: %s\n", name);
  delay(1200);
}

// Рамка по краю + кутові мітки: якщо щось обрізано або з'їхало — буде видно одразу
void showFrame() {
  tft.fillScreen(TFT_BLACK);
  tft.drawRect(0, 0, tft.width(), tft.height(), TFT_WHITE);
  tft.fillRect(0, 0, 12, 12, TFT_RED);                                   // лівий верхній
  tft.fillRect(tft.width() - 12, 0, 12, 12, TFT_GREEN);                  // правий верхній
  tft.fillRect(0, tft.height() - 12, 12, 12, TFT_BLUE);                  // лівий нижній
  tft.fillRect(tft.width() - 12, tft.height() - 12, 12, 12, TFT_YELLOW); // правий нижній
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextDatum(MC_DATUM);
  tft.drawString("320 x 240", tft.width() / 2, tft.height() / 2 - 14, 4);
  tft.drawString("R G / B Y", tft.width() / 2, tft.height() / 2 + 14, 2);
  Serial.println("Рамка: кути червоний, зелений, синій, жовтий");
  delay(3000);
}

// Експеримент: яскравість через регістри ST7789 (0x53 / 0x51).
// На цьому модулі підсвітка, найімовірніше, на це не реагує — перевіряємо.
void testBrightnessRegister() {
  tft.fillScreen(TFT_WHITE);
  tft.setTextColor(TFT_BLACK, TFT_WHITE);
  tft.setTextDatum(MC_DATUM);
  tft.drawString("Test yaskravosti", tft.width() / 2, tft.height() / 2, 4);
  Serial.println("Тест яскравості через регістр: дивись, чи тьмяніє екран");

  tft.writecommand(0x53);   // WRCTRLD: увімкнути керування яскравістю
  tft.writedata(0x24);
  const uint8_t levels[] = {255, 128, 32, 0, 255};
  for (uint8_t lvl : levels) {
    tft.writecommand(0x51); // WRDISBV: рівень яскравості
    tft.writedata(lvl);
    Serial.printf("  рівень %u\n", lvl);
    delay(1500);
  }
}

// Заготовка головного екрана: великі цифри + дата
void showClockDraft(uint32_t secs) {
  static uint32_t lastShown = UINT32_MAX;
  if (secs == lastShown) return;
  lastShown = secs;

  char buf[8];
  snprintf(buf, sizeof(buf), "%02lu:%02lu", (secs / 60) % 100, secs % 60);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextDatum(MC_DATUM);
  tft.drawString(buf, tft.width() / 2, 105, 7);   // шрифт 7 — "семисегментний"
}

void setup() {
  Serial.begin(115200);
  delay(800);
  Serial.println("\n=== Годинник: крок 1, тест екрана ===");
  Serial.printf("Піни: SCLK=%d MOSI=%d CS=%d DC=%d RST=%d\n",
                TFT_SCLK, TFT_MOSI, TFT_CS, TFT_DC, TFT_RST);

  tft.init();
  tft.setRotation(1);   // горизонтально, 320x240
  Serial.printf("Екран: %d x %d\n", tft.width(), tft.height());

  showColor(TFT_RED,   TFT_WHITE, "CHERVONYI");
  showColor(TFT_GREEN, TFT_BLACK, "ZELENYI");
  showColor(TFT_BLUE,  TFT_WHITE, "SYNIY");
  showColor(TFT_WHITE, TFT_BLACK, "BILYI");
  showFrame();
  testBrightnessRegister();

  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
  tft.setTextDatum(MC_DATUM);
  tft.drawString("lichylnyk z momentu startu", tft.width() / 2, 170, 2);
  Serial.println("Готово. Далі — лічильник хв:сек на екрані");
}

void loop() {
  showClockDraft(millis() / 1000);
  delay(50);
}