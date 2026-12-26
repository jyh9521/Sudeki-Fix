# Combo Assist

[简体中文](README.md)

Makes the timing of melee combos more forgiving. Damage, moves and attack speed stay the same.

- A combo press that comes slightly early still counts (up to 150 ms by default). The original treats it as button mashing, and the third hit becomes a failed move. Fast mashing still fails.
- The button prompt flashes only while a press really counts.
- An attack pressed just before a finisher, a roll or a hit reaction ends is no longer lost. It starts as soon as the movement is over.

## Installation

Requires the English GOG version of Sudeki and SudekiFix 0.10.1 or later. Download `ComboAssist-1.0.zip` from the [release page](https://github.com/jyh9521/Sudeki-Fix/releases/tag/ComboAssist-v1.0) and extract it into the game folder, next to `SUDEKI.exe`.

To uninstall, delete the folder `SudekiFix\mods\ComboAssist`.

## Settings

All three changes can be adjusted separately in the game under OPTIONS → Sudeki-Fix Options → Mod Options. `mod.ini` also holds the interval that counts as mashing, and `Enabled=0` there turns the whole mod off.

## Status

Version 1.0 has passed offline tests that run the game's own combo code. The game has been played to the end with all official mods installed; not every case has been checked one by one. Please report problems under [Issues](https://github.com/jyh9521/Sudeki-Fix/issues) and attach `SudekiFix\SudekiFix.log`.

The technical background is in [docs/COMBOS.md](../../docs/COMBOS.md) (in Chinese).
