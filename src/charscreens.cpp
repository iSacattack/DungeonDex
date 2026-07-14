#include "config.h"
#include "charscreens.h"
#include "character.h"
#include "dice.h"
#include "led.h"
#include "fraktur_font.h"
#include <SD.h>
#include <ArduinoJson.h>

// ── Theme system ──────────────────────────────────────────────────────────────

// C_GOLD is declared extern in config.h; defined here so all files share one instance.
uint16_t C_GOLD = 0xFEA0; // default: proper gold RGB(248,212,0) — overwritten by applySettings()
bool sdAvailable = true;  // cleared in setup() if SD.begin() fails

// Sound globals declared extern in config.h; defined here.
bool keySoundEnabled  = true;
bool diceSoundEnabled = true;
int  speakerVolume    = 5;   // 1–10

// LED mode declared extern in config.h; defined here. 1 = Theme (default).
int  ledMode = 1;

struct ThemeEntry { const char* name; uint16_t color; };
static constexpr ThemeEntry THEMES[] = {
    { "Gold",           0xFEA0 },  // RGB(248,212,  0)
    { "Silver",         0xC618 },  // RGB(192,192,192)
    { "Crimson",        0xD8A7 },  // RGB(216, 20, 56)
    { "Emerald",        0x3660 },  // RGB( 48,204,  0)
    { "Sapphire",       0x3C5F },  // RGB( 56,136,248)
    { "Amethyst",       0xCB3F },  // RGB(200,100,248)
    { "Ice Knife",      0xA6FF },  // RGB(160,220,248)
    { "Eldritch Blast", 0xF819 },  // RGB(248,  0,200) — neon hot pink
    { "Wildfire",       0xFBC0 },  // RGB(248,120,  0)
    { "Void Walk",      0xA01F },  // RGB(160,  0,248) — neon purple
    { "Thornwood",      0x4D06 },  // RGB( 72,160, 48)
    { "Celestial",      0xFFD9 },  // RGB(248,248,200)
    { "Bugbear",        0xA2A4 },  // RGB(160, 84, 32) — earthy brown
    { "Color Spray",    0x0000 },  // sentinel — overridden by updateRainbowAccent()
};
static constexpr int THEME_COUNT = 14;

static int currentThemeIdx = 0;
static int brightness = 7; // 1-10, maps to 25-250

// Last-loaded character path, persisted in /settings.json ("lastChar") so the
// title screen can drop straight into the main menu on the next boot.
static char lastCharPath[64] = "";

bool isColorSpray() { return currentThemeIdx == THEME_COUNT - 1; }

static uint16_t hueToRgb565(uint8_t hue) {
    uint8_t r, g, b;
    if (hue < 85) {
        r = 255 - hue * 3; g = hue * 3; b = 0;
    } else if (hue < 170) {
        uint8_t p = hue - 85;
        r = 0; g = 255 - p * 3; b = p * 3;
    } else {
        uint8_t p = hue - 170;
        r = p * 3; g = 0; b = 255 - p * 3;
    }
    return ((uint16_t)(r & 0xF8) << 8) | ((uint16_t)(g & 0xFC) << 3) | (b >> 3);
}

// Draw a string with each character in a different hue across the rainbow.
void drawRainbowString(int x, int y, const char* str, uint8_t size) {
    int len = (int)strlen(str);
    if (len == 0) return;
    int charW = 6 * size;
    for (int i = 0; i < len; i++) {
        uint8_t hue = (uint8_t)((i * 255) / (len > 1 ? len - 1 : 1));
        M5Cardputer.Display.setTextColor(hueToRgb565(hue), C_BG);
        M5Cardputer.Display.setTextSize(size);
        char ch[2] = { str[i], '\0' };
        M5Cardputer.Display.drawString(ch, x + i * charW, y);
    }
}

// Draw a horizontal line as a pixel-by-pixel rainbow gradient.
void drawRainbowLine(int x0, int y, int x1) {
    int w = x1 - x0;
    if (w <= 0) return;
    for (int x = x0; x <= x1; x++) {
        uint8_t hue = (uint8_t)(((x - x0) * 255) / w);
        M5Cardputer.Display.drawPixel(x, y, hueToRgb565(hue));
    }
}

// No-op for non-Color-Spray themes; called from menu/dice draw functions
// to keep a valid C_GOLD for any accent elements not explicitly rainbow-drawn.
void updateRainbowAccent() {
    if (!isColorSpray()) return;
    C_GOLD = hueToRgb565((uint8_t)(millis() / 16));
}

static void applyBrightness() {
    M5Cardputer.Display.setBrightness((uint8_t)(brightness * 25));
}

void applySettings() {
    File f = SD.open("/settings.json", FILE_READ);
    if (!f) { applyBrightness(); return; }
    JsonDocument doc;
    if (!deserializeJson(doc, f)) {
        int ti = doc["theme"] | 0;
        if (ti >= 0 && ti < THEME_COUNT) {
            currentThemeIdx = ti;
            if (ti < THEME_COUNT - 1) C_GOLD = THEMES[ti].color; // Color Spray sets via updateRainbowAccent
        }
        int br = doc["brightness"] | 7;
        if (br >= 1 && br <= 10) brightness = br;
        int sv = doc["volume"] | 5;
        if (sv >= 1 && sv <= 10) speakerVolume = sv;
        keySoundEnabled  = doc["keySound"]  | true;
        diceSoundEnabled = doc["diceSound"] | true;
        int lm = doc["led"] | 1;
        if (lm >= 0 && lm < ledModeCount()) ledMode = lm;
        strlcpy(lastCharPath, doc["lastChar"] | "", sizeof(lastCharPath));
    }
    f.close();
    applyBrightness();
    M5Cardputer.Speaker.setVolume((uint8_t)(speakerVolume * 25));
}

static void saveSettings() {
    File f = SD.open("/settings.json", FILE_WRITE);
    if (!f) return;
    JsonDocument doc;
    doc["theme"]      = currentThemeIdx;
    doc["brightness"] = brightness;
    doc["volume"]     = speakerVolume;
    doc["keySound"]   = keySoundEnabled;
    doc["diceSound"]  = diceSoundEnabled;
    doc["led"]        = ledMode;
    doc["lastChar"]   = lastCharPath;
    serializeJson(doc, f);
    f.close();
}

// Record the character to auto-load on the next boot. Called after every
// successful load/create (charSelectPage, newCharacterWizard).
void rememberLastCharacter(const char* path) {
    if (strcmp(lastCharPath, path) == 0) return;   // no change — skip the SD write
    strlcpy(lastCharPath, path, sizeof(lastCharPath));
    saveSettings();
}

// ─────────────────────────────────────────────────────────────────────────────

static constexpr char KEY_UP   = ';';
static constexpr char KEY_DOWN = '.';

// ── Layout helpers ────────────────────────────────────────────────────────────

static void pageHeader(const char* title, const char* sub = nullptr) {
    updateRainbowAccent();
    M5Cardputer.Display.fillScreen(C_BG);
    M5Cardputer.Display.setTextSize(1);
    if (isColorSpray()) {
        drawRainbowString(4, 6, title, 1);
        drawRainbowLine(0, 27, DISP_W - 1);
    } else {
        M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
        M5Cardputer.Display.drawString(title, 4, 6);
        M5Cardputer.Display.drawLine(0, 27, DISP_W, 27, C_GOLD);
    }
    if (sub && sub[0]) {
        M5Cardputer.Display.setTextColor(C_HINT, C_BG);
        M5Cardputer.Display.drawString(sub, 4, 17);
    }
}

static void pgFooter(const char* msg) {
    M5Cardputer.Display.setTextColor(C_HINT, C_BG);
    drawHintText(4, 122, msg);   // renders AR_* arrow codes as vector arrows
}

static void fmtMod(char* buf, int sz, int mod) {
    if (mod >= 0) snprintf(buf, sz, "+%d", mod);
    else          snprintf(buf, sz, "%d",  mod);
}

// ── Text input helper ─────────────────────────────────────────────────────────

static void drawTextInput(const char* prompt, const char* buf, int len, bool capsOn = false, bool multiline = false, bool wizNav = false) {
    M5Cardputer.Display.fillScreen(C_BG);
    M5Cardputer.Display.setTextSize(1);
    M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
    M5Cardputer.Display.drawString(prompt, 4, 6);
    if (capsOn) {
        M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
        M5Cardputer.Display.drawString("[CAPS]", DISP_W - 40, 6);
    }
    M5Cardputer.Display.drawLine(0, 17, DISP_W, 17, C_GOLD);

    if (multiline) {
        M5Cardputer.Display.setTextColor(C_HINT, C_BG);
        M5Cardputer.Display.drawString("Aa=caps  del=bk  fn=save  opt=cancel", 4, 20);

        // Display buffer: text + cursor block
        char disp[130];
        strlcpy(disp, buf, sizeof(disp) - 1);
        int dlen = (int)strlen(disp);
        disp[dlen] = '_'; disp[dlen + 1] = '\0'; dlen++;

        // Single wrap pass: record start index + visible length of every line.
        // The SAME break logic feeds both layout and rendering, so the bottom-
        // scroll window and the drawn rows can never diverge (the old two-pass
        // version drifted on lines ending in spaces and hid the cursor).
        uint8_t ls[130], ll[130];
        int n = 0, p = 0;
        while (n < 130) {
            ls[n] = (uint8_t)p;
            int rem = dlen - p, show, adv, nl = -1;
            for (int i = 0; i < rem && i < 38; i++)
                if (disp[p + i] == '\n') { nl = i; break; }
            if (nl >= 0)        { show = nl;  adv = nl + 1; }   // consume the newline
            else if (rem <= 38) { show = rem; adv = rem;     }  // last line
            else {
                int brk = 38;
                while (brk > 0 && disp[p + brk - 1] != ' ') brk--;
                if (brk == 0) { show = 38;      adv = 38;  }    // no space: hard cut
                else          { show = brk - 1; adv = brk; }    // break at space, consume it
            }
            ll[n] = (uint8_t)show; n++; p += adv;
            if (p >= dlen) break;
        }

        // Bottom-scroll: render the last 5 lines so the cursor stays visible.
        int start = (n > 5) ? n - 5 : 0;
        M5Cardputer.Display.setTextColor(C_TEXT, C_BG);
        char line[40];
        for (int row = 0; row < 5 && start + row < n; row++) {
            int idx = start + row;
            int c = ll[idx]; if (c > 38) c = 38;
            memcpy(line, disp + ls[idx], c);
            line[c] = '\0';
            M5Cardputer.Display.drawString(line, 4, 30 + row * 16);
        }
    } else {
        M5Cardputer.Display.setTextColor(C_HINT, C_BG);
        M5Cardputer.Display.drawString("Aa=caps lock  del=back  enter=ok", 4, 26);

        // Show text with cursor; left-truncate if too long (keep cursor visible)
        char disp[44];
        if (len <= 36) {
            snprintf(disp, sizeof(disp), "%s_", buf);
        } else {
            snprintf(disp, sizeof(disp), "...%.33s_", buf + len - 33);
        }
        M5Cardputer.Display.setTextColor(C_TEXT, C_BG);
        M5Cardputer.Display.drawString(disp, 4, 55);

        pgFooter(wizNav ? "enter=ok   opt=back   esc=cancel" : "opt=cancel");
    }
}

// buf must hold the starting value (or be empty). Edited in a temp copy —
// only written back if confirmed. Returns true=confirmed, false=cancelled.
// Wizard navigation outcome. Shared inputs (textInput/numInput) and the wizard-only
// pickers return false and set g_wizExit so the step machine knows whether the user
// wanted to step back (opt) or cancel the whole wizard (backtick).
enum WizR { WR_NEXT, WR_BACK, WR_CANCEL };
static WizR g_wizExit = WR_BACK;

static bool textInput(const char* prompt, char* buf, int maxLen,
                      bool multiline = false, bool wizNav = false) {
    drainKeyboard();
    char tmp[128];
    strlcpy(tmp, buf, sizeof(tmp));
    int  len    = strlen(tmp);
    bool capsOn = false;
    drawTextInput(prompt, tmp, len, capsOn, multiline, wizNav);

    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
        auto st = M5Cardputer.Keyboard.keysState();

        if (st.opt) { if (wizNav) g_wizExit = WR_BACK; return false; }
        if (wizNav) for (auto k : st.word) if (k == '`') { g_wizExit = WR_CANCEL; return false; }

        if (multiline) {
            if (st.fn) { strlcpy(buf, tmp, maxLen); return true; }
        } else {
            if (st.enter) { strlcpy(buf, tmp, maxLen); return true; }
        }

        // Aa (shift) pressed alone: word empty, no other modifier active
        if (st.word.empty() && !st.enter && !st.del && !st.opt && !st.fn) {
            capsOn = !capsOn;
            drawTextInput(prompt, tmp, len, capsOn, multiline, wizNav);
            continue;
        }

        bool changed = false;
        if (st.del && len > 0) { tmp[--len] = '\0'; changed = true; }

        if (multiline && st.enter && len < maxLen - 1) {
            tmp[len++] = '\n'; tmp[len] = '\0'; changed = true;
        }

        for (auto k : st.word) {
            if (k >= 32 && k < 127 && len < maxLen - 1) {
                char c = (char)k;
                if (capsOn && c >= 'a' && c <= 'z') c = c - 'a' + 'A';
                tmp[len++] = c;
                tmp[len]   = '\0';
                changed = true;
            }
        }
        if (changed) drawTextInput(prompt, tmp, len, capsOn, multiline, wizNav);
    }
}

// ── Numeric input helper ──────────────────────────────────────────────────────

static void drawNumInput(const char* prompt, int curVal, const char* buf, int len, bool wizNav = false) {
    M5Cardputer.Display.fillScreen(C_BG);
    M5Cardputer.Display.setTextSize(1);
    M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
    M5Cardputer.Display.drawString(prompt, 4, 6);
    M5Cardputer.Display.drawLine(0, 17, DISP_W, 17, C_GOLD);

    // The current/default value; a bare Enter keeps it.
    char hint[28]; snprintf(hint, sizeof(hint), "default: %d", curVal);
    M5Cardputer.Display.setTextColor(C_HINT, C_BG);
    M5Cardputer.Display.drawString(hint, 4, 24);

    // Big typed value, or the default (greyed) if nothing typed yet
    const char* disp = (len > 0) ? buf : "_";
    M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
    M5Cardputer.Display.setTextSize(3);
    int dx = (DISP_W - (int)strlen(disp) * 18) / 2;
    M5Cardputer.Display.drawString(disp, dx > 0 ? dx : 4, 50);

    M5Cardputer.Display.setTextSize(1);
    M5Cardputer.Display.setTextColor(C_HINT, C_BG);
    M5Cardputer.Display.drawString("0-9 type  del=erase", 4, 108);
    M5Cardputer.Display.drawString(wizNav ? "enter=use default  opt=back  esc=cancel"
                                          : "enter=ok (keeps default)  opt=cancel", 4, 120);
}

// Returns true=confirmed (*val updated and clamped), false=cancelled.
static bool numInput(const char* prompt, int curVal, int* val, int minVal, int maxVal,
                     bool wizNav = false) {
    drainKeyboard();
    char buf[8] = {};
    int  len    = 0;
    drawNumInput(prompt, curVal, buf, len, wizNav);

    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
        auto st = M5Cardputer.Keyboard.keysState();

        if (st.opt) { if (wizNav) g_wizExit = WR_BACK; return false; }
        if (wizNav) for (auto k : st.word) if (k == '`') { g_wizExit = WR_CANCEL; return false; }

        if (st.enter) {
            // Empty field → keep the shown current/default value.
            int v = (len > 0) ? atoi(buf) : curVal;
            if (v < minVal) v = minVal;
            if (v > maxVal) v = maxVal;
            *val = v;
            return true;
        }

        bool changed = false;
        if (st.del && len > 0) { buf[--len] = '\0'; changed = true; }

        for (auto k : st.word) {
            if (k >= '0' && k <= '9' && len < 5) {
                buf[len++] = k; buf[len] = '\0'; changed = true;
            } else if (k == '-' && len == 0 && minVal < 0) {
                buf[len++] = '-'; buf[len] = '\0'; changed = true;
            }
        }
        if (changed) drawNumInput(prompt, curVal, buf, len, wizNav);
    }
}

// ── Stats & Combat (view) ─────────────────────────────────────────────────────

static void drawStats() {
    const Character& c = currentCharacter;

    char sub[64];
    if (c.class2[0])
        snprintf(sub, sizeof(sub), "%s %s %u/%s %u", c.race, c.charClass, c.level, c.class2, c.level2);
    else if (c.subclass[0])
        snprintf(sub, sizeof(sub), "%s %s/%s  Lv.%u", c.race, c.charClass, c.subclass, c.level);
    else
        snprintf(sub, sizeof(sub), "%s %s  Lv.%u", c.race, c.charClass, c.level);
    pageHeader("STATS & COMBAT", sub);

    // Inspiration star (top right)
    if (c.inspiration) {
        M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
        M5Cardputer.Display.setTextSize(1);
        M5Cardputer.Display.drawString("[INSP]", DISP_W - 40, 6);
    }

    static const char* const SLBL[] = { "STR","DEX","CON","INT","WIS","CHA" };
    const uint8_t sc[6] = { c.str, c.dex, c.con, c.intel, c.wis, c.cha };
    static const uint8_t CX[] = { 20, 60, 100, 140, 180, 220 };

    M5Cardputer.Display.setTextSize(1);
    char buf[48];
    for (int i = 0; i < 6; i++) {
        int cx = CX[i];
        M5Cardputer.Display.setTextColor(C_HINT, C_BG);
        M5Cardputer.Display.drawString(SLBL[i], cx - 9, 30);
        snprintf(buf, sizeof(buf), "%u", sc[i]);
        M5Cardputer.Display.setTextColor(C_TEXT, C_BG);
        M5Cardputer.Display.drawString(buf, cx - (int)strlen(buf) * 3, 40);
        int mod = abilityMod(sc[i]);
        fmtMod(buf, sizeof(buf), mod);
        M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
        M5Cardputer.Display.drawString(buf, cx - (int)strlen(buf) * 3, 50);
    }

    char ibuf[8]; fmtMod(ibuf, sizeof(ibuf), initiative(c));
    M5Cardputer.Display.setTextColor(C_TEXT, C_BG);
    snprintf(buf, sizeof(buf), "AC %u  Init %s  Spd %u  Prof +%d",
             c.ac, ibuf, c.speed, profBonus(totalLevel(c)));
    M5Cardputer.Display.drawString(buf, 4, 63);

    // HP + Passive Perception
    int pp = 10 + skillMod(c, SK_PERCEPTION);
    snprintf(buf, sizeof(buf), "HP %d/%u  Tmp %d  PP %d",
             c.hpCurrent, c.hpMax, (int)c.hpTemp, pp);
    M5Cardputer.Display.drawString(buf, 4, 74);

    // Hit dice + Exhaustion + Death saves
    M5Cardputer.Display.setTextColor(C_HINT, C_BG);
    snprintf(buf, sizeof(buf), "HD %u/%u  Exh:%u  Death %uS %uF",
             c.hitDiceRemaining, c.hitDiceTotal,
             c.exhaustion, c.deathSuccesses, c.deathFailures);
    M5Cardputer.Display.drawString(buf, 4, 85);

    int atkY = 97;
    for (int i = 0; i < 3; i++) {
        if (!c.attacks[i].name[0]) continue;
        char row[48];
        snprintf(row, sizeof(row), "%.10s %s %s",
                 c.attacks[i].name, c.attacks[i].bonus, c.attacks[i].damage);
        M5Cardputer.Display.setTextColor(C_TEXT, C_BG);
        M5Cardputer.Display.drawString(row, 4, atkY);
        atkY += 10;
    }

    pgFooter("i=insp  e=exh  r=init roll  opt=back");
}

static void statsPage() {
    drainKeyboard();
    drawStats();

    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
        auto st = M5Cardputer.Keyboard.keysState();
        // Opt is the app-wide back key; Enter deliberately does nothing here —
        // every other view page gives Enter a job, so exiting on it broke habit.
        if (st.opt) return;

        for (auto k : st.word) {
            if (k == 'i' || k == 'I') {
                currentCharacter.inspiration = !currentCharacter.inspiration;
                saveCharacter(currentCharacterPath, currentCharacter);
                drawStats();
            } else if (k == 'e' || k == 'E') {
                int exh = currentCharacter.exhaustion;
                if (numInput("Exhaustion level (0-6):", exh, &exh, 0, 6)) {
                    currentCharacter.exhaustion = (uint8_t)exh;
                    saveCharacter(currentCharacterPath, currentCharacter);
                }
                drawStats();
            } else if (k == 'r' || k == 'R') {
                int d20     = rollAnimation(5, -1, false); // d20 spin, no dice-page hints
                delay(900);
                int initMod = initiative(currentCharacter);
                int total   = d20 + initMod;

                updateRainbowAccent();
                M5Cardputer.Display.fillScreen(C_BG);

                if (isColorSpray()) drawRainbowString((DISP_W - 10*12)/2, 8, "INITIATIVE", 2);
                else {
                    M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
                    M5Cardputer.Display.setTextSize(2);
                    M5Cardputer.Display.drawString("INITIATIVE", (DISP_W - 10*12)/2, 8);
                }

                char totBuf[6]; snprintf(totBuf, sizeof(totBuf), "%d", total);
                M5Cardputer.Display.setTextSize(6);
                M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
                M5Cardputer.Display.drawString(totBuf, (DISP_W - (int)strlen(totBuf)*36)/2, 38);

                if (d20 == 20 || d20 == 1) {
                    const char* critMsg = (d20 == 20) ? "CRITICAL SUCCESS!" : "CRITICAL FAILURE!";
                    uint16_t critCol = (d20 == 20) ? 0xFEA0 : TFT_RED;
                    int ctw = (int)strlen(critMsg) * 6;
                    if (isColorSpray()) drawRainbowString((DISP_W - ctw) / 2, 27, critMsg, 1);
                    else {
                        M5Cardputer.Display.setTextColor(critCol, C_BG);
                        M5Cardputer.Display.setTextSize(1);
                        M5Cardputer.Display.drawString(critMsg, (DISP_W - ctw) / 2, 27);
                    }
                }

                char modBuf[8]; fmtMod(modBuf, sizeof(modBuf), initMod);
                char formula[28]; snprintf(formula, sizeof(formula), "d20: %d   mod: %s", d20, modBuf);
                M5Cardputer.Display.setTextSize(1);
                M5Cardputer.Display.setTextColor(C_HINT, C_BG);
                M5Cardputer.Display.drawString(formula, (DISP_W - (int)strlen(formula)*6)/2, 102);
                M5Cardputer.Display.drawString("any key to return", (DISP_W - 17*6)/2, 116);

                // Wait for a fresh keypress
                do { M5Cardputer.update(); } while (M5Cardputer.Keyboard.isPressed());
                while (true) {
                    M5Cardputer.update();
                    if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) break;
                }
                drawStats();
            }
        }
    }
}

// ── Edit Stats ────────────────────────────────────────────────────────────────

static const char* const SF_LABELS[] = {
    "Level", "STR", "DEX", "CON", "INT", "WIS", "CHA",
    "AC", "Init Bonus", "Speed", "HP Max", "Hit Dice Total"
};
static constexpr int SF_COUNT   = 12;
static constexpr int SF_VISIBLE = 5;

