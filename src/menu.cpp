#include "config.h"
#include "menu.h"
#include "dice.h"
#include "character.h"
#include "charscreens.h"

static constexpr char KEY_UP   = ';';
static constexpr char KEY_DOWN = '.';

static constexpr int MENU_COUNT   = 4;
static constexpr int ITEM_Y_START = 36;
static constexpr int ITEM_SPACING = 18;

// Item 0 is dynamic (character name or "No Character"); rest are static
static const char* const MENU_ITEMS[] = {
    "No Character",
    "Dice Roller",
    "Switch Character",
    "Settings",
};

static void drawBatteryMeter() {
    int pct = M5Cardputer.Power.getBatteryLevel();
    if (pct < 0)   pct = 0;
    if (pct > 100) pct = 100;

    // Body: 28×13 px, right-aligned with 2px margin; 3×5 terminal nub on right
    const int bx = DISP_W - 2 - 3 - 28; // 207
    const int by = 10;

    // Outline and nub in theme accent color
    M5Cardputer.Display.drawRect(bx, by, 28, 13, C_GOLD);
    M5Cardputer.Display.fillRect(bx + 28, by + 4, 3, 5, C_GOLD);
    M5Cardputer.Display.fillRect(bx + 1, by + 1, 26, 11, C_BG); // clear interior

    // Percentage text centered inside body
    char buf[5];
    snprintf(buf, sizeof(buf), "%d%%", pct);
    int tw = (int)strlen(buf) * 6;
    M5Cardputer.Display.setTextSize(1);
    M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
    M5Cardputer.Display.drawString(buf, bx + 1 + (26 - tw) / 2, by + 3);
}

static void drawMenu(int selected) {
    updateRainbowAccent();
    M5Cardputer.Display.fillScreen(C_BG);

    if (isColorSpray()) {
        drawRainbowString(60, 8, "DUNGEONDEX", 2);
        drawRainbowLine(0, 30, DISP_W - 1);
    } else {
        M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
        M5Cardputer.Display.setTextSize(2);
        M5Cardputer.Display.drawString("DUNGEONDEX", 60, 8);
        M5Cardputer.Display.drawLine(0, 30, DISP_W, 30, C_GOLD);
    }

    drawBatteryMeter();

    M5Cardputer.Display.setTextSize(1);
    for (int i = 0; i < MENU_COUNT; i++) {
        int y = ITEM_Y_START + i * ITEM_SPACING;
        bool sel = (i == selected);
        const char* label = (i == 0 && hasCharacter) ? currentCharacter.name : MENU_ITEMS[i];
        M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
        M5Cardputer.Display.drawString(sel ? ">" : " ", 8, y);
        M5Cardputer.Display.setTextColor(sel ? C_TEXT : C_HINT, C_BG);
        M5Cardputer.Display.drawString(label, 22, y);
    }

    M5Cardputer.Display.setTextColor(C_HINT, C_BG);
    drawHintText(8, 122, AR_UD " navigate   enter=select");
}

static void showPlaceholder(int selected, const char* msg) {
    M5Cardputer.Display.fillScreen(C_BG);
    M5Cardputer.Display.setTextColor(C_HINT, C_BG);
    M5Cardputer.Display.setTextSize(1);
    M5Cardputer.Display.drawString(msg, 20, 58);
    delay(1500);
    drawMenu(selected);
}

void menuPage() {
    int selected = 0;
    drawMenu(selected);

    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;

        auto status = M5Cardputer.Keyboard.keysState();

        for (auto key : status.word) {
            if (key == KEY_UP) {
                selected = (selected - 1 + MENU_COUNT) % MENU_COUNT;
                playClick();
                drawMenu(selected);
            } else if (key == KEY_DOWN) {
                selected = (selected + 1) % MENU_COUNT;
                playClick();
                drawMenu(selected);
            }
        }

        if (status.enter) {
            playClick();
            switch (selected) {
                case 0:
                    if (hasCharacter) {
                        charMenuPage();
                        drawMenu(selected);
                    } else {
                        showPlaceholder(selected, "Load a character via Switch Character.");
                    }
                    break;
                case 1:
                    dicePage();
                    drawMenu(selected);
                    break;
                case 2:
                    charSelectPage();
                    drawMenu(selected);
                    break;
                case 3:
                    settingsPage();
                    drawMenu(selected);
                    break;
            }
        }
    }
}
