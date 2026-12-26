# Companion Skills

[简体中文](README.md)

In the original game companions only move and use basic attacks; skills are up to the player. With this mod the characters you do not control use skills they have learned during combat:

- Attack skills when enemies stand together or a boss is near. The companion stops, turns to the target and then uses the skill, and does not use it when it would hit nobody.
- Ailish (Alexine in the shadow world) heals when somebody is low on health and revives those who have fallen.
- Against several or strong enemies they give the party positive effects, unless the party has them already.
- Skills cost SP as usual, and some SP are kept. Each companion waits a while after a skill, and only one of them uses a skill at a time.
- The skills of companions come without slow motion and close-ups, do not lock your controls and do not hide the HUD. You can use a skill of your own meanwhile. Your own skills are exactly as before.

This goes for all companions: Tal, Ailish, Buki and Elco, and Kazel, Alexine and Nico in the shadow world.

The character you control never uses skills by itself. When you switch characters, a skill that has not started is cancelled. A companion that is using a skill is passed over until the skill has ended; when there is nobody else to change to, the switch buttons do nothing for that time.

## Installation

Requires the English GOG version of Sudeki and SudekiFix 0.10.1 or later. Download `CompanionSkills-1.3.zip` from the [release page](https://github.com/jyh9521/Sudeki-Fix/releases/tag/CompanionSkills-v1.3) and extract it into the game folder, next to `SUDEKI.exe`. It works together with Combo Assist, Skill Aim, Lock On and Walk Speed.

To uninstall, delete the folder `SudekiFix\mods\CompanionSkills`.

## Settings

Companions Use Skills under OPTIONS → Sudeki-Fix Options → Mod Options, effective at once:

| Level | When skills are used | SP kept | Between two skills of one companion |
|---|---|---|---|
| Off | As in the original | | |
| Conservative | When they hit two or more enemies, a leader or a boss | 40% | 20 seconds or more |
| Active (default) | Whenever there is a good target | 10% | 9 seconds or more |

Healing may use the SP that are kept, and nothing is kept when SP are nearly full. `Enabled=0` in `mod.ini` turns the whole mod off.

The game's own companion tactics still count: a companion told to retreat uses no attack skills, only healing and positive effects.

## Skills they do not use

- The spinning attacks of Tal, Kazel, Buki and Nico, which the player steers with the stick.
- The skill of Buki and Nico that slows time, because it changes the speed of the whole game.
- The summon of Buki and Nico is only used at the Active level.

The mod is only about skills. How companions move, attack, block and dodge is unchanged.

## Status

Version 1.3 has passed offline tests. The game has been played to the end with all official mods installed; not every case has been checked one by one. Please report problems under [Issues](https://github.com/jyh9521/Sudeki-Fix/issues) and attach `SudekiFix\SudekiFix.log`: its lines with `companion skills` say whether the mod is on, and who used which skill for how many SP.

## Changes

- 1.3: Kazel, Alexine and Nico of the shadow world use skills too; before, only the other four characters did.
- 1.2: fixes companion skills, mostly Elco's, that sometimes did not end for half a minute or more. When the animation of a skill does not play through, the skill now still takes effect and ends within seconds.
- 1.1: fixes the controls staying off after switching characters while a companion uses a skill.
- 1.0: first test version.

The technical background is in [docs/COMPANIONSKILLS.md](../../docs/COMPANIONSKILLS.md) (in Chinese).
