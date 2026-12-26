# Skill Aim

[简体中文](README.md)

Some skills show a cone, a line or a circle on the ground and wait for you to choose a direction. In the original only the left stick aims, walking the character about, and the skill goes off by itself after about two seconds. With this mod:

- The left stick only moves the character. The right stick only turns the target area, all the way round if wanted, and the skill goes that way. Leave the left stick alone and the character turns on the spot.
- The skill waits for an attack button (weak, strong or sweep, on a controller, keyboard or mouse), for up to 30 seconds. The target area stays on the ground all the while.

Damage and cost stay the same. Every skill that shows an area and waits is covered (by its number, counted from 0); all others work exactly as in the original:

| Character | Aimed and released by you | Left alone (no area) |
|---|---|---|
| Tal, Kazel | 2, 3, 4 (Geyser Charge), 5 (Will of the Sword, circle) | 0, 1 (Blade Dance) |
| Buki, Nico | 1, 2 | 0, 3, 4, 5 |
| Ailish, Alexine | 0 (circle), 1, 4 (circle) | 2, 3, 5 |
| Elco | 0, 1, 2, 5 | 3, 4 |

In the shadow world, the skills of Kazel, Nico and Alexine are exactly those of Tal, Buki and Ailish and work the same way.

A circle is centred on the character, so turning makes no difference: walk to a good place with the left stick and release it there. The 4 of Tal and Kazel and Elco's 5 hit a single enemy: point the line at it and press an attack button once it is marked. The last marked enemy stays the target when the line moves off it; with no enemy marked the skill hits nothing, as in the original.

## Installation

Requires the English GOG version of Sudeki and SudekiFix 0.10.1 or later (not the test versions 0.14.0 and 0.14.1; update those to 0.14.2 first). Download `SkillAim-1.6.zip` from the [release page](https://github.com/jyh9521/Sudeki-Fix/releases/tag/SkillAim-v1.6) and extract it into the game folder, next to `SUDEKI.exe`.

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

Version 1.6 adds Kazel, Nico and Alexine of the shadow world, where only Tal, Buki, Ailish and Elco were known before; 1.5 lets you place and release every skill that shows an area: it adds Geyser Charge (Tal 4) and Elco 5, missed until now, and brings back the circles that 1.4 left out; 1.4 lowered the default aiming speed from 100 to 50; 1.3 added the aiming speed (the camera and first-person speeds of SudekiFix itself do not affect skills); 1.2 fixed the target area vanishing after about 3 seconds of waiting; 1.1 fixed the whole mod staying off when Combo Assist was installed too. Players' videos confirm that turning on the spot with the right stick works and that the target area stays. Version 1.6 has passed offline tests that run the game's own code. The game has been played to the end with all official mods installed; not every case has been checked one by one. Please report problems under [Issues](https://github.com/jyh9521/Sudeki-Fix/issues) and attach `SudekiFix\SudekiFix.log`: its lines with `skill aim` say whether the mod is on, and which stick values and release each skill got.

The technical background is in [docs/SKILLAIM.md](../../docs/SKILLAIM.md) (in Chinese).