static int getStatField(int i) {
    const Character& c = currentCharacter;
    switch (i) {
        case 0:  return c.level;
        case 1:  return c.str;
        case 2:  return c.dex;
        case 3:  return c.con;
        case 4:  return c.intel;
        case 5:  return c.wis;
        case 6:  return c.cha;
        case 7:  return c.ac;
        case 8:  return c.initiativeBonus;
        case 9:  return c.speed;
        case 10: return c.hpMax;
        case 11: return c.hitDiceTotal;
        default: return 0;
    }
}

static void setStatField(int i, int v) {
    Character& c = currentCharacter;
    switch (i) {
        case 0:  c.level           = (uint8_t)v;  break;
        case 1:  c.str             = (uint8_t)v;  break;
        case 2:  c.dex             = (uint8_t)v;  break;
        case 3:  c.con             = (uint8_t)v;  break;
        case 4:  c.intel           = (uint8_t)v;  break;
        case 5:  c.wis             = (uint8_t)v;  break;
        case 6:  c.cha             = (uint8_t)v;  break;
        case 7:  c.ac              = (uint8_t)v;  break;
        case 8:  c.initiativeBonus = (int8_t)v;   break;
        case 9:  c.speed           = (uint8_t)v;  break;
        case 10: c.hpMax           = (uint16_t)v; break;
        case 11: c.hitDiceTotal    = (uint8_t)v;  break;
    }
}

static void sfMinMax(int i, int* mn, int* mx) {
    switch (i) {
        case 0:  *mn = 1;   *mx = 20;  break; // Level
        case 1: case 2: case 3:
        case 4: case 5: case 6: *mn = 1; *mx = 30; break; // Ability scores
        case 7:  *mn = 0;   *mx = 30;  break; // AC
        case 8:  *mn = -10; *mx = 10;  break; // Init bonus
        case 9:  *mn = 0;   *mx = 120; break; // Speed
        case 10: *mn = 1;   *mx = 999; break; // HP Max
        case 11: *mn = 1;   *mx = 20;  break; // Hit Dice Total
        default: *mn = 0;   *mx = 999; break;
    }
}

static void drawStatsEdit(int sel, int scr) {
    char sub[32];
    snprintf(sub, sizeof(sub), "%s  Lv.%u", currentCharacter.name, currentCharacter.level);
    pageHeader("EDIT STATS", sub);

    M5Cardputer.Display.setTextSize(1);
    for (int i = 0; i < SF_VISIBLE && scr + i < SF_COUNT; i++) {
        int idx = scr + i;
        int y   = 32 + i * 18;
        bool s  = (idx == sel);
        M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
        M5Cardputer.Display.drawString(s ? ">" : " ", 4, y);
        M5Cardputer.Display.setTextColor(s ? C_TEXT : C_HINT, C_BG);
        M5Cardputer.Display.drawString(SF_LABELS[idx], 16, y);

        char valBuf[8]; snprintf(valBuf, sizeof(valBuf), "%d", getStatField(idx));
        int vx = DISP_W - (int)strlen(valBuf) * 6 - 4;
        M5Cardputer.Display.setTextColor(s ? C_GOLD : C_HINT, C_BG);
        M5Cardputer.Display.drawString(valBuf, vx, y);
    }
    pgFooter(AR_UD " nav   enter=edit   opt=back");
}

static void statsEditPage() {
    drainKeyboard();
    int sel = 0, scr = 0;
    drawStatsEdit(sel, scr);

    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
        auto st = M5Cardputer.Keyboard.keysState();
        if (st.opt) return;

        for (auto k : st.word) {
            if (k == KEY_UP && sel > 0) {
                sel--;
                if (sel < scr) scr = sel;
                drawStatsEdit(sel, scr);
            } else if (k == KEY_DOWN && sel < SF_COUNT - 1) {
                sel++;
                if (sel >= scr + SF_VISIBLE) scr = sel - SF_VISIBLE + 1;
                drawStatsEdit(sel, scr);
            }
        }

        if (st.enter) {
            int mn, mx;
            sfMinMax(sel, &mn, &mx);
            char prompt[32];
            snprintf(prompt, sizeof(prompt), "Edit: %s", SF_LABELS[sel]);
            int newVal;
            if (numInput(prompt, getStatField(sel), &newVal, mn, mx)) {
                setStatField(sel, newVal);
                // Level change: keep hit dice total in sync (merged pool = total level)
                if (sel == 0) {
                    currentCharacter.hitDiceTotal = (uint8_t)totalLevel(currentCharacter);
                    if (currentCharacter.hitDiceRemaining > currentCharacter.hitDiceTotal)
                        currentCharacter.hitDiceRemaining = currentCharacter.hitDiceTotal;
                }
                saveCharacter(currentCharacterPath, currentCharacter);
            }
            drawStatsEdit(sel, scr);
        }
    }
}

// ── Edit Attacks ──────────────────────────────────────────────────────────────

static constexpr int AE_COUNT   = 9; // 3 slots × 3 fields (Name, Bonus, Damage)
static constexpr int AE_VISIBLE = 5;

static void aeLabel(int idx, char* out, int outLen) {
    static const char* const F[] = { "Name", "Bonus", "Dmg" };
    snprintf(out, outLen, "Atk%d %s:", idx / 3 + 1, F[idx % 3]);
}

static const char* aeValue(int idx) {
    int atk = idx / 3, field = idx % 3;
    const char* v = nullptr;
    switch (field) {
        case 0: v = currentCharacter.attacks[atk].name;   break;
        case 1: v = currentCharacter.attacks[atk].bonus;  break;
        case 2: v = currentCharacter.attacks[atk].damage; break;
    }
    return (v && v[0]) ? v : "(empty)";
}

static void drawAttacksEdit(int sel, int scr) {
    pageHeader("EDIT ATTACKS", currentCharacter.name);
    M5Cardputer.Display.setTextSize(1);

    for (int i = 0; i < AE_VISIBLE && scr + i < AE_COUNT; i++) {
        int idx = scr + i;
        int y   = 32 + i * 18;
        bool s  = (idx == sel);
        char lbl[20]; aeLabel(idx, lbl, sizeof(lbl));

        M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
        M5Cardputer.Display.drawString(s ? ">" : " ", 4, y);
        M5Cardputer.Display.setTextColor(s ? C_TEXT : C_HINT, C_BG);
        M5Cardputer.Display.drawString(lbl, 16, y);

        int valX = 16 + (int)strlen(lbl) * 6 + 4;
        M5Cardputer.Display.setTextColor(s ? C_GOLD : C_HINT, C_BG);
        M5Cardputer.Display.drawString(aeValue(idx), valX, y);
    }
    pgFooter(AR_UD " nav   enter=edit   opt=back");
}

static void attacksEditPage() {
    drainKeyboard();
    int sel = 0, scr = 0;
    drawAttacksEdit(sel, scr);

    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
        auto st = M5Cardputer.Keyboard.keysState();
        if (st.opt) return;

        for (auto k : st.word) {
            if (k == KEY_UP && sel > 0) {
                sel--;
                if (sel < scr) scr = sel;
                drawAttacksEdit(sel, scr);
            } else if (k == KEY_DOWN && sel < AE_COUNT - 1) {
                sel++;
                if (sel >= scr + AE_VISIBLE) scr = sel - AE_VISIBLE + 1;
                drawAttacksEdit(sel, scr);
            }
        }

        if (st.enter) {
            int atk = sel / 3, field = sel % 3;
            char prompt[24]; aeLabel(sel, prompt, sizeof(prompt));
            char tmp[48];
            bool confirmed = false;

            switch (field) {
                case 0:
                    strlcpy(tmp, currentCharacter.attacks[atk].name, sizeof(tmp));
                    if (textInput(prompt, tmp, 32)) {
                        strlcpy(currentCharacter.attacks[atk].name, tmp, 32);
                        confirmed = true;
                    }
                    break;
                case 1:
                    strlcpy(tmp, currentCharacter.attacks[atk].bonus, sizeof(tmp));
                    if (textInput(prompt, tmp, 8)) {
                        strlcpy(currentCharacter.attacks[atk].bonus, tmp, 8);
                        confirmed = true;
                    }
                    break;
                case 2:
                    strlcpy(tmp, currentCharacter.attacks[atk].damage, sizeof(tmp));
                    if (textInput(prompt, tmp, 16)) {
                        strlcpy(currentCharacter.attacks[atk].damage, tmp, 16);
                        confirmed = true;
                    }
                    break;
            }
            if (confirmed) saveCharacter(currentCharacterPath, currentCharacter);
            drawAttacksEdit(sel, scr);
        }
    }
}

// ── Skills & Saves ────────────────────────────────────────────────────────────

static const uint8_t SK_PARENT[SK_COUNT] = {
    1, 4, 3, 0,
    5, 3, 4, 5,
    3, 4, 3, 4,
    5, 5, 3,
    1, 1, 4
};
static const char* const STAT_ABBR[] = { "STR","DEX","CON","INT","WIS","CHA" };
static const char* const SAVE_LBL[]  = {
    "STR Save","DEX Save","CON Save","INT Save","WIS Save","CHA Save"
};

static constexpr int SS_COUNT   = 6 + SK_COUNT;
static constexpr int SS_VISIBLE = 5;

static const char* ssName(int idx) {
    return idx < 6 ? SAVE_LBL[idx] : SKILL_NAMES[idx - 6];
}
static int ssMod(int idx) {
    return idx < 6 ? saveMod(currentCharacter, idx) : skillMod(currentCharacter, idx - 6);
}
static bool ssProf(int idx) {
    return idx < 6 ? currentCharacter.saveProf[idx] : currentCharacter.skillProf[idx - 6];
}
static int ssStat(int idx) {
    return idx < 6 ? idx : (int)SK_PARENT[idx - 6];
}

static void drawSS(int sel, int scr) {
    char sub[40];
    snprintf(sub, sizeof(sub), "%s  %d/%d", currentCharacter.name, sel + 1, SS_COUNT);
    pageHeader("SKILLS & SAVES", sub);

    M5Cardputer.Display.setTextSize(1);
    for (int i = 0; i < SS_VISIBLE && scr + i < SS_COUNT; i++) {
        int idx = scr + i;
        int y   = 30 + i * 18;
        bool s  = (idx == sel);
        bool p  = ssProf(idx);
        char mb[8]; fmtMod(mb, sizeof(mb), ssMod(idx));

        M5Cardputer.Display.setTextColor(p ? C_GOLD : C_HINT, C_BG);
        M5Cardputer.Display.drawString(s ? ">" : (p ? "*" : " "), 4, y);
        M5Cardputer.Display.setTextColor(s ? C_TEXT : C_HINT, C_BG);
        M5Cardputer.Display.drawString(ssName(idx), 16, y);

        int mx = DISP_W - (int)strlen(mb) * 6 - 4;
        M5Cardputer.Display.setTextColor(s ? C_GOLD : C_HINT, C_BG);
        M5Cardputer.Display.drawString(mb, mx, y);
    }
    M5Cardputer.Display.setTextColor(C_HINT, C_BG);
    M5Cardputer.Display.drawString("a-z=jump  fn=prof  enter=mod", 4, 111);
    pgFooter(AR_UD " nav   opt=back");
}

static void drawSSDetail(int idx) {
    M5Cardputer.Display.fillScreen(C_BG);

    int  mod  = ssMod(idx);
    bool prof = ssProf(idx);
    const char* statN = STAT_ABBR[ssStat(idx)];

    char nameLine[40];
    snprintf(nameLine, sizeof(nameLine), "%s  (%s)", ssName(idx), statN);
    M5Cardputer.Display.setTextColor(C_HINT, C_BG);
    M5Cardputer.Display.setTextSize(1);
    int nlx = (DISP_W - (int)strlen(nameLine) * 6) / 2;
    M5Cardputer.Display.drawString(nameLine, nlx > 0 ? nlx : 0, 24);

    char modBuf[8]; fmtMod(modBuf, sizeof(modBuf), mod);
    M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
    M5Cardputer.Display.setTextSize(4);
    int bx = (DISP_W - (int)strlen(modBuf) * 24) / 2;
    M5Cardputer.Display.drawString(modBuf, bx > 0 ? bx : 0, 46);

    M5Cardputer.Display.setTextSize(1);
    if (prof) {
        M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
        M5Cardputer.Display.drawString("Proficient", 90, 90);
    }
    M5Cardputer.Display.setTextColor(C_HINT, C_BG);
    M5Cardputer.Display.drawString("r=roll  a=adv  d=dis", 60, 100);
    M5Cardputer.Display.drawString("enter / opt = back", 66, 112);
}

// Roll a d20 check with the dice animation and show the total — same
// presentation as the Stats page initiative roll. advMode 0/1/-1 picks
// normal / advantage / disadvantage for the FIRST roll (the detail screen
// pre-selects via r/a/d); on the result screen a/d rerolls with adv/dis.
// (a/d can't live on the list itself — letters are jump keys there.)
static void rollCheckScreen(const char* title, int mod, int advMode = 0) {
    int d20;
    if (advMode == 0) {
        d20 = rollAnimation(5, -1, false);   // single d20 spin, no dice-page hints
        delay(900);
    } else {
        d20 = rollAdvCheck(advMode > 0);     // two-d20 adv/dis (holds internally)
    }

    while (true) {
        int total = d20 + mod;

        updateRainbowAccent();
        M5Cardputer.Display.fillScreen(C_BG);

        int tw = (int)strlen(title) * 12;
        if (isColorSpray()) drawRainbowString((DISP_W - tw) / 2, 8, title, 2);
        else {
            M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
            M5Cardputer.Display.setTextSize(2);
            M5Cardputer.Display.drawString(title, (DISP_W - tw) / 2, 8);
        }

        char totBuf[8]; snprintf(totBuf, sizeof(totBuf), "%d", total);
        M5Cardputer.Display.setTextSize(6);
        M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
        M5Cardputer.Display.drawString(totBuf, (DISP_W - (int)strlen(totBuf) * 36) / 2, 38);

        if (d20 == 20 || d20 == 1) {
            const char* critMsg = (d20 == 20) ? "CRITICAL SUCCESS!" : "CRITICAL FAILURE!";
            uint16_t critCol = (d20 == 20) ? 0xFEA0 : TFT_RED;
            int ctw = (int)strlen(critMsg) * 6;
            if (isColorSpray()) drawRainbowString((DISP_W - ctw) / 2, 27, critMsg, 1);
            else {
                M5Cardputer.Display.setTextColor(critCol, C_BG);
                M5Cardputer.Display.setTextSize(1);
                M5Cardputer.Display.drawString(critMsg, (DISP_W - ctw) / 2, 27);
            }
        }

        char modBuf[8]; fmtMod(modBuf, sizeof(modBuf), mod);
        const char* tag = (advMode > 0) ? " (adv)" : (advMode < 0) ? " (dis)" : "";
        char formula[32]; snprintf(formula, sizeof(formula), "d20: %d%s   mod: %s", d20, tag, modBuf);
        M5Cardputer.Display.setTextSize(1);
        M5Cardputer.Display.setTextColor(C_HINT, C_BG);
        M5Cardputer.Display.drawString(formula, (DISP_W - (int)strlen(formula)*6)/2, 102);
        M5Cardputer.Display.drawString("a/d=adv/dis  any key=back", (DISP_W - 25*6)/2, 116);

        // Wait for a fresh keypress; a/d reroll, anything else returns
        do { M5Cardputer.update(); } while (M5Cardputer.Keyboard.isPressed());
        int m = 0;
        while (m == 0) {
            M5Cardputer.update();
            if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
            auto st = M5Cardputer.Keyboard.keysState();
            for (auto k : st.word) {
                if      (k == 'a' || k == 'A') m = 1;
                else if (k == 'd' || k == 'D') m = -1;
            }
            if (m == 0) return;
        }
        advMode = m;
        d20 = rollAdvCheck(m > 0);   // two-d20 animation; returns the kept die
    }
}

static void skillsPage() {
    drainKeyboard();
    int sel = 0, scr = 0;
    drawSS(sel, scr);

    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
        auto st = M5Cardputer.Keyboard.keysState();
        if (st.opt) return;

        if (st.fn) {
            if (sel < 6) currentCharacter.saveProf[sel]        = !currentCharacter.saveProf[sel];
            else         currentCharacter.skillProf[sel - 6]   = !currentCharacter.skillProf[sel - 6];
            saveCharacter(currentCharacterPath, currentCharacter);
            drawSS(sel, scr);
            continue;
        }

        for (auto k : st.word) {
            if (k == KEY_UP && sel > 0) {
                sel--;
                if (sel < scr) scr = sel;
                drawSS(sel, scr);
            } else if (k == KEY_DOWN && sel < SS_COUNT - 1) {
                sel++;
                if (sel >= scr + SS_VISIBLE) scr = sel - SS_VISIBLE + 1;
                drawSS(sel, scr);
            } else if ((k >= 'a' && k <= 'z') || (k >= 'A' && k <= 'Z')) {
                char letter = (k >= 'A' && k <= 'Z') ? k - 'A' + 'a' : k;
                for (int i = 1; i <= SS_COUNT; i++) {
                    int idx = (sel + i) % SS_COUNT;
                    char first = ssName(idx)[0];
                    if (first >= 'A' && first <= 'Z') first = first - 'A' + 'a';
                    if (first == letter) {
                        sel = idx;
                        if (sel < scr) scr = sel;
                        else if (sel >= scr + SS_VISIBLE) scr = sel - SS_VISIBLE + 1;
                        drawSS(sel, scr);
                        break;
                    }
                }
            }
        }

        if (st.enter) {
            drawSSDetail(sel);
            bool stay = true;
            while (stay) {
                M5Cardputer.update();
                if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
                auto st2 = M5Cardputer.Keyboard.keysState();
                if (st2.opt || st2.enter) { stay = false; break; }
                for (auto k2 : st2.word) {
                    // r/a/d roll straight from the detail screen with the mode
                    // pre-selected — no throwaway normal roll first.
                    int m = 2;   // 2 = not a roll key
                    if      (k2 == 'r' || k2 == 'R') m = 0;
                    else if (k2 == 'a' || k2 == 'A') m = 1;
                    else if (k2 == 'd' || k2 == 'D') m = -1;
                    if (m != 2) {
                        rollCheckScreen(ssName(sel), ssMod(sel), m);
                        drawSSDetail(sel);
                        break;
                    }
                }
            }
            drawSS(sel, scr);
        }
    }
}

// ── HP Tracker ────────────────────────────────────────────────────────────────

static bool mathInput(const char* title, long curVal, long mn, long mx, long* out);   // defined in Currency section

static void drawHP(bool editingTemp) {
    const Character& c = currentCharacter;
    pageHeader("HP TRACKER", c.name);

    M5Cardputer.Display.setTextSize(1);
    M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
    M5Cardputer.Display.drawString(editingTemp ? "> TEMP HP:" : "> CURRENT HP:", 4, 30);

    int val = editingTemp ? (int)c.hpTemp : (int)c.hpCurrent;
    char numBuf[8]; snprintf(numBuf, sizeof(numBuf), "%d", val);

    uint16_t col;
    if (editingTemp) {
        col = TFT_CYAN;
    } else if (c.hpCurrent <= 0) {
        col = TFT_RED;
    } else if ((int)c.hpCurrent * 2 <= (int)c.hpMax) {
        col = TFT_YELLOW;
    } else {
        col = TFT_GREEN;
    }

    M5Cardputer.Display.setTextColor(col, C_BG);
    M5Cardputer.Display.setTextSize(3);
    int nx = (DISP_W - (int)strlen(numBuf) * 18) / 2;
    M5Cardputer.Display.drawString(numBuf, nx > 0 ? nx : 0, 42);

    M5Cardputer.Display.setTextSize(1);
    M5Cardputer.Display.setTextColor(C_HINT, C_BG);
    char sub[36];
    if (editingTemp) {
        snprintf(sub, sizeof(sub), "Cur HP: %d / %u", c.hpCurrent, c.hpMax);
    } else {
        snprintf(sub, sizeof(sub), "/ %u max    Tmp: %d", c.hpMax, (int)c.hpTemp);
    }
    M5Cardputer.Display.drawString(sub, 4, 70);

    bool dying = (c.hpCurrent <= 0);
    M5Cardputer.Display.setTextColor(dying ? C_GOLD : C_HINT, C_BG);
    M5Cardputer.Display.drawString("Death Saves:", 4, 80);

    M5Cardputer.Display.setTextColor(C_HINT, C_BG);
    M5Cardputer.Display.drawString("S:", 4, 91);
    M5Cardputer.Display.drawString("F:", 68, 91);
    for (int i = 0; i < 3; i++) {
        int sx = 18 + i * 11;
        int fx = 82 + i * 11;
        if (i < (int)c.deathSuccesses)
            M5Cardputer.Display.fillRect(sx, 92, 8, 7, TFT_GREEN);
        else
            M5Cardputer.Display.drawRect(sx, 92, 8, 7, C_HINT);
        if (i < (int)c.deathFailures)
            M5Cardputer.Display.fillRect(fx, 92, 8, 7, TFT_RED);
        else
            M5Cardputer.Display.drawRect(fx, 92, 8, 7, C_HINT);
    }

    M5Cardputer.Display.setTextColor(C_HINT, C_BG);
    drawHintText(4, 103, AR_UP "+1  " AR_DOWN "-1  enter=field  m=math");
    if (dying)
        M5Cardputer.Display.drawString("s=succ  f=fail  r=reset", 4, 113);
    pgFooter("opt=back  (auto-saves)");
}

static void hpPage() {
    drainKeyboard();
    bool editingTemp = false;
    drawHP(editingTemp);

    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
        auto st = M5Cardputer.Keyboard.keysState();
        if (st.opt) return;

        if (st.enter) {
            editingTemp = !editingTemp;
            drawHP(editingTemp);
            continue;
        }

        bool changed = false;
        for (auto k : st.word) {
            if (k == KEY_UP) {
                if (editingTemp) {
                    currentCharacter.hpTemp++;
                    changed = true;
                } else {
                    if (currentCharacter.hpCurrent < (int16_t)currentCharacter.hpMax) {
                        currentCharacter.hpCurrent++;
                        changed = true;
                    }
                }
            } else if (k == KEY_DOWN) {
                if (editingTemp) {
                    if (currentCharacter.hpTemp > 0) { currentCharacter.hpTemp--; changed = true; }
                } else {
                    if (currentCharacter.hpCurrent > -(int16_t)currentCharacter.hpMax) {
                        currentCharacter.hpCurrent--;
                        changed = true;
                    }
                }
            } else if (k == 'm' || k == 'M') {
                // Math entry: +N damage healed / -N damage taken / N set —
                // beats tapping ^/v thirty times after a fireball.
                long v;
                if (editingTemp) {
                    if (mathInput("TEMP HP", currentCharacter.hpTemp, 0, 999, &v)) {
                        currentCharacter.hpTemp = (int16_t)v; changed = true;
                    }
                } else {
                    long mx = (long)currentCharacter.hpMax;
                    if (mathInput("CURRENT HP", currentCharacter.hpCurrent, -mx, mx, &v)) {
                        currentCharacter.hpCurrent = (int16_t)v; changed = true;
                    }
                }
                drawHP(editingTemp);   // redraw even when cancelled
            } else if (k == 's' || k == 'S') {
                if (currentCharacter.hpCurrent <= 0 && currentCharacter.deathSuccesses < 3) { currentCharacter.deathSuccesses++; changed = true; }
            } else if (k == 'f' || k == 'F') {
                if (currentCharacter.hpCurrent <= 0 && currentCharacter.deathFailures < 3) { currentCharacter.deathFailures++; changed = true; }
            } else if (k == 'r' || k == 'R') {
                if (currentCharacter.hpCurrent <= 0) {
                    currentCharacter.deathSuccesses = 0;
                    currentCharacter.deathFailures  = 0;
                    changed = true;
                }
            }
        }

        if (changed) {
            // Auto-clear death saves when HP climbs back above 0
            if (currentCharacter.hpCurrent > 0 &&
                (currentCharacter.deathSuccesses || currentCharacter.deathFailures)) {
                currentCharacter.deathSuccesses = 0;
                currentCharacter.deathFailures  = 0;
            }
            saveCharacter(currentCharacterPath, currentCharacter);
            drawHP(editingTemp);
        }
    }
}

