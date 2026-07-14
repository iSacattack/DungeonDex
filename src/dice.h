#pragma once

// Entry point for the dice roller page. Blocking — runs its own event loop.
// Returns when the user presses the back key (once a menu exists; currently loops forever).
void dicePage();

// Runs the 700ms spinning animation for die index dieIdx (0=d4…5=d20…6=d100).
// Plays chime, runs crit animation on nat 20/1, draws final result, returns value.
// Pass forceResult 1–max to override the random roll (debug/test use).
// showHints=false suppresses the dice-page footer for callers (initiative,
// skill checks) that draw their own result screen.
int rollAnimation(int dieIdx, int forceResult = -1, bool showHints = true);

// Rolls six ability scores (4d6 drop lowest each) with a tumbling four-cube
// animation per score. Fills pool[6], sorted descending. Used by the wizard.
void rollAbilityPool(int pool[6]);

// Two-d20 advantage/disadvantage animation; returns the kept die (1-20).
// Used by the Skills & Saves check roller, which draws its own result screen.
int rollAdvCheck(bool advantage);
