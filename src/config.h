#pragma once
#include <M5Cardputer.h>
#include <SPI.h>
#include <SD.h>

// SD SPI
constexpr int SD_SCK_PIN  = 40;
constexpr int SD_MISO_PIN = 39;
constexpr int SD_MOSI_PIN = 14;
constexpr int SD_CS_PIN   = 12;

// Display (landscape, setRotation(1))
constexpr int DISP_W = 240;
constexpr int DISP_H = 135;

// Colors — C_GOLD is mutable (theme changes at runtime)
extern uint16_t C_GOLD;

// False when SD.begin() failed at boot — titlePage skips the character gate
// so the dice roller stays usable without a card.
extern bool sdAvailable;

// Arrow codes for key hints — CP437 positions 0x18-0x1B. Use these
// (string-literal concatenation: AR_UD " nav") instead of ^/v/</> in
// footer/hint text, and draw the string with drawHintText() below:
// LovyanGFX's Font0 renderer skips codes < 0x20, so plain drawString
// renders them BLANK. drawHintText draws them as vector arrows instead.
#define AR_UP    "\x18"
#define AR_DOWN  "\x19"
#define AR_RIGHT "\x1a"
#define AR_LEFT  "\x1b"
#define AR_UD    AR_UP  AR_DOWN    // up-down pair
#define AR_LR    AR_LEFT AR_RIGHT  // left-right pair

// Size-1 hint-string renderer. Arrow codes become little filled-triangle
// arrows (drawn in the current text color, fitted to the 6x8 Font0 cell);
// every other character falls through to drawString. Top-left datum, same
// 6px advance as drawString, so it's a drop-in swap for hint lines.
inline void drawHintText(int x, int y, const char* s) {
    auto& d = M5Cardputer.Display;
    d.setTextSize(1);
    uint32_t col = d.getTextStyle().fore_rgb888;
    char one[2] = { 0, 0 };
    for (; *s; s++, x += 6) {
        switch ((unsigned char)*s) {
            case 0x18:  // up arrow: head on top, stem below
                d.fillTriangle(x, y + 3, x + 4, y + 3, x + 2, y, col);
                d.drawFastVLine(x + 2, y + 4, 3, col);
                break;
            case 0x19:  // down arrow
                d.drawFastVLine(x + 2, y, 3, col);
                d.fillTriangle(x, y + 3, x + 4, y + 3, x + 2, y + 6, col);
                break;
            case 0x1a:  // right arrow
                d.drawFastHLine(x, y + 3, 3, col);
                d.fillTriangle(x + 2, y + 1, x + 2, y + 5, x + 4, y + 3, col);
                break;
            case 0x1b:  // left arrow
                d.fillTriangle(x + 2, y + 1, x + 2, y + 5, x, y + 3, col);
                d.drawFastHLine(x + 2, y + 3, 3, col);
                break;
            default:
                one[0] = *s;
                d.drawString(one, x, y);
        }
    }
}

// Sound — toggled in Settings, persisted to /settings.json
extern bool keySoundEnabled;
extern bool diceSoundEnabled;
extern int  speakerVolume;    // 1–10, maps to 25–250

// RGB LED — StampS3A onboard WS2812 (single addressable LED), driven by neopixelWrite().
constexpr int LED_PIN = 21;
extern int ledMode;           // 0=Off, 1=Theme(accent/rainbow), 2+=custom color; see led.h

// Thonky two-stage mechanical keyboard click: short mid transient + deep,
// longer thunk body (was 2500Hz/160Hz — retuned lower for a fuller "thock").
// Waits for the first tone to actually finish (isPlaying check) so the async
// speaker buffer doesn't drop the second stage.
inline void playClick() {
    if (!keySoundEnabled) return;
    M5Cardputer.Speaker.tone(1200, 4);
    unsigned long t = millis();
    while (M5Cardputer.Speaker.isPlaying() && millis() - t < 15) {}
    M5Cardputer.Speaker.tone(110, 26);
}

// Plain tone for dice chimes (does not check keySoundEnabled — callers check diceSoundEnabled).
inline void playTone(uint16_t freq, uint32_t ms = 60) {
    M5Cardputer.Speaker.tone(freq, ms);
}
constexpr uint16_t C_BG   = TFT_BLACK;
constexpr uint16_t C_TEXT = TFT_WHITE;
constexpr uint16_t C_HINT = TFT_DARKGREY;

// Consume any keys held over from a previous page before starting a new event loop.
// Call this at the top of every page entry point.
inline void drainKeyboard() {
    do { M5Cardputer.update(); } while (M5Cardputer.Keyboard.isPressed());
}
