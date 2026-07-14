#include "config.h"
#include "character.h"
#include "charscreens.h"
#include <ArduinoJson.h>

// ── Condition tables ──────────────────────────────────────────────────────────

const char* const COND_NAMES[COND_COUNT] = {
    "Blinded", "Charmed", "Deafened", "Frightened", "Grappled",
    "Incapacitated", "Invisible", "Paralyzed", "Petrified", "Poisoned",
    "Prone", "Restrained", "Stunned", "Unconscious"
};

static const char* const COND_JSON_KEYS[COND_COUNT] = {
    "blinded", "charmed", "deafened", "frightened", "grappled",
    "incapacitated", "invisible", "paralyzed", "petrified", "poisoned",
    "prone", "restrained", "stunned", "unconscious"
};

// ── Global state ─────────────────────────────────────────────────────────────

Character currentCharacter;
char      currentCharacterPath[64] = "";
bool      hasCharacter = false;

// ── Derived stat math ─────────────────────────────────────────────────────────

// Skill index → parent ability index (str=0 dex=1 con=2 int=3 wis=4 cha=5)
// Order matches SkillIndex enum (alphabetical)
static const uint8_t SKILL_STAT[SK_COUNT] = {
    1, 4, 3, 0,  // Acrobatics(DEX) AnimalHandling(WIS) Arcana(INT) Athletics(STR)
    5, 3, 4, 5,  // Deception(CHA) History(INT) Insight(WIS) Intimidation(CHA)
    3, 4, 3, 4,  // Investigation(INT) Medicine(WIS) Nature(INT) Perception(WIS)
    5, 5, 3,     // Performance(CHA) Persuasion(CHA) Religion(INT)
    1, 1, 4      // SleightOfHand(DEX) Stealth(DEX) Survival(WIS)
};

static uint8_t statScore(const Character& c, int idx) {
    const uint8_t scores[] = { c.str, c.dex, c.con, c.intel, c.wis, c.cha };
    return scores[idx];
}

// floor((score - 10) / 2) — plain C++ division truncates wrong for negatives
int abilityMod(uint8_t score) {
    int s = (int)score - 10;
    return (s < 0) ? (s - 1) / 2 : s / 2;
}

int profBonus(uint8_t level) {
    return (level - 1) / 4 + 2;
}

// Total character level across both classes — drives proficiency bonus and
// the merged hit-dice pool.
int totalLevel(const Character& c) {
    int t = (int)c.level + (int)c.level2;
    return (t > 20) ? 20 : t;
}

int skillMod(const Character& c, int skillIdx) {
    int mod = abilityMod(statScore(c, SKILL_STAT[skillIdx]));
    if (c.skillProf[skillIdx]) mod += profBonus(totalLevel(c));
    return mod;
}

int saveMod(const Character& c, int statIdx) {
    int mod = abilityMod(statScore(c, statIdx));
    if (c.saveProf[statIdx]) mod += profBonus(totalLevel(c));
    return mod;
}

int initiative(const Character& c) {
    return abilityMod(c.dex) + c.initiativeBonus;
}

// ── Load / save ───────────────────────────────────────────────────────────────

