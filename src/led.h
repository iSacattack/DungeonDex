#pragma once
#include <stdint.h>

// StampS3A onboard RGB LED. A background FreeRTOS task continuously drives the LED
// from shared state (ledMode in config.h, the active theme color, and a title flag),
// so animation (rainbow / torch flicker) runs independently of the blocking UI loops.

void ledBegin();             // init pin + start the update task; call once after applySettings()
void ledSetTitle(bool on);   // true = orange torch flicker (matches title-screen torches)

int  ledModeCount();                 // total selectable modes (Off, Theme, + custom colors)
const char* ledModeLabel(int mode);  // display name for a mode
uint16_t ledModeSwatch565(int mode); // RGB565 swatch for the Settings preview (0 = Off/none)
