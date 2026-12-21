这里的每个文件夹是一个模组。里面的文件按游戏目录的结构摆放：例如
mods\MyMod\sound\Speech\speech.1.sf 会代替游戏的 sound\Speech\speech.1.sf。
游戏原文件不会被修改。
Each folder here is one mod. Files inside mirror the game folder: for
example mods\MyMod\sound\Speech\speech.1.sf is used instead of the game's
sound\Speech\speech.1.sf. Original game files are never changed.

封包条目（多个模组可以改同一个封包）
Archive entries (several mods can change one archive)

以封包命名的文件夹放的是单个条目，而不是整个封包：
A folder named like an archive holds single entries instead of the archive:

  mods\MyMod\SOLData.baf\Strings.1.dat
  mods\MyMod\Fonts.baf\#80b93434.pdo

文件名就是条目名（不分大小写）；不知道名字时写 # 加 8 位十六进制哈希，后面
可以带扩展名。游戏第一次打开封包时，SudekiFix 把所有模组的条目按优先级合进
原封包的副本 SudekiFix\cache\（游戏目录不可写时在 %LOCALAPPDATA%\SudekiFix\cache\），
游戏读这个副本。输入文件的大小或修改时间变了才重建。两个模组给出同一个条目时，
优先级高的生效，SudekiFix.log 里会写警告。SOLData.baf 的条目放进 Fonts.baf 的
副本（游戏先查 Fonts.baf），不必复制 800 MB 的 SOLData.baf。删除 cache 文件夹
是安全的，下次启动会重建。
The file name is the entry name (case does not matter); when the name is not
known, write # and the 8 hex digits of its hash, optionally followed by an
extension. When the game first opens the archive, SudekiFix puts the entries
of all mods, by priority, into a copy of the original in SudekiFix\cache\ (or
%LOCALAPPDATA%\SudekiFix\cache\ when the game folder cannot be written), and
the game reads that copy. It is rebuilt only when the size or time of an input
file changes. When two mods give the same entry, the higher priority wins and
SudekiFix.log has a warning. Entries of SOLData.baf go into the copy of
Fonts.baf (the game looks there first), so the 800 MB SOLData.baf is not
copied. Deleting the cache folder is safe; it is rebuilt at the next start.

整个替换封包的旧做法仍然有效（例如 mods\MyMod\Fonts.baf 是文件）；这时其他
模组的条目合进这个替换后的封包。
Replacing a whole archive still works (mods\MyMod\Fonts.baf as a file); the
entries of other mods are then put into that one.

可选的 mods\<名称>\mod.ini：
Optional mods\<name>\mod.ini:

  [Mod]
  ; 1 = 启用 / 1 = enabled
  Enabled=1
  ; 两个模组提供同一文件或条目时，数字大的生效
  ; higher wins when two mods provide the same file or entry
  Priority=0
  ; 本文件夹里导出 SudekiFixModInit 的插件 DLL（见 include\sudekifix_api.h）
  ; plugin DLL in this folder exporting SudekiFixModInit (see include\sudekifix_api.h)
  Plugin=

  [Settings]
  ; 插件用 get_int / get_string 读取的任意值；插件加到设置页的选项也存在这里
  ; free-form values a plugin reads with get_int / get_string; options a
  ; plugin adds to the settings page are kept here too

可选的 mods\<名称>\sudekifix_lang.ini（UTF-16 LE，带 BOM）翻译游戏内 OPTIONS
菜单里 SudekiFix 的页面：
Optional mods\<name>\sudekifix_lang.ini (UTF-16 LE with BOM) translates the
SudekiFix pages of the in-game options menu:

  [Menu]
  WindowMode=...
  Value.On=...
  ; 字幕和提示的字体，例如 Microsoft YaHei UI
  ; font of subtitles and messages, for example Microsoft YaHei UI
  Font=...

可选的 mods\<名称>\subtitles\ 翻译字幕。文件是 UTF-8 的 SubRip，与
SudekiFix\subtitles 里的英文文件同名：每段影片一个文件；游玩中的语音在
voices.srt，时间行上面写的是声音的名字而不是序号。模组没有提供的文件和语音
仍显示英文。
Optional mods\<name>\subtitles\ translates the subtitles. The files are
SubRip files in UTF-8, named like the English ones in SudekiFix\subtitles:
one for each movie, and voices.srt for speech during play, where the line
above the times is the name of the sound instead of a number. Files and
sounds a mod leaves out stay English.

制作模组的工具和说明：https://github.com/jyh9521/Sudeki-Fix （tools\sudeki-modtool、docs\MODDING.md）
Tools and a guide for making mods: https://github.com/jyh9521/Sudeki-Fix (tools\sudeki-modtool, docs\MODDING.md)