bool loadCharacter(const char* path, Character& out) {
    File f = SD.open(path, FILE_READ);
    if (!f) return false;

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, f);
    f.close();
    if (err) return false;

    strlcpy(out.name,       doc["name"]       | "", sizeof(out.name));
    strlcpy(out.charClass,  doc["class"]      | "", sizeof(out.charClass));
    strlcpy(out.race,       doc["race"]       | "", sizeof(out.race));
    strlcpy(out.background, doc["background"] | "", sizeof(out.background));
    strlcpy(out.subclass,   doc["subclass"]   | "", sizeof(out.subclass));
    strlcpy(out.feat,       doc["feat"]       | "", sizeof(out.feat));
    strlcpy(out.tools,      doc["tools"]      | "", sizeof(out.tools));
    strlcpy(out.langs,      doc["languages"]  | "", sizeof(out.langs));
    out.level = doc["level"] | 1;
    strlcpy(out.class2, doc["class2"] | "", sizeof(out.class2));
    out.level2 = doc["level2"] | 0;

    out.str   = doc["stats"]["str"] | 10;
    out.dex   = doc["stats"]["dex"] | 10;
    out.con   = doc["stats"]["con"] | 10;
    out.intel = doc["stats"]["int"] | 10;
    out.wis   = doc["stats"]["wis"] | 10;
    out.cha   = doc["stats"]["cha"] | 10;

    out.saveProf[0] = doc["saves_prof"]["str"] | false;
    out.saveProf[1] = doc["saves_prof"]["dex"] | false;
    out.saveProf[2] = doc["saves_prof"]["con"] | false;
    out.saveProf[3] = doc["saves_prof"]["int"] | false;
    out.saveProf[4] = doc["saves_prof"]["wis"] | false;
    out.saveProf[5] = doc["saves_prof"]["cha"] | false;

    out.skillProf[SK_ACROBATICS]      = doc["skills_prof"]["acrobatics"]      | false;
    out.skillProf[SK_ANIMAL_HANDLING] = doc["skills_prof"]["animal_handling"]  | false;
    out.skillProf[SK_ARCANA]          = doc["skills_prof"]["arcana"]           | false;
    out.skillProf[SK_ATHLETICS]       = doc["skills_prof"]["athletics"]        | false;
    out.skillProf[SK_DECEPTION]       = doc["skills_prof"]["deception"]        | false;
    out.skillProf[SK_HISTORY]         = doc["skills_prof"]["history"]          | false;
    out.skillProf[SK_INSIGHT]         = doc["skills_prof"]["insight"]          | false;
    out.skillProf[SK_INTIMIDATION]    = doc["skills_prof"]["intimidation"]     | false;
    out.skillProf[SK_INVESTIGATION]   = doc["skills_prof"]["investigation"]    | false;
    out.skillProf[SK_MEDICINE]        = doc["skills_prof"]["medicine"]         | false;
    out.skillProf[SK_NATURE]          = doc["skills_prof"]["nature"]           | false;
    out.skillProf[SK_PERCEPTION]      = doc["skills_prof"]["perception"]       | false;
    out.skillProf[SK_PERFORMANCE]     = doc["skills_prof"]["performance"]      | false;
    out.skillProf[SK_PERSUASION]      = doc["skills_prof"]["persuasion"]       | false;
    out.skillProf[SK_RELIGION]        = doc["skills_prof"]["religion"]         | false;
    out.skillProf[SK_SLEIGHT_OF_HAND] = doc["skills_prof"]["sleight_of_hand"] | false;
    out.skillProf[SK_STEALTH]         = doc["skills_prof"]["stealth"]          | false;
    out.skillProf[SK_SURVIVAL]        = doc["skills_prof"]["survival"]         | false;

    out.ac               = doc["combat"]["ac"]                | 10;
    out.initiativeBonus  = doc["combat"]["initiative_bonus"]  | 0;
    out.speed            = doc["combat"]["speed"]             | 30;
    out.hpMax            = doc["combat"]["hp_max"]            | 1;
    out.hpCurrent        = doc["combat"]["hp_current"]        | 1;
    out.hpTemp           = doc["combat"]["hp_temp"]           | 0;
    out.hitDiceTotal     = doc["combat"]["hit_dice_total"]    | 1;
    out.hitDiceRemaining = doc["combat"]["hit_dice_remaining"]| 1;

    out.deathSuccesses = doc["death_saves"]["successes"] | 0;
    out.deathFailures  = doc["death_saves"]["failures"]  | 0;

    int ai = 0;
    for (JsonObject atk : doc["attacks"].as<JsonArray>()) {
        if (ai >= 3) break;
        strlcpy(out.attacks[ai].name,   atk["name"]   | "", sizeof(out.attacks[ai].name));
        strlcpy(out.attacks[ai].bonus,  atk["bonus"]  | "", sizeof(out.attacks[ai].bonus));
        strlcpy(out.attacks[ai].damage, atk["damage"] | "", sizeof(out.attacks[ai].damage));
        ai++;
    }
    for (; ai < 3; ai++) memset(&out.attacks[ai], 0, sizeof(Attack));

    for (int i = 0; i < 9; i++) {
        char key[3];
        snprintf(key, sizeof(key), "%d", i + 1);
        out.spellSlots[i].max  = doc["spell_slots"][key]["max"]  | 0;
        out.spellSlots[i].used = doc["spell_slots"][key]["used"] | 0;
    }

    out.pp = doc["currency"]["pp"] | 0;
    out.gp = doc["currency"]["gp"] | 0;
    out.sp = doc["currency"]["sp"] | 0;
    out.cp = doc["currency"]["cp"] | 0;

    out.inventoryCount = 0;
    for (JsonVariant item : doc["inventory"].as<JsonArray>()) {
        if (out.inventoryCount >= 20) break;
        strlcpy(out.inventory[out.inventoryCount], item | "", 48);
        out.inventoryCount++;
    }
    for (int i = 0; i < (int)out.inventoryCount; i++) {
        out.inventoryQty[i] = doc["inventory_qty"][i] | 1;
        if (out.inventoryQty[i] < 1) out.inventoryQty[i] = 1;
    }

    out.spellCount = 0;
    for (JsonObject sp : doc["spells"].as<JsonArray>()) {
        if (out.spellCount >= 40) break;
        strlcpy(out.spells[out.spellCount].name, sp["name"] | "", 32);
        uint8_t slv = sp["level"] | 0;
        out.spells[out.spellCount].level    = (slv > 9) ? 9 : slv; // spellSlots[level-1] — clamp hand-edited JSON
        out.spells[out.spellCount].prepared = sp["prepared"] | false;
        out.spellCount++;
    }

    strlcpy(out.notes, doc["notes"] | "", sizeof(out.notes));

    out.inspiration = doc["status"]["inspiration"] | false;
    out.exhaustion  = doc["status"]["exhaustion"]  | 0;
    memset(out.conditions, 0, sizeof(out.conditions));
    for (JsonVariant v : doc["status"]["conditions"].as<JsonArray>()) {
        const char* key = v | "";
        for (int i = 0; i < COND_COUNT; i++) {
            if (strcmp(key, COND_JSON_KEYS[i]) == 0) { out.conditions[i] = true; break; }
        }
    }

    return true;
}