// ── Spell Slots ───────────────────────────────────────────────────────────────

static constexpr int SP_VISIBLE = 6;

static void drawSpell(int sel, int scr, int* lvls, int cnt) {
    pageHeader("SPELL SLOTS", currentCharacter.name);

    if (cnt == 0) {
        M5Cardputer.Display.setTextColor(C_HINT, C_BG);
        M5Cardputer.Display.setTextSize(1);
        M5Cardputer.Display.drawString("No spell slots. Press E to set.", 4, 68);
        pgFooter("e=edit max   opt=back");
        return;
    }

    M5Cardputer.Display.setTextSize(1);
    for (int i = 0; i < SP_VISIBLE && scr + i < cnt; i++) {
        int li  = scr + i;
        int lvl = lvls[li];
        auto& slot = currentCharacter.spellSlots[lvl];
        int remaining = (int)slot.max - (int)slot.used;
        if (remaining < 0) remaining = 0;
        bool s = (li == sel);
        int y = 32 + i * 14;

        M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
        M5Cardputer.Display.drawString(s ? ">" : " ", 4, y);

        char lbl[8]; snprintf(lbl, sizeof(lbl), "Lv %d:", lvl + 1);
        M5Cardputer.Display.setTextColor(s ? C_TEXT : C_HINT, C_BG);
        M5Cardputer.Display.drawString(lbl, 16, y);

        char pips[12] = {};
        int  pi = 0;
        for (int k = 0; k < remaining      && pi < 9; k++) pips[pi++] = '*';
        for (int k = 0; k < (int)slot.used && pi < 9; k++) pips[pi++] = '-';
        pips[pi] = '\0';

        M5Cardputer.Display.setTextColor(remaining > 0 ? C_GOLD : C_HINT, C_BG);
        M5Cardputer.Display.drawString(pips, 52, y);

        char cnt_buf[8]; snprintf(cnt_buf, sizeof(cnt_buf), "%d/%u", remaining, slot.max);
        M5Cardputer.Display.setTextColor(s ? C_TEXT : C_HINT, C_BG);
        M5Cardputer.Display.drawString(cnt_buf, DISP_W - 28, y);
    }
    pgFooter(AR_UD "  enter=use  del=recover  e=max  opt=back");
}

static void spellPage() {
    drainKeyboard();

    int lvls[9]; int cnt = 0;
    auto rebuild = [&]() {
        cnt = 0;
        for (int i = 0; i < 9; i++)
            if (currentCharacter.spellSlots[i].max > 0) lvls[cnt++] = i;
    };
    rebuild();

    int sel = 0, scr = 0;
    drawSpell(sel, scr, lvls, cnt);

    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
        auto st = M5Cardputer.Keyboard.keysState();
        if (st.opt) return;

        bool changed = false;
        if (st.enter && cnt > 0) {
            auto& slot = currentCharacter.spellSlots[lvls[sel]];
            if (slot.used < slot.max) { slot.used++; changed = true; }
        }
        if (st.del && cnt > 0) {
            auto& slot = currentCharacter.spellSlots[lvls[sel]];
            if (slot.used > 0) { slot.used--; changed = true; }
        }

        for (auto k : st.word) {
            if (k == KEY_UP && sel > 0) {
                sel--;
                if (sel < scr) scr = sel;
                drawSpell(sel, scr, lvls, cnt);
            } else if (k == KEY_DOWN && sel < cnt - 1) {
                sel++;
                if (sel >= scr + SP_VISIBLE) scr = sel - SP_VISIBLE + 1;
                drawSpell(sel, scr, lvls, cnt);
            } else if (k == 'e' || k == 'E') {
                // Edit a slot level's maximum — needed for custom classes,
                // third-caster subclasses (Eldritch Knight etc.) and homebrew.
                int lvl = (cnt > 0) ? lvls[sel] + 1 : 1;
                bool ok = true;
                if (cnt == 0) ok = numInput("Slot level (1-9):", lvl, &lvl, 1, 9);
                if (ok) {
                    auto& slot = currentCharacter.spellSlots[lvl - 1];
                    char prompt[24]; snprintf(prompt, sizeof(prompt), "Lv %d slots max:", lvl);
                    int mx = slot.max;
                    if (numInput(prompt, mx, &mx, 0, 9)) {
                        slot.max = (uint8_t)mx;
                        if (slot.used > slot.max) slot.used = slot.max;
                        changed = true;
                    }
                }
                rebuild();
                if (sel >= cnt) sel = (cnt > 0) ? cnt - 1 : 0;
                if (scr > sel) scr = sel;
                drawSpell(sel, scr, lvls, cnt);
            }
        }

        if (changed) {
            saveCharacter(currentCharacterPath, currentCharacter);
            drawSpell(sel, scr, lvls, cnt);
        }
    }
}

// ── Currency ──────────────────────────────────────────────────────────────────

static const char* const CUR_LBL[] = { "PP", "GP", "SP", "CP" };

// Math-mode numeric input: `+N` add, `-N` subtract, `N` set, live result
// preview, clamped to [mn, mx]. Shared by Currency and the HP tracker.
static void drawMathInput(const char* title, long curVal, const char* buf, int len,
                          long mn, long mx) {
    M5Cardputer.Display.fillScreen(C_BG);
    M5Cardputer.Display.setTextSize(1);
    M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
    M5Cardputer.Display.drawString(title, 4, 6);
    M5Cardputer.Display.drawLine(0, 17, DISP_W, 17, C_GOLD);

    char cur[24]; snprintf(cur, sizeof(cur), "current: %ld", curVal);
    M5Cardputer.Display.setTextColor(C_HINT, C_BG);
    M5Cardputer.Display.drawString(cur, 4, 24);

    // Typed value (big, centered)
    char disp[12]; snprintf(disp, sizeof(disp), len > 0 ? "%s_" : "_", buf);
    M5Cardputer.Display.setTextColor(C_TEXT, C_BG);
    M5Cardputer.Display.setTextSize(2);
    int dx = (DISP_W - (int)strlen(disp) * 12) / 2;
    M5Cardputer.Display.drawString(disp, dx > 0 ? dx : 4, 42);

    // Result preview
    if (len > 0 && !(len == 1 && (buf[0] == '+' || buf[0] == '-'))) {
        long result;
        if      (buf[0] == '+') result = curVal + atol(buf + 1);
        else if (buf[0] == '-') result = curVal - atol(buf + 1);
        else                    result = atol(buf);
        if (result < mn) result = mn;
        if (result > mx) result = mx;
        char res[16]; snprintf(res, sizeof(res), "=> %ld", result);
        M5Cardputer.Display.setTextSize(1);
        M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
        int rx = (DISP_W - (int)strlen(res) * 6) / 2;
        M5Cardputer.Display.drawString(res, rx > 0 ? rx : 4, 72);
    }

    M5Cardputer.Display.setTextSize(1);
    M5Cardputer.Display.setTextColor(C_HINT, C_BG);
    M5Cardputer.Display.drawString("+N add  -N subtract  N set", 4, 96);
    M5Cardputer.Display.drawString("del=bk  enter=ok (empty=keep)  opt=cancel", 4, 108);
}

// Returns true and writes the clamped result to *out on confirm; false on cancel.
static bool mathInput(const char* title, long curVal, long mn, long mx, long* out) {
    drainKeyboard();
    char buf[8] = {};
    int  len    = 0;
    drawMathInput(title, curVal, buf, len, mn, mx);

    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
        auto st = M5Cardputer.Keyboard.keysState();

        if (st.opt) return false;

        // Empty field → keep the shown current value (mirrors numInput's
        // default-accept; previously a silent no-op).
        if (st.enter && len == 0) { *out = curVal; return true; }

        if (st.enter && len > 0 && !(len == 1 && (buf[0] == '+' || buf[0] == '-'))) {
            long result;
            if      (buf[0] == '+') result = curVal + atol(buf + 1);
            else if (buf[0] == '-') result = curVal - atol(buf + 1);
            else                    result = atol(buf);
            if (result < mn) result = mn;
            if (result > mx) result = mx;
            *out = result;
            return true;
        }

        bool changed = false;
        if (st.del && len > 0) { buf[--len] = '\0'; changed = true; }

        for (auto k : st.word) {
            if (len == 0 && (k == '+' || k == '-')) {
                buf[len++] = k; buf[len] = '\0'; changed = true;
            } else if (k >= '0' && k <= '9' && len < 6) {
                buf[len++] = k; buf[len] = '\0'; changed = true;
            }
        }
        if (changed) drawMathInput(title, curVal, buf, len, mn, mx);
    }
}

// Returns true and updates *val on confirm; returns false on cancel.
static bool currencyInput(const char* label, uint16_t* val) {
    char title[24]; snprintf(title, sizeof(title), "CURRENCY - %s", label);
    long v;
    if (!mathInput(title, *val, 0, 9999, &v)) return false;
    *val = (uint16_t)v;
    return true;
}

static void drawCurrency(int sel) {
    pageHeader("CURRENCY", currentCharacter.name);

    const uint16_t vals[4] = {
        currentCharacter.pp, currentCharacter.gp,
        currentCharacter.sp, currentCharacter.cp
    };

    M5Cardputer.Display.setTextSize(1);
    for (int i = 0; i < 4; i++) {
        int y = 32 + i * 16;
        bool s = (i == sel);
        M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
        M5Cardputer.Display.drawString(s ? ">" : " ", 4, y);
        char row[20]; snprintf(row, sizeof(row), "%s: %u", CUR_LBL[i], vals[i]);
        M5Cardputer.Display.setTextColor(s ? C_TEXT : C_HINT, C_BG);
        M5Cardputer.Display.drawString(row, 16, y);
    }

    M5Cardputer.Display.setTextColor(C_HINT, C_BG);
    drawHintText(4, 111, AR_UD " nav   enter=edit   opt=back");
}

static void currencyPage() {
    drainKeyboard();
    int sel = 1; // default to GP
    drawCurrency(sel);

    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
        auto st = M5Cardputer.Keyboard.keysState();
        if (st.opt) return;

        uint16_t* fields[4] = {
            &currentCharacter.pp, &currentCharacter.gp,
            &currentCharacter.sp, &currentCharacter.cp
        };

        for (auto k : st.word) {
            if (k == KEY_UP && sel > 0) {
                sel--; drawCurrency(sel);
            } else if (k == KEY_DOWN && sel < 3) {
                sel++; drawCurrency(sel);
            }
        }

        if (st.enter) {
            if (currencyInput(CUR_LBL[sel], fields[sel])) {
                saveCharacter(currentCharacterPath, currentCharacter);
            }
            drawCurrency(sel);
        }
    }
}

// ── Inventory ─────────────────────────────────────────────────────────────────

static constexpr int INV_VISIBLE = 5;

// Simple yes/no confirmation. Returns true=confirmed (Enter), false=cancelled (Opt).
static bool confirmDialog(const char* line1, const char* line2 = nullptr) {
    drainKeyboard();
    M5Cardputer.Display.fillScreen(C_BG);
    M5Cardputer.Display.setTextSize(1);
    M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
    M5Cardputer.Display.drawString("Confirm?", 4, 6);
    M5Cardputer.Display.drawLine(0, 17, DISP_W, 17, C_GOLD);
    M5Cardputer.Display.setTextColor(C_TEXT, C_BG);
    M5Cardputer.Display.drawString(line1, 4, 40);
    if (line2 && line2[0]) M5Cardputer.Display.drawString(line2, 4, 54);
    M5Cardputer.Display.setTextColor(C_HINT, C_BG);
    M5Cardputer.Display.drawString("enter=yes   opt=cancel", 4, 108);

    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
        auto st = M5Cardputer.Keyboard.keysState();
        if (st.enter) return true;
        if (st.opt)   return false;
    }
}

static void drawInvList(int sel, int scr, const char (*items)[48], int cnt,
                        const char* title, bool editable = false,
                        const uint8_t* qtys = nullptr) {
    pageHeader(title, currentCharacter.name);

    if (cnt == 0) {
        M5Cardputer.Display.setTextColor(C_HINT, C_BG);
        M5Cardputer.Display.setTextSize(1);
        if (editable) {
            M5Cardputer.Display.drawString("Empty. Press N to add an item.", 4, 68);
            pgFooter("n=add   opt=back");
        } else {
            M5Cardputer.Display.drawString("Empty.", 104, 68);
            pgFooter("opt=back");
        }
        return;
    }

    M5Cardputer.Display.setTextSize(1);
    for (int i = 0; i < INV_VISIBLE && scr + i < cnt; i++) {
        int idx = scr + i;
        int y   = 30 + i * 15;
        bool s  = (idx == sel);
        M5Cardputer.Display.setTextColor(s ? C_GOLD : C_HINT, C_BG);
        M5Cardputer.Display.drawString(s ? ">" : " ", 4, y);
        M5Cardputer.Display.setTextColor(s ? C_TEXT : C_HINT, C_BG);
        M5Cardputer.Display.drawString(items[idx], 16, y);

        if (qtys && qtys[idx] > 1) {
            char qbuf[6]; snprintf(qbuf, sizeof(qbuf), "x%u", qtys[idx]);
            int qx = DISP_W - (int)strlen(qbuf) * 6 - 2;
            M5Cardputer.Display.setTextColor(s ? C_GOLD : C_HINT, C_BG);
            M5Cardputer.Display.drawString(qbuf, qx, y);
        }
    }

    if (cnt > INV_VISIBLE) {
        char ind[8]; snprintf(ind, sizeof(ind), "%d/%d", sel + 1, cnt);
        M5Cardputer.Display.setTextColor(C_HINT, C_BG);
        M5Cardputer.Display.drawString(ind, DISP_W - 30, 120);
    }

    if (editable) {
        M5Cardputer.Display.setTextColor(C_HINT, C_BG);
        M5Cardputer.Display.drawString("n=add  e=edit  q=qty  del=remove", 4, 111);
        pgFooter(AR_UD " scroll   opt=back");
    } else {
        pgFooter(AR_UD " scroll   opt=back");
    }
}

static void inventoryPage() {
    drainKeyboard();
    int sel = 0, scr = 0;
    drawInvList(sel, scr, currentCharacter.inventory, currentCharacter.inventoryCount,
                "INVENTORY", true, currentCharacter.inventoryQty);

    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
        auto st = M5Cardputer.Keyboard.keysState();
        if (st.opt) return;

        bool changed = false;

        if (st.del && currentCharacter.inventoryCount > 0) {
            char msg[52];
            snprintf(msg, sizeof(msg), "Remove: %.44s?", currentCharacter.inventory[sel]);
            if (confirmDialog(msg)) {
                for (int i = sel; i < (int)currentCharacter.inventoryCount - 1; i++) {
                    strlcpy(currentCharacter.inventory[i], currentCharacter.inventory[i + 1], 48);
                    currentCharacter.inventoryQty[i] = currentCharacter.inventoryQty[i + 1];
                }
                currentCharacter.inventoryCount--;
                if (sel >= (int)currentCharacter.inventoryCount && sel > 0) sel--;
                if (sel < scr) scr = sel;
                changed = true;
            }
            drawInvList(sel, scr, currentCharacter.inventory, currentCharacter.inventoryCount,
                        "INVENTORY", true, currentCharacter.inventoryQty);
        }

        for (auto k : st.word) {
            if (k == KEY_UP && sel > 0) {
                sel--;
                if (sel < scr) scr = sel;
                drawInvList(sel, scr, currentCharacter.inventory, currentCharacter.inventoryCount,
                            "INVENTORY", true, currentCharacter.inventoryQty);
            } else if (k == KEY_DOWN && sel < (int)currentCharacter.inventoryCount - 1) {
                sel++;
                if (sel >= scr + INV_VISIBLE) scr = sel - INV_VISIBLE + 1;
                drawInvList(sel, scr, currentCharacter.inventory, currentCharacter.inventoryCount,
                            "INVENTORY", true, currentCharacter.inventoryQty);
            } else if ((k == 'n' || k == 'N') && currentCharacter.inventoryCount < 20) {
                char tmp[48] = {};
                if (textInput("Add Item:", tmp, 48) && tmp[0]) {
                    strlcpy(currentCharacter.inventory[currentCharacter.inventoryCount], tmp, 48);
                    currentCharacter.inventoryQty[currentCharacter.inventoryCount] = 1;
                    sel = currentCharacter.inventoryCount++;
                    if (sel >= scr + INV_VISIBLE) scr = sel - INV_VISIBLE + 1;
                    changed = true;
                }
                drawInvList(sel, scr, currentCharacter.inventory, currentCharacter.inventoryCount,
                            "INVENTORY", true, currentCharacter.inventoryQty);
            } else if ((k == 'e' || k == 'E') && currentCharacter.inventoryCount > 0) {
                char tmp[48];
                strlcpy(tmp, currentCharacter.inventory[sel], 48);
                if (textInput("Edit Item:", tmp, 48) && tmp[0]) {
                    strlcpy(currentCharacter.inventory[sel], tmp, 48);
                    changed = true;
                }
                drawInvList(sel, scr, currentCharacter.inventory, currentCharacter.inventoryCount,
                            "INVENTORY", true, currentCharacter.inventoryQty);
            } else if ((k == 'q' || k == 'Q') && currentCharacter.inventoryCount > 0) {
                char prompt[52];
                snprintf(prompt, sizeof(prompt), "Qty: %.40s", currentCharacter.inventory[sel]);
                int newQty;
                if (numInput(prompt, currentCharacter.inventoryQty[sel], &newQty, 1, 99)) {
                    currentCharacter.inventoryQty[sel] = (uint8_t)newQty;
                    changed = true;
                }
                drawInvList(sel, scr, currentCharacter.inventory, currentCharacter.inventoryCount,
                            "INVENTORY", true, currentCharacter.inventoryQty);
            }
        }

        if (changed) {
            saveCharacter(currentCharacterPath, currentCharacter);
            drawInvList(sel, scr, currentCharacter.inventory, currentCharacter.inventoryCount,
                        "INVENTORY", true, currentCharacter.inventoryQty);
        }
    }
}

// ── Bag of Holding ────────────────────────────────────────────────────────────

static char    bagItems[20][48];
static uint8_t bagQtys[20];
static int     bagCount = 0;

static bool loadBag() {
    bagCount = 0;
    File f = SD.open("/party_bag.json", FILE_READ);
    if (!f) return true; // treat missing file as empty bag (will be created on first save)
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, f);
    f.close();
    if (err) return true;
    int i = 0;
    for (JsonVariant v : doc["inventory"].as<JsonArray>()) {
        if (i >= 20) break;
        strlcpy(bagItems[i], v | "", 48);
        bagQtys[i] = doc["inventory_qty"][i] | 1;
        if (bagQtys[i] < 1) bagQtys[i] = 1;
        i++;
    }
    bagCount = i;
    return true;
}

static void saveBag() {
    File f = SD.open("/party_bag.json", FILE_WRITE);
    if (!f) return;
    JsonDocument doc;
    JsonArray inv = doc["inventory"].to<JsonArray>();
    JsonArray qty = doc["inventory_qty"].to<JsonArray>();
    for (int i = 0; i < bagCount; i++) { inv.add(bagItems[i]); qty.add(bagQtys[i]); }
    serializeJson(doc, f);
    f.close();
}

static void drawBagList(int sel, int scr) {
    pageHeader("BAG OF HOLDING", "Party Shared");
    if (bagCount == 0) {
        M5Cardputer.Display.setTextColor(C_HINT, C_BG);
        M5Cardputer.Display.setTextSize(1);
        M5Cardputer.Display.drawString("Empty. Press N to add an item.", 4, 68);
        pgFooter("n=add   opt=back");
        return;
    }
    M5Cardputer.Display.setTextSize(1);
    for (int i = 0; i < INV_VISIBLE && scr + i < bagCount; i++) {
        int idx = scr + i;
        int y   = 30 + i * 15;
        bool s  = (idx == sel);
        M5Cardputer.Display.setTextColor(s ? C_GOLD : C_HINT, C_BG);
        M5Cardputer.Display.drawString(s ? ">" : " ", 4, y);
        M5Cardputer.Display.setTextColor(s ? C_TEXT : C_HINT, C_BG);
        M5Cardputer.Display.drawString(bagItems[idx], 16, y);
        if (bagQtys[idx] > 1) {
            char qbuf[6]; snprintf(qbuf, sizeof(qbuf), "x%u", bagQtys[idx]);
            M5Cardputer.Display.setTextColor(s ? C_GOLD : C_HINT, C_BG);
            M5Cardputer.Display.drawString(qbuf, DISP_W - (int)strlen(qbuf)*6 - 2, y);
        }
    }
    if (bagCount > INV_VISIBLE) {
        char ind[8]; snprintf(ind, sizeof(ind), "%d/%d", sel + 1, bagCount);
        M5Cardputer.Display.setTextColor(C_HINT, C_BG);
        M5Cardputer.Display.drawString(ind, DISP_W - 30, 120);
    }
    M5Cardputer.Display.setTextColor(C_HINT, C_BG);
    M5Cardputer.Display.drawString("n=add  e=edit  q=qty  del=remove", 4, 111);
    pgFooter(AR_UD " scroll   opt=back");
}

static void bagPage() {
    drainKeyboard();
    loadBag();
    int sel = 0, scr = 0;
    drawBagList(sel, scr);

    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
        auto st = M5Cardputer.Keyboard.keysState();
        if (st.opt) return;

        bool changed = false;

        if (st.del && bagCount > 0) {
            char msg[52]; snprintf(msg, sizeof(msg), "Remove: %.44s?", bagItems[sel]);
            if (confirmDialog(msg)) {
                for (int i = sel; i < bagCount - 1; i++) {
                    strlcpy(bagItems[i], bagItems[i+1], 48);
                    bagQtys[i] = bagQtys[i+1];
                }
                bagCount--;
                if (sel >= bagCount && sel > 0) sel--;
                if (sel < scr) scr = sel;
                changed = true;
            }
            drawBagList(sel, scr);
        }

        for (auto k : st.word) {
            if (k == KEY_UP && sel > 0) {
                sel--; if (sel < scr) scr = sel;
                drawBagList(sel, scr);
            } else if (k == KEY_DOWN && sel < bagCount - 1) {
                sel++; if (sel >= scr + INV_VISIBLE) scr = sel - INV_VISIBLE + 1;
                drawBagList(sel, scr);
            } else if ((k == 'n' || k == 'N') && bagCount < 20) {
                char tmp[48] = {};
                if (textInput("Add to Bag:", tmp, 48) && tmp[0]) {
                    strlcpy(bagItems[bagCount], tmp, 48);
                    bagQtys[bagCount] = 1;
                    sel = bagCount++;
                    if (sel >= scr + INV_VISIBLE) scr = sel - INV_VISIBLE + 1;
                    changed = true;
                }
                drawBagList(sel, scr);
            } else if ((k == 'e' || k == 'E') && bagCount > 0) {
                char tmp[48]; strlcpy(tmp, bagItems[sel], 48);
                if (textInput("Edit Item:", tmp, 48) && tmp[0]) {
                    strlcpy(bagItems[sel], tmp, 48);
                    changed = true;
                }
                drawBagList(sel, scr);
            } else if ((k == 'q' || k == 'Q') && bagCount > 0) {
                char prompt[52]; snprintf(prompt, sizeof(prompt), "Qty: %.40s", bagItems[sel]);
                int newQty;
                if (numInput(prompt, bagQtys[sel], &newQty, 1, 99)) {
                    bagQtys[sel] = (uint8_t)newQty;
                    changed = true;
                }
                drawBagList(sel, scr);
            }
        }

        if (changed) { saveBag(); drawBagList(sel, scr); }
    }
}

