#include "led.h"
#include "config.h"
#include "charscreens.h"   // isColorSpray()
#include <Arduino.h>
#define FASTLED_INTERNAL   // silence FastLED's pragma version banner
#include <FastLED.h>

// Onboard WS2812 (single LED, GPIO 21) driven by FastLED's RMT controller. We do NOT use
// M5.Led here: M5Unified's addressable-LED RMT driver only has a real implementation for
// ESP-IDF 5.x (M5UNIFIED_RMT_VERSION 2); on this Arduino core (ESP-IDF 4.x) it's an empty
// stub that always fails init -> the LED stayed dark. The core neopixelWrite() lit it but
// wouldn't hold a steady color. FastLED's controller latches/holds cleanly, so a static
// color is written once.

static CRGB g_led[1];

// ── Custom color palette (modes 2..) ────────────────────────────────────────────
struct LedColor { const char* name; uint8_t r, g, b; };
static const LedColor CUSTOM[] = {
    { "Red",    255,   0,   0 },
    { "Orange", 255, 110,   0 },
    { "Yellow", 255, 220,   0 },
    { "Green",    0, 220,  40 },
    { "Cyan",     0, 210, 210 },
    { "Blue",    30,  90, 255 },
    { "Purple", 170,   0, 255 },
    { "White",  255, 255, 255 },
};
static const int CUSTOM_N = (int)(sizeof(CUSTOM) / sizeof(CUSTOM[0]));

// Modes: 0=Off, 1=Theme, 2..(2+CUSTOM_N-1)=custom colors
int ledModeCount() { return 2 + CUSTOM_N; }

const char* ledModeLabel(int mode) {
    if (mode <= 0) return "Off";
    if (mode == 1) return "Theme";
    return CUSTOM[(mode - 2) % CUSTOM_N].name;
}

// Overall brightness cap (a single onboard LED at full white is harsh). Applied globally
// by FastLED, so the task passes full-range 0-255 colors.
static constexpr uint8_t LED_BRIGHT = 140;

static void rgb565to888(uint16_t c, uint8_t& r, uint8_t& g, uint8_t& b) {
    r = (uint8_t)(((c >> 11) & 0x1F) * 255 / 31);
    g = (uint8_t)(((c >> 5)  & 0x3F) * 255 / 63);
    b = (uint8_t)(( c        & 0x1F) * 255 / 31);
}

uint16_t ledModeSwatch565(int mode) {
    if (mode <= 0) return 0;          // Off — caller shows nothing
    if (mode == 1) return C_GOLD;     // Theme (rainbow handled by caller under Color Spray)
    const LedColor& c = CUSTOM[(mode - 2) % CUSTOM_N];
    return (uint16_t)(((c.r & 0xF8) << 8) | ((c.g & 0xFC) << 3) | (c.b >> 3));
}

static volatile bool g_onTitle = false;
void ledSetTitle(bool on) { g_onTitle = on; }

// Continuous refresh: dithering is disabled, so each show() writes the exact color. We refresh
// fast (~200Hz) so it stays steady whether or not the LED self-holds; the title flame just
// wobbles its brightness on a ~22Hz cadence on top of the same fast refresh.
static void ledTask(void*) {
    unsigned long lastFlame = 0;
    uint8_t fr = 0, fg = 0, fb = 0;
    for (;;) {
        uint8_t r = 0, g = 0, b = 0;
        if (g_onTitle) {
            if (millis() - lastFlame > 45) {   // ~22Hz flame flicker
                int lv = 150 + (int)random(0, 106);
                fr = (uint8_t)lv; fg = (uint8_t)(lv * 70 / 255); fb = 0;   // deep orange
                lastFlame = millis();
            }
            r = fr; g = fg; b = fb;
        } else if (ledMode <= 0) {
            r = g = b = 0;
        } else if (ledMode == 1) {
            rgb565to888(C_GOLD, r, g, b);   // Theme mode: mirror the live accent color
        } else {
            const LedColor& c = CUSTOM[(ledMode - 2) % CUSTOM_N];
            r = c.r; g = c.g; b = c.b;
        }
        g_led[0] = CRGB(r, g, b);
        FastLED.show();
        vTaskDelay(pdMS_TO_TICKS(5));   // ~200Hz
    }
}

void ledBegin() {
    FastLED.addLeds<WS2812B, LED_PIN, GRB>(g_led, 1);
    FastLED.setCorrection(UncorrectedColor);   // raw colors, no temperature shift
    FastLED.setDither(DISABLE_DITHER);          // CRITICAL: dithering at brightness<255 caused
                                                // the "lights once then off" / flicker behavior
    FastLED.setBrightness(LED_BRIGHT);
    g_led[0] = CRGB::Black;
    FastLED.show();
    // Pin core 0 (Arduino loop runs on core 1) so LED refresh never stutters the UI.
    xTaskCreatePinnedToCore(ledTask, "led", 4096, nullptr, 1, nullptr, 0);
}