bool saveCharacter(const char* path, const Character& c) {
    File f = SD.open(path, FILE_WRITE);
    if (!f) return false;

    JsonDocument doc;

    doc["name"]       = c.name;
    doc["class"]      = c.charClass;
    doc["race"]       = c.race;
    doc["background"] = c.background;
    doc["subclass"]   = c.subclass;
    doc["feat"]       = c.feat;
    doc["tools"]      = c.tools;
    doc["languages"]  = c.langs;
    doc["level"]      = c.level;
    doc["class2"]     = c.class2;
    doc["level2"]     = c.level2;

    doc["stats"]["str"] = c.str;
    doc["stats"]["dex"] = c.dex;
    doc["stats"]["con"] = c.con;
    doc["stats"]["int"] = c.intel;
    doc["stats"]["wis"] = c.wis;
    doc["stats"]["cha"] = c.cha;

    doc["saves_prof"]["str"] = c.saveProf[0];
    doc["saves_prof"]["dex"] = c.saveProf[1];
    doc["saves_prof"]["con"] = c.saveProf[2];
    doc["saves_prof"]["int"] = c.saveProf[3];
    doc["saves_prof"]["wis"] = c.saveProf[4];
    doc["saves_prof"]["cha"] = c.saveProf[5];

    doc["skills_prof"]["acrobatics"]      = c.skillProf[SK_ACROBATICS];
    doc["skills_prof"]["animal_handling"] = c.skillProf[SK_ANIMAL_HANDLING];
    doc["skills_prof"]["arcana"]          = c.skillProf[SK_ARCANA];
    doc["skills_prof"]["athletics"]       = c.skillProf[SK_ATHLETICS];
    doc["skills_prof"]["deception"]       = c.skillProf[SK_DECEPTION];
    doc["skills_prof"]["history"]         = c.skillProf[SK_HISTORY];
    doc["skills_prof"]["insight"]         = c.skillProf[SK_INSIGHT];
    doc["skills_prof"]["intimidation"]    = c.skillProf[SK_INTIMIDATION];
    doc["skills_prof"]["investigation"]   = c.skillProf[SK_INVESTIGATION];
    doc["skills_prof"]["medicine"]        = c.skillProf[SK_MEDICINE];
    doc["skills_prof"]["nature"]          = c.skillProf[SK_NATURE];
    doc["skills_prof"]["perception"]      = c.skillProf[SK_PERCEPTION];
    doc["skills_prof"]["performance"]     = c.skillProf[SK_PERFORMANCE];
    doc["skills_prof"]["persuasion"]      = c.skillProf[SK_PERSUASION];
    doc["skills_prof"]["religion"]        = c.skillProf[SK_RELIGION];
    doc["skills_prof"]["sleight_of_hand"] = c.skillProf[SK_SLEIGHT_OF_HAND];
    doc["skills_prof"]["stealth"]         = c.skillProf[SK_STEALTH];
    doc["skills_prof"]["survival"]        = c.skillProf[SK_SURVIVAL];

    doc["combat"]["ac"]                 = c.ac;
    doc["combat"]["initiative_bonus"]   = c.initiativeBonus;
    doc["combat"]["speed"]              = c.speed;
    doc["combat"]["hp_max"]             = c.hpMax;
    doc["combat"]["hp_current"]         = c.hpCurrent;
    doc["combat"]["hp_temp"]            = c.hpTemp;
    doc["combat"]["hit_dice_total"]     = c.hitDiceTotal;
    doc["combat"]["hit_dice_remaining"] = c.hitDiceRemaining;

    doc["death_saves"]["successes"] = c.deathSuccesses;
    doc["death_saves"]["failures"]  = c.deathFailures;

    JsonArray attacks = doc["attacks"].to<JsonArray>();
    for (int i = 0; i < 3; i++) {
        JsonObject atk = attacks.add<JsonObject>();
        atk["name"]   = c.attacks[i].name;
        atk["bonus"]  = c.attacks[i].bonus;
        atk["damage"] = c.attacks[i].damage;
    }

    for (int i = 0; i < 9; i++) {
        char key[3];
        snprintf(key, sizeof(key), "%d", i + 1);
        doc["spell_slots"][key]["max"]  = c.spellSlots[i].max;
        doc["spell_slots"][key]["used"] = c.spellSlots[i].used;
    }

    doc["currency"]["pp"] = c.pp;
    doc["currency"]["gp"] = c.gp;
    doc["currency"]["sp"] = c.sp;
    doc["currency"]["cp"] = c.cp;

    JsonArray inv = doc["inventory"].to<JsonArray>();
    for (int i = 0; i < c.inventoryCount; i++) inv.add(c.inventory[i]);

    JsonArray qty = doc["inventory_qty"].to<JsonArray>();
    for (int i = 0; i < c.inventoryCount; i++) qty.add(c.inventoryQty[i]);

    JsonArray spellArr = doc["spells"].to<JsonArray>();
    for (int i = 0; i < c.spellCount; i++) {
        JsonObject sp = spellArr.add<JsonObject>();
        sp["name"]     = c.spells[i].name;
        sp["level"]    = c.spells[i].level;
        sp["prepared"] = c.spells[i].prepared;
    }

    doc["notes"] = c.notes;

    doc["status"]["inspiration"] = c.inspiration;
    doc["status"]["exhaustion"]  = c.exhaustion;
    JsonArray conds = doc["status"]["conditions"].to<JsonArray>();
    for (int i = 0; i < COND_COUNT; i++) {
        if (c.conditions[i]) conds.add(COND_JSON_KEYS[i]);
    }

    serializeJson(doc, f);
    f.close();
    return true;
}

