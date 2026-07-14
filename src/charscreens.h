#pragma once
#include <Arduino.h>
void applySettings();       // load /settings.json and set C_GOLD; call once in setup()
void rememberLastCharacter(const char* path); // persist auto-load target in /settings.json
void updateRainbowAccent(); // update C_GOLD if Color Spray theme is active
bool isColorSpray();
void drawRainbowString(int x, int y, const char* str, uint8_t size);
void drawRainbowLine(int x0, int y, int x1);
void settingsPage();
void titlePage();
void charMenuPage();
