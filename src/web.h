#pragma once

// Сторінка налаштувань у домашній мережі: http://smartclock.local або http://<IP>
void webBegin();
void webLoop();     // викликати в loop()

// Реалізовані в main.cpp — веб-сторінка повідомляє годинник про зміни
void onSettingsChanged(bool locationChanged);
void playChime(int volume);
void testAlert(int kind);   // тестове сповіщення: 2 — тривога, 1 — загроза, 0 — відбій