// ── Character select screen ───────────────────────────────────────────────────

static constexpr int MAX_CHARS    = 12;
static constexpr int VISIBLE_CHARS = 5;

static char charPaths[MAX_CHARS][64];
static char charNames[MAX_CHARS][32];  // display names (filename without .json)
static int  charCount = 0;

static int scanCharacters() {
    charCount = 0;
    File dir = SD.open("/characters");
    if (!dir || !dir.isDirectory()) return 0;

    while (charCount < MAX_CHARS) {
        File entry = dir.openNextFile();
        if (!entry) break;
        if (entry.isDirectory()) { entry.close(); continue; }

        // entry.name() returns the full path on ESP32 SD lib
        const char* raw = entry.name();
        size_t len = strlen(raw);
        if (len < 5 || strcmp(raw + len - 5, ".json") != 0) { entry.close(); continue; }

        // Store full path
        if (raw[0] == '/') {
            strlcpy(charPaths[charCount], raw, 64);
        } else {
            snprintf(charPaths[charCount], 64, "/characters/%s", raw);
        }

        // Display name: everything after last '/' with .json stripped
        const char* base = strrchr(charPaths[charCount], '/');
        strlcpy(charNames[charCount], base ? base + 1 : charPaths[charCount], 32);
        char* dot = strrchr(charNames[charCount], '.');
        if (dot) *dot = '\0';

        charCount++;
        entry.close();
    }
    dir.close();
    return charCount;
}