// ── Spellbook ─────────────────────────────────────────────────────────────────

static void showToast(const char* msg);        // defined in Rest actions below
static bool spellDcAtk(int* dc, int* atk);     // defined with the class table below

static constexpr int SB_VISIBLE = 5;

// Keep the book grouped: stable insertion sort by level, cantrips first
// (insertion order preserved within a level). Cheap for max 40 spells.
static void sortSpells() {
    for (int i = 1; i < (int)currentCharacter.spellCount; i++) {
        Spell s = currentCharacter.spells[i];
        int j = i - 1;
        while (j >= 0 && currentCharacter.spells[j].level > s.level) {
            currentCharacter.spells[j + 1] = currentCharacter.spells[j];
            j--;
        }
        currentCharacter.spells[j + 1] = s;
    }
}

static void drawSpellbook(int sel, int scr) {
    int dc, atk;
    char sub[40];
    if (spellDcAtk(&dc, &atk))
        snprintf(sub, sizeof(sub), "%.18s  DC %d  Atk %+d", currentCharacter.name, dc, atk);
    else
        strlcpy(sub, currentCharacter.name, sizeof(sub));
    pageHeader("SPELLBOOK", sub);
    int cnt = currentCharacter.spellCount;

    if (cnt == 0) {
        M5Cardputer.Display.setTextColor(C_HINT, C_BG);
        M5Cardputer.Display.setTextSize(1);
        M5Cardputer.Display.drawString("No spells. Press N to add.", 4, 68);
        pgFooter("n=add   opt=back");
        return;
    }

    M5Cardputer.Display.setTextSize(1);
    for (int i = 0; i < SB_VISIBLE && scr + i < cnt; i++) {
        int idx = scr + i;
        int y   = 30 + i * 17;
        bool s  = (idx == sel);
        const Spell& sp = currentCharacter.spells[idx];

        // Level badge: [C] for cantrip, [1]-[9] for spell levels
        char badge[4];
        snprintf(badge, sizeof(badge), "[%c]", sp.level == 0 ? 'C' : ('0' + sp.level));

        M5Cardputer.Display.setTextColor(s ? C_GOLD : C_HINT, C_BG);
        M5Cardputer.Display.drawString(s ? ">" : " ", 4, y);
        M5Cardputer.Display.setTextColor(s ? C_GOLD : C_HINT, C_BG);
        M5Cardputer.Display.drawString(badge, 14, y);
        M5Cardputer.Display.setTextColor(sp.prepared ? C_GOLD : (s ? C_TEXT : C_HINT), C_BG);

        // Truncate name to fit after badge
        char nameDisp[26];
        strlcpy(nameDisp, sp.name, sizeof(nameDisp));
        M5Cardputer.Display.drawString(nameDisp, 38, y);

        if (sp.prepared) {   // prepared marker at the right edge
            M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
            M5Cardputer.Display.drawString("*", DISP_W - 10, y);
        }
    }

    if (cnt > SB_VISIBLE) {
        char ind[8]; snprintf(ind, sizeof(ind), "%d/%d", sel + 1, cnt);
        M5Cardputer.Display.setTextColor(C_HINT, C_BG);
        M5Cardputer.Display.drawString(ind, DISP_W - 36, 120);
    }

    M5Cardputer.Display.setTextColor(C_HINT, C_BG);
    M5Cardputer.Display.drawString("n=add e=edit p=prep u=undo del=rm 0-9", 4, 111);

    // Footer shows slot availability for the selected spell's level
    const Spell& cur = currentCharacter.spells[sel];
    if (cur.level > 0) {
        const auto& slot = currentCharacter.spellSlots[cur.level - 1];
        int rem = (int)slot.max - (int)slot.used; if (rem < 0) rem = 0;
        char f[40]; snprintf(f, sizeof(f), "enter=cast (%d slot%s left)   opt=back",
                             rem, rem == 1 ? "" : "s");
        pgFooter(f);
    } else {
        pgFooter("enter=cast (cantrip)   opt=back");
    }
}

static void spellbookPage() {
    drainKeyboard();
    sortSpells();   // group by level on entry (persisted on the next save)
    int sel = 0, scr = 0;
    int lastCast = -1;   // slot level of the last cast this visit (u=undo); -1 = none
    drawSpellbook(sel, scr);

    // After a sort, find a spell by name and move the cursor to it.
    auto locate = [&](const char* nm) {
        for (int i = 0; i < (int)currentCharacter.spellCount; i++)
            if (strcmp(currentCharacter.spells[i].name, nm) == 0) { sel = i; break; }
        if (sel >= scr + SB_VISIBLE) scr = sel - SB_VISIBLE + 1;
        if (sel < scr) scr = sel;
    };

    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
        auto st = M5Cardputer.Keyboard.keysState();
        if (st.opt) return;

        bool changed = false;

        // Enter = cast: burn a slot of the spell's level (cross-refs Spell Slots)
        if (st.enter && currentCharacter.spellCount > 0) {
            Spell& sp = currentCharacter.spells[sel];
            if (sp.level == 0) {
                showToast("Cantrip - no slot needed.");
            } else {
                auto& slot = currentCharacter.spellSlots[sp.level - 1];
                char msg[36];
                if (slot.used < slot.max) {
                    slot.used++;
                    lastCast = sp.level;
                    saveCharacter(currentCharacterPath, currentCharacter);
                    snprintf(msg, sizeof(msg), "Lv %u slot used (%d left)",
                             sp.level, (int)slot.max - (int)slot.used);
                } else {
                    snprintf(msg, sizeof(msg), "No Lv %u slots left!", sp.level);
                }
                showToast(msg);
            }
            drawSpellbook(sel, scr);
        }

        if (st.del && currentCharacter.spellCount > 0) {
            char msg[40];
            snprintf(msg, sizeof(msg), "Remove: %.32s?", currentCharacter.spells[sel].name);
            if (confirmDialog(msg)) {
                for (int i = sel; i < (int)currentCharacter.spellCount - 1; i++)
                    currentCharacter.spells[i] = currentCharacter.spells[i + 1];
                currentCharacter.spellCount--;
                if (sel >= (int)currentCharacter.spellCount && sel > 0) sel--;
                if (sel < scr) scr = sel;
                changed = true;
            }
            drawSpellbook(sel, scr);
        }

        for (auto k : st.word) {
            if (k == KEY_UP && sel > 0) {
                sel--; if (sel < scr) scr = sel;
                drawSpellbook(sel, scr);
            } else if (k == KEY_DOWN && sel < (int)currentCharacter.spellCount - 1) {
                sel++; if (sel >= scr + SB_VISIBLE) scr = sel - SB_VISIBLE + 1;
                drawSpellbook(sel, scr);
            } else if (k == 'u' || k == 'U') {
                // Undo the last cast made from this page — recovering a
                // fat-fingered Enter used to mean a trip to Spell Slots.
                if (lastCast > 0) {
                    auto& slot = currentCharacter.spellSlots[lastCast - 1];
                    if (slot.used > 0) {
                        slot.used--;
                        saveCharacter(currentCharacterPath, currentCharacter);
                        char msg[32];
                        snprintf(msg, sizeof(msg), "Lv %d slot recovered.", lastCast);
                        showToast(msg);
                    }
                    lastCast = -1;
                } else {
                    showToast("Nothing to undo.");
                }
                drawSpellbook(sel, scr);
            } else if ((k == 'p' || k == 'P') && currentCharacter.spellCount > 0) {
                currentCharacter.spells[sel].prepared = !currentCharacter.spells[sel].prepared;
                changed = true;
                drawSpellbook(sel, scr);
            } else if (k >= '0' && k <= '9') {
                // Jump to the first spell of that level (0 = cantrips)
                int lv = k - '0';
                for (int i = 0; i < (int)currentCharacter.spellCount; i++)
                    if (currentCharacter.spells[i].level == lv) {
                        sel = i;
                        if (sel >= scr + SB_VISIBLE) scr = sel - SB_VISIBLE + 1;
                        if (sel < scr) scr = sel;
                        drawSpellbook(sel, scr);
                        break;
                    }
            } else if ((k == 'e' || k == 'E') && currentCharacter.spellCount > 0) {
                Spell& sp = currentCharacter.spells[sel];
                char tmp[32]; strlcpy(tmp, sp.name, sizeof(tmp));
                if (textInput("Edit spell name:", tmp, sizeof(tmp)) && tmp[0]) {
                    strlcpy(sp.name, tmp, sizeof(sp.name));
                    int lvl = sp.level;
                    if (numInput("Level (0=cantrip):", lvl, &lvl, 0, 9))
                        sp.level = (uint8_t)lvl;
                    changed = true;
                    sortSpells();          // level may have changed — regroup
                    locate(tmp);
                }
                drawSpellbook(sel, scr);
            } else if ((k == 'n' || k == 'N') && currentCharacter.spellCount < 40) {
                char spName[32] = {};
                if (textInput("Spell name:", spName, sizeof(spName)) && spName[0]) {
                    int lvl = 0;
                    if (numInput("Level (0=cantrip):", 0, &lvl, 0, 9)) {
                        Spell& s = currentCharacter.spells[currentCharacter.spellCount];
                        strlcpy(s.name, spName, sizeof(s.name));
                        s.level    = (uint8_t)lvl;
                        s.prepared = false;
                        currentCharacter.spellCount++;
                        changed = true;
                        sortSpells();      // slot the new spell into its level group
                        locate(spName);
                    }
                }
                drawSpellbook(sel, scr);
            }
        }

        if (changed) saveCharacter(currentCharacterPath, currentCharacter);
    }
}

// ── Notes ─────────────────────────────────────────────────────────────────────

// Single wrap pass over the notes text: record each line's (start, len), the
// SAME break logic as the multiline editor (break at the last space before
// col 38, honor hard '\n') so view and editor can never disagree. Returns the
// line count.
static int wrapNotes(const char* text, uint8_t* ls, uint8_t* ll) {
    int len = (int)strlen(text);
    int n = 0, p = 0;
    while (p < len && n < 130) {
        ls[n] = (uint8_t)p;
        int rem = len - p, show, adv, nl = -1;
        for (int i = 0; i < rem && i < 38; i++)
            if (text[p + i] == '\n') { nl = i; break; }
        if (nl >= 0)        { show = nl;  adv = nl + 1; }   // consume the newline
        else if (rem <= 38) { show = rem; adv = rem;     }  // last line
        else {
            int brk = 38;
            while (brk > 0 && text[p + brk - 1] != ' ') brk--;
            if (brk == 0) { show = 38;      adv = 38;  }    // no space: hard cut
            else          { show = brk - 1; adv = brk; }    // break at space, consume it
        }
        ll[n] = (uint8_t)show; n++; p += adv;
    }
    return n;
}

constexpr int NOTES_VISIBLE = 5;

// scroll = first wrapped line shown; nLines = wrapNotes() count (view window).
static void drawNotes(const uint8_t* ls, const uint8_t* ll, int nLines, int scroll) {
    pageHeader("NOTES", currentCharacter.name);
    M5Cardputer.Display.setTextSize(1);

    const char* text = currentCharacter.notes;
    if (nLines == 0) {
        M5Cardputer.Display.setTextColor(C_HINT, C_BG);
        M5Cardputer.Display.drawString("No notes. Press E to add.", 4, 68);
    } else {
        M5Cardputer.Display.setTextColor(C_TEXT, C_BG);
        char line[40];
        for (int row = 0; row < NOTES_VISIBLE && scroll + row < nLines; row++) {
            int idx = scroll + row;
            int c = ll[idx]; if (c > 38) c = 38;
            memcpy(line, text + ls[idx], c);
            while (c > 0 && line[c - 1] == ' ') c--;
            line[c] = '\0';
            M5Cardputer.Display.drawString(line, 4, 32 + row * 16);
        }
        if (nLines > NOTES_VISIBLE) {
            char ind[8]; snprintf(ind, sizeof(ind), "%d/%d", scroll + 1, nLines);
            M5Cardputer.Display.setTextColor(C_HINT, C_BG);
            M5Cardputer.Display.drawString(ind, DISP_W - 30, 120);
        }
    }

    pgFooter(nLines > NOTES_VISIBLE ? AR_UD " scroll   e=edit   opt=back"
                                    : "e=edit   opt=back");
}

static void notesPage() {
    drainKeyboard();
    uint8_t ls[130], ll[130];
    int nLines = wrapNotes(currentCharacter.notes, ls, ll);
    int scroll = 0;
    int maxScroll = (nLines > NOTES_VISIBLE) ? nLines - NOTES_VISIBLE : 0;
    drawNotes(ls, ll, nLines, scroll);

    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
        auto st = M5Cardputer.Keyboard.keysState();
        if (st.opt) return;
        for (auto k : st.word) {
            if (k == KEY_UP && scroll > 0) {
                scroll--; drawNotes(ls, ll, nLines, scroll);
            } else if (k == KEY_DOWN && scroll < maxScroll) {
                scroll++; drawNotes(ls, ll, nLines, scroll);
            } else if (k == 'e' || k == 'E') {
                if (textInput("Notes:", currentCharacter.notes, sizeof(currentCharacter.notes), true))
                    saveCharacter(currentCharacterPath, currentCharacter);
                nLines    = wrapNotes(currentCharacter.notes, ls, ll);
                maxScroll = (nLines > NOTES_VISIBLE) ? nLines - NOTES_VISIBLE : 0;
                scroll    = 0;
                drawNotes(ls, ll, nLines, scroll);
            }
        }
    }
}

// ── Conditions ────────────────────────────────────────────────────────────────

static void drawConditions(int sel, int scr) {
    pageHeader("CONDITIONS", currentCharacter.name);
    M5Cardputer.Display.setTextSize(1);
    constexpr int COND_VISIBLE = 5;
    for (int i = 0; i < COND_VISIBLE && scr + i < COND_COUNT; i++) {
        int idx = scr + i;
        int y   = 32 + i * 17;
        bool s  = (idx == sel);
        bool on = currentCharacter.conditions[idx];
        M5Cardputer.Display.setTextColor(s ? C_GOLD : C_HINT, C_BG);
        M5Cardputer.Display.drawString(s ? ">" : " ", 4, y);
        M5Cardputer.Display.setTextColor(on ? C_GOLD : (s ? C_TEXT : C_HINT), C_BG);
        char row[24]; snprintf(row, sizeof(row), "[%c] %s", on ? 'x' : ' ', COND_NAMES[idx]);
        M5Cardputer.Display.drawString(row, 16, y);
    }
    pgFooter(AR_UD " nav   enter=toggle   opt=back");
}

static void conditionsPage() {
    drainKeyboard();
    int sel = 0, scr = 0;
    constexpr int COND_VISIBLE = 5;
    drawConditions(sel, scr);

    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
        auto st = M5Cardputer.Keyboard.keysState();
        if (st.opt) return;
        for (auto k : st.word) {
            // Wrap-around, matching the char menu (Unconscious is 13 presses otherwise)
            if (k == KEY_UP || k == KEY_DOWN) {
                sel = (k == KEY_UP) ? (sel - 1 + COND_COUNT) % COND_COUNT
                                    : (sel + 1) % COND_COUNT;
                if (sel < scr)                 scr = sel;
                if (sel >= scr + COND_VISIBLE) scr = sel - COND_VISIBLE + 1;
                drawConditions(sel, scr);
            }
        }
        if (st.enter) {
            currentCharacter.conditions[sel] = !currentCharacter.conditions[sel];
            saveCharacter(currentCharacterPath, currentCharacter);
            drawConditions(sel, scr);
        }
    }
}

// ── Origin Feat / Tools / Languages ───────────────────────────────────────────

// Draw `text` word-wrapped at 38 columns, up to maxLines rows of 10px.
static void drawWrapText(const char* text, int y, int maxLines) {
    int len = (int)strlen(text), pos = 0;
    char line[40];
    for (int row = 0; row < maxLines && pos < len; row++) {
        int count = len - pos;
        if (count > 38) {
            count = 38;
            int brk = count;
            while (brk > 0 && text[pos + brk - 1] != ' ') brk--;
            if (brk > 0) count = brk;
        }
        memcpy(line, text + pos, count);
        while (count > 0 && line[count - 1] == ' ') count--;
        line[count] = '\0';
        M5Cardputer.Display.drawString(line, 4, y + row * 10);
        pos += count;
        if (pos < len && text[pos] == ' ') pos++;
    }
}

static void drawFeatProfs() {
    pageHeader("FEAT & PROFS", currentCharacter.name);
    M5Cardputer.Display.setTextSize(1);
    struct Row { const char* lbl; const char* val; } rows[3] = {
        { "Origin Feat:", currentCharacter.feat  },
        { "Tools:",       currentCharacter.tools },
        { "Languages:",   currentCharacter.langs },
    };
    int y = 30;
    for (int i = 0; i < 3; i++) {
        M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
        M5Cardputer.Display.drawString(rows[i].lbl, 4, y);
        if (rows[i].val[0]) {
            M5Cardputer.Display.setTextColor(C_TEXT, C_BG);
            drawWrapText(rows[i].val, y + 10, 2);
        } else {
            M5Cardputer.Display.setTextColor(C_HINT, C_BG);
            M5Cardputer.Display.drawString("(none)", 4, y + 10);
        }
        y += 31;
    }
    pgFooter("f/t/l=edit   opt=back");
}

static void featProfsPage() {
    drainKeyboard();
    drawFeatProfs();
    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
        auto st = M5Cardputer.Keyboard.keysState();
        if (st.opt) return;
        for (auto k : st.word) {
            bool ed;
            if      (k == 'f' || k == 'F') ed = textInput("Origin Feat:", currentCharacter.feat,  sizeof(currentCharacter.feat));
            else if (k == 't' || k == 'T') ed = textInput("Tool profs:",  currentCharacter.tools, sizeof(currentCharacter.tools));
            else if (k == 'l' || k == 'L') ed = textInput("Languages:",   currentCharacter.langs, sizeof(currentCharacter.langs));
            else continue;
            if (ed) saveCharacter(currentCharacterPath, currentCharacter);
            drawFeatProfs();
        }
    }
}

// ── Character sub-menu ────────────────────────────────────────────────────────

// ── Rest actions ──────────────────────────────────────────────────────────────

static void showToast(const char* msg) {
    M5Cardputer.Display.fillScreen(C_BG);
    M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
    M5Cardputer.Display.setTextSize(1);
    int tx = (DISP_W - (int)strlen(msg) * 6) / 2;
    M5Cardputer.Display.drawString(msg, tx > 0 ? tx : 4, 62);
    // Skippable wait: drain the triggering key first so a held Enter doesn't
    // blow straight through, then any fresh keypress dismisses early.
    drainKeyboard();
    unsigned long t0 = millis();
    while (millis() - t0 < 1200) {
        M5Cardputer.update();
        if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) break;
    }
}

static void longRestAction() {
    if (!confirmDialog("Long Rest?", "Restores HP, slots, half hit dice.")) return;
    currentCharacter.hpCurrent = (int16_t)currentCharacter.hpMax;
    currentCharacter.hpTemp    = 0;
    // A long rest restores HALF your max hit dice, minimum 1 (PHB, both editions)
    {
        uint8_t regain = currentCharacter.hitDiceTotal / 2;
        if (regain < 1) regain = 1;
        uint16_t rem = (uint16_t)currentCharacter.hitDiceRemaining + regain;
        currentCharacter.hitDiceRemaining =
            (rem > currentCharacter.hitDiceTotal) ? currentCharacter.hitDiceTotal : (uint8_t)rem;
    }
    currentCharacter.deathSuccesses   = 0;
    currentCharacter.deathFailures    = 0;
    for (int i = 0; i < 9; i++) currentCharacter.spellSlots[i].used = 0;
    saveCharacter(currentCharacterPath, currentCharacter);
    showToast("Long rest complete.");
}

static void shortRestAction() {
    if (!confirmDialog("Short Rest?", "Restores hit dice. Adj. HP manually.")) return;
    currentCharacter.hitDiceRemaining = currentCharacter.hitDiceTotal;
    currentCharacter.deathSuccesses   = 0;
    currentCharacter.deathFailures    = 0;
    saveCharacter(currentCharacterPath, currentCharacter);
    showToast("Short rest complete.");
}

// Defined after the wizard data tables (needs CLASS_DATA + pickOrCustom).
static void multiclassPage();

static const char* const CM_ITEMS[] = {
    "Stats & Combat",
    "Skills & Saves",
    "HP Tracker",
    "Spell Slots",
    "Spellbook",
    "Currency",
    "Inventory",
    "Bag of Holding",
    "Conditions",
    "Feat & Profs",
    "Edit Stats",
    "Edit Attacks",
    "Multiclass",
    "Long Rest",
    "Short Rest",
    "Notes",
};
static constexpr int CM_COUNT   = 16;
static constexpr int CM_VISIBLE = 5;

static void drawCharMenu(int sel, int scr) {
    char sub[48];
    if (currentCharacter.class2[0])
        snprintf(sub, sizeof(sub), "%s %s %u/%s %u",
                 currentCharacter.race, currentCharacter.charClass, currentCharacter.level,
                 currentCharacter.class2, currentCharacter.level2);
    else
        snprintf(sub, sizeof(sub), "%s %s  Lv.%u",
                 currentCharacter.race, currentCharacter.charClass, currentCharacter.level);
    pageHeader(currentCharacter.name, sub);

    M5Cardputer.Display.setTextSize(1);
    for (int i = 0; i < CM_VISIBLE && scr + i < CM_COUNT; i++) {
        int idx = scr + i;
        int y   = 33 + i * 17;
        bool s  = (idx == sel);
        M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
        M5Cardputer.Display.drawString(s ? ">" : " ", 4, y);
        M5Cardputer.Display.setTextColor(s ? C_TEXT : C_HINT, C_BG);
        M5Cardputer.Display.drawString(CM_ITEMS[idx], 16, y);
    }
    pgFooter(AR_UD " nav   enter=select   opt=back");
}

