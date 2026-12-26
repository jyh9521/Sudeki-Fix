# Lock On

[简体中文](README.md)

Gives combat a lock-on like the one in The Legend of Zelda. Red arrows, modelled on the game's own marker for a locked target, surround the enemy.

The melee characters: Tal and Buki, and Kazel and Nico in the shadow world:

- In combat, LT locks on to an enemy, preferring near ones ahead of the camera, and lets go when pressed again.
- The character keeps facing the enemy. Left and right on the left stick circle it, up and down go closer and back away.
- The camera turns behind the character by itself and keeps the enemy in view.
- Push the right stick left or right to pick another target, one for each push. With a mouse, move it quickly to the side.
- Melee attacks go towards the enemy. When it dies the next one is picked; the lock ends when no enemy is left, when it is too far away or when the fight is over.

In first person: Ailish and Elco, and Alexine in the shadow world:

- Hold LT and the view turns smoothly to the enemy near the crosshair and follows it; let go to aim freely again. A short press keeps the lock until the next press. With no enemy near the crosshair, it locks on as soon as you move close to one.
- The left stick moves as usual, so you can circle and shoot. Pushing the right stick slowly adjusts the aim, to the head for example, and the adjustment stays.
- Push the right stick all the way at once to pick the enemy on that side.
- Without a lock, the crosshair slows down over an enemy when you aim with the stick, so it is easier to stop there. A mouse is not affected.

Rolling (block and the left stick) works as in the original. Outside of combat LT is still the first person view.

On a keyboard, use either of the first person keys (hold or toggle).

## Installation

Requires the English GOG version of Sudeki and SudekiFix 0.10.1 or later. Download `LockOn-1.5.zip` from the [release page](https://github.com/jyh9521/Sudeki-Fix/releases/tag/LockOn-v1.5) and extract it into the game folder, next to `SUDEKI.exe`. It works together with Combo Assist, Skill Aim and Walk Speed.

To uninstall, delete the folder `SudekiFix\mods\LockOn`.

## Settings

Under OPTIONS → Sudeki-Fix Options → Mod Options, effective at once:

- Lock On in Combat: Off / On
- Lock On Camera: Off / Slow / Normal / Fast. When off, the right stick moves the camera as usual and does not pick targets.
- Lock On in First Person: Off / Slow / Normal / Fast, how fast the view follows the enemy. Off is as in the original, without the slower crosshair.
- Lock On Marker: Off / On

`Enabled=0` in `mod.ini` turns the whole mod off.

## Notes

- The game has no animations for walking sideways or backwards, so the feet seem to slide while circling or backing away.
- While a skill waits for its direction the sticks belong to the game or to Skill Aim. The lock continues afterwards. During a skill the left stick and the facing are the game's too, so spinning skills such as Blade Dance can be moved as usual.
- Some boss fights use a camera of their own, which may not follow.

## Status

The lock of the melee characters and the marker work in actual play. The lock in first person never worked in 1.2; version 1.3 fixed it. Version 1.4 fixes Blade Dance, which only spun on the spot while locked on. Version 1.5 lets Kazel and Nico of the shadow world lock on too; before, only Tal and Buki could. It has passed offline tests that run the game's own code. The game has been played to the end with all official mods installed; not every case has been checked one by one. Please report problems under [Issues](https://github.com/jyh9521/Sudeki-Fix/issues) and attach `SudekiFix\SudekiFix.log`: its lines with `lock on` say whether the mod is on, and why each lock started, failed, changed or ended.

The technical background is in [docs/LOCKON.md](../../docs/LOCKON.md) (in Chinese).
