# Skill Aim

[简体中文](README.md)

Some skills show a cone or a line on the ground and wait for you to choose a direction. In the original only the left stick aims, walking the character about, and the skill goes off by itself after about two seconds. With this mod:

- The left stick only moves the character. The right stick only turns the target area, all the way round if wanted, and the skill goes that way. Leave the left stick alone and the character turns on the spot.
- The skill waits for an attack button (weak, strong or sweep, on a controller, keyboard or mouse), for up to 30 seconds. The target area stays on the ground all the while.

Damage and cost stay the same. Only these skills are changed (by their number, counted from 0); all others work exactly as in the original:

| Character | Needs a direction | Left alone |
|---|---|---|
| Tal | 2, 3 | 0, 1 (Blade Dance), 4, 5 (circle) |
| Buki | 1, 2 | 0, 3, 4, 5 |
| Ailish | 1 | 0, 4 (circle), 2, 3, 5 |
| Elco | 0, 1, 2 | 3, 4, 5 |

A circle is centred on the character and hits the same enemies whichever way it faces, so from version 1.4 on those skills are left alone and go off after about two seconds, as in the original.

## Installation

Requires the English GOG version of Sudeki and SudekiFix 0.10.1 or later (not the test versions 0.14.0 and 0.14.1; update those to 0.14.2 first). Extract `SkillAim-1.4.zip` into the game folder, next to `SUDEKI.exe`.

To uninstall, delete the folder `SudekiFix\mods\SkillAim`.

## Settings

Under OPTIONS → Sudeki-Fix Options → Mod Options:

- Aim Skills With Right Stick: Original / Point (faces where the stick is pushed) / Hold Left/Right (keeps turning while held, stops when let go)
- Skill Aiming Speed: 10 to 200 percent, 50 by default, for both ways of aiming. Lower it if the area turns too fast to aim well
- Skill Release: Automatic (original) / Attack Button

The settings are independent and take effect at once. `mod.ini` also holds the longest wait and the hint on the screen, and `Enabled=0` there turns the whole mod off.

## Notes

- The game has no animations for walking sideways or backwards, so the feet seem to slide when the character moves another way than it faces.
- When moving with the keyboard, the direction still follows the movement as in the original, and so it does in first person. Releasing with an attack button works everywhere.

## Status

Version 1.4 leaves the skills with a circle alone and lowers the default aiming speed from 100 to 50; 1.3 added the aiming speed (the camera and first-person speeds of SudekiFix itself do not affect skills); 1.2 fixed the target area vanishing after about 3 seconds of waiting; 1.1 fixed the whole mod staying off when Combo Assist was installed too. Players' videos confirm that turning on the spot with the right stick works and that the target area stays. Version 1.4 has passed offline tests that run the game's own code. It has not been confirmed in actual play and is not released yet. Please report problems under [Issues](https://github.com/jyh9521/Sudeki-Fix/issues) and attach `SudekiFix\SudekiFix.log`: its lines with `skill aim` say whether the mod is on, and which stick values and release each skill got.

The technical background is in [docs/SKILLAIM.md](../../docs/SKILLAIM.md) (in Chinese).