void charMenuPage() {
    drainKeyboard();
    int sel = 0, scr = 0;
    drawCharMenu(sel, scr);

    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
        auto st = M5Cardputer.Keyboard.keysState();
        if (st.opt) { playClick(); return; }

        for (auto k : st.word) {
            // Wrap-around: 16 items is a long walk without it (Notes is 15 down)
            if (k == KEY_UP || k == KEY_DOWN) {
                sel = (k == KEY_UP) ? (sel - 1 + CM_COUNT) % CM_COUNT
                                    : (sel + 1) % CM_COUNT;
                if (sel < scr)                   scr = sel;
                if (sel >= scr + CM_VISIBLE)     scr = sel - CM_VISIBLE + 1;
                playClick();
                drawCharMenu(sel, scr);
            }
        }

        if (st.enter) {
            playClick();
            switch (sel) {
                case 0: statsPage();       break;
                case 1: skillsPage();      break;
                case 2: hpPage();          break;
                case 3: spellPage();        break;
                case 4: spellbookPage();    break;
                case 5: currencyPage();     break;
                case 6: inventoryPage();    break;
                case 7: bagPage();          break;
                case 8: conditionsPage();   break;
                case 9: featProfsPage();    break;
                case 10: statsEditPage();   break;
                case 11: attacksEditPage(); break;
                case 12: multiclassPage();  break;
                case 13: longRestAction();  break;
                case 14: shortRestAction(); break;
                case 15: notesPage();       break;
            }
            drawCharMenu(sel, scr);
        }
    }
}

// ── Race / Class lists & list-picker ─────────────────────────────────────────

// ── Wizard data tables ────────────────────────────────────────────────────────
#define SKB(i) (1u << (i))   // skill-index → bitmask bit (used by races and classes)
// Race: fixed ASI bonuses [str,dex,con,int,wis,cha], speed, number of user-choice
// +1 bonuses (e.g. Half-Elf picks 2 stats for +1 each), a bitmask of always-granted
// skill proficiencies (Keen Senses etc.), and flexAsi = the race uses a floating
// ASI, so its `bon` is only a seeded suggestion the player edits in the ASI screen.
struct RaceData { const char* name; int8_t bon[6]; uint8_t speed; uint8_t freeCount;
                  uint32_t skillGrant; bool flexAsi; };
static const RaceData RACE_DATA[] = {
    // PHB sub-races with fixed ASI
    { "Dragonborn",           { 2, 0, 0, 0, 0, 1}, 30, 0 },
    { "Dwarf (Hill)",         { 0, 0, 2, 0, 1, 0}, 25, 0 },
    { "Dwarf (Mountain)",     { 2, 0, 2, 0, 0, 0}, 25, 0 },
    { "Elf (High)",           { 0, 2, 0, 1, 0, 0}, 30, 0, SKB(SK_PERCEPTION) },  // Keen Senses
    { "Elf (Wood)",           { 0, 2, 0, 0, 1, 0}, 35, 0, SKB(SK_PERCEPTION) },
    { "Elf (Drow)",           { 0, 2, 0, 0, 0, 1}, 30, 0, SKB(SK_PERCEPTION) },
    { "Gnome (Forest)",       { 0, 1, 0, 2, 0, 0}, 25, 0 },
    { "Gnome (Rock)",         { 0, 0, 1, 2, 0, 0}, 25, 0 },
    { "Half-Elf",             { 0, 0, 0, 0, 0, 2}, 30, 2 },  // +2 CHA + pick 2 for +1
    { "Half-Orc",             { 2, 0, 1, 0, 0, 0}, 30, 0, SKB(SK_INTIMIDATION) },  // Menacing
    { "Halfling (Lightfoot)", { 0, 2, 0, 0, 0, 1}, 25, 0 },
    { "Halfling (Stout)",     { 0, 2, 1, 0, 0, 0}, 25, 0 },
    { "Human",                { 1, 1, 1, 1, 1, 1}, 30, 0 },
    { "Human (Variant)",      { 0, 0, 0, 0, 0, 0}, 30, 2 },  // pick any 2 for +1
    { "Tiefling",             { 0, 0, 0, 1, 0, 2}, 30, 0 },
    // Common supplement races
    { "Aasimar",              { 0, 0, 0, 0, 0, 2}, 30, 0 },
    { "Changeling",           { 0, 0, 0, 0, 0, 2}, 30, 1 },
    { "Firbolg",              { 1, 0, 0, 0, 2, 0}, 30, 0 },
    { "Genasi",               { 0, 0, 2, 0, 0, 0}, 30, 1 },  // CON+2 + pick 1 for subrace
    { "Githyanki",            { 2, 0, 0, 1, 0, 0}, 30, 0 },
    { "Githzerai",            { 0, 0, 0, 2, 1, 0}, 30, 0 },
    { "Goblin",               { 0, 2, 1, 0, 0, 0}, 30, 0 },
    { "Goliath",              { 2, 0, 1, 0, 0, 0}, 30, 0, SKB(SK_ATHLETICS) },  // Natural Athlete
    { "Kenku",                { 0, 2, 0, 0, 1, 0}, 30, 0 },
    { "Lizardfolk",           { 0, 0, 2, 0, 1, 0}, 30, 0 },
    { "Orc",                  { 2, 0, 1, 0, 0, 0}, 30, 0 },
    { "Satyr",                { 0, 1, 0, 0, 0, 2}, 35, 0 },
    { "Shifter",              { 0, 2, 0, 0, 0, 0}, 30, 0 },
    { "Tabaxi",               { 0, 2, 0, 0, 0, 1}, 30, 0, SKB(SK_PERCEPTION)|SKB(SK_STEALTH) },  // Cat's Talent
    { "Warforged",            { 0, 0, 2, 0, 0, 0}, 30, 1 },  // CON+2 + pick 1
    // Ravnica / Theros / other sourcebooks
    { "Leonin",               { 2, 0, 1, 0, 0, 0}, 35, 0 },
    { "Loxodon",              { 0, 0, 2, 0, 1, 0}, 30, 0 },
    { "Minotaur",             { 2, 0, 1, 0, 0, 0}, 30, 0 },
    { "Simic Hybrid",         { 0, 0, 2, 0, 0, 0}, 30, 1 },  // CON+2 + pick 1
    { "Tortle",               { 2, 0, 0, 0, 1, 0}, 30, 0 },
    { "Vedalken",             { 0, 0, 0, 2, 1, 0}, 30, 0 },
    { "Yuan-Ti Pureblood",    { 0, 0, 0, 1, 0, 2}, 30, 0 },
    // Wild Beyond the Witchlight / Strixhaven / Locathah Rising (flexible-ASI races,
    // given a thematic fixed spread here to match this table's fixed-ASI convention)
    { "Fairy",                { 0, 2, 0, 0, 0, 1}, 30, 0, 0,                 true },  // floating ASI
    { "Harengon",             { 0, 2, 0, 0, 1, 0}, 30, 0, SKB(SK_PERCEPTION), true },  // Leporine Senses
    { "Locathah",             { 2, 0, 0, 0, 1, 0}, 30, 0 },  // fixed ASI (Locathah Rising)
    { "Owlin",                { 0, 2, 0, 0, 1, 0}, 30, 0, SKB(SK_STEALTH),    true },  // Silent Feathers
};
static constexpr int RACE_DATA_COUNT = (int)(sizeof(RACE_DATA)/sizeof(RACE_DATA[0]));

// Class: hit die, two save proficiency indices (0=STR…5=CHA), skill pick count,
// a bitmask of allowed skills (one bit per SkillIndex value), the caster
// progression kind (drives auto-filled spell slot maxima), and the PHB'24
// "gold instead of starting equipment" amount (Artificer: Tasha's average).
// Skill lists are the 2024 versions — 2024 added Persuasion to Fighter and
// Nature to Wizard; every other class list is identical in 2014 and 2024.
enum : uint8_t { CAST_NONE = 0, CAST_FULL, CAST_HALF, CAST_HALF_UP, CAST_PACT };
struct ClassData {
    const char* name;
    uint8_t  hitDie;
    uint8_t  saveA, saveB;
    uint8_t  picks;
    uint32_t skillMask;
    uint8_t  caster;
    uint16_t gold;
    uint8_t  castStat;   // casting ability 0=STR…5=CHA, 255 = non-caster
};
static const ClassData CLASS_DATA[] = {
    { "Artificer",  8,  2/*CON*/, 3/*INT*/, 2,
      SKB(SK_ARCANA)|SKB(SK_HISTORY)|SKB(SK_INVESTIGATION)|SKB(SK_MEDICINE)|SKB(SK_NATURE)|SKB(SK_PERCEPTION)|SKB(SK_SLEIGHT_OF_HAND),
      CAST_HALF_UP, 125, 3 },
    { "Barbarian", 12,  0/*STR*/, 2/*CON*/, 2,
      SKB(SK_ANIMAL_HANDLING)|SKB(SK_ATHLETICS)|SKB(SK_INTIMIDATION)|SKB(SK_NATURE)|SKB(SK_PERCEPTION)|SKB(SK_SURVIVAL),
      CAST_NONE, 75, 255 },
    { "Bard",       8,  1/*DEX*/, 5/*CHA*/, 3,
      (1u<<SK_COUNT)-1u,   // any skill
      CAST_FULL, 90, 5 },
    { "Cleric",     8,  4/*WIS*/, 5/*CHA*/, 2,
      SKB(SK_HISTORY)|SKB(SK_INSIGHT)|SKB(SK_MEDICINE)|SKB(SK_PERSUASION)|SKB(SK_RELIGION),
      CAST_FULL, 110, 4 },
    { "Druid",      8,  3/*INT*/, 4/*WIS*/, 2,
      SKB(SK_ANIMAL_HANDLING)|SKB(SK_ARCANA)|SKB(SK_INSIGHT)|SKB(SK_MEDICINE)|SKB(SK_NATURE)|SKB(SK_PERCEPTION)|SKB(SK_RELIGION)|SKB(SK_SURVIVAL),
      CAST_FULL, 50, 4 },
    { "Fighter",   10,  0/*STR*/, 2/*CON*/, 2,
      SKB(SK_ACROBATICS)|SKB(SK_ANIMAL_HANDLING)|SKB(SK_ATHLETICS)|SKB(SK_HISTORY)|SKB(SK_INSIGHT)|SKB(SK_INTIMIDATION)|SKB(SK_PERCEPTION)|SKB(SK_PERSUASION)|SKB(SK_SURVIVAL),
      CAST_NONE, 155, 255 },
    { "Monk",       8,  0/*STR*/, 1/*DEX*/, 2,
      SKB(SK_ACROBATICS)|SKB(SK_ATHLETICS)|SKB(SK_HISTORY)|SKB(SK_INSIGHT)|SKB(SK_RELIGION)|SKB(SK_STEALTH),
      CAST_NONE, 50, 255 },
    { "Paladin",   10,  4/*WIS*/, 5/*CHA*/, 2,
      SKB(SK_ATHLETICS)|SKB(SK_INSIGHT)|SKB(SK_INTIMIDATION)|SKB(SK_MEDICINE)|SKB(SK_PERSUASION)|SKB(SK_RELIGION),
      CAST_HALF, 150, 5 },
    { "Ranger",    10,  0/*STR*/, 1/*DEX*/, 3,
      SKB(SK_ANIMAL_HANDLING)|SKB(SK_ATHLETICS)|SKB(SK_INSIGHT)|SKB(SK_INVESTIGATION)|SKB(SK_NATURE)|SKB(SK_PERCEPTION)|SKB(SK_STEALTH)|SKB(SK_SURVIVAL),
      CAST_HALF, 150, 4 },
    { "Rogue",      8,  1/*DEX*/, 3/*INT*/, 4,
      SKB(SK_ACROBATICS)|SKB(SK_ATHLETICS)|SKB(SK_DECEPTION)|SKB(SK_INSIGHT)|SKB(SK_INTIMIDATION)|SKB(SK_INVESTIGATION)|SKB(SK_PERCEPTION)|SKB(SK_PERFORMANCE)|SKB(SK_PERSUASION)|SKB(SK_SLEIGHT_OF_HAND)|SKB(SK_STEALTH),
      CAST_NONE, 100, 255 },
    { "Sorcerer",   6,  2/*CON*/, 5/*CHA*/, 2,
      SKB(SK_ARCANA)|SKB(SK_DECEPTION)|SKB(SK_INSIGHT)|SKB(SK_INTIMIDATION)|SKB(SK_PERSUASION)|SKB(SK_RELIGION),
      CAST_FULL, 50, 5 },
    { "Warlock",    8,  4/*WIS*/, 5/*CHA*/, 2,
      SKB(SK_ARCANA)|SKB(SK_DECEPTION)|SKB(SK_HISTORY)|SKB(SK_INTIMIDATION)|SKB(SK_INVESTIGATION)|SKB(SK_NATURE)|SKB(SK_RELIGION),
      CAST_PACT, 100, 5 },
    { "Wizard",     6,  3/*INT*/, 4/*WIS*/, 2,
      SKB(SK_ARCANA)|SKB(SK_HISTORY)|SKB(SK_INSIGHT)|SKB(SK_INVESTIGATION)|SKB(SK_MEDICINE)|SKB(SK_NATURE)|SKB(SK_RELIGION),
      CAST_FULL, 55, 3 },
};
static constexpr int CLASS_DATA_COUNT = (int)(sizeof(CLASS_DATA)/sizeof(CLASS_DATA[0]));

static const ClassData* findClass(const char* name) {
    for (int i = 0; i < CLASS_DATA_COUNT; i++)
        if (strcmp(CLASS_DATA[i].name, name) == 0) return &CLASS_DATA[i];
    return nullptr;
}

// Spell save DC (8 + prof + casting mod) and spell attack bonus (prof + mod)
// for the current character — derived, never stored. False for custom classes
// and non-casters. When the primary class can't cast, falls back to the second
// class's casting stat (Fighter 3 / Wizard 2 etc.). Forward-declared above the
// Spellbook page, which shows it.
static bool spellDcAtk(int* dc, int* atk) {
    const ClassData* cd = findClass(currentCharacter.charClass);
    if (!cd || cd->castStat > 5) {
        cd = findClass(currentCharacter.class2);
        if (!cd || cd->castStat > 5) return false;
    }
    const uint8_t sc[6] = { currentCharacter.str,   currentCharacter.dex,
                            currentCharacter.con,   currentCharacter.intel,
                            currentCharacter.wis,   currentCharacter.cha };
    int m  = abilityMod(sc[cd->castStat]);
    int pb = profBonus(totalLevel(currentCharacter));
    *dc  = 8 + pb + m;
    *atk = pb + m;
    return true;
}

// Spell slots for full casters by character level (identical in 2014/2024).
// Row = level 1-20, column = slot level 1-9. 180 bytes in flash.
static const uint8_t FULL_SLOTS[20][9] = {
    {2,0,0,0,0,0,0,0,0}, {3,0,0,0,0,0,0,0,0}, {4,2,0,0,0,0,0,0,0},
    {4,3,0,0,0,0,0,0,0}, {4,3,2,0,0,0,0,0,0}, {4,3,3,0,0,0,0,0,0},
    {4,3,3,1,0,0,0,0,0}, {4,3,3,2,0,0,0,0,0}, {4,3,3,3,1,0,0,0,0},
    {4,3,3,3,2,0,0,0,0}, {4,3,3,3,2,1,0,0,0}, {4,3,3,3,2,1,0,0,0},
    {4,3,3,3,2,1,1,0,0}, {4,3,3,3,2,1,1,0,0}, {4,3,3,3,2,1,1,1,0},
    {4,3,3,3,2,1,1,1,0}, {4,3,3,3,2,1,1,1,1}, {4,3,3,3,3,1,1,1,1},
    {4,3,3,3,3,2,1,1,1}, {4,3,3,3,3,2,2,1,1},
};

// Warlock Pact Magic, ADDED onto whatever slots are already set: slots at the
// single pact-slot level, plus one pip per Mystic Arcanum (6th-9th) so those
// once-per-long-rest castings are trackable too.
static void addPactSlots(Character& nc, int L) {
    if (L < 1) L = 1; if (L > 20) L = 20;
    int num = (L >= 17) ? 4 : (L >= 11) ? 3 : (L >= 2) ? 2 : 1;
    int slv = (L >= 9) ? 5 : (L >= 7) ? 4 : (L >= 5) ? 3 : (L >= 3) ? 2 : 1;
    nc.spellSlots[slv - 1].max += (uint8_t)num;
    if (L >= 11) nc.spellSlots[5].max += 1;   // Mystic Arcanum 6th
    if (L >= 13) nc.spellSlots[6].max += 1;   // 7th
    if (L >= 15) nc.spellSlots[7].max += 1;   // 8th
    if (L >= 17) nc.spellSlots[8].max += 1;   // 9th
}

// Fill spell slot maxima from one or two classes (c2 = nullptr when
// single-classed). PHB multiclassing rules:
// - Both classes have Spellcasting → shared slots from the combined caster
//   level = full-caster levels + floor(half-caster levels / 2) (the Artificer
//   rounds up), indexed into FULL_SLOTS.
// - Only ONE class has Spellcasting → that class keeps its own single-class
//   progression: half casters use the full-caster row at ceil(level/2); under
//   2014 rules Paladin/Ranger have no slots at level 1 (Spellcasting arrives
//   at 2), while 2024 gives them slots from level 1. Artificer rounds up from
//   level 1 in both editions.
// - Warlock Pact Magic never joins the shared math — it is computed separately
//   and ADDED on top (addPactSlots), so pact slots stay additive.
static void applyMulticlassSlots(Character& nc, const ClassData* c1, int L1,
                                 const ClassData* c2, int L2, bool rules2024) {
    for (int i = 0; i < 9; i++) { nc.spellSlots[i].max = 0; nc.spellSlots[i].used = 0; }

    struct { const ClassData* cd; int L; } cls[2] = { { c1, L1 }, { c2, L2 } };
    for (auto& e : cls) { if (e.L < 1) e.L = 1; if (e.L > 20) e.L = 20; }

    auto isSpellcaster = [](const ClassData* cd) {
        return cd && (cd->caster == CAST_FULL || cd->caster == CAST_HALF ||
                      cd->caster == CAST_HALF_UP);
    };
    int nCasters = (int)isSpellcaster(c1) + (int)isSpellcaster(c2);

    if (nCasters == 2) {
        int cl = 0;
        for (auto& e : cls) switch (e.cd->caster) {
            case CAST_FULL:    cl += e.L;           break;
            case CAST_HALF:    cl += e.L / 2;       break;
            case CAST_HALF_UP: cl += (e.L + 1) / 2; break;
            default: break;
        }
        if (cl > 20) cl = 20;
        if (cl > 0)
            for (int i = 0; i < 9; i++) nc.spellSlots[i].max = FULL_SLOTS[cl - 1][i];
    } else if (nCasters == 1) {
        for (auto& e : cls) {
            if (!isSpellcaster(e.cd)) continue;
            switch (e.cd->caster) {
                case CAST_FULL:
                    for (int i = 0; i < 9; i++) nc.spellSlots[i].max = FULL_SLOTS[e.L - 1][i];
                    break;
                case CAST_HALF:
                    if (!rules2024 && e.L == 1) break;
                    // fall through
                case CAST_HALF_UP: {
                    int r = (e.L + 1) / 2;
                    for (int i = 0; i < 9; i++) nc.spellSlots[i].max = FULL_SLOTS[r - 1][i];
                    break;
                }
                default: break;
            }
        }
    }

    for (auto& e : cls)
        if (e.cd && e.cd->caster == CAST_PACT) addPactSlots(nc, e.L);
}

// Single-class wrapper — the character-creation wizard's entry point.
// Custom class (cd == nullptr) gets zeros; set maxima on the Spell Slots page.
static void applyClassSlots(Character& nc, const ClassData* cd, bool rules2024) {
    applyMulticlassSlots(nc, cd, nc.level, nullptr, 0, rules2024);
}

// Background: two granted skill proficiencies plus (2024 rules) the three
// abilities eligible for the background ASI (indices 0=STR…5=CHA). All 16
// PHB'24 backgrounds are here with their 2024 skills; the four extra entries
// marked "2014" are legacy backgrounds that no longer exist in 2024 — their
// ab[0]==BG_ANY, which opens the ASI to all six abilities per the PHB'24
// older-books rule. Origin feats are noted in comments only (no feat data,
// per the no-compendium mission).
static constexpr uint8_t BG_ANY = 0xFF;
struct BgData { const char* name; uint8_t sk1, sk2; uint8_t ab[3];
                const char* feat; const char* tool; };
static const BgData BG_DATA[] = {
    { "Acolyte",       SK_INSIGHT,         SK_RELIGION,       {3,4,5}, "Magic Initiate (Cleric)", "Calligrapher's Supplies" },
    { "Artisan",       SK_INVESTIGATION,   SK_PERSUASION,     {0,1,3}, "Crafter",                 "Artisan's Tools (choice)" },
    { "Charlatan",     SK_DECEPTION,       SK_SLEIGHT_OF_HAND,{1,2,5}, "Skilled",                 "Forgery Kit" },
    { "Criminal",      SK_SLEIGHT_OF_HAND, SK_STEALTH,        {1,2,3}, "Alert",                   "Thieves' Tools" },   // 2014 gave Deception instead of SoH
    { "Entertainer",   SK_ACROBATICS,      SK_PERFORMANCE,    {0,1,5}, "Musician",                "Musical Instrument (choice)" },
    { "Farmer",        SK_ANIMAL_HANDLING, SK_NATURE,         {0,2,4}, "Tough",                   "Carpenter's Tools" },
    { "Folk Hero",     SK_ANIMAL_HANDLING, SK_SURVIVAL,       {BG_ANY,BG_ANY,BG_ANY}, "",         "Artisan's Tools, Vehicles (land)" }, // 2014
    { "Guard",         SK_ATHLETICS,       SK_PERCEPTION,     {0,3,4}, "Alert",                   "Gaming Set (choice)" },
    { "Guide",         SK_STEALTH,         SK_SURVIVAL,       {1,2,4}, "Magic Initiate (Druid)",  "Cartographer's Tools" },
    { "Guild Artisan", SK_INSIGHT,         SK_PERSUASION,     {BG_ANY,BG_ANY,BG_ANY}, "",         "Artisan's Tools" },                  // 2014
    { "Hermit",        SK_MEDICINE,        SK_RELIGION,       {2,4,5}, "Healer",                  "Herbalism Kit" },
    { "Merchant",      SK_ANIMAL_HANDLING, SK_PERSUASION,     {2,3,5}, "Lucky",                   "Navigator's Tools" },
    { "Noble",         SK_HISTORY,         SK_PERSUASION,     {0,3,5}, "Skilled",                 "Gaming Set (choice)" },
    { "Outlander",     SK_ATHLETICS,       SK_SURVIVAL,       {BG_ANY,BG_ANY,BG_ANY}, "",         "Musical Instrument" },               // 2014
    { "Sage",          SK_ARCANA,          SK_HISTORY,        {2,3,4}, "Magic Initiate (Wizard)", "Calligrapher's Supplies" },
    { "Sailor",        SK_ACROBATICS,      SK_PERCEPTION,     {0,1,4}, "Tavern Brawler",          "Navigator's Tools" },   // 2014 gave Athletics instead of Acrobatics
    { "Scribe",        SK_INVESTIGATION,   SK_PERCEPTION,     {1,3,4}, "Skilled",                 "Calligrapher's Supplies" },
    { "Soldier",       SK_ATHLETICS,       SK_INTIMIDATION,   {0,1,2}, "Savage Attacker",         "Gaming Set (choice)" },
    { "Urchin",        SK_SLEIGHT_OF_HAND, SK_STEALTH,        {BG_ANY,BG_ANY,BG_ANY}, "",         "Disguise Kit, Thieves' Tools" },     // 2014
    { "Wayfarer",      SK_INSIGHT,         SK_STEALTH,        {1,4,5}, "Lucky",                   "Thieves' Tools" },
};
static constexpr int BG_DATA_COUNT = (int)(sizeof(BG_DATA)/sizeof(BG_DATA[0]));

