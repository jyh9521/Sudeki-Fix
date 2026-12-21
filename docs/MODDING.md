# 模组制作说明

适用于 SudekiFix 0.10.0 及以上、GOG 版《Sudeki》。格式细节见 [FORMATS.md](FORMATS.md)，插件见 [PLUGINS.md](PLUGINS.md)。

## 模组是什么

`SudekiFix\mods\` 下每个文件夹是一个模组。SudekiFix 在游戏打开文件时把它换成模组里的文件，游戏原文件始终不动，删掉模组文件夹就还原。

```
SudekiFix\mods\MyMod\
  mod.ini                          可选：启用、优先级、插件
  sound\Speech\speech.1.sf         整个文件替换（按游戏目录的路径）
  SOLData.baf\MON_Grotesque.sol    封包条目覆盖（见下）
  Fonts.baf\Strings.1.dat
  subtitles\voices.srt             字幕翻译
  sudekifix_lang.ini               SudekiFix 设置页的翻译
```

`mod.ini`：

```ini
[Mod]
Enabled=1
; 多个模组提供同一文件或条目时，数字大的生效
Priority=0
; 可选的插件 DLL
Plugin=

[Settings]
; 插件自己的设置
```

## 封包条目覆盖

游戏的资源几乎都在 `SOLData.baf`、`Fonts.baf`、`controller.baf` 三个封包里。以前改一张图也要附带整个封包；现在把**单个条目**放进与封包同名的文件夹即可：

- 文件名就是条目名，不分大小写：`SOLData.baf\MON_Grotesque.sol`。
- 不知道名字时用 `#` 加 8 位十六进制哈希，可以带扩展名方便辨认：`Fonts.baf\#80b93434.dat`。
- 文件夹里只放文件，不要再分子文件夹。

游戏第一次打开封包时，SudekiFix 把所有模组的条目按优先级合进原封包的副本（`SudekiFix\cache\`），游戏读这个副本；模组文件没变就不重建。不同模组改不同条目时互不影响；改同一条目时优先级高的生效，`SudekiFix.log` 里有 `WARNING: entry … comes from several mods`。

几个要点：

- `SOLData.baf\` 的条目实际放进 `Fonts.baf` 的副本：游戏先查 `Fonts.baf`，结果一样，而且不用复制 800 MB 的文件。
- **有些条目两个封包都有，游戏用 `Fonts.baf` 那份**：`Strings.1.dat`…`Strings.7.dat`、界面文字表 `#80b93434`、`Credits.Lst`。修改时从 `Fonts.baf` 解出原件。
- `controller.baf` 只在连接手柄时加载，它里面的手柄图标会盖住其他封包里的同名图。
- 游戏目录里的散文件夹 `data\`、`gfx\`、`fonts\` 比封包后查找，封包里已有的条目放到那里**不会生效**（见 [TECHNICAL.md](TECHNICAL.md#游戏的挂载顺序散文件目录与封包谁优先)）。请用条目覆盖。
- 整个替换封包的旧做法仍然可用（`mods\X\Fonts.baf` 是文件）。这时其他模组的条目合进这个替换后的封包，但被替换的封包本身不参与优先级比较：同一条目以条目覆盖为准。
- 缓存可以随时删除，下次启动重建。第一次启动或模组变化后，`Fonts.baf` 的副本要复制一次（原版约 8 MB，装了汉化约 77 MB）。

## sudeki-modtool

[tools/sudeki-modtool](../tools/sudeki-modtool/) 是命令行工具，需要 Python 3.10+，贴图功能还要 numpy 和 Pillow：

```powershell
pip install -r tools\sudeki-modtool\requirements.txt
python tools\sudeki-modtool\sudeki-modtool.py -h
```

下文用 `modtool` 代表 `python tools\sudeki-modtool\sudeki-modtool.py`，`$G` 代表游戏目录。

| 命令 | 作用 |
|---|---|
| `list 封包 [通配符…]` | 列出条目：哈希、大小、类型、名字 |
| `unpack 封包 输出目录 [通配符…]` | 解出条目，文件名可直接用作条目覆盖 |
| `pack 目录 输出.baf [--base 原封包]` | 用目录里的文件打包，`--base` 时在原封包上替换和添加 |
| `hash 名字…` | 名字的哈希 |
| `names 游戏目录 输出.txt` | 重新生成名字表（工具已自带一份） |
| `sqx2png` / `png2sqx` | 贴图与 PNG 互转 |
| `strings-export` / `strings-import` | `Strings.N.dat` ⇄ JSON |
| `speech-export` / `speech-import` | `speech.N.sf` ⇄ JSON |
| `uitable-export` / `uitable-import` | 界面文字表 `#80b93434` ⇄ JSON |
| `mao-export` / `mao-import` | `UIStringData*.mao` ⇄ JSON |
| `data-export` / `data-import` | 数值数据（`.sol`、`items.items`、`character.abilities`、`CombatGlobals.dat`、关卡 `.spawns` 等）⇄ JSON |

