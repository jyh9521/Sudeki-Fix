# SudekiFix

[简体中文](README.md)

A modernization patch for the GOG version of *Sudeki* (the 2005 PC release). It is a `dinput8.dll` proxy that never modifies the game's original files. Delete it and you have the original game back.

**Download:** [latest version](https://github.com/jyh9521/Sudeki-Fix/releases/latest). The official mods are in the [table below](#official-mods).

**Status:** the game has been played to the end with 0.15.1, all official mods and the Simplified Chinese translation. The features have not each been checked in actual play. Please report problems under [Issues](https://github.com/jyh9521/Sudeki-Fix/issues) and attach `SudekiFix\SudekiFix.log`. Copy it before you start the game again, because a new start overwrites it.

## Features

| Feature | Details |
|---|---|
| Borderless window | The default mode; fills the primary monitor. Windowed and exclusive full screen are also available |
| Any resolution | Follows the desktop resolution by default. You can also set a render resolution, and the picture is scaled to the window |
| Anti-aliasing | 2× / 4× / 8× MSAA, turned off automatically if the graphics card does not support it. Supersampling (SSAA) from 125% to 200% is also available; it is off by default, very demanding, and not used in exclusive full screen |
| Anisotropic filtering | Up to 16×, limited to what the graphics card supports |
| VSync and frame rate limit | VSync can be switched on the settings page. The frame rate limit can be 30 to 240 or off; the default is 60 |
| Camera fix for high frame rates | The original camera follows more slowly as the frame rate rises, so above 60 fps it lags behind and gets stuck in walls and floors. The patch makes it follow at its 60 fps speed at any frame rate |
| Camera collision | The original camera only steers slowly around obstacles and often sinks into the ground or rocks on slopes and near cliffs. The patch uses the game's own collision check to keep the visible camera in front of walls and floors, then eases it back. On by default; it can be turned off on the settings page. New in 0.11.0 |
| Looking up and down | In the original, moving the right stick up and down or the mouse forwards and back only moves the camera nearer and farther. By default it now tilts the view, from slightly below the character to almost overhead. Right stick up and mouse forwards look up; Invert 3rd Person Up/Down on the settings page turns that round, independently of the game's own option, which is for first person. The button that resets the camera restores the original height, and it works together with camera collision. Only the third-person follow cameras change; first person and fixed cameras stay as they are. Use the camera distance setting below for the distance. The settings page can also turn it off, which brings the original zoom back, and set separate speeds for up/down and left/right (10% to 500%). New in 0.13.0, the left/right speed in 0.15.0 |
| First-person aiming | The speed of the right stick in first person, also when aiming a gun in combat, can be set from 10% to 300%, separately for left/right and up/down. 1st Person Smooth Aim makes small movements of the stick or mouse move the crosshair finely and evenly: the original drops the vertical part of a slanted movement and lets the vertical speed grow with the square of the stick, so the crosshair jumps. Smooth aiming is off and the speeds are 100% by default, as in the original. The speeds are for controllers; for a mouse, use the game's own Mouse Sensitivity. That option also applies to controllers, and the two multiply. The original also turns by a fixed angle per frame when aiming in combat, more than twice as fast at 144 frames per second as at 60; the patch keeps controllers at the speed of 60. New in 0.15.0 |
| Falling out of the level | Characters that climb walls, such as Buki and Nico, can sink into the ground when getting on or off a wall and then fall forever, with a black screen and only the minimap left. The patch puts a character that has sunk back on the ground when it gets off. If it still falls out of the level, it returns to where the climb ended or began. A fall out of the level without climbing goes back to the last firm ground. On by default; `FallRecovery=0` in `SudekiFix.ini` turns it off. Why characters sink in is not known yet, so this only repairs the result. New in 0.15.1 |
| Field of view and camera distance | Adjustable for exploration and combat: field of view from 65° to 110° (originally 60°, vertical), distance from 0.75× to 2.5×. Takes effect at once |
| Interface shape and size | The original stretches its 4:3 interface across wide screens. By default the patch keeps it at 4:3 and centred, while full-screen backgrounds and fades still fill the screen. Size can be 50% to 100%. Takes effect at once, and the stretched layout is still available |
| Skip intro | Goes straight to the title screen without the Climax logo and the opening movie. On by default. The opening movie that plays from the title screen is not affected |
| Subtitles | Adds subtitles to speech that has no on-screen text in the original: 11 movies, companion chatter, Krenn's warnings and more. English is included, the size is adjustable, and they are on by default |
| Voice speed fix | Same as the `-relax_audio_cap` launch option |
| In-game settings | Change the options and controls above from the game's own OPTIONS menu, see below |
| Key remapping | In the OPTIONS menu, or as `pressed key=game key` under `[KeyMap]` in `SudekiFix.ini`. Keys can be swapped or disabled, and mouse buttons and keys can stand in for each other |
| Shadow resolution | The original shadow maps are 512 and 1024. The default is raised to 4096 for finer edges; the original sizes can be restored on the settings page |
| Brightness | 50% to 250%; the default of 100% is the original brightness. Higher values brighten dark places while black and white stay as they are, and the picture changes while you adjust it on the settings page. The Gamma setting of the original launcher only works in exclusive full screen mode; the patch makes it work in borderless and windowed mode too. New in 0.12.0 |
| Icons in text | Button icons in dialogue and tutorials are drawn at the width the text asks for. The original uses the size of the image, which makes the triggers, D-pad and Back twice as large |
| Controller | Can be connected after the game has started. Button icons follow the device used last: controller icons for the controller, keyboard icons for the keyboard. Screenshot and window-switching shortcuts and mouse clicks do not change the icons |
| Alt+F4 | Opens the game's own "quit to Windows?" question. In menus, movies and loading screens, where the game does not have that screen, a Windows dialog asks instead |
| Controller remapping | Under Custom Controller Buttons on the settings page, or under `[PadMap]` in `SudekiFix.ini`. Triggers, D-pad and stick clicks can be changed too. Menu buttons stay the same |
| Mod loading | Files in `SudekiFix\mods\<name>\` replace game files with the same path. A mod can also supply single archive entries (`SOLData.baf\items.items`), so several mods can change the same archive without overwriting each other. Mods can include a plugin DLL |
| Modding tool | [tools/sudeki-modtool](tools/sudeki-modtool/) unpacks and packs archives, converts textures to and from PNG, and exports and imports text tables and stats (items, monsters, characters) as JSON |

## Installation

Extract the SudekiFix zip into the game folder, next to `SUDEKI.exe`. You should then have:

```
dinput8.dll
SudekiFix\SudekiFix.ini
SudekiFix\subtitles\
SudekiFix\mods\
```

When updating, the `SudekiFix\SudekiFix.ini` in the zip resets your settings to the defaults. To keep them, do not replace that file.

Start the game as usual from GOG Galaxy or with `SUDEKI.exe`. Settings are in `SudekiFix\SudekiFix.ini`, and the log is `SudekiFix\SudekiFix.log` (or `%LOCALAPPDATA%\SudekiFix\` if the game folder cannot be written to).

To uninstall, delete `dinput8.dll` and the `SudekiFix` folder.

## In-game settings

Open the game's OPTIONS menu. The last entry, below Mouse sensitivity, is **Sudeki-Fix Options** (scroll down to see it). Confirm it to open a separate settings page. Confirm **Custom Keys** on that page to open the list of keys.

- Settings page: left and right change a value; Enter or Esc returns to OPTIONS.
- Key page: select an entry, press Enter, then press the new key. Esc keeps the old key. The function that was on the new key moves to the old one.
- Controller button page: select an entry and confirm, then press and release the button you want. This applies only while you control a character, and tutorial icons still show the original buttons.
- Changes are saved to `SudekiFix.ini` when you go back. F3 shows help, and F4 restores the defaults of the current page.
- There is no separate switch for custom keys. Changing any key turns them on, and restoring the defaults turns them off.
- Brightness changes while you adjust it. Anisotropic filtering, shadow resolution, frame rate limit, field of view, camera settings, interface shape and size, subtitles and keys take effect as soon as you go back. Entries marked (restart) take effect the next time the game starts.
- The arrow keys, Enter, Esc, F3, F4 and the Windows key operate the menu and cannot be chosen as new keys. To remap them, edit `[KeyMap]` in `SudekiFix.ini`.

Mods can translate these pages: put a `sudekifix_lang.ini` (UTF-16 LE with BOM) in the mod folder and write `id=translation` under `[Menu]`. The ids are in [src/menu_text.hpp](src/menu_text.hpp).

## Mods

Each folder in `SudekiFix\mods\` is one mod, and its files are laid out like the game folder. For example, `mods\zh-CN\Fonts.baf` is used instead of the game's `Fonts.baf`. A folder named after an archive holds single entries: `mods\MyMod\SOLData.baf\MON_Grotesque.sol` replaces only that entry. SudekiFix merges the entries of all mods, by priority, into a copy of the archive in `SudekiFix\cache\`. `mod.ini` can enable or disable a mod, set its priority and name its plugin; see `SudekiFix\mods\README.txt`.

Documentation for mod authors (currently in Chinese):

- [Modding guide](docs/MODDING.md): entry overrides, how to use `sudeki-modtool`, and examples
- [File formats](docs/FORMATS.md): the kinds of entries in the archives, and where item, monster and character stats are kept
- [Plugin interface](docs/PLUGINS.md): [include/sudekifix_api.h](include/sudekifix_api.h), with an example in [examples/clock_plugin](examples/clock_plugin/)

### Official mods

Their source code is in [mods/](mods/) in this repository. Each mod is packaged and versioned separately. Extract its zip into the game folder.

| Mod | What it does | SudekiFix needed | Download |
|---|---|---|---|
| [Combo Assist](mods/ComboAssist/README.en.md) | Slightly early combo presses still count, the button prompt matches the real timing, and attacks pressed just before a movement ends are not lost. Damage and moves are unchanged | 0.10.1 or later | [ComboAssist 1.0](https://github.com/jyh9521/Sudeki-Fix/releases/tag/ComboAssist-v1.0) |
| [Skill Aim](mods/SkillAim/README.en.md) | For skills that need a direction: the left stick only moves, the right stick turns the target area all the way round, and the skill waits for an attack button. Other skills are not affected. Both parts can be turned off separately | 0.10.1 or later (not 0.14.0 or 0.14.1) | [SkillAim 1.6](https://github.com/jyh9521/Sudeki-Fix/releases/tag/SkillAim-v1.6) |
| [Lock On](mods/LockOn/README.en.md) | In combat LT locks on to an enemy: melee characters (Tal, Buki, Kazel, Nico) keep facing it, the left stick circles it, the camera stays behind and the right stick picks another target; with Ailish, Alexine and Elco, in first person, the view follows the enemy while LT is held | 0.10.1 or later | [LockOn 1.5](https://github.com/jyh9521/Sudeki-Fix/releases/tag/LockOn-v1.5) |
| [Companion Skills](mods/CompanionSkills/README.en.md) | In combat the companions you do not control use skills they have learned, heal and give positive effects, at the usual SP cost and without slow motion or close-ups. Off, Conservative or Active | 0.10.1 or later | [CompanionSkills 1.3](https://github.com/jyh9521/Sudeki-Fix/releases/tag/CompanionSkills-v1.3) |
| [Walk Speed](mods/WalkSpeed/README.en.md) | Walking and running are faster outside of combat, adjustable from 100% to 200%, 150% by default. Combat keeps the original speed | 0.10.1 or later | [WalkSpeed 1.0](https://github.com/jyh9521/Sudeki-Fix/releases/tag/WalkSpeed-v1.0) |

These mods work for every character you can control, including Kazel, Alexine and Nico in the shadow world.

The Simplified Chinese translation is also a mod: [Sudeki-CN](https://github.com/jyh9521/Sudeki-CN).

## Subtitle files

Subtitles are SubRip (`.srt`) files in UTF-8. The English ones are in `SudekiFix\subtitles\`. Each movie has one file, named like the movie in `movies`. Speech during play is in `voices.srt`, where the line above the times is the name of the sound event instead of a number, and times count from the start of that voice line.

A mod puts its translations in its own `subtitles\` folder under the same file names. Movies and voices without a translation are shown in English. The font is set by `Font` in `sudekifix_lang.ini`.

## Building

Requires the Visual Studio 2022 Build Tools (x86 MSVC).

```powershell
powershell -ExecutionPolicy Bypass -File tools/build.ps1           # build\dinput8.dll, the mods and the test programs
powershell -ExecutionPolicy Bypass -File tools/package.ps1         # dist\SudekiFix-<version>.zip
powershell -ExecutionPolicy Bypass -File tools/package-combo.ps1   # dist\ComboAssist-<version>.zip
powershell -ExecutionPolicy Bypass -File tools/package-skillaim.ps1   # dist\SkillAim-<version>.zip
powershell -ExecutionPolicy Bypass -File tools/package-lockon.ps1     # dist\LockOn-<version>.zip
powershell -ExecutionPolicy Bypass -File tools/package-companions.ps1 # dist\CompanionSkills-<version>.zip
powershell -ExecutionPolicy Bypass -File tools/package-walk.ps1    # dist\WalkSpeed-<version>.zip
```

The offline tests do not start the game. Most take the path of `SUDEKI.exe`, for example `build\menu_test.exe "<game folder>\SUDEKI.exe"`. The full list is in the [Chinese README](README.md#构建).

## Troubleshooting

**The game stutters badly when a menu opens:** the graphics card is probably out of memory. The game creates another full-screen buffer for its menu, which grows with the resolution and the anti-aliasing level: about 253 MB at 4K with 8× anti-aliasing. Lower anti-aliasing to 4× or 2× (restart the game), then shadow resolution to 2048, leave supersampling off, and close other programs that use graphics memory.

Rough use at 4K (estimates, not measured one by one): 8× anti-aliasing about 500 MB, 4× about half of that; 4096 shadows about 380 MB, 2048 about 100 MB.

## Compatibility

Only the English `SUDEKI.exe` from GOG is supported (sha256 `8ceb1d3cf667ad906f13252cb5bdf762eb018ebbecb8bffeb92f3b27b0dfbb94`). The patch checks the game code at startup. If it does not match, only the dinput8 forwarding stays active, no patches are applied, and the log says so.

## License

[MIT](LICENSE).
