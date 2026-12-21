# 资源格式

GOG 版《Sudeki》资源的静态分析结果（2026-12-21）。只读文件、不启动游戏。每条结论标明：

- **已确认**：解析结果能逐字节重建原文件，或与游戏代码、其他数据互相印证。
- **推断**：根据字段名、文件名或数据特征判断，没有在游戏里改动验证过。

修改后的数值在游戏里是否按预期生效，**都没有实测**。

## 封包与名字

- `SOLData.baf`（18330 个条目，约 800 MB）、`Fonts.baf`（16 个）、`controller.baf`（74 个）。格式与查找顺序见 [TECHNICAL.md](TECHNICAL.md#文件重定向)。**已确认**（重建原版封包逐字节一致）。
- 封包里只存名字的哈希（`sudeki-modtool hash 名字`）。`sudeki-modtool names` 从 `SUDEKI.exe`、`Data\*` 和所有条目内容里收集词语，加上常见扩展名逐个哈希，能找回 13104 个（71%）；工具自带这份名字表。32 位哈希会有少量巧合命中，个别名字可能是错的，但它们的哈希一定对，用作条目覆盖的文件名仍然有效。
- 数据里引用别的资源时写成 `名字.扩展名:类型号` 加一个 `…ResourceHash` 值，例如 `GROTESQUE.HOM:41` 与 `d0784ab1`。ResourceHash 是**去掉扩展名和类型号**后的名字哈希（`GROTESQUE`），与条目在封包里的哈希（`GROTESQUE.HOM`）不同。**已确认**（4 个不同类型的样本）。改引用时两处都要改。
- 类型号：`.sol` 15/25/32，`.HOM` 41，`.SQX` 42，`.cst` 49，`.Area` 50，簇 52，出生点 54/55。**推断**（只按出现位置归纳）。

## 条目类型

按找回的名字统计（未找回名字的条目不计）。

| 扩展名 | 数量 | 内容 | 状态 |
|---|---|---|---|
| `.sqx` | 6742 | 贴图，见下文 | 已确认 |
| `.sol` | 2531 | 对象定义：怪物、角色、机关、场景物件、触发器。标签数据 | 已确认 |
| `.hom` | 2433 | 模型，开头 `HOM\x05`，内含动画名。关卡几何也是 `<关卡>.hom`。未解析 | 推断 |
| `.sph` | 396 | 二进制，开头 `ea 03 00 00`，与 `.cst` 同一种头；每个关卡有一个，其余属于物件 | 推断：碰撞或空间划分 |
| `.ani` | 185 | 动画脚本（顶层节点 `AnimScript File`），按动作设定正面、背面防御等。标签数据 | 已确认格式 |
| `.xsb` | 142 | 音效脚本（`SSBN`），配合 `sound\` 里的 `.xwb` | 推断 |
| `.xml` | 101 | 文本 XML（特效、镜头、布局） | 已确认 |
| `.uidata` | 78 | 菜单布局，见 Sudeki-CN 的 TECHNICAL.md | 已确认 |
| `.cls` | 66 | 二进制，大量 0–1 的浮点数，名字是“体型_角色”（`Caprine_Caprine.cls`） | 推断：角色外观参数 |
| `.cst` | 43 | 角色碰撞体（`CCharacterCollision` 的 `Collision filename` 引用它） | 引用已确认，内容未解析 |
| `.area` | 40 | 攻击范围（`Area Primitives`：形状、伤害倍率、伤害间隔）。标签数据 | 已确认格式 |
| 关卡数据 | 34 关 × 10 | `<关卡>.spawns` `.zoneinfo` `.cameras` `.clusters` `.puzzles` `.audio` `.ai`（标签数据）；`.aid`（`DWIA` 开头，导航网格）；`.sph` `.hom` | 标签数据已确认格式，其余推断 |
| `.gel` | 21 | 调试手柄图示 | 推断 |
| `.dat` | 15 | `Strings.N.dat`（文字）、`CombatGlobals.dat`（标签数据）、着色器 | 已确认 |
| `.mao` | 11 | `UIStringData*.mao`（界面文字）、`QuestLog.mao`（任务）、`RUNES.mao`（符文，标签数据） | 已确认 |
| `.pdo` | 8 | 位图字体 | 已确认（汉化在用） |

关卡名取自 `SUDEKI.exe` 里的 `*.baf` 字符串，共 34 个，如 `temple_of_mo`、`illumina_countryside_ne`、`ws_crystal_se_to_nassaria`。

`Data\` 下的散文件 `SOLWORLDM.gex`、`WINSOLM.gex`（`Version:0004` 开头）和 `WINSOLM.fubi` 不在任何封包里，**推断**是编译后的游戏脚本与函数表；未解析。

## 标签数据（数值所在的格式）

游戏的序列化格式，`.sol`、`items.items`、`character.abilities`、`CombatGlobals.dat`、`.area`、`.ani`、关卡的 `.spawns` 等都用它。**已确认**：SOLData.baf 里 3359 个这种条目，经 `sudeki-modtool data-export` / `data-import` 往返后逐字节一致。

- 节点：`u32 大小`（含自身）+ 以 0 结尾的 ASCII 名字 + 内容。大小的第 31 位为 1 时是值，内容是 `大小 - 4 - 名字长度 - 1` 字节；否则内容是子节点。
- 文件就是若干个顶层节点。
- 字符串是一个容器，含 `length`（u32，含结尾 0）和 `string` 两个值。
- 名字带 `:enum_int_value` 的是枚举的数值，后面紧跟同名的字符串形式。两者都改才一致（**推断**：游戏读哪个未核对）。
- **值的类型没有写在文件里**。导出时按长度猜：1 字节 `u8`，2 字节 `i16`，4 字节按数值大小猜 `i32` 或 `f32`；同一文件里同名字段有浮点数时，0 也显示成 `0.0`。改数值时保持原来的类型；一个字段在所有文件里都是 0 时，类型无法判断。

## 数值在哪里

### 物品：`items.items`

**已确认**（字段名自带）。顶层 `CItemManager`，`ItemIndexArray` 后是 `Item 000` 起的各物品：

- `Item Common Data`：`Item Type`（WeaponTal、ArmourDarkAlice 等）、`Item Price`、`Item Name` / `Item Desc.` / `Item Flavour Text.` / `Pickup text`（文字编号，对应 `Strings.N.dat` 里的同号文字，**已确认**：5854 = “Recruit's Sword”）、`UI Icon Filename`、`Item Model`、`Cure Status Effects`（解除各种状态）。
- `Weapon Properties`：`Critical Bonus`、`Damage Types` 下的 `Base Damage`、`Random Damage`、`Firing Rate`。
- `Armour Properties`：外观模型、符文槽。
- `Cause Status Effects`：附带的状态（类型、持续时间、数值、频率）。
- `Runes`：符文槽数量、大小、预装符文。
- `Menu information`：菜单上显示的说明文字。

### 角色成长：`character.abilities`、`PC_*.sol`

- `character.abilities`：40 个技能树项目（`AbilityBonusHPTal` 等），含名称文字编号、`Level Requirement`、`Base Cost`、`Max advances`、`Modifier 1`（如每级 +500 生命）。**已确认**格式，含义按字段名推断。
- `PC_TAL.sol`、`PC_AILISH.sol`、`pc_Buki.sol`、`PC_ELCO.sol`（及剧情角色 `PC_ALEXINE`、`PC_CAFU`、`PC_KAZEL`、`PC_NICO`）：`CStats` 基础属性，`CCharacterExperience` 的 `Experience Table` 下 `XP[0]`… 为升级经验表。**已确认**位置，含义按字段名。

### 怪物：`MON_*.sol`

69 个可识别（另有 BOSS、ELITE 等前缀）。以 `MON_Grotesque.sol` 为例（**已确认**位置与原值）：

| 路径 | 原值 |
|---|---|
| `Group/CStats/HitPoints`、`Maximum HitPoints` | 500.0 |
| `Group/CStats/Level` | 1.0 |
| `Group/CStats/ExperiencePointValue` | 15.0 |
| `Group/CStats/Power`、`Essence`，各 `… Multiplier` | 0 / 1.0 |
| `Group/CStats/CompendiumNameID`、`CompendiumDescriptionID` | 图鉴文字编号 8796、8797 |
| `Group/CCharacterWeapon/Base Weapon Damage`、`Random Weapon Damage` | 5、5 |
| `Group/CEntityAttacks/Attacks/ElementN/Base damage` 等 | 各招式伤害（DOUBLESMASH 100、SUICIDE 250），出招和收招速度 |
| `Group/CAiUnit` | AI 状态序列 |
| `Group/CCombat` | 正面、背面防御的材质（影响打击效果） |

同一种怪常有多个变体文件（`MON_Grotesque_Trooper.sol`、`…_noXP.sol`），关卡里引用的是具体那一个。

### 战斗全局：`CombatGlobals.dat`

**已确认**格式：打击特效表、状态特效、闪光颜色、`Skill targetting duration`、`Strafe mode pc swap delay`、`SSP Monster Killed XP Percentage`（10.0）、`SSP Heath Lost Multiplier`、`Skill turn rate` 等。

### 关卡：`<关卡>.spawns`

**已确认**格式：`Zone spawns` 下 `SimpleObjects`（场景物件、位置、缩放、朝向）、`SoloSpawn`（单个出生点：位置、`Spawn file` 引用的 `.sol`、所属簇、出现的剧情时间段）、`Zone spawn groups`（成组刷怪：随机遭遇、出生点、生成条件、剧情区间）。改这里可以换掉某处出现的怪物或物件。**推断**：`timeblock`、`story block` 是剧情进度的范围。

## 贴图 `.sqx`

**已确认**（各格式解码后目视正常；BGRA/BGRX 往返逐字节一致）：

- 像素在前，最大的 mip 级在前；调色板格式在像素后接 256 色 BGRA 调色板。整个条目补齐到 0x800，最后一个 u32 是格式字：位 0–7 恒为 0x23，8–15 格式，16–19 mip 级数，20–23、24–27 为宽、高的 log2。
- 格式（SOLData.baf 内的数量）：`0x0c` DXT1（3903）、`0x0b` 256 色调色板（1860）、`0x0f` DXT5（1328）、`0x06` BGRA（63）、`0x07` BGRX（48，第 4 字节不作透明度）、`0x00`（20，未知，工具不支持）。
- `sudeki-modtool png2sqx` 要求尺寸不变，重建全部 mip。DXT 用简单的包围盒压缩，画质不如专业编码器，可先用别的工具做好再写回；调色板贴图保留原调色板，颜色就近匹配。

## 文字

`Strings.N.dat`、`speech.N.sf`、`UIStringData*.mao`、界面文字表（Fonts.baf `#80b93434`）、`.uidata` 菜单布局的格式见 [Sudeki-CN 技术说明](https://github.com/jyh9521/Sudeki-CN/blob/main/TECHNICAL.md)。注意：`Fonts.baf` 里有比 `SOLData.baf` 更新的 `Strings.N.dat` 和界面文字表，游戏用的是 `Fonts.baf` 那份。

语言槽（按 `speech.N.sf` 内容核对，**已确认**）：1 英语、2 日语、3 德语、4 法语、5 西班牙语、6 意大利语、7 俄语。`SOLData.baf` 有 `Strings.1.dat` 到 `Strings.6.dat`，`Fonts.baf` 到 `Strings.7.dat`。

## 没做的

- `.hom` 模型与动画、`.cls`、`.cst`、`.sph`、`.aid` 的内部结构。
- `.gex` 脚本。
- 数值改动的游戏内验证：哪些字段在读档后才生效、哪些会被存档覆盖，都不知道。