文字类的导入命令以原文件为底：JSON 里没有的条目保持原样，所以可以只保留要改的几行（数值数据 `data-import` 需要完整的 JSON）。输出文件所在的文件夹会自动创建。

### 例：改一件武器的伤害

```powershell
modtool unpack "$G\SOLData.baf" work items.items
modtool data-export work\items.items items.json
# 编辑 items.json：Item 000 → Weapon Properties → Damage Types → Base Damage 的 "i32": 15 改成 30
modtool data-import items.json "$G\SudekiFix\mods\StrongSword\SOLData.baf\items.items"
```

### 例：加强一种怪物

```powershell
modtool unpack "$G\SOLData.baf" work MON_Grotesque.sol
modtool data-export work\MON_Grotesque.sol grot.json
# Group → CStats → HitPoints / Maximum HitPoints 的 "f32": 500.0 改成 1000.0
modtool data-import grot.json "$G\SudekiFix\mods\ToughGrotesque\SOLData.baf\MON_Grotesque.sol"
```

数值 JSON 的注意事项：

- 每个值带类型（`u8`、`i16`、`i32`、`f32`、`hash`、`text`、`hex`），这是按长度猜的。**只改数，不要改类型**；`500.0` 写成 `500` 也按 `f32` 存。
- 引用别的资源时有文字和 `…ResourceHash` 两项，改引用要两项一起改，哈希用 `modtool hash` 算**去掉扩展名**的名字（`GROTESQUE`，不是 `GROTESQUE.HOM`）。
- 文字编号（`Item Name` 等）对应 `Strings.N.dat` 里同号的文字，可以配合 `strings-export` 查看。
- 这些改动没有在游戏里系统验证过：有的值可能在读档时被存档里的数覆盖，建议开新档测试。

### 例：改一行文字

```powershell
modtool unpack "$G\Fonts.baf" work Strings.1.dat
modtool strings-export work\Strings.1.dat strings.json
# strings.json 里每项是 {"key": "组/编号", "text": "..."}，改 text，可删掉不改的项
modtool strings-import work\Strings.1.dat strings.json "$G\SudekiFix\mods\MyText\Fonts.baf\Strings.1.dat"
```

英文以外的文字需要字体支持；位图字体在 `Fonts.baf`，中文的做法见 [Sudeki-CN](https://github.com/jyh9521/Sudeki-CN)。

### 例：换一张贴图

```powershell
modtool unpack "$G\SOLData.baf" work SFE_OPTION1.SQX
modtool sqx2png work\SFE_OPTION1.SQX option1.png
# 用图像软件编辑 option1.png，尺寸不变
modtool png2sqx work\SFE_OPTION1.SQX option1.png "$G\SudekiFix\mods\MyArt\SOLData.baf\SFE_OPTION1.SQX"
```

### 找条目

```powershell
modtool list "$G\SOLData.baf" "MON_*" "*.items"
modtool list "$G\SOLData.baf" "temple_of_mo.*"
```

没有名字的条目显示为 `#哈希`，类型一栏按内容判断。

## 发布模组

- 只发布改动过的条目，不要附带整个封包或原版文件。
- 在 `mod.ini` 写上 `Priority`；和其他模组有冲突时日志会提示，玩家可以调整数字。
- 需要的 SudekiFix 版本写在说明里：条目覆盖需要 0.10.0 及以上，旧版会把 `SOLData.baf\` 当普通文件夹忽略。
