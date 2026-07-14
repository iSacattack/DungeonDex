#pragma once
#include <Arduino.h>

struct Attack {
    char name[32];
    char bonus[8];
    char damage[16];
};

struct Spell {
    char    name[32];
    uint8_t level;     // 0=cantrip, 1-9
    bool    prepared;
};

struct SpellSlots {
    uint8_t max;
    uint8_t used;
};

struct Character {
    char name[32];
    char charClass[32];
    char race[32];
    char background[32];
    char subclass[32];
    char feat[32];    // 2024 origin feat (name only)
    char tools[64];   // tool proficiencies, free text
    char langs[64];   // languages, free text
    uint8_t level;

    // Multiclass: second class + its level ("" / 0 = single-classed).
    // `level` stays the primary-class level; total = level + level2.
    char    class2[32];
    uint8_t level2;

    // Ability scores
    uint8_t str, dex, con, intel, wis, cha;

    // Saving throw proficiencies — index order: str=0 dex=1 con=2 int=3 wis=4 cha=5
    bool saveProf[6];

    // Skill proficiencies — index order matches SkillIndex enum below
    bool skillProf[18];

    // Combat
    uint8_t  ac;
    int8_t   initiativeBonus;
    uint8_t  speed;
    uint16_t hpMax;
    int16_t  hpCurrent;
    int16_t  hpTemp;
    uint8_t  hitDiceTotal;
    uint8_t  hitDiceRemaining;

    // Death saves
    uint8_t deathSuccesses;
    uint8_t deathFailures;

    // Attacks (up to 3)
    Attack attacks[3];

    // Spell slots levels 1–9 (index 0 = level 1)
    SpellSlots spellSlots[9];

    // Currency
    uint16_t pp, gp, sp, cp;

    // Inventory
    char    inventory[20][48];
    uint8_t inventoryQty[20];
    uint8_t inventoryCount;

    // Spellbook (known spells, separate from spell slot uses)
    Spell   spells[40];
    uint8_t spellCount;

    // Notes
    char notes[128];

    // Status
    bool    inspiration;
    uint8_t exhaustion;      // 0–6
    bool    conditions[14];  // see COND_NAMES[]
};

// 14 standard conditions (alphabetical, excluding Exhaustion which is tracked as a level)
constexpr int COND_COUNT = 14;
extern const char* const COND_NAMES[COND_COUNT];

// Alphabetical order — must match JSON skills_prof array order
enum SkillIndex {
    SK_ACROBATICS = 0, SK_ANIMAL_HANDLING, SK_ARCANA, SK_ATHLETICS,
    SK_DECEPTION,      SK_HISTORY,         SK_INSIGHT, SK_INTIMIDATION,
    SK_INVESTIGATION,  SK_MEDICINE,        SK_NATURE,  SK_PERCEPTION,
    SK_PERFORMANCE,    SK_PERSUASION,      SK_RELIGION,
    SK_SLEIGHT_OF_HAND, SK_STEALTH,        SK_SURVIVAL,
    SK_COUNT
};

static const char* const SKILL_NAMES[SK_COUNT] = {
    "Acrobatics",    "Animal Handling", "Arcana",      "Athletics",
    "Deception",     "History",         "Insight",     "Intimidation",
    "Investigation", "Medicine",        "Nature",      "Perception",
    "Performance",   "Persuasion",      "Religion",
    "Sleight of Hand", "Stealth",       "Survival"
};

// Derived stat helpers
int abilityMod(uint8_t score);
int profBonus(uint8_t level);
int totalLevel(const Character& c);   // level + level2, capped at 20
int skillMod(const Character& c, int skillIdx);
int saveMod(const Character& c, int statIdx);  // statIdx: 0=str … 5=cha
int initiative(const Character& c);

// Global current character state — set by charSelectPage() / loadCharacter()
extern Character currentCharacter;
extern char      currentCharacterPath[64];
extern bool      hasCharacter;

// SD load/save
bool loadCharacter(const char* path, Character& out);
bool saveCharacter(const char* path, const Character& c);

// Blocking UI page: scan /characters/ on SD and let the user pick one
void charSelectPage();

// Blocking UI wizard: create a new character on-device and save to SD
void newCharacterWizard();
