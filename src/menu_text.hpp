// Texts of the SudekiFix pages in the options menu. A mod can translate them
// with a file sudekifix_lang.ini in its folder (UTF-16 LE with BOM), section
// [Menu], using these ids as keys. The game's font must have the glyphs.
#pragma once

namespace sfx {

struct MenuText {
    const wchar_t* id;
    const wchar_t* text;
};

constexpr MenuText kMenuText[] = {
    // the entry in the game's OPTIONS page
    {L"Options", L"Sudeki-Fix Options"},
    {L"Options.Info", L"Display, graphics and key settings added by SudekiFix."},
    // settings page: name and help text (shown with F3)
    {L"WindowMode", L"Window Mode (restart)"},
    {L"WindowMode.Info", L"Borderless fills the screen. Takes effect the next time the game starts."},
    {L"Resolution", L"Resolution (restart)"},
    {L"Resolution.Info", L"Desktop uses the resolution of your screen. Takes effect the next time the game starts."},
    {L"AntiAliasing", L"Anti-Aliasing (restart)"},
    {L"AntiAliasing.Info", L"Smooths jagged edges. Takes effect the next time the game starts."},
    {L"Anisotropy", L"Anisotropic Filtering"},
    {L"Anisotropy.Info", L"Keeps textures sharp at a distance."},
    {L"Shadows", L"Shadow Resolution"},
    {L"Shadows.Info", L"Higher values give shadows smoother edges. Takes effect at once."},
    {L"VSync", L"Vertical Sync (restart)"},
    {L"VSync.Info", L"Prevents tearing. Takes effect the next time the game starts."},
    {L"FPSLimit", L"Frame Rate Limit"},
    {L"FPSLimit.Info", L"The camera and physics of the game misbehave above 60."},
    {L"VoiceFix", L"Voice Speed Fix (restart)"},
    {L"VoiceFix.Info", L"Stops voices from playing too fast. Takes effect the next time the game starts."},
    {L"Keys", L"Custom Keys"},
    {L"Keys.Info", L"Opens the list of keys. Restoring the defaults there turns custom keys off."},
    {L"Mods", L"Mods (restart)"},
    {L"Mods.Info", L"Loads the folders in SudekiFix\\mods. Takes effect the next time the game starts."},
    // key page
    {L"Key.Info", L"Press Enter, then the new key. Esc keeps the old one. F4 restores all keys."},
    {L"Key.Forward", L"Move Forward"},
    {L"Key.Back", L"Move Back"},
    {L"Key.Left", L"Move Left"},
    {L"Key.Right", L"Move Right"},
    {L"Key.Walk", L"Walk"},
    {L"Key.Block", L"Block / Evade"},
    {L"Key.Primary", L"Primary Action"},
    {L"Key.Secondary", L"Secondary Action"},
    {L"Key.Sweep", L"Sweep Attack"},
    {L"Key.FirstPerson", L"First-Person View"},
    {L"Key.FirstPersonHold", L"First-Person View (hold)"},
    {L"Key.ResetCamera", L"Reset Camera"},
    {L"Key.PrevCharacter", L"Previous Character"},
    {L"Key.NextCharacter", L"Next Character"},
    {L"Key.QuickMenu", L"Quick Menu"},
    {L"Key.MainMenu", L"Main Menu"},
    {L"Key.NextWeapon", L"Next Weapon"},
    {L"Key.PrevWeapon", L"Previous Weapon"},
    {L"Key.QuickShot1", L"Quickshot Item 1"},
    {L"Key.QuickShot2", L"Quickshot Item 2"},
    {L"Key.QuickShot3", L"Quickshot Item 3"},
    {L"Key.QuickShot4", L"Quickshot Item 4"},
    {L"Key.QuickSkill1", L"Quick Skill 1"},
    {L"Key.QuickSkill2", L"Quick Skill 2"},
    {L"Key.QuickSkill3", L"Quick Skill 3"},
    {L"Key.QuickSkill4", L"Quick Skill 4"},
    {L"Key.QuickSkill5", L"Quick Skill 5"},
    {L"Key.QuickSave", L"Quick Save"},
    {L"Key.QuickLoad", L"Quick Load"},
    // values
    {L"Value.On", L"On"},
    {L"Value.Off", L"Off"},
    {L"Value.Open", L"Open"},
    {L"Value.Default", L"Default"},
    {L"Value.Custom", L"Custom"},
    {L"Value.Original", L"Original"},
    {L"Value.Desktop", L"Desktop"},
    {L"Value.Fullscreen", L"Fullscreen"},
    {L"Value.Borderless", L"Borderless"},
    {L"Value.Windowed", L"Windowed"},
    {L"Value.PressKey", L"Press a key"},
    {L"Value.NoKey", L"None"},
    // quick save messages, drawn with a Windows font
    {L"Quick.Saved", L"Quick save complete"},
    {L"Quick.Failed", L"Quick save failed"},
    {L"Quick.Combat", L"Cannot save during combat"},
    {L"Quick.Moving", L"Stand still to save"},
    {L"Quick.NotNow", L"Cannot save right now"},
    {L"Quick.NoLoadNow", L"Cannot load right now"},
    {L"Quick.NoSave", L"No quick save found"},
    // shown in a Windows message box by Alt+F4 where the game has no quit screen
    {L"Quit.Question", L"Quit to Windows? Progress since your last save will be lost."},
};

}  // namespace sfx