// Common subclasses per class (names only — no feature data). The wizard offers
// these as a picker keyed by class; custom/unknown classes fall back to free text.
static const char* const SUB_ARTIFICER[] = { "Alchemist","Armorer","Artillerist","Battle Smith" };
static const char* const SUB_BARBARIAN[] = { "Berserker","Totem Warrior","Ancestral Guardian","Storm Herald","Zealot","Beast","Wild Magic" };
static const char* const SUB_BARD[]      = { "Lore","Valor","Glamour","Swords","Whispers","Eloquence","Creation","Spirits" };
static const char* const SUB_CLERIC[]    = { "Knowledge","Life","Light","Nature","Tempest","Trickery","War","Death","Forge","Grave","Order","Peace","Twilight" };
static const char* const SUB_DRUID[]     = { "Land","Moon","Dreams","Shepherd","Spores","Stars","Wildfire" };
static const char* const SUB_FIGHTER[]   = { "Champion","Battle Master","Eldritch Knight","Arcane Archer","Cavalier","Samurai","Psi Warrior","Rune Knight","Echo Knight" };
static const char* const SUB_MONK[]      = { "Open Hand","Shadow","Four Elements","Drunken Master","Kensei","Sun Soul","Mercy","Astral Self","Ascendant Dragon" };
static const char* const SUB_PALADIN[]   = { "Devotion","Ancients","Vengeance","Conquest","Redemption","Glory","Watchers","Oathbreaker" };
static const char* const SUB_RANGER[]    = { "Hunter","Beast Master","Gloom Stalker","Horizon Walker","Monster Slayer","Fey Wanderer","Swarmkeeper","Drakewarden" };
static const char* const SUB_ROGUE[]     = { "Thief","Assassin","Arcane Trickster","Mastermind","Swashbuckler","Inquisitive","Scout","Soulknife","Phantom" };
static const char* const SUB_SORCERER[]  = { "Draconic","Wild Magic","Divine Soul","Shadow","Storm","Aberrant Mind","Clockwork Soul" };
static const char* const SUB_WARLOCK[]   = { "Fiend","Archfey","Great Old One","Celestial","Hexblade","Fathomless","Genie","Undead" };
static const char* const SUB_WIZARD[]    = { "Abjuration","Conjuration","Divination","Enchantment","Evocation","Illusion","Necromancy","Transmutation","Bladesinging","War Magic" };

struct SubclassList { const char* cls; const char* const* subs; uint8_t n; };
#define SUBN(a) (uint8_t)(sizeof(a)/sizeof((a)[0]))
static const SubclassList SUBCLASS_TABLE[] = {
    { "Artificer", SUB_ARTIFICER, SUBN(SUB_ARTIFICER) },
    { "Barbarian", SUB_BARBARIAN, SUBN(SUB_BARBARIAN) },
    { "Bard",      SUB_BARD,      SUBN(SUB_BARD)      },
    { "Cleric",    SUB_CLERIC,    SUBN(SUB_CLERIC)    },
    { "Druid",     SUB_DRUID,     SUBN(SUB_DRUID)     },
    { "Fighter",   SUB_FIGHTER,   SUBN(SUB_FIGHTER)   },
    { "Monk",      SUB_MONK,      SUBN(SUB_MONK)      },
    { "Paladin",   SUB_PALADIN,   SUBN(SUB_PALADIN)   },
    { "Ranger",    SUB_RANGER,    SUBN(SUB_RANGER)    },
    { "Rogue",     SUB_ROGUE,     SUBN(SUB_ROGUE)     },
    { "Sorcerer",  SUB_SORCERER,  SUBN(SUB_SORCERER)  },
    { "Warlock",   SUB_WARLOCK,   SUBN(SUB_WARLOCK)   },
    { "Wizard",    SUB_WIZARD,    SUBN(SUB_WIZARD)    },
};
static constexpr int SUBCLASS_TABLE_COUNT = (int)(sizeof(SUBCLASS_TABLE)/sizeof(SUBCLASS_TABLE[0]));

// Scrollable list picker with letter-jump. "Custom..." is appended as the last entry.
// Selecting Custom opens textInput. Returns false if the user cancels (opt).
static WizR pickOrCustom(const char* title, const char* const* opts, int count,
                          char* out, int maxLen) {
    drainKeyboard();
    int sel = 0, scr = 0;
    constexpr int VIS   = 5;
    int           total = count + 1; // +1 for "Custom..."

    // Preselect the current value if `out` already holds one (back-navigation).
    if (out[0]) for (int i = 0; i < count; i++)
        if (strcmp(opts[i], out) == 0) { sel = i; scr = (sel > VIS/2) ? sel - VIS/2 : 0;
            if (scr + VIS > total) scr = (total > VIS) ? total - VIS : 0; break; }

    auto draw = [&]() {
        pageHeader(title, nullptr);
        M5Cardputer.Display.setTextSize(1);
        for (int i = 0; i < VIS && scr + i < total; i++) {
            int idx = scr + i;
            int y   = 32 + i * 17;
            bool s  = (idx == sel);
            M5Cardputer.Display.setTextColor(s ? C_GOLD : C_HINT, C_BG);
            M5Cardputer.Display.drawString(s ? ">" : " ", 4, y);
            M5Cardputer.Display.setTextColor(s ? C_TEXT : C_HINT, C_BG);
            const char* label = (idx < count) ? opts[idx] : "Custom...";
            M5Cardputer.Display.drawString(label, 16, y);
        }
        pgFooter(AR_UD " nav  letter=jump  enter=ok  opt=back");
    };
    draw();

    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
        auto st = M5Cardputer.Keyboard.keysState();
        if (st.opt) { g_wizExit = WR_BACK; return WR_BACK; }

        for (auto k : st.word) {
            if (k == '`') { g_wizExit = WR_CANCEL; return WR_CANCEL; }
            if (k == KEY_UP && sel > 0) {
                sel--; if (sel < scr) scr = sel; draw();
            } else if (k == KEY_DOWN && sel < total - 1) {
                sel++; if (sel >= scr + VIS) scr = sel - VIS + 1; draw();
            } else if ((k >= 'a' && k <= 'z') || (k >= 'A' && k <= 'Z')) {
                // Letter-jump: find first option whose name starts with this letter
                char upper = (k >= 'a') ? k - 'a' + 'A' : k;
                for (int i = 0; i < count; i++) {
                    if (opts[i][0] == upper) {
                        sel = i;
                        scr = (sel > VIS / 2) ? sel - VIS / 2 : 0;
                        if (scr + VIS > total) scr = (total > VIS) ? total - VIS : 0;
                        draw(); break;
                    }
                }
            }
        }

        if (st.enter) {
            if (sel < count) {
                strlcpy(out, opts[sel], maxLen);
                return WR_NEXT;
            }
            // Custom... → free-text entry (its own opt returns to this list)
            char tmp[32]; tmp[0] = '\0';
            if (textInput(title, tmp, sizeof(tmp)) && tmp[0]) {
                strlcpy(out, tmp, maxLen);
                return WR_NEXT;
            }
            draw();   // custom cancelled → stay in the picker
        }
    }
}

// ── Character creation wizard ─────────────────────────────────────────────────

// Toggle-list page used for save profs and skill profs during wizard.
// fn=proceed, opt=back, backtick(esc)=cancel, enter=toggle.
// maxChecked >= 0: cap on non-locked checked items (shows current/max in subtitle).
// locked[i]=true: item is pre-checked and cannot be unchecked (background-granted skills).
// Returns false if user cancels.
static WizR wizToggleList(const char* title, const char* sub,
                           const char* const* labels, bool* flags, int count,
                           int maxChecked = -1, const bool* locked = nullptr) {
    drainKeyboard();
    int sel = 0, scr = 0;
    constexpr int VIS = 5;

    // Count checked items that are not locked (user choices only)
    auto countFree = [&]() {
        int n = 0;
        for (int i = 0; i < count; i++)
            if (flags[i] && !(locked && locked[i])) n++;
        return n;
    };

    auto draw = [&]() {
        char fullSub[48];
        if (maxChecked >= 0) {
            snprintf(fullSub, sizeof(fullSub), "%s  (%d/%d)",
                     sub ? sub : "", countFree(), maxChecked);
        } else {
            strlcpy(fullSub, sub ? sub : "", sizeof(fullSub));
        }
        pageHeader(title, fullSub[0] ? fullSub : nullptr);
        M5Cardputer.Display.setTextSize(1);
        for (int i = 0; i < VIS && scr + i < count; i++) {
            int idx = scr + i;
            int y   = 32 + i * 17;
            bool s  = (idx == sel);
            bool on = flags[idx];
            bool lk = locked && locked[idx];
            M5Cardputer.Display.setTextColor(s ? C_GOLD : C_HINT, C_BG);
            M5Cardputer.Display.drawString(s ? ">" : " ", 4, y);
            // Locked items shown in cyan; checked non-locked in gold; unchecked in hint/text
            uint16_t tc = lk ? TFT_CYAN : (on ? C_GOLD : (s ? C_TEXT : C_HINT));
            M5Cardputer.Display.setTextColor(tc, C_BG);
            char row[36];
            snprintf(row, sizeof(row), "[%c] %s%s", on ? 'x' : ' ', labels[idx], lk ? "*" : "");
            M5Cardputer.Display.drawString(row, 16, y);
        }
        pgFooter("enter=toggle  fn=done  opt=back");
    };
    draw();

    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
        auto st = M5Cardputer.Keyboard.keysState();
        if (st.opt)  { g_wizExit = WR_BACK; return WR_BACK; }
        if (st.fn)   return WR_NEXT;
        for (auto k : st.word) {
            if (k == '`') { g_wizExit = WR_CANCEL; return WR_CANCEL; }
            if (k == KEY_UP && sel > 0) {
                sel--; if (sel < scr) scr = sel; draw();
            } else if (k == KEY_DOWN && sel < count - 1) {
                sel++; if (sel >= scr + VIS) scr = sel - VIS + 1; draw();
            }
        }
        if (st.enter) {
            if (locked && locked[sel]) { /* locked — cannot toggle */ }
            else if (flags[sel]) {
                flags[sel] = false; draw();
            } else if (maxChecked < 0 || countFree() < maxChecked) {
                flags[sel] = true; draw();
            }
        }
    }
}

// Let user pick `count` stats to receive +1 bonus each (for races with free ASI picks,
// e.g. Half-Elf: +2 CHA fixed + pick any 2 for +1 each).
// chosen[6] output: true at each stat index that was selected.
static WizR wizPickFreeStats(int count, bool chosen[6]) {
    drainKeyboard();   // caller clears `chosen` when the race changes; keep picks on re-entry
    int sel = 0;
    static const char* const STAT_LABELS[] = {
        "STR (+1)", "DEX (+1)", "CON (+1)", "INT (+1)", "WIS (+1)", "CHA (+1)"
    };

    auto countChosen = [&]() { int n=0; for(int i=0;i<6;i++) if(chosen[i]) n++; return n; };
    auto draw = [&]() {
        int rem = count - countChosen();
        char sub[32];
        if (rem > 0) snprintf(sub, sizeof(sub), "Pick %d more", rem);
        else strlcpy(sub, "fn=confirm when done", sizeof(sub));
        pageHeader("RACE BONUSES", sub);
        M5Cardputer.Display.setTextSize(1);
        for (int i = 0; i < 6; i++) {
            int y = 32 + i * 15;
            bool s = (i == sel);
            M5Cardputer.Display.setTextColor(s ? C_GOLD : C_HINT, C_BG);
            M5Cardputer.Display.drawString(s ? ">" : " ", 4, y);
            M5Cardputer.Display.setTextColor(chosen[i] ? C_GOLD : (s ? C_TEXT : C_HINT), C_BG);
            char row[24]; snprintf(row, sizeof(row), "[%c] %s", chosen[i] ? 'x' : ' ', STAT_LABELS[i]);
            M5Cardputer.Display.drawString(row, 16, y);
        }
        pgFooter("enter=toggle  fn=done  opt=back");
    };
    draw();

    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
        auto st = M5Cardputer.Keyboard.keysState();
        if (st.opt) { g_wizExit = WR_BACK; return WR_BACK; }
        if (st.fn && countChosen() == count) return WR_NEXT;
        for (auto k : st.word) {
            if (k == '`') { g_wizExit = WR_CANCEL; return WR_CANCEL; }
            if (k == KEY_UP && sel > 0) { sel--; draw(); }
            else if (k == KEY_DOWN && sel < 5) { sel++; draw(); }
        }
        if (st.enter) {
            if (chosen[sel]) { chosen[sel] = false; draw(); }
            else if (countChosen() < count) { chosen[sel] = true; draw(); }
        }
    }
}

// ── Stat generation ──────────────────────────────────────────────────────────
// Ability-score method chooser: 0=Manual entry, 1=Standard array, 2=Roll 4d6.
// Writes the chosen method to *outMethod on WR_NEXT.
static WizR wizStatMethod(int* outMethod) {
    drainKeyboard();
    static const char* const METHODS[] = { "Manual entry", "Standard array", "Roll 4d6 drop low", "Point buy" };
    static const char* const HINTS[]   = { " -type each score", " -15 14 13 12 10 8", " -auto-roll a pool", " -27 pts, scores 8-15" };
    constexpr int N = 4;
    int sel = (*outMethod >= 0 && *outMethod < N) ? *outMethod : 0;
    auto draw = [&]() {
        pageHeader("ABILITY SCORES", "how to generate?");
        M5Cardputer.Display.setTextSize(1);
        for (int i = 0; i < N; i++) {
            int y = 32 + i * 22;
            bool s = (i == sel);
            M5Cardputer.Display.setTextColor(s ? C_GOLD : C_HINT, C_BG);
            M5Cardputer.Display.drawString(s ? ">" : " ", 4, y);
            M5Cardputer.Display.setTextColor(C_GOLD, C_BG);   // theme color on method names
            M5Cardputer.Display.drawString(METHODS[i], 16, y);
            M5Cardputer.Display.setTextColor(C_HINT, C_BG);
            M5Cardputer.Display.drawString(HINTS[i], 16, y + 10);
        }
        pgFooter(AR_UD " select  enter=choose  opt=back");
    };
    draw();
    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
        auto st = M5Cardputer.Keyboard.keysState();
        if (st.opt) { g_wizExit = WR_BACK; return WR_BACK; }
        if (st.enter) { *outMethod = sel; return WR_NEXT; }
        for (auto k : st.word) {
            if (k == '`') { g_wizExit = WR_CANCEL; return WR_CANCEL; }
            if (k == KEY_UP && sel > 0) { sel--; draw(); }
            else if (k == KEY_DOWN && sel < N - 1) { sel++; draw(); }
        }
    }
}

// Assignment screen: hand out the pool values (highest first) onto STR..CHA.
// The header shows the value currently being placed; ^/v (`;`/`.`) moves the
// cursor over the six stats — each row shows its race bonus so you can aim high
// scores at bonused stats — and Enter drops the current value there. opt undoes
// the last placement (or leaves at the start). `r` re-rolls when 4d6 (canReroll).
// Fills base[6] with the chosen base scores (before race ASI). `bon[6]` is the
// effective per-stat race bonus (for display only). WR_NEXT/BACK/CANCEL.
static WizR wizAssignStats(int pool[6], int base[6],
                           const int8_t bon[6], bool canReroll) {
    drainKeyboard();
    static const char* const STATSH[] = { "STR","DEX","CON","INT","WIS","CHA" };
    int from[6];                 // pool index dropped on each stat (-1 = empty)
    for (int i = 0; i < 6; i++) from[i] = -1;
    int placedStat[6];           // stat that received pool[k], for undo
    int pi  = 0;                 // values placed so far = next pool index to place
    int sel = 0;                 // highlighted stat

    auto raceBonus      = [&](int i) { return (int)bon[i]; };
    auto firstUnplaced  = [&]() { for (int i = 0; i < 6; i++) if (from[i] < 0) return i; return sel; };
    auto finalize       = [&]() { for (int i = 0; i < 6; i++) base[i] = pool[from[i]]; };

    auto draw = [&]() {
        char sub[40];
        if (pi < 5) {
            char rest[28] = "";
            for (int k = pi + 1; k < 6; k++) { char t[6]; snprintf(t, sizeof(t), "%d ", pool[k]); strncat(rest, t, sizeof(rest) - strlen(rest) - 1); }
            snprintf(sub, sizeof(sub), "place %d   left: %s", pool[pi], rest);
        } else {
            snprintf(sub, sizeof(sub), "place %d   (last one)", pool[pi]);
        }
        pageHeader("ASSIGN SCORES", sub);
        M5Cardputer.Display.setTextSize(1);
        for (int i = 0; i < 6; i++) {
            int y = 32 + i * 15;
            bool s = (i == sel);
            M5Cardputer.Display.setTextColor(s ? C_GOLD : C_HINT, C_BG);
            M5Cardputer.Display.drawString(s ? ">" : " ", 4, y);
            int bon = raceBonus(i);
            char row[32];
            if (from[i] >= 0) {                          // placed
                int val = pool[from[i]];
                if (bon) snprintf(row, sizeof(row), "%s  %2d  (%+d = %d)", STATSH[i], val, bon, val + bon);
                else     snprintf(row, sizeof(row), "%s  %2d", STATSH[i], val);
                M5Cardputer.Display.setTextColor(C_TEXT, C_BG);
            } else {                                     // empty — still show the bonus
                if (bon) snprintf(row, sizeof(row), "%s   --  (%+d)", STATSH[i], bon);
                else     snprintf(row, sizeof(row), "%s   --", STATSH[i]);
                M5Cardputer.Display.setTextColor(s ? C_GOLD : C_HINT, C_BG);
            }
            M5Cardputer.Display.drawString(row, 16, y);
        }
        pgFooter(canReroll ? AR_UD " stat  enter=place  r=reroll  opt=back"
                           : AR_UD " stat   enter=place   opt=back");
    };
    draw();

    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
        auto st = M5Cardputer.Keyboard.keysState();
        if (st.opt) {
            if (pi == 0) { g_wizExit = WR_BACK; return WR_BACK; }   // nothing placed → leave
            pi--; from[placedStat[pi]] = -1; sel = placedStat[pi]; draw();  // undo last
            continue;
        }
        if (st.enter) {
            if (from[sel] < 0) {                         // drop current value here
                from[sel] = pi; placedStat[pi] = sel; pi++;
                if (pi == 6) { finalize(); return WR_NEXT; }
                sel = firstUnplaced();
                draw();
            }
            continue;
        }
        for (auto k : st.word) {
            if (k == '`') { g_wizExit = WR_CANCEL; return WR_CANCEL; }
            if (k == KEY_UP && sel > 0)        { sel--; draw(); }
            else if (k == KEY_DOWN && sel < 5) { sel++; draw(); }
            else if ((k == 'r' || k == 'R') && canReroll) {
                rollAbilityPool(pool);                   // fresh 4d6 pool, restart placement
                for (int i = 0; i < 6; i++) from[i] = -1;
                pi = 0; sel = 0; draw();
            }
        }
    }
}

// Race ASI editor: set a per-stat racial bonus. Used for a free-typed "Custom..."
// race (no data-table entry) and for floating-ASI races (flexAsi, pre-seeded with
// their thematic spread). ^/v pick stat, </> adjust, fn=done, opt=back, esc=cancel.
// Edits bon[6] in place. WR_NEXT/BACK/CANCEL.
static WizR wizCustomBonus(int8_t bon[6]) {
    drainKeyboard();
    static const char* const STATSH[] = { "STR","DEX","CON","INT","WIS","CHA" };
    int sel = 0;
    auto draw = [&]() {
        pageHeader("RACE ASI", "set racial bonuses");
        M5Cardputer.Display.setTextSize(1);
        for (int i = 0; i < 6; i++) {
            int y = 32 + i * 15;
            bool s = (i == sel);
            M5Cardputer.Display.setTextColor(s ? C_GOLD : C_HINT, C_BG);
            M5Cardputer.Display.drawString(s ? ">" : " ", 4, y);
            char row[24]; snprintf(row, sizeof(row), "%s   %+d", STATSH[i], bon[i]);
            M5Cardputer.Display.setTextColor(s ? C_TEXT : C_HINT, C_BG);
            M5Cardputer.Display.drawString(row, 16, y);
        }
        pgFooter(AR_UD " stat  " AR_LR " adjust  fn=done  opt=back");
    };
    draw();
    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
        auto st = M5Cardputer.Keyboard.keysState();
        if (st.opt) { g_wizExit = WR_BACK; return WR_BACK; }
        if (st.fn)  return WR_NEXT;
        for (auto k : st.word) {
            if (k == '`') { g_wizExit = WR_CANCEL; return WR_CANCEL; }
            if (k == KEY_UP && sel > 0)        { sel--; draw(); }
            else if (k == KEY_DOWN && sel < 5) { sel++; draw(); }
            else if (k == ',' && bon[sel] > -2) { bon[sel]--; draw(); }
            else if (k == '/' && bon[sel] <  5) { bon[sel]++; draw(); }
        }
    }
}

// First wizard step: which PHB the table plays. 2024 moves the ASI from the
// race to the background (+2/+1 or +1/+1/+1 from its three listed abilities),
// floors species speed at 30, and gives half-casters slots at level 1.
static WizR wizRulesVersion(bool* rules2024) {
    drainKeyboard();
    static const char* const OPTS[2]  = { "2024 rules (revised)",  "2014 rules (classic)" };
    static const char* const HINTS[2] = { " -background gives the ASI", " -race gives the ASI" };
    int sel = *rules2024 ? 0 : 1;
    auto draw = [&]() {
        pageHeader("RULES VERSION", "which PHB does your table use?");
        M5Cardputer.Display.setTextSize(1);
        for (int i = 0; i < 2; i++) {
            int y = 42 + i * 26;
            bool s = (i == sel);
            M5Cardputer.Display.setTextColor(s ? C_GOLD : C_HINT, C_BG);
            M5Cardputer.Display.drawString(s ? ">" : " ", 4, y);
            M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
            M5Cardputer.Display.drawString(OPTS[i], 16, y);
            M5Cardputer.Display.setTextColor(C_HINT, C_BG);
            M5Cardputer.Display.drawString(HINTS[i], 16, y + 10);
        }
        pgFooter(AR_UD " select  enter=choose  opt=exit");
    };
    draw();
    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
        auto st = M5Cardputer.Keyboard.keysState();
        if (st.opt)   { g_wizExit = WR_BACK; return WR_BACK; }
        if (st.enter) { *rules2024 = (sel == 0); return WR_NEXT; }
        for (auto k : st.word) {
            if (k == '`') { g_wizExit = WR_CANCEL; return WR_CANCEL; }
            if (k == KEY_UP && sel > 0)        { sel--; draw(); }
            else if (k == KEY_DOWN && sel < 1) { sel++; draw(); }
        }
    }
}