static void drawCharSelect(int selected, int scrollOffset) {
    M5Cardputer.Display.fillScreen(C_BG);

    M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
    M5Cardputer.Display.setTextSize(2);
    M5Cardputer.Display.drawString("CHARACTERS", 60, 8);
    M5Cardputer.Display.drawLine(0, 30, DISP_W, 30, C_GOLD);

    if (charCount == 0) {
        M5Cardputer.Display.setTextColor(C_HINT, C_BG);
        M5Cardputer.Display.setTextSize(1);
        M5Cardputer.Display.drawString("No .json files found in", 16, 50);
        M5Cardputer.Display.drawString("/characters/ on the SD card.", 8, 65);
    } else {
        M5Cardputer.Display.setTextSize(1);
        for (int i = 0; i < VISIBLE_CHARS && (scrollOffset + i) < charCount; i++) {
            int idx = scrollOffset + i;
            int y   = 38 + i * 16;
            bool sel = (idx == selected);
            M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
            M5Cardputer.Display.drawString(sel ? ">" : " ", 8, y);
            M5Cardputer.Display.setTextColor(sel ? C_TEXT : C_HINT, C_BG);
            M5Cardputer.Display.drawString(charNames[idx], 22, y);
        }
        if (charCount > VISIBLE_CHARS) {
            char indicator[8];
            snprintf(indicator, sizeof(indicator), "%d/%d", selected + 1, charCount);
            M5Cardputer.Display.setTextColor(C_HINT, C_BG);
            M5Cardputer.Display.setTextSize(1);
            M5Cardputer.Display.drawString(indicator, DISP_W - 30, 38);
        }
    }

    M5Cardputer.Display.setTextColor(C_HINT, C_BG);
    M5Cardputer.Display.setTextSize(1);
    M5Cardputer.Display.drawString("enter=load  n=new  del=delete  opt=back", 4, 122);
}

