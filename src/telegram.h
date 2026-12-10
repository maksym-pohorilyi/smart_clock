#pragma once
#include <Arduino.h>

// Надсилає повідомлення через Telegram Bot API в один чат. true — Telegram відповів 200.
bool tgSend(const char* token, const char* chat, const String& text);
// Те саме, але в кілька чатів через кому ("123, 456"). Повертає маску тих, кому НЕ вдалося надіслати.
// only — маска, кому слати (за замовчуванням усім).
uint8_t tgSendAll(const char* token, const char* chats, const String& text, uint8_t only = 0xFF);

// Стежить, чи є світло (5 В від USB-зарядки), і пише в Telegram, коли воно зникає або зʼявляється.
// Викликати в loop().
void powerMonitorLoop();
// Стан для сторінки налаштувань: "є", "немає" або "невідомо"
const char* powerStateText();
