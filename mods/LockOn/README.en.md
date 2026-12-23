# Lock On

[简体中文](README.md)

Gives the melee characters, Tal and Buki, a lock-on like the one in The Legend of Zelda:

- In combat, LT locks on to an enemy, preferring near ones ahead of the camera, and lets go when pressed again. The game's own marker for a locked target appears on the enemy.
- The character keeps facing the enemy. Left and right on the left stick circle it, up and down go closer and back away.
- The camera turns behind the character by itself and keeps the enemy in view.
- Push the right stick left or right to pick another target, one for each push. With a mouse, move it quickly to the side.
- Melee attacks go towards the enemy. When it dies the next one is picked; the lock ends when no enemy is left, when it is too far away or when the fight is over.

Rolling (block and the left stick) works as in the original. Outside of combat LT is still the first person view, and nothing changes for Ailish and Elco.

On a keyboard, use either of the first person keys (hold or toggle).

## Installation

Requires the English GOG version of Sudeki and SudekiFix 0.10.1 or later. Extract `LockOn-1.1.zip` into the game folder, next to `SUDEKI.exe`. It works together with Combo Assist, Skill Aim and Walk Speed.

To uninstall, delete the folder `SudekiFix\mods\LockOn`.

## Settings

Under OPTIONS → Sudeki-Fix Options → Mod Options, effective at once:

- Lock On in Combat: Off / On
- Lock On Camera: Off / Slow / Normal / Fast. When off, the right stick moves the camera as usual and does not pick targets.

`Enabled=0` in `mod.ini` turns the whole mod off.

## Notes

- The game has no animations for walking sideways or backwards, so the feet seem to slide while circling or backing away.
- While a skill waits for its direction the sticks belong to the game or to Skill Aim. The lock continues afterwards.
- Some boss fights use a camera of their own, which may not follow.

## Status

In testing, not released yet. Version 1.1 fixes the lock ending at once in 1.0. It has passed offline tests that run the game's own code, but has not been confirmed in actual play. Please report problems under [Issues](https://github.com/jyh9521/Sudeki-Fix/issues) and attach `SudekiFix\SudekiFix.log`: its lines with `lock on` say whether the mod is on, and why each lock started, changed or ended.

The technical background is in [docs/LOCKON.md](../../docs/LOCKON.md) (in Chinese).
