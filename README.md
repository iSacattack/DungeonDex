# DungeonDex

A D&D 5e mechanical reference companion for the **M5Stack Cardputer ADV**. Designed for at-the-table use — tracks stats, HP, spells, inventory, currency, conditions, and dice rolls without requiring a phone or laptop. Supports both **2024 and 2014 rules** and **multiclassing**.

---

## Hardware

- **Device:** M5Stack Cardputer ADV (StampS3A / ESP32-S3FN8)
- **Display:** 1.14" TFT 240×135, landscape
- **Input:** Built-in QWERTY keyboard
- **Extras:** Onboard RGB LED (theme-linked), buzzer speaker (key clicks, dice sounds, crit fanfares)

---

## Features

### Character Management
- Load and switch between multiple characters stored on SD card
- **Last character auto-loads on boot** — press any key on the title screen and you're back at your sheet
- **Guided character creation wizard:**
  - **Rules version step** — build under 2024 or 2014 rules; ability score increases come from the background (2024) or the race (2014) accordingly
  - Race, class, background, and subclass **pickers** (34 races, 13 classes, 20 backgrounds — all 16 PHB'24 origins plus 4 legacy — and common subclasses per class), each with a "Custom…" free-text fallback
  - Auto-derives the error-prone mechanical bits: hit die, saving-throw proficiencies, class skill options (with pick limits), background skill grants, racial/background ASIs, speed, and **spell slots by class and level** (full/half/pact casters, including Warlock Mystic Arcanum pips)
  - Four ability-score methods: **manual entry**, **standard array** `[15,14,13,12,10,8]`, **roll 4d6-drop-lowest** with an animated tumbling-dice roll, or **27-point buy** — rolled/array values are dealt onto stats on a hand-out screen showing each stat's bonus
  - Origin feat (2024), tool proficiencies, and starting GP seeded from the background/class tables
  - Custom and floating-ASI races get an ASI editor to distribute their own bonuses
  - Full **back-navigation** — `Opt` steps back a screen, backtick (`` ` ``) cancels the whole wizard
- Delete characters with double-confirmation (type "delete" to confirm)
- Sample characters in [examples/characters/](examples/characters/) — copy them to the SD card to try the app fully populated (a fighter, a wizard, a paladin/warlock multiclass, and a warlock dying at 0 HP)

### Stats & Combat
- Stats & Combat page: ability scores, modifiers, AC, speed, initiative, HP, hit dice, passive perception, proficiency bonus, death saves
- Toggle inspiration (`i`), edit exhaustion level (`e`), roll initiative with animation (`r`)
- Skills & Saves: all 18 skills and 6 saves with proficiency markers; letter keys jump to a skill; Enter opens a big-modifier detail screen where `r`/`a`/`d` roll **normal / advantage / disadvantage** directly
- Edit Stats and Edit Attacks pages for in-field updates (level changes auto-sync hit dice)

### Multiclassing
- Add a second class with its own level; proficiency bonus, hit-dice pool, and the class subtitle ("Paladin 3/Warlock 2") all follow total level
- Optional **multiclass spell-slot recalculation** using the PHB combined-caster-level rule (Warlock pact slots stay separate and additive) — decline it and any manually edited slot maximums are kept as-is

### HP Tracker
- Track current HP, temporary HP, and max HP; `Enter` toggles current/temp editing
- **Math input** (`m`): type `+8`, `-12`, or `25` to add, subtract, or set — no arrow mashing after a fireball
- Death save tracking (successes/failures), auto-cleared on rest

### Spell Management
- Spell slot tracker for levels 1–9: use, recover, and **edit maxima** (`e`)
- **Spellbook**, grouped and sorted by level:
  - Header shows your **spell save DC and attack bonus** (derived from class casting stat, multiclass-aware)
  - `p` toggles **prepared** (accent-colored name + `*` marker), digit keys jump to a spell level
  - `Enter` **casts** — burns a slot of the spell's level with a toast showing slots remaining (cantrips are free); `u` undoes the last cast
- Long/Short Rest actions follow the rules: long rest restores HP, slots, and **half** your hit dice (min 1); short rest restores hit dice; both clear death saves

### Feats & Proficiencies
- Origin feat (name), tool proficiencies, and languages as free-text fields, seeded by the wizard and editable any time

### Inventory & Currency
- Per-character inventory with item names and quantities
- Math-mode currency input: `+N` / `-N` / `N` for add, subtract, or set (per coin type)
- **Bag of Holding**: shared party inventory stored separately (`/party_bag.json`)

### Conditions
- Toggle all 14 standard 5e conditions (blinded, charmed, poisoned, etc.), auto-saved
- Exhaustion tracked separately as a 0–6 level

### Dice Roller
- d4, d6, d8, d10, d12, d20, d100
- All dice rendered as true 3D wireframe polyhedra (tetrahedron, cube, octahedron, pentagonal trapezohedron with backface culling, dodecahedron, icosahedron) with spinning animation
- Advantage and disadvantage modes (2d20, kept die highlighted in the accent color); `a`/`d` on any result screen rerolls with adv/dis
- Multi-die roller: set die type, count (1–20), and modifier; shows all individual rolls + total
- Natural 20 / natural 1 on a d20 trigger procedural vector crit animations — a crossed-swords clash or the Grim Reaper — with victory/doom fanfares
- Rattling animation sound + ascending chime on normal results

### Notes
- 128-character free-text notes per character with a word-wrapping multiline editor; the view scrolls when notes run long

### Title Screen
- Blackletter **Fraktur** lettering, ornamental theme-colored border with a crossed-swords divider, and two animated torch sconces with real flame colors; the RGB LED flickers amber to match

### Settings
- 14 color accent themes: Gold, Silver, Crimson, Emerald, Sapphire, Amethyst, Ice Knife, Eldritch Blast, Wildfire, Void Walk, Thornwood, Celestial, Bugbear, Color Spray (rainbow)
- Color Spray renders titles, dividers, and borders as live rainbow gradients across all screens
- Adjustable screen brightness and speaker volume (1–10, with a preview tone)
- Key sounds toggle — thonky two-stage mechanical keyboard click on every keypress
- Dice sounds toggle — roll rattle, result chime, and crit fanfares
- RGB LED mode — off, match theme accent, or a fixed custom color
- Inline editing: `,`/`/` adjust the selected item directly
- All settings persisted to SD card

---

## Navigation

| Key | Action |
|-----|--------|
| `;` | Navigate up (`^`) |
| `.` | Navigate down (`v`) |
| `,` / `/` | Adjust value left/right (`<` / `>`) |
| `Enter` | Select / confirm |
| `Opt` | Back / cancel (system-wide; steps back one screen in the wizard) |
| `` ` `` | Escape — cancel the character-creation wizard |
| `Fn` | Next step / done (wizard toggle screens); proficiency toggle (Skills page) |
| `Del` | Backspace / remove |
| Letters/digits | Jump to list entries (skills, spell levels, race/class pickers) |

Lists wrap around at both ends. Page-specific keys are always shown in the on-screen footer.

---

## SD Card Layout

```
/characters/<name>.json   — one file per character
/party_bag.json           — shared party Bag of Holding
/settings.json            — theme, brightness, volume, sounds, LED, last character
```

SD card must be FAT32 formatted (16–32 GB recommended). Sample data to copy over lives in [examples/](examples/).

---

## Building & Flashing

Requires [PlatformIO](https://platformio.org/). Dependencies (M5Cardputer, ArduinoJson, FastLED) are declared in [platformio.ini](platformio.ini) and fetched automatically.

```bash
pio run              # build
pio run -t upload    # flash directly over USB
```

**Deploy via M5Launcher (recommended):**
1. `pio run` to build
2. Copy `.pio/build/m5stack-stamps3/firmware.bin` to the SD card
3. On the Cardputer: Launcher → SD → Install

**Download mode** (if needed): Side power switch OFF → hold G0 → power on → release G0.

---

## Project Structure

```
src/
├── config.h           — SD pins, display constants, colors, sounds, arrow-glyph helpers
├── main.cpp           — setup() + loop()
├── menu.h/.cpp        — Top-level main menu
├── dice.h/.cpp        — Dice roller (3D wireframes, crit animations, sounds)
├── character.h/.cpp   — Character struct, JSON load/save, derived stat math
├── charscreens.h/.cpp — All character UI pages, creation wizard, title screen, settings
└── led.h/.cpp         — RGB LED driver + background animation task

include/
└── fraktur_font.h     — generated blackletter title font

examples/
├── characters/        — sample character JSON files (copy to SD)
└── party_bag.json     — sample shared bag
```

---

## Character JSON Schema

```json
{
  "name": "Thorin Ironforge",
  "class": "Fighter",
  "race": "Dwarf (Mountain)",
  "background": "Soldier",
  "subclass": "Battle Master",
  "level": 5,
  "class2": "",
  "level2": 0,
  "feat": "Savage Attacker",
  "tools": "Smith's Tools",
  "languages": "Common, Dwarvish",
  "stats": { "str": 18, "dex": 12, "con": 16, "int": 10, "wis": 13, "cha": 8 },
  "saves_prof": { "str": true, "dex": false, "con": true, "int": false, "wis": false, "cha": false },
  "skills_prof": { "acrobatics": false, "athletics": true },
  "combat": {
    "ac": 18, "initiative_bonus": 1, "speed": 30,
    "hp_max": 49, "hp_current": 49, "hp_temp": 0,
    "hit_dice_total": 5, "hit_dice_remaining": 5
  },
  "death_saves": { "successes": 0, "failures": 0 },
  "attacks": [{ "name": "Longsword", "bonus": "+7", "damage": "1d8+4 S" }],
  "spell_slots": { "1": { "max": 0, "used": 0 } },
  "spells": [{ "name": "Fireball", "level": 3, "prepared": true }],
  "currency": { "pp": 0, "gp": 150, "sp": 23, "cp": 7 },
  "inventory": ["Chain Mail"],
  "inventory_qty": [1],
  "notes": "",
  "status": {
    "inspiration": false,
    "exhaustion": 0,
    "conditions": ["poisoned"]
  }
}
```

Derived values (ability modifiers, proficiency bonus, skill/save modifiers, initiative, passive perception, spell DC) are computed on-device and never stored. `class2`/`level2` hold the multiclass; total level drives proficiency and hit dice.

Character JSON files can be edited manually on a PC and placed in `/characters/` on the SD card.

---

## Planned

- WiFi edit mode — edit character JSON from a PC browser over a local AP

---

## License & Attribution

Code is licensed under the [MIT License](LICENSE).

Game mechanics (class, race, and background data, spell slot progressions, conditions, and other rules content) are derived from the *System Reference Document 5.1* and *System Reference Document 5.2* by Wizards of the Coast LLC, available under the [Creative Commons Attribution 4.0 International License](https://creativecommons.org/licenses/by/4.0/legalcode). This project is unofficial fan content and is not affiliated with or endorsed by Wizards of the Coast.

The title-screen blackletter font (`include/fraktur_font.h`) is generated from *MathJax Fraktur Bold*, part of the [MathJax fonts](https://github.com/mathjax/MathJax) © The MathJax Consortium, licensed under the [Apache License 2.0](https://www.apache.org/licenses/LICENSE-2.0).