// 2024 background ASI: +2 to one and +1 to another of the background's three
// abilities, or +1 to each of the three. Legacy/custom backgrounds have no
// 2024 triad, so all six abilities are offered per the PHB'24 older-books
// rule. Enter cycles the highlighted ability +0 → +1 → +2 → +0 (only one +2
// allowed); fn accepts once the spread is legal. Edits asi[6] in place.
static WizR wizBgAsi(const BgData* bgD, int8_t asi[6]) {
    drainKeyboard();
    static const char* const STATSH[] = { "STR","DEX","CON","INT","WIS","CHA" };
    uint8_t list[6]; int n = 0;
    if (bgD && bgD->ab[0] != BG_ANY) for (int i = 0; i < 3; i++) list[n++] = bgD->ab[i];
    else                             for (int i = 0; i < 6; i++) list[n++] = (uint8_t)i;
    int sel = 0;
    auto valid = [&]() {
        int ones = 0, twos = 0;
        for (int i = 0; i < 6; i++) { if (asi[i] == 1) ones++; else if (asi[i] == 2) twos++; }
        return (twos == 1 && ones == 1) || (twos == 0 && ones == 3);
    };
    auto draw = [&]() {
        pageHeader("BACKGROUND ASI", valid() ? "fn=done" : "+2/+1 or +1/+1/+1");
        M5Cardputer.Display.setTextSize(1);
        int dy = (n > 5) ? 15 : 17;
        for (int i = 0; i < n; i++) {
            int y  = 32 + i * dy;
            bool s = (i == sel);
            int ai = list[i];
            M5Cardputer.Display.setTextColor(s ? C_GOLD : C_HINT, C_BG);
            M5Cardputer.Display.drawString(s ? ">" : " ", 4, y);
            char row[16]; snprintf(row, sizeof(row), "%s   %+d", STATSH[ai], asi[ai]);
            M5Cardputer.Display.setTextColor(asi[ai] ? C_GOLD : (s ? C_TEXT : C_HINT), C_BG);
            M5Cardputer.Display.drawString(row, 16, y);
        }
        pgFooter("enter=cycle bonus  fn=done  opt=back");
    };
    draw();
    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
        auto st = M5Cardputer.Keyboard.keysState();
        if (st.opt) { g_wizExit = WR_BACK; return WR_BACK; }
        if (st.fn && valid()) return WR_NEXT;
        if (st.enter) {
            int i = list[sel];
            int next = (asi[i] + 1) % 3;
            if (next == 2)   // only one +2 in the spread
                for (int j = 0; j < 6; j++) if (j != i && asi[j] == 2) { next = 0; break; }
            asi[i] = (int8_t)next;
            draw();
        }
        for (auto k : st.word) {
            if (k == '`') { g_wizExit = WR_CANCEL; return WR_CANCEL; }
            if (k == KEY_UP && sel > 0)            { sel--; draw(); }
            else if (k == KEY_DOWN && sel < n - 1) { sel++; draw(); }
        }
    }
}

// Point buy (PHB, identical in 2014/2024): 27 points, base scores 8-15. The
// cost curve is 1 point per step up to 13, then 2 per step for 14 and 15 —
// so the standard array (15 14 13 12 10 8) is exactly one legal spend.
// ^/v pick stat, </> adjust (raises are refused when unaffordable), fn=done
// (leftover points may go unspent). Rows show the race/background ASI so high
// buys can be aimed. Edits base[6] in place. WR_NEXT/BACK/CANCEL.
static WizR wizPointBuy(int base[6], const int8_t bon[6]) {
    drainKeyboard();
    static const char* const STATSH[] = { "STR","DEX","CON","INT","WIS","CHA" };
    static const uint8_t COST[8] = { 0, 1, 2, 3, 4, 5, 7, 9 };   // cost of score 8..15
    // Re-entry keeps a previous valid spread; anything out of range resets all to 8.
    for (int i = 0; i < 6; i++) if (base[i] < 8 || base[i] > 15) {
        for (int j = 0; j < 6; j++) base[j] = 8;
        break;
    }
    auto spent = [&]() { int s = 0; for (int i = 0; i < 6; i++) s += COST[base[i] - 8]; return s; };
    int sel = 0;
    auto draw = [&]() {
        char sub[28]; snprintf(sub, sizeof(sub), "points left: %d", 27 - spent());
        pageHeader("POINT BUY", sub);
        M5Cardputer.Display.setTextSize(1);
        for (int i = 0; i < 6; i++) {
            int y = 32 + i * 15;
            bool s = (i == sel);
            M5Cardputer.Display.setTextColor(s ? C_GOLD : C_HINT, C_BG);
            M5Cardputer.Display.drawString(s ? ">" : " ", 4, y);
            char row[32];
            if (bon[i]) snprintf(row, sizeof(row), "%s  %2d  (%+d = %d)", STATSH[i], base[i], bon[i], base[i] + bon[i]);
            else        snprintf(row, sizeof(row), "%s  %2d", STATSH[i], base[i]);
            M5Cardputer.Display.setTextColor(s ? C_TEXT : C_HINT, C_BG);
            M5Cardputer.Display.drawString(row, 16, y);
        }
        pgFooter(AR_UD " stat  " AR_LR " adjust  fn=done  opt=back");
    };
    draw();
    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
        auto st = M5Cardputer.Keyboard.keysState();
        if (st.opt) { g_wizExit = WR_BACK; return WR_BACK; }
        if (st.fn)  return WR_NEXT;
        for (auto k : st.word) {
            if (k == '`') { g_wizExit = WR_CANCEL; return WR_CANCEL; }
            if (k == KEY_UP && sel > 0)         { sel--; draw(); }
            else if (k == KEY_DOWN && sel < 5)  { sel++; draw(); }
            else if (k == ',' && base[sel] > 8) { base[sel]--; draw(); }
            else if (k == '/' && base[sel] < 15 &&
                     spent() - COST[base[sel] - 8] + COST[base[sel] - 7] <= 27) {
                base[sel]++; draw();
            }
        }
    }
}

void newCharacterWizard() {
    Character nc = {};
    nc.level            = 1;
    nc.str = nc.dex = nc.con = nc.intel = nc.wis = nc.cha = 10;
    nc.ac               = 10;
    nc.speed            = 30;
    nc.hpMax            = 10;
    nc.hpCurrent        = 10;
    nc.hitDiceTotal     = 1;
    nc.hitDiceRemaining = 1;
    for (int i = 0; i < 9; i++) nc.spellSlots[i] = {0, 0};
    for (int i = 0; i < 20; i++) nc.inventoryQty[i] = 1;
    strlcpy(nc.langs, "Common", sizeof(nc.langs));   // everyone knows Common; add picks later

    // Build picker name lists from data tables
    const char* raceNames[RACE_DATA_COUNT];
    for (int i = 0; i < RACE_DATA_COUNT; i++) raceNames[i] = RACE_DATA[i].name;
    // Races are grouped in RACE_DATA; show them alphabetically (Custom stays last,
    // appended by pickOrCustom). Name→RaceData lookup is by strcmp, so order is free.
    for (int a = 0; a < RACE_DATA_COUNT - 1; a++)
        for (int b = a + 1; b < RACE_DATA_COUNT; b++)
            if (strcmp(raceNames[b], raceNames[a]) < 0) { const char* t = raceNames[a]; raceNames[a] = raceNames[b]; raceNames[b] = t; }
    const char* classNames[CLASS_DATA_COUNT];
    for (int i = 0; i < CLASS_DATA_COUNT; i++) classNames[i] = CLASS_DATA[i].name;
    const char* bgNames[BG_DATA_COUNT];
    for (int i = 0; i < BG_DATA_COUNT; i++) bgNames[i] = BG_DATA[i].name;

    static const char* const STATSH[]     = { "STR","DEX","CON","INT","WIS","CHA" };
    static const char* const SAVE_LABELS[] = { "STR","DEX","CON","INT","WIS","CHA" };

    // ── Wizard state (persists across back-navigation) ────────────────────────
    const RaceData*  raceD  = nullptr;
    const ClassData* classD = nullptr;
    const BgData*    bgD    = nullptr;
    bool   freeStats[6] = {};
    int8_t customBon[6] = {};                         // 2014 ASI for a free-typed custom race
    int8_t bgAsi[6]     = {};                         // 2024 background ASI (+2/+1 or +1 x3)
    bool rules2024    = true;                         // 2024 vs 2014 PHB (first wizard step)
    int  base[6]      = { 10, 10, 10, 10, 10, 10 };  // ability scores before the ASI
    int  method       = -1;                          // stat method (0/1/2)
    int  pool[6]      = {};                           // rolled/array pool (fresh each visit)
    int  lvl          = 1;
    bool hpSet        = false;                        // whether the user committed an HP value
    bool goldSet      = false;                        // whether the user committed starting GP

    // A race uses the editable ASI (customBon) when it's a free-typed "Custom..."
    // (raceD == nullptr) or a floating-ASI race (flexAsi); otherwise the data-table bon.
    auto customAsi = [&]() { return raceD == nullptr || raceD->flexAsi; };

    // Effective per-stat ASI. 2024 rules: the background grants it (bgAsi).
    // 2014 rules: data-table race + any free-ASI pick, or the editable
    // custom/flex bonuses.
    auto effBonus = [&](int i) {
        if (rules2024) return (int)bgAsi[i];
        int b = customAsi() ? (int)customBon[i] : (int)raceD->bon[i];
        if (freeStats[i]) b++;
        return b;
    };

    // Recompute derived values from base[] + race ASI (idempotent). AC and
    // initiative are auto: AC = 10 + DEX mod (unarmored), init bonus = 0 (the
    // stats page adds DEX mod itself). Both are editable later in Edit Stats.
    auto applyStats = [&]() {
        uint8_t* fstat[6] = { &nc.str, &nc.dex, &nc.con, &nc.intel, &nc.wis, &nc.cha };
        for (int i = 0; i < 6; i++) {
            int f = base[i] + effBonus(i);
            if (f < 1) f = 1; if (f > 30) f = 30;
            *fstat[i] = (uint8_t)f;
        }
        int ac = 10 + abilityMod(nc.dex);
        nc.ac = (uint8_t)(ac < 0 ? 0 : ac);
        nc.initiativeBonus = 0;
        // Speed from the race table; 2024 floors species speed at 30 (dwarves,
        // gnomes and halflings were bumped from 25 in the 2024 PHB).
        nc.speed = raceD ? raceD->speed : 30;
        if (rules2024 && nc.speed < 30) nc.speed = 30;
    };

    // Step ids in canonical order. Conditional steps are skipped by active().
    enum { S_RULES, S_NAME, S_RACE, S_FREE, S_CUSTOMRACE, S_CLASS, S_BG, S_BGASI, S_SUB,
           S_LEVEL, S_METHOD,
           S_STR, S_DEX, S_CON, S_INT, S_WIS, S_CHA, S_ASSIGN, S_BUY,
           S_HP, S_SAVES, S_SKILLS, S_GOLD, S_CONFIRM };
    auto active = [&](int s) -> bool {
        switch (s) {
            case S_FREE:       return !rules2024 && raceD && raceD->freeCount > 0;
            case S_CUSTOMRACE: return !rules2024 && (raceD == nullptr || raceD->flexAsi);
            case S_BGASI:      return rules2024;   // 2024: the background grants the ASI
            case S_STR: case S_DEX: case S_CON:
            case S_INT: case S_WIS: case S_CHA: return method == 0;
            case S_ASSIGN: return method == 1 || method == 2;
            case S_BUY:    return method == 3;
            case S_SAVES:  return classD == nullptr;   // custom class picks saves manually
            default:       return true;
        }
    };
    auto nextStep = [&](int s) { for (int n = s+1; n <= S_CONFIRM; n++) if (active(n)) return n; return (int)S_CONFIRM; };
    auto prevStep = [&](int s) { for (int n = s-1; n >= S_RULES;  n--) if (active(n)) return n; return (int)S_RULES; };

    // Wizard-nav wrappers around the shared inputs (opt=back, backtick=cancel).
    auto wtext = [&](const char* p, char* b, int m) { return textInput(p, b, m, false, true) ? WR_NEXT : g_wizExit; };
    auto wnum  = [&](const char* p, int cur, int* v, int mn, int mx) { return numInput(p, cur, v, mn, mx, true) ? WR_NEXT : g_wizExit; };
    auto manualStat = [&](int si) -> WizR {
        int bonus = effBonus(si);
        char lbl[28];
        if (bonus != 0) snprintf(lbl, sizeof(lbl), "%s base (%+d %s):", STATSH[si], bonus,
                                 rules2024 ? "bg" : "race");
        else            snprintf(lbl, sizeof(lbl), "%s (1-30):", STATSH[si]);
        return wnum(lbl, base[si], &base[si], 1, 30);
    };

    int step = S_RULES;
    for (;;) {
        applyStats();
        WizR r = WR_NEXT;
        switch (step) {
        case S_RULES:
            r = wizRulesVersion(&rules2024);
            break;

        case S_NAME:
            r = wtext("Character Name:", nc.name, sizeof(nc.name));
            if (r == WR_NEXT && !nc.name[0]) continue;   // name is required
            break;

        case S_RACE:
            r = pickOrCustom("RACE", raceNames, RACE_DATA_COUNT, nc.race, sizeof(nc.race));
            if (r == WR_NEXT) {
                if (!nc.race[0]) strlcpy(nc.race, "Unknown", sizeof(nc.race));
                raceD = nullptr;
                for (int i = 0; i < RACE_DATA_COUNT; i++)
                    if (strcmp(RACE_DATA[i].name, nc.race) == 0) { raceD = &RACE_DATA[i]; break; }
                // speed derives from raceD in applyStats() (2024 floors it at 30)
                memset(freeStats, 0, sizeof(freeStats));   // race changed → clear free ASI
                // Seed the editable ASI: floating-ASI races start from their thematic
                // spread (editable), a free-typed custom race starts blank.
                if (raceD && raceD->flexAsi) memcpy(customBon, raceD->bon, sizeof(customBon));
                else if (!raceD)             memset(customBon, 0, sizeof(customBon));
            }
            break;

        case S_FREE:
            r = wizPickFreeStats(raceD->freeCount, freeStats);
            break;

        case S_CUSTOMRACE:
            r = wizCustomBonus(customBon);
            break;

        case S_CLASS:
            r = pickOrCustom("CLASS", classNames, CLASS_DATA_COUNT, nc.charClass, sizeof(nc.charClass));
            if (r == WR_NEXT) {
                if (!nc.charClass[0]) strlcpy(nc.charClass, "Unknown", sizeof(nc.charClass));
                classD = nullptr;
                for (int i = 0; i < CLASS_DATA_COUNT; i++)
                    if (strcmp(CLASS_DATA[i].name, nc.charClass) == 0) { classD = &CLASS_DATA[i]; break; }
                memset(nc.saveProf, 0, sizeof(nc.saveProf));   // reset, then auto-fill from class
                if (classD) { nc.saveProf[classD->saveA] = true; nc.saveProf[classD->saveB] = true; }
            }
            break;

        case S_BG:
            r = pickOrCustom("BACKGROUND", bgNames, BG_DATA_COUNT, nc.background, sizeof(nc.background));
            if (r == WR_NEXT) {
                bgD = nullptr;
                if (nc.background[0])
                    for (int i = 0; i < BG_DATA_COUNT; i++)
                        if (strcmp(BG_DATA[i].name, nc.background) == 0) { bgD = &BG_DATA[i]; break; }
                memset(bgAsi, 0, sizeof(bgAsi));   // background changed → re-pick its ASI
                // Seed origin feat (a 2024-only concept) + tool proficiency —
                // both editable later on the Feat & Profs page.
                strlcpy(nc.feat, (rules2024 && bgD) ? bgD->feat : "", sizeof(nc.feat));
                strlcpy(nc.tools, bgD ? bgD->tool : "", sizeof(nc.tools));
            }
            break;

        case S_BGASI:
            r = wizBgAsi(bgD, bgAsi);
            break;

        case S_SUB: {
            const SubclassList* sl = nullptr;
            for (int i = 0; i < SUBCLASS_TABLE_COUNT; i++)
                if (strcmp(SUBCLASS_TABLE[i].cls, nc.charClass) == 0) { sl = &SUBCLASS_TABLE[i]; break; }
            if (sl) {
                const char* opts[20];
                opts[0] = "(None)";
                for (int i = 0; i < sl->n; i++) opts[i + 1] = sl->subs[i];
                r = pickOrCustom("SUBCLASS", opts, sl->n + 1, nc.subclass, sizeof(nc.subclass));
                if (r == WR_NEXT && strcmp(nc.subclass, "(None)") == 0) nc.subclass[0] = '\0';
            } else {
                r = wtext("Subclass name:", nc.subclass, sizeof(nc.subclass));  // custom class
            }
            break;
        }

        case S_LEVEL:
            r = wnum("Level (1-20):", lvl, &lvl, 1, 20);
            if (r == WR_NEXT) { nc.level = (uint8_t)lvl; nc.hitDiceTotal = nc.level; nc.hitDiceRemaining = nc.level; }
            break;

        case S_METHOD:
            r = wizStatMethod(&method);
            break;

        case S_STR: r = manualStat(0); break;
        case S_DEX: r = manualStat(1); break;
        case S_CON: r = manualStat(2); break;
        case S_INT: r = manualStat(3); break;
        case S_WIS: r = manualStat(4); break;
        case S_CHA: r = manualStat(5); break;

        case S_ASSIGN:
            if (method == 1) {
                static const int ARRAY[6] = { 15, 14, 13, 12, 10, 8 };
                for (int i = 0; i < 6; i++) pool[i] = ARRAY[i];
            } else {
                rollAbilityPool(pool);        // fresh 4d6 roll each visit (animated)
            }
            {
                int8_t eb[6];
                for (int i = 0; i < 6; i++) eb[i] = (int8_t)effBonus(i);
                r = wizAssignStats(pool, base, eb, method == 2);
            }
            break;

        case S_BUY: {
            int8_t eb[6];
            for (int i = 0; i < 6; i++) eb[i] = (int8_t)effBonus(i);
            r = wizPointBuy(base, eb);
            break;
        }

        case S_HP: {
            // Default = standard "fixed" HP: max hit die + CON at 1st level, then
            // the die average (+CON) each level after. A sensible one-Enter default.
            uint8_t hitDie = classD ? classD->hitDie : 8;
            int conMod = abilityMod(nc.con);
            int hpDef = (hitDie + conMod) + ((int)nc.level - 1) * (hitDie / 2 + 1 + conMod);
            if (hpDef < 1) hpDef = 1;
            int hp = hpSet ? (int)nc.hpMax : hpDef;
            r = wnum("Max HP:", hp, &hp, 1, 999);
            if (r == WR_NEXT) { nc.hpMax = (uint16_t)hp; nc.hpCurrent = (int16_t)hp; hpSet = true; }
            break;
        }

        case S_SAVES:
            r = wizToggleList("SAVE PROFICIENCIES", nullptr, SAVE_LABELS, nc.saveProf, 6);
            break;

        case S_SKILLS: {
            // Rebuild from scratch each time so race/class/background changes stay clean.
            // Auto-granted (and locked) skills = background grants + fixed racial grants
            // (Keen Senses, Menacing, Cat's Talent, Leporine Senses, …).
            memset(nc.skillProf, 0, sizeof(nc.skillProf));
            bool granted[SK_COUNT] = {};
            if (bgD) { granted[bgD->sk1] = true; granted[bgD->sk2] = true; }
            // Fixed racial grants are 2014 traits; their 2024 versions (Elf Keen
            // Senses, Human Skillful) are player choices — toggle on Skills page.
            if (raceD && !rules2024) for (int i = 0; i < SK_COUNT; i++)
                if (raceD->skillGrant & (1u << i)) granted[i] = true;
            for (int i = 0; i < SK_COUNT; i++) if (granted[i]) nc.skillProf[i] = true;

            if (classD) {
                int   filtCount = 0, filtIdx[SK_COUNT];
                const char* filtNames[SK_COUNT];
                bool  filtFlags[SK_COUNT] = {}, filtLocked[SK_COUNT] = {};
                for (int i = 0; i < SK_COUNT; i++) if (classD->skillMask & (1u << i)) {
                    filtIdx[filtCount]    = i;
                    filtNames[filtCount]  = SKILL_NAMES[i];
                    filtFlags[filtCount]  = granted[i];   // auto-granted → pre-checked
                    filtLocked[filtCount] = granted[i];   // and locked
                    filtCount++;
                }
                r = wizToggleList("SKILL PROFICIENCIES", nullptr, filtNames, filtFlags, filtCount,
                                  classD->picks, filtLocked);
                if (r == WR_NEXT)
                    for (int i = 0; i < filtCount; i++)
                        nc.skillProf[filtIdx[i]] = filtFlags[i] || filtLocked[i];
                // Grants outside the class list stay set in nc.skillProf from above.
            } else {
                r = wizToggleList("SKILL PROFICIENCIES", nullptr, SKILL_NAMES, nc.skillProf,
                                  SK_COUNT, -1, granted);
            }
            break;
        }

        case S_GOLD: {
            // Default = the PHB'24 class "gold instead of equipment" amount plus
            // the background's 50 GP option. Just a suggested default — most
            // players take the gear for one or both; edit to what you actually have.
            int defGold = (classD ? (int)classD->gold : 50) + 50;
            int g = goldSet ? (int)nc.gp : defGold;
            r = wnum("Starting GP:", g, &g, 0, 9999);
            if (r == WR_NEXT) { nc.gp = (uint16_t)g; goldSet = true; }
            break;
        }

        case S_CONFIRM: {
            auto& d = M5Cardputer.Display;
            d.fillScreen(C_BG);
            d.setTextColor(C_GOLD, C_BG); d.setTextSize(1);
            d.drawString("CREATE CHARACTER?", 4, 6);
            d.drawLine(0, 17, DISP_W, 17, C_GOLD);
            d.setTextColor(C_TEXT, C_BG); d.setTextSize(2);
            d.drawString(nc.name, 4, 22);
            d.setTextSize(1); d.setTextColor(C_HINT, C_BG);
            char line[48];
            snprintf(line, sizeof(line), "%s %s  Lv.%u", nc.race, nc.charClass, nc.level);
            d.drawString(line, 4, 44);
            if (nc.background[0] || nc.subclass[0]) {
                if (nc.background[0] && nc.subclass[0])
                    snprintf(line, sizeof(line), "%s / %s", nc.background, nc.subclass);
                else if (nc.background[0]) strlcpy(line, nc.background, sizeof(line));
                else                       strlcpy(line, nc.subclass,   sizeof(line));
                d.drawString(line, 4, 54);
            }
            snprintf(line, sizeof(line), "S%u D%u C%u I%u W%u Ch%u  AC%u",
                     nc.str, nc.dex, nc.con, nc.intel, nc.wis, nc.cha, nc.ac);
            d.setTextColor(C_TEXT, C_BG); d.drawString(line, 4, 66);
            static const char* const SAVE_SHORT[] = {"STR","DEX","CON","INT","WIS","CHA"};
            char saves[48] = "Saves:"; bool anySave = false;
            for (int i = 0; i < 6; i++) if (nc.saveProf[i]) {
                strncat(saves, " ",           sizeof(saves) - strlen(saves) - 1);
                strncat(saves, SAVE_SHORT[i], sizeof(saves) - strlen(saves) - 1);
                anySave = true;
            }
            d.setTextColor(C_HINT, C_BG);
            d.drawString(anySave ? saves : "Saves: none", 4, 78);
            int skillCount = 0;
            for (int i = 0; i < SK_COUNT; i++) if (nc.skillProf[i]) skillCount++;
            snprintf(line, sizeof(line), "%d skills  HP %u  %u gp", skillCount, nc.hpMax, nc.gp);
            d.drawString(line, 4, 88);
            d.drawString("enter=create  opt=back  esc=cancel", 4, 108);
            drainKeyboard();
            bool decided = false;
            while (!decided) {
                M5Cardputer.update();
                if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
                auto st = M5Cardputer.Keyboard.keysState();
                if (st.opt)        { r = WR_BACK;   decided = true; }
                else if (st.enter) { r = WR_NEXT;   decided = true; }
                else for (auto k : st.word) if (k == '`') { r = WR_CANCEL; decided = true; }
            }
            break;
        }
        }

        // ── Navigate on the step outcome ──────────────────────────────────────
        if (r == WR_CANCEL) return;                       // backtick anywhere
        if (r == WR_BACK) {
            if (step == S_RULES) return;                  // back out of the wizard
            step = prevStep(step);
            continue;
        }
        if (step == S_CONFIRM) break;                     // confirmed → save
        step = nextStep(step);
    }

    // Auto-fill spell slot maxima from class + level (editable afterwards on
    // the Spell Slots page with e=edit max).
    applyClassSlots(nc, classD, rules2024);

    // Build filename from name (lowercase, spaces → underscores)
    char filename[32] = {};
    int j = 0;
    for (int i = 0; nc.name[i] && j < 28; i++) {
        char c = nc.name[i];
        if (c >= 'A' && c <= 'Z')          filename[j++] = c - 'A' + 'a';
        else if ((c>='a'&&c<='z')||(c>='0'&&c<='9')) filename[j++] = c;
        else if (c == ' ')                 filename[j++] = '_';
    }
    if (!filename[0]) strlcpy(filename, "character", sizeof(filename));

    char path[64];
    snprintf(path, sizeof(path), "/characters/%s.json", filename);
    SD.mkdir("/characters");

    if (saveCharacter(path, nc)) {
        strlcpy(currentCharacterPath, path, sizeof(currentCharacterPath));
        currentCharacter = nc;
        hasCharacter = true;
        rememberLastCharacter(currentCharacterPath);
        showToast("Character created!");
    } else {
        showToast("Save failed!");
    }
}