// Two-screen delete confirmation. Returns true only if user types "delete" exactly.
static bool confirmDeleteCharacter(const char* charName) {
    // ── Screen 1: "You sure about that?" ─────────────────────────────────────
    M5Cardputer.Display.fillScreen(C_BG);
    M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
    M5Cardputer.Display.setTextSize(1);
    M5Cardputer.Display.drawString("DELETE CHARACTER?", 4, 6);
    M5Cardputer.Display.drawLine(0, 17, DISP_W, 17, C_GOLD);
    M5Cardputer.Display.setTextColor(TFT_RED, C_BG);
    M5Cardputer.Display.setTextSize(2);
    M5Cardputer.Display.drawString(charName, 4, 28);
    M5Cardputer.Display.setTextColor(C_TEXT, C_BG);
    M5Cardputer.Display.setTextSize(1);
    M5Cardputer.Display.drawString("You sure about that?", 4, 60);
    M5Cardputer.Display.setTextColor(C_HINT, C_BG);
    M5Cardputer.Display.drawString("enter=yes   opt=cancel", 4, 108);

    do { M5Cardputer.update(); } while (M5Cardputer.Keyboard.isPressed());
    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
        auto st = M5Cardputer.Keyboard.keysState();
        if (st.opt)   return false;
        if (st.enter) break;
    }

    // ── Screen 2: type "delete" ───────────────────────────────────────────────
    char typed[8] = {};
    int  len      = 0;
    bool match    = false;

    auto drawTypeScreen = [&]() {
        M5Cardputer.Display.fillScreen(C_BG);
        M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
        M5Cardputer.Display.setTextSize(1);
        M5Cardputer.Display.drawString("FINAL CONFIRMATION", 4, 6);
        M5Cardputer.Display.drawLine(0, 17, DISP_W, 17, C_GOLD);
        M5Cardputer.Display.setTextColor(C_TEXT, C_BG);
        M5Cardputer.Display.drawString("Type \"delete\" to confirm:", 4, 32);
        // Typed text large and red
        M5Cardputer.Display.setTextSize(3);
        char disp[10]; snprintf(disp, sizeof(disp), "%s_", typed);
        uint16_t textCol = match ? C_GOLD : TFT_RED;
        M5Cardputer.Display.setTextColor(textCol, C_BG);
        int tx = (DISP_W - (int)strlen(disp) * 18) / 2;
        M5Cardputer.Display.drawString(disp, tx > 4 ? tx : 4, 60);
        M5Cardputer.Display.setTextSize(1);
        M5Cardputer.Display.setTextColor(C_HINT, C_BG);
        M5Cardputer.Display.drawString("del=backspace  enter=confirm  opt=cancel", 4, 115);
    };

    do { M5Cardputer.update(); } while (M5Cardputer.Keyboard.isPressed());
    drawTypeScreen();

    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
        auto st = M5Cardputer.Keyboard.keysState();

        if (st.opt) return false;

        if (st.del && len > 0) {
            typed[--len] = '\0';
            match = (strcmp(typed, "delete") == 0);
            drawTypeScreen();
            continue;
        }

        if (st.enter) return match;

        for (auto k : st.word) {
            if (k >= 'a' && k <= 'z' && len < 6) {
                typed[len++] = k;
                typed[len]   = '\0';
                match = (strcmp(typed, "delete") == 0);
                drawTypeScreen();
            }
        }
    }
}

void charSelectPage() {
    drainKeyboard();
    scanCharacters();

    int selected     = 0;
    int scrollOffset = 0;
    drawCharSelect(selected, scrollOffset);

    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;

        auto status = M5Cardputer.Keyboard.keysState();

        if (status.opt) return;

        for (auto key : status.word) {
            if (key == ';' && selected > 0) {
                selected--;
                if (selected < scrollOffset) scrollOffset = selected;
                drawCharSelect(selected, scrollOffset);
            } else if (key == '.' && charCount > 0 && selected < charCount - 1) {
                selected++;
                if (selected >= scrollOffset + VISIBLE_CHARS)
                    scrollOffset = selected - VISIBLE_CHARS + 1;
                drawCharSelect(selected, scrollOffset);
            } else if (key == 'n' || key == 'N') {
                newCharacterWizard();
                // Re-scan after wizard (may have created a new file)
                scanCharacters();
                selected = 0; scrollOffset = 0;
                drawCharSelect(selected, scrollOffset);
                if (hasCharacter) return; // wizard auto-loaded the new character
            }
        }

        if (status.del && charCount > 0) {
            if (confirmDeleteCharacter(charNames[selected])) {
                // Clear loaded character if it's the one being deleted
                if (hasCharacter && strcmp(currentCharacterPath, charPaths[selected]) == 0) {
                    hasCharacter = false;
                    memset(&currentCharacter, 0, sizeof(currentCharacter));
                    currentCharacterPath[0] = '\0';
                }
                SD.remove(charPaths[selected]);
                scanCharacters();
                if (selected >= charCount) selected = charCount > 0 ? charCount - 1 : 0;
                scrollOffset = 0;
            }
            drawCharSelect(selected, scrollOffset);
        }

        if (status.enter && charCount > 0) {
            if (loadCharacter(charPaths[selected], currentCharacter)) {
                strlcpy(currentCharacterPath, charPaths[selected], sizeof(currentCharacterPath));
                hasCharacter = true;
                rememberLastCharacter(currentCharacterPath);
                return;
            } else {
                M5Cardputer.Display.setTextColor(TFT_RED, C_BG);
                M5Cardputer.Display.setTextSize(1);
                M5Cardputer.Display.drawString("Load failed!", 88, 65);
                delay(1500);
                drawCharSelect(selected, scrollOffset);
            }
        }
    }
}
