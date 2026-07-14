#include "config.h"
#include "menu.h"
#include "charscreens.h"
#include "led.h"

void setup() {
    auto cfg = M5.config();
    M5Cardputer.begin(cfg);
    M5Cardputer.Display.setRotation(1);

    SPI.begin(SD_SCK_PIN, SD_MISO_PIN, SD_MOSI_PIN, SD_CS_PIN);
    if (!SD.begin(SD_CS_PIN)) {
        sdAvailable = false;
        M5Cardputer.Display.fillScreen(C_BG);
        M5Cardputer.Display.setTextColor(TFT_RED, C_BG);
        M5Cardputer.Display.setTextSize(1);
        M5Cardputer.Display.drawString("SD card not found.", 20, 55);
        M5Cardputer.Display.setTextColor(C_HINT, C_BG);
        M5Cardputer.Display.drawString("Character features disabled.", 8, 70);
        M5Cardputer.Display.drawString("Dice roller still works.", 20, 85);
        delay(2500);
    }
    applySettings();
    ledBegin();   // start RGB LED task (reads ledMode loaded by applySettings)
}

void loop() {
    titlePage();   // blocks until a character is chosen
    menuPage();    // runs forever
}