// ── Multiclass ────────────────────────────────────────────────────────────────

// Add, change or remove the second class. Uses the wizard's class picker with
// a "(None)" entry (= drop back to single class). Multiclass prerequisites and
// the reduced proficiency grants are the player's job — display tool, not a
// validator. HIT DICE DECISION: kept as ONE MERGED POOL sized by total level —
// per-class d10/d8 pools would need new schema plus UI on the HP and rest
// screens, and a single count is enough at the table (the player knows which
// die to roll for which class).
static void multiclassPage() {
    Character& c = currentCharacter;

    // Snapshot for cancel-safety: the picker writes into c.class2 directly.
    char    oldClass2[32]; strlcpy(oldClass2, c.class2, sizeof(oldClass2));
    uint8_t oldLevel2 = c.level2;

    const char* opts[CLASS_DATA_COUNT + 1];
    opts[0] = "(None)";
    for (int i = 0; i < CLASS_DATA_COUNT; i++) opts[i + 1] = CLASS_DATA[i].name;

    // opt = back to the char menu, backtick = same thing outside the wizard
    if (pickOrCustom("SECOND CLASS", opts, CLASS_DATA_COUNT + 1,
                     c.class2, sizeof(c.class2)) != WR_NEXT) {
        strlcpy(c.class2, oldClass2, sizeof(c.class2));
        return;
    }

    if (strcmp(c.class2, "(None)") == 0) {
        c.class2[0] = '\0';
        c.level2    = 0;
    } else {
        int lv = (c.level2 > 0) ? c.level2 : 1;
        char prompt[48];
        snprintf(prompt, sizeof(prompt), "%.24s level (1-19):", c.class2);
        if (!numInput(prompt, lv, &lv, 1, 19)) {
            strlcpy(c.class2, oldClass2, sizeof(c.class2));
            c.level2 = oldLevel2;
            return;
        }
        c.level2 = (uint8_t)lv;
    }

    // Merged hit-dice pool follows total level (same sync rule as Edit Stats)
    c.hitDiceTotal = (uint8_t)totalLevel(c);
    if (c.hitDiceRemaining > c.hitDiceTotal) c.hitDiceRemaining = c.hitDiceTotal;

    // Optional slot rebuild — skippable because it overwrites hand-edited
    // maxima (Eldritch Knight thirds, homebrew). Uses the 2024 half-caster
    // rule (slots at level 1); a 2014 level-1 Paladin/Ranger can zero the
    // maxima with e on the Spell Slots page.
    if (confirmDialog("Recalc spell slots?", "Overwrites edited slot maxima.")) {
        applyMulticlassSlots(c, findClass(c.charClass), c.level,
                             c.class2[0] ? findClass(c.class2) : nullptr, c.level2, true);
    }

    saveCharacter(currentCharacterPath, c);
    showToast(c.class2[0] ? "Multiclass saved." : "Second class removed.");
}

// ── Settings page ─────────────────────────────────────────────────────────────

// Draw a 10-block bar at (x,y). Filled blocks use `color`, empty use C_BG.
static void drawBlockBar(int x, int y, int filled, uint16_t color) {
    for (int i = 0; i < 10; i++) {
        M5Cardputer.Display.fillRect(x + i * 12, y, 10, 7,
            (i < filled) ? color : C_BG);
        M5Cardputer.Display.drawRect(x + i * 12, y, 10, 7, C_HINT);
    }
}

// One swatch (18x7) at (x, y): rainbow gradient if spray, else solid color.
static void drawSettingSwatch(int x, int y, uint16_t color, bool rainbow) {
    if (rainbow) {
        for (int sx = x; sx < x + 18; sx++) {
            uint8_t hue = (uint8_t)(((sx - x) * 255) / 17);
            for (int row = 0; row < 7; row++)
                M5Cardputer.Display.drawPixel(sx, y + row, hueToRgb565(hue));
        }
    } else {
        M5Cardputer.Display.fillRect(x, y, 18, 7, color);
    }
    M5Cardputer.Display.drawRect(x - 1, y - 1, 20, 9, C_HINT);
}

static constexpr int SETTINGS_COUNT = 6;
static int setRowY(int i) { return 33 + i * 15; }

static void drawSettings(int sel) {
    pageHeader("SETTINGS", nullptr);
    M5Cardputer.Display.setTextSize(1);
    auto& d = M5Cardputer.Display;

    // Selectors + labels (one row each)
    static const char* labels[SETTINGS_COUNT] =
        { "Theme:", "Bright:", "Volume:", "Key snd:", "Dice snd:", "LED:" };
    for (int i = 0; i < SETTINGS_COUNT; i++) {
        int y = setRowY(i);
        d.setTextColor(sel == i ? C_GOLD : C_HINT, C_BG);
        d.drawString(sel == i ? ">" : " ", 4, y);
        d.setTextColor(C_HINT, C_BG);
        d.drawString(labels[i], 16, y);
    }

    // Item 0: Theme — name + swatch
    {
        int y = setRowY(0);
        char nm[20]; snprintf(nm, sizeof(nm), "<%s>", THEMES[currentThemeIdx].name);
        d.setTextColor(sel == 0 ? C_GOLD : C_HINT, C_BG);
        d.drawString(nm, 70, y);
        int sx = 70 + (int)strlen(nm) * 6 + 5;
        if (sx + 18 < DISP_W - 4)
            drawSettingSwatch(sx, y, THEMES[currentThemeIdx].color, isColorSpray());
    }

    // Item 1: Brightness — inline bar + value
    {
        int y = setRowY(1);
        drawBlockBar(70, y, brightness, sel == 1 ? C_GOLD : C_HINT);
        char b[4]; snprintf(b, sizeof(b), "%2d", brightness);
        d.setTextColor(sel == 1 ? C_GOLD : C_HINT, C_BG);
        d.drawString(b, 194, y);
    }

    // Item 2: Volume — inline bar + value
    {
        int y = setRowY(2);
        drawBlockBar(70, y, speakerVolume, sel == 2 ? C_GOLD : C_HINT);
        char b[4]; snprintf(b, sizeof(b), "%2d", speakerVolume);
        d.setTextColor(sel == 2 ? C_GOLD : C_HINT, C_BG);
        d.drawString(b, 194, y);
    }

    // Item 3: Key sounds
    d.setTextColor(sel == 3 ? C_GOLD : C_HINT, C_BG);
    d.drawString(keySoundEnabled ? "ON" : "OFF", 70, setRowY(3));

    // Item 4: Dice sounds
    d.setTextColor(sel == 4 ? C_GOLD : C_HINT, C_BG);
    d.drawString(diceSoundEnabled ? "ON" : "OFF", 70, setRowY(4));

    // Item 5: LED — mode name + swatch
    {
        int y = setRowY(5);
        d.setTextColor(sel == 5 ? C_GOLD : C_HINT, C_BG);
        d.drawString(ledModeLabel(ledMode), 70, y);
        if (ledMode > 0) {
            int sx = 70 + (int)strlen(ledModeLabel(ledMode)) * 6 + 5;
            bool rainbow = (ledMode == 1 && isColorSpray());
            if (sx + 18 < DISP_W - 4)
                drawSettingSwatch(sx, y, ledModeSwatch565(ledMode), rainbow);
        }
    }

    pgFooter(AR_LR " chg   " AR_UD " sel   opt=back");
}

void settingsPage() {
    drainKeyboard();
    int sel = 0;
    drawSettings(sel);

    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
        auto st = M5Cardputer.Keyboard.keysState();

        if (st.opt) { saveSettings(); return; }

        bool changed = false;
        bool redraw  = false;

        for (auto k : st.word) {
            if (k == KEY_UP && sel > 0) {
                playClick(); sel--; redraw = true;
            } else if (k == KEY_DOWN && sel < SETTINGS_COUNT - 1) {
                playClick(); sel++; redraw = true;
            } else if (k == ',' || k == '/') {
                bool inc = (k == '/');
                if (sel == 0) {
                    currentThemeIdx = inc
                        ? (currentThemeIdx + 1) % THEME_COUNT
                        : (currentThemeIdx - 1 + THEME_COUNT) % THEME_COUNT;
                    if (currentThemeIdx < THEME_COUNT - 1) C_GOLD = THEMES[currentThemeIdx].color;
                    changed = true;
                } else if (sel == 1) {
                    if (inc && brightness < 10)  { brightness++; applyBrightness(); changed = true; }
                    if (!inc && brightness > 1)  { brightness--; applyBrightness(); changed = true; }
                } else if (sel == 2) {
                    int oldVol = speakerVolume;
                    if (inc && speakerVolume < 10) speakerVolume++;
                    if (!inc && speakerVolume > 1) speakerVolume--;
                    if (speakerVolume != oldVol) {
                        M5Cardputer.Speaker.setVolume((uint8_t)(speakerVolume * 25));
                        playTone(880, 50);   // sample the new level immediately
                        changed = true;
                    }
                } else if (sel == 3) {
                    keySoundEnabled = !keySoundEnabled; changed = true;
                } else if (sel == 4) {
                    diceSoundEnabled = !diceSoundEnabled; changed = true;
                } else if (sel == 5) {
                    int n = ledModeCount();
                    ledMode = inc ? (ledMode + 1) % n : (ledMode - 1 + n) % n;
                    changed = true;
                }
            }
        }
        // Enter toggles booleans / LED on-off directly
        if (st.enter && sel == 3) { keySoundEnabled  = !keySoundEnabled;  changed = true; }
        if (st.enter && sel == 4) { diceSoundEnabled = !diceSoundEnabled; changed = true; }
        if (st.enter && sel == 5) { ledMode = (ledMode == 0) ? 1 : 0;     changed = true; }

        if (changed) { saveSettings(); redraw = true; }
        if (redraw)  { drawSettings(sel); }
    }
}

// ── Title screen ──────────────────────────────────────────────────────────────

// Diamond ornament centered at (cx, cy) — used for border mid-edge ornaments
static void drawEdgeDiamond(int cx, int cy) {
    int s = 4;
    M5Cardputer.Display.drawLine(cx,   cy-s, cx+s, cy,   C_GOLD);
    M5Cardputer.Display.drawLine(cx+s, cy,   cx,   cy+s, C_GOLD);
    M5Cardputer.Display.drawLine(cx,   cy+s, cx-s, cy,   C_GOLD);
    M5Cardputer.Display.drawLine(cx-s, cy,   cx,   cy-s, C_GOLD);
}

// Horizontal rule with a diamond at the center
static void drawOrnamentLine(int y) {
    int cx = DISP_W / 2, s = 4;
    M5Cardputer.Display.drawLine(8,      y, cx-s-2, y, C_GOLD);
    M5Cardputer.Display.drawLine(cx+s+2, y, DISP_W-8, y, C_GOLD);
    drawEdgeDiamond(cx, y);
}

// Horizontal rule with a crossed-swords emblem at center
static void drawSwordsLine(int y) {
    int cx = DISP_W / 2;

    // Lines to each side of the emblem
    M5Cardputer.Display.drawLine(8,     y, cx-20, y, C_GOLD);
    M5Cardputer.Display.drawLine(cx+20, y, DISP_W-8, y, C_GOLD);

    // Crossed blades (X)
    M5Cardputer.Display.drawLine(cx-11, y-10, cx+9,  y+10, C_GOLD); // sword 1
    M5Cardputer.Display.drawLine(cx+11, y-10, cx-9,  y+10, C_GOLD); // sword 2

    // Shared crossguard bar (below the blade-crossing point)
    M5Cardputer.Display.drawLine(cx-8, y+4, cx+8, y+4, C_GOLD);

    // Pommels (small squares at hilt ends)
    M5Cardputer.Display.fillRect(cx+8,  y+8,  4, 4, C_GOLD);
    M5Cardputer.Display.fillRect(cx-12, y+8,  4, 4, C_GOLD);
}

// Scale an RGB565 color toward black by pct/100 (per-channel). Used for glow halos.
static uint16_t dim565(uint16_t c, int pct) {
    int r = ((c >> 11) & 0x1F) * pct / 100;
    int g = ((c >> 5)  & 0x3F) * pct / 100;
    int b = ( c        & 0x1F) * pct / 100;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

// Draw the crisp top pass of a title string at (x, y) — rainbow per-char under
// Color Spray, else solid gold. Transparent background (glow sits behind it).
static void drawFraktTop(LGFX_Device& d, const char* s, int x, int y) {
    if (isColorSpray()) {
        int len = (int)strlen(s);
        int cx = x;
        for (int i = 0; i < len; i++) {
            char ch[2] = { s[i], '\0' };
            uint8_t hue = (uint8_t)((i * 255) / (len > 1 ? len - 1 : 1));
            d.setTextColor(hueToRgb565(hue));
            d.drawString(ch, cx, y);
            cx += d.textWidth(ch);
        }
    } else {
        d.setTextColor(C_GOLD);
        d.drawString(s, x, y);
    }
}

// Draw a Fraktur (blackletter) title string horizontally centered with top at y,
// with a soft glow halo behind it. Resets to the default 6x8 font on return so
// the rest of the UI is unaffected.
static void drawFraktTitle(const char* s, int y, const lgfx::GFXfont* font) {
    auto& d = M5Cardputer.Display;
    d.setFont(font);
    d.setTextSize(1);
    int total = d.textWidth(s);
    int x = (DISP_W - total) / 2;

    // Glow halo: dim offset copies behind the crisp text (transparent bg so the
    // copies layer instead of erasing each other). Fades into the black bg.
    uint16_t base = isColorSpray() ? 0xFFFF : C_GOLD;
    static const int8_t outer[4][2] = { {2,0},{-2,0},{0,2},{0,-2} };
    static const int8_t inner[8][2] = { {1,0},{-1,0},{0,1},{0,-1},{1,1},{1,-1},{-1,1},{-1,-1} };
    d.setTextColor(dim565(base, 16));
    for (auto& o : outer) d.drawString(s, x + o[0], y + o[1]);
    d.setTextColor(dim565(base, 38));
    for (auto& o : inner) d.drawString(s, x + o[0], y + o[1]);

    // Crisp letters on top
    drawFraktTop(d, s, x, y);

    d.setFont(&fonts::Font0);
    d.setTextSize(1);
}

// Flickering torch flame — layered red/orange/yellow teardrops with per-frame
// jitter. Clears only its own bounding box (interior, clear of border + text).
// Real fire colors, independent of theme. `baseY` is the top of the sconce cup.
static void drawTorchFlame(int cx, int baseY) {
    constexpr uint16_t FLAME_RED    = 0xC0A0; // deep ember red
    constexpr uint16_t FLAME_ORANGE = 0xFC60; // orange
    constexpr uint16_t FLAME_YELLOW = 0xFF60; // bright yellow
    constexpr uint16_t FLAME_CORE   = 0xFFF0; // near-white hot core

    // Clear the flame region above the sconce (not the sconce itself)
    M5Cardputer.Display.fillRect(cx - 9, baseY - 30, 18, 30, C_BG);

    int jit = random(-2, 3);        // tip horizontal sway
    int h   = 24 + random(-4, 5);   // overall flame height this frame

    // outer (red)
    M5Cardputer.Display.fillTriangle(cx - 7, baseY, cx + 7, baseY, cx + jit, baseY - h, FLAME_RED);
    // mid (orange)
    int h2 = h - 5;
    M5Cardputer.Display.fillTriangle(cx - 5, baseY, cx + 5, baseY, cx + jit, baseY - h2, FLAME_ORANGE);
    // inner (yellow)
    int h3 = h - 11;
    M5Cardputer.Display.fillTriangle(cx - 3, baseY - 1, cx + 3, baseY - 1, cx + jit / 2, baseY - h3, FLAME_YELLOW);
    // hot core
    int h4 = h - 17;
    if (h4 > 2)
        M5Cardputer.Display.fillTriangle(cx - 2, baseY - 2, cx + 2, baseY - 2, cx + jit / 2, baseY - h4, FLAME_CORE);
}

// Static torch hardware: a wall bracket + cup the flame sits in.
static void drawTorchSconce(int cx, int baseY) {
    constexpr uint16_t IRON  = 0x8410; // grey
    constexpr uint16_t BROWN = 0x6180; // dark brown (matches dice scythe shaft)
    // Cup the flame burns in
    M5Cardputer.Display.fillRect(cx - 4, baseY, 8, 4, IRON);
    // Handle
    M5Cardputer.Display.fillRect(cx - 2, baseY + 4, 4, 9, BROWN);
    // Wall bracket arm
    M5Cardputer.Display.fillRect(cx - 1, baseY + 9, 2, 4, IRON);
}

constexpr int TORCH_LX = 18;          // left torch center x
constexpr int TORCH_RX = DISP_W - 18; // right torch center x
constexpr int TORCH_BY = 80;          // sconce cup top y

// Draw everything except the animated flames (border, ornaments, text, sconces).
static void drawTitleFrame() {
    updateRainbowAccent();
    M5Cardputer.Display.fillScreen(C_BG);

    if (isColorSpray()) {
        // Rainbow border — horizontal lines are gradients, vertical lines sample their endpoint hue
        for (int i = 0; i < 2; i++) {
            drawRainbowLine(i, i,          DISP_W-1-i);
            drawRainbowLine(i, DISP_H-1-i, DISP_W-1-i);
            for (int y = i; y <= DISP_H-1-i; y++) {
                uint8_t hue = (uint8_t)((y * 255) / (DISP_H - 1));
                uint16_t c = hueToRgb565(hue);
                M5Cardputer.Display.drawPixel(i,          y, c);
                M5Cardputer.Display.drawPixel(DISP_W-1-i, y, c);
            }
        }
        M5Cardputer.Display.fillRect(0,        0,        8, 8, hueToRgb565(0));
        M5Cardputer.Display.fillRect(DISP_W-8, 0,        8, 8, hueToRgb565(64));
        M5Cardputer.Display.fillRect(0,        DISP_H-8, 8, 8, hueToRgb565(192));
        M5Cardputer.Display.fillRect(DISP_W-8, DISP_H-8, 8, 8, hueToRgb565(128));
    } else {
        for (int i = 0; i < 2; i++) {
            M5Cardputer.Display.drawLine(i,          i,          DISP_W-1-i, i,          C_GOLD);
            M5Cardputer.Display.drawLine(i,          DISP_H-1-i, DISP_W-1-i, DISP_H-1-i, C_GOLD);
            M5Cardputer.Display.drawLine(i,          i,          i,          DISP_H-1-i, C_GOLD);
            M5Cardputer.Display.drawLine(DISP_W-1-i, i,          DISP_W-1-i, DISP_H-1-i, C_GOLD);
        }
        M5Cardputer.Display.fillRect(0,        0,        8, 8, C_GOLD);
        M5Cardputer.Display.fillRect(DISP_W-8, 0,        8, 8, C_GOLD);
        M5Cardputer.Display.fillRect(0,        DISP_H-8, 8, 8, C_GOLD);
        M5Cardputer.Display.fillRect(DISP_W-8, DISP_H-8, 8, 8, C_GOLD);
    }

    // Mid-edge ornaments (diamonds centered on each border edge, jutting inward)
    drawEdgeDiamond(DISP_W/2, 1);
    drawEdgeDiamond(DISP_W/2, DISP_H-2);
    drawEdgeDiamond(1,        DISP_H/2);
    drawEdgeDiamond(DISP_W-2, DISP_H/2);

    // "DUNGEON" — blackletter
    drawFraktTitle("DUNGEON", 10, &FraktTitle);

    // Crossed swords divider
    drawSwordsLine(36);

    // "DEX" — big blackletter hero
    drawFraktTitle("DEX", 44, &FraktHero);

    // Diamond ornament rule
    drawOrnamentLine(82);

    // Torch sconces (static; flames animate over them)
    drawTorchSconce(TORCH_LX, TORCH_BY);
    drawTorchSconce(TORCH_RX, TORCH_BY);

    // Tagline + prompt
    M5Cardputer.Display.setTextColor(C_HINT, C_BG);
    M5Cardputer.Display.setTextSize(1);
    const char* tag = "D&D 5e Companion";
    M5Cardputer.Display.drawString(tag, (DISP_W - (int)strlen(tag)*6) / 2, 93);
    const char* pk = "Press any key to begin";
    M5Cardputer.Display.drawString(pk,  (DISP_W - (int)strlen(pk)*6)  / 2, 114);
}

void titlePage() {
    drainKeyboard();
    ledSetTitle(true);   // LED flickers orange to match the torches
    drawTitleFrame();

    while (true) {
        // Animate the two torches
        drawTorchFlame(TORCH_LX, TORCH_BY);
        drawTorchFlame(TORCH_RX, TORCH_BY);

        // Poll keyboard for one flame frame (~80ms)
        unsigned long t = millis();
        while (millis() - t < 80) {
            M5Cardputer.update();
            if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
                ledSetTitle(false);   // back to theme/custom on character select + menu
                // No SD card: skip the character gate entirely — the main menu
                // handles hasCharacter==false, so the dice roller stays usable.
                if (!sdAvailable) { drainKeyboard(); return; }
                // Auto-resume the last-played character — any key drops straight
                // into the main menu. Switch Character remains for changing.
                // If the file is gone (deleted/SD swapped), fall through to select.
                if (!hasCharacter && lastCharPath[0] &&
                    loadCharacter(lastCharPath, currentCharacter)) {
                    strlcpy(currentCharacterPath, lastCharPath, sizeof(currentCharacterPath));
                    hasCharacter = true;
                    drainKeyboard();
                    return;
                }
                charSelectPage();
                if (hasCharacter) return;
                ledSetTitle(true);
                drainKeyboard();
                drawTitleFrame();
                break;
            }
        }
    }
}
