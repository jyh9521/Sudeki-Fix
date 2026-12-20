Each folder here is one mod. Files inside mirror the game folder: for
example mods\MyMod\sound\Speech\speech.1.sf is used instead of the game's
sound\Speech\speech.1.sf. Original game files are never changed.

Optional mods\<name>\mod.ini:

  [Mod]
  Enabled=1
  ; higher wins when two mods provide the same file
  Priority=0
  ; plugin DLL in this folder exporting SudekiFixModInit (see include\sudekifix_api.h)
  Plugin=

  [Settings]
  ; free-form values a plugin reads with get_int / get_string

Optional mods\<name>\sudekifix_lang.ini (UTF-16 LE with BOM) translates the
SudekiFix pages of the in-game options menu:

  [Menu]
  WindowMode=...
  Value.On=...
  ; font of subtitles and messages, for example Microsoft YaHei UI
  Font=...

Optional mods\<name>\subtitles\ translates the subtitles. The files are
SubRip files in UTF-8, named like the English ones in SudekiFix\subtitles:
one for each movie, and voices.srt for speech during play, where the line
above the times is the name of the sound instead of a number. Files and
sounds a mod leaves out stay English.
