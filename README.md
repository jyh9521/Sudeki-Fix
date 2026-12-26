# SudekiFix

[English](README.en.md)

《Sudeki》（GOG 版，2005 年 PC 版）的现代化补丁。它是一个 `dinput8.dll` 代理，不修改游戏的任何原文件，删掉就能恢复原版。

**下载：** [最新版本](https://github.com/jyh9521/Sudeki-Fix/releases/latest)，官方模组见[下面的表](#官方模组)。

**状态：** 0.15.1 连同全部官方模组和简体中文汉化做过通关测试，可以通关。各项功能没有逐一在游戏里核对，遇到问题请到 [Issues](https://github.com/jyh9521/Sudeki-Fix/issues) 反馈，并附上 `SudekiFix\SudekiFix.log`。再次启动游戏会覆盖日志，请先复制出来。

## 功能

| 功能 | 说明 |
|---|---|
| 无边框窗口 | 默认模式，铺满主显示器，也可选普通窗口或独占全屏 |
| 任意分辨率 | 默认跟随桌面分辨率，也可以指定渲染分辨率，画面会缩放到窗口大小 |
| 抗锯齿 | 2× / 4× / 8× MSAA；显卡不支持时自动关闭。另有超采样（SSAA）125% 到 200%，默认关闭，很吃显卡；独占全屏下不可用 |
| 各向异性过滤 | 最高 16×，按显卡能力取上限 |
| 垂直同步与帧率上限 | 设置页里可以开关垂直同步，帧率上限可选 30 到 240 或不限，默认 60 |
| 高帧率镜头修复 | 原版镜头的跟随速度随帧率升高而变慢，超过 60 帧会跟不上人物、卡进墙和地面；补丁让它在任何帧率下都按 60 帧时的速度跟随 |
| 镜头防穿模 | 原版跟随镜头只会慢慢绕开遮挡，上下坡、贴近岩壁时常常钻进地面或石头里；补丁用游戏自己的镜头碰撞检测，画面上的镜头在挡住时移到墙和地面前面，离开后平滑退回原位。镜头本身的跟随逻辑不变。默认开启，可在设置页关闭。0.11.0 新增 |
| 视角上下调节 | 原版里右摇杆上下、鼠标前后移动只会拉近拉远镜头；默认改为调节视角的上下，从略微仰视到接近俯视。默认右摇杆上推、鼠标前移向上看，设置页的“Invert 3rd Person Up/Down”可以反过来，和游戏自己的第一人称反转选项互不影响。按镜头复位键回到原来的高度，和防穿模一起生效。只影响第三人称的跟随镜头，第一人称和固定镜头不变。镜头远近改用下一行的镜头距离设置。设置页里还可以关掉这项功能（恢复原版的拉近拉远），并分别调整上下和左右的转动速度（10% 到 500%）。0.13.0 新增，左右速度 0.15.0 新增 |
| 第一人称瞄准 | 手柄右摇杆在第一人称里（包括战斗时用枪瞄准）的左右、上下速度可以分别设为 10% 到 300%。“1st Person Smooth Aim”让轻推摇杆或慢移鼠标时准心细微均匀地移动：原版斜推时会丢掉上下分量，上下速度又按摇杆幅度的平方增长，准心因此一跳一跳。平滑瞄准默认关闭，速度默认 100%，与原版相同。速度只管手柄，鼠标请用游戏自己的“Mouse Sensitivity”；那个选项对手柄也有效，两者相乘。另外，原版战斗瞄准时每帧转固定角度，144 帧时转得比 60 帧快一倍多，补丁让手柄在 60 帧以上保持 60 帧时的速度。0.15.0 新增 |
| 掉出场景自动送回 | 布琪、尼科这类能爬墙的角色在上下墙时可能陷进地面，然后一直往下掉，画面全黑，只剩小地图。补丁会在下墙时把陷下去的角色抬回地面；如果还是掉出场景，就送回下墙或上墙的位置。不爬墙时掉出场景，也会送回最近站稳的地方。默认开启，可以在 `SudekiFix.ini` 里用 `FallRecovery=0` 关闭。角色为什么会陷进地面还没有查明，这里只是补救。0.15.1 新增 |
| 视野角度、镜头距离 | 探索、战斗镜头都可以调，视野 65° 到 110°（原版 60°），距离 0.75 到 2.5 倍，改完立即生效 |
| 界面比例和大小 | 原版把 4:3 的界面拉满宽屏；默认改为保持 4:3 比例并居中，铺满全屏的背景和淡入淡出不变。大小可选 50% 到 100%。改完立即生效，也能改回拉伸 |
| 跳过开场 | 启动后不播放 Climax 标志和开场动画，直接进标题；默认开启。在标题画面再次播放的开场动画不受影响 |
| 字幕 | 给原版没有文字的语音加字幕：11 段过场动画、队友闲聊、Krenn 的警告等。自带英文，大小可选，默认开启 |
| 语音速度修复 | 相当于加了 `-relax_audio_cap` 启动参数 |
| 游戏内设置 | 在游戏自带的 OPTIONS 菜单里直接改上面的选项和按键，见下文 |
| 按键映射 | 在 OPTIONS 菜单里改，或在 `SudekiFix.ini` 的 `[KeyMap]` 里写 `实际按键=游戏按键`，可以互换、禁用按键，鼠标键和键盘键也能互相映射 |
| 阴影分辨率 | 原版的阴影贴图是 512 和 1024，默认提高到 4096，阴影边缘更细；可在设置页改回原版 |
| 画面亮度 | 50% 到 250%，默认 100%（原版亮度）。调高后暗处变亮，纯黑和纯白不变，在设置页里调节时马上能看到效果。原版启动器里的 Gamma 设置只在独占全屏下有效，补丁让它在无边框和窗口模式下也有效。0.12.0 新增 |
| 文本里的图标 | 对白、教程里的按键图标按文本指定的宽度绘制；原版按图片原尺寸画，扳机、十字键、Back 会大一倍 |
| 手柄 | 启动游戏后再连接手柄也能用；界面上的按键图标跟随最后使用的设备，用手柄时显示手柄图标，用键盘操作时显示键盘图标；截图、切换窗口的快捷键和鼠标点击不会切换图标 |
| Alt+F4 | 弹出游戏自己的“退出到 Windows？”确认；菜单、过场和读取画面里游戏没有这个画面，改用 Windows 对话框询问 |
| 手柄按键映射 | 在设置页的 Custom Controller Buttons 里改，或在 `SudekiFix.ini` 的 `[PadMap]` 里写；扳机、十字键、摇杆按下都能改，菜单里的按键不变 |
| 模组加载 | `SudekiFix\mods\<名称>\` 中的文件按原路径替换游戏文件；也可以只放封包里的单个条目（`SOLData.baf\items.items`），多个模组改同一个封包互不覆盖；模组可以附带插件 DLL |
| 模组工具 | [tools/sudeki-modtool](tools/sudeki-modtool/)：封包解包打包、贴图与 PNG 互转、文字表和数值数据（物品、怪物、角色）导出导入 JSON，见 [模组制作说明](docs/MODDING.md) |

## 安装

把压缩包内容解压到游戏目录（与 `SUDEKI.exe` 同级），得到：

```
dinput8.dll
SudekiFix\SudekiFix.ini
SudekiFix\subtitles\
SudekiFix\mods\
```

覆盖旧版时，压缩包里的 `SudekiFix\SudekiFix.ini` 会把设置恢复默认；想保留原来的设置，就不要覆盖这个文件。

正常从 GOG Galaxy 或 `SUDEKI.exe` 启动即可。设置在 `SudekiFix\SudekiFix.ini`，日志写到 `SudekiFix\SudekiFix.log`（游戏目录不可写时写到 `%LOCALAPPDATA%\SudekiFix\`）。

卸载：删除 `dinput8.dll` 和 `SudekiFix` 文件夹。

## 游戏内设置

打开游戏的 OPTIONS 菜单，最后一项是 **Sudeki-Fix Options**（在 Mouse sensitivity 下面，向下滚动可见）。在它上面确认就进入单独的设置页；在设置页的 **Custom Keys** 上确认，再进入按键页。

- 设置页：左右键改数值，Enter 或 Esc 返回 OPTIONS。
- 按键页：选中一项后按 Enter，再按想用的新键；Esc 保留原来的键。新键原来的功能会换到旧键上。
- 手柄按键页：选中一项后按确认，再按想用的手柄键并松开。只在操作角色时生效；教程里的按键图标仍显示原来的键。
- 改动在返回时自动写进 `SudekiFix.ini`。F3 看说明，F4 把当前这一页恢复默认。
- 没有单独的按键开关：改过任何按键就启用自定义按键，恢复默认就是关闭。
- 亮度在调节时立即变化。各向异性过滤、阴影分辨率、帧率上限、视野、镜头的各项设置、界面比例和大小、字幕和按键返回后立即生效；标有 (restart) 的项目下次启动游戏时生效。
- 方向键、Enter、Esc、F3、F4 和 Windows 键用来操作菜单，不能选作新键。要改它们，请编辑 `SudekiFix.ini` 的 `[KeyMap]`。

模组可以翻译这些页面：在模组文件夹放 `sudekifix_lang.ini`（UTF-16 LE，带 BOM），在 `[Menu]` 下写 `编号=译文`，编号见 [src/menu_text.hpp](src/menu_text.hpp)。

## 模组

每个子文件夹是一个模组，里面的文件按游戏目录的结构摆放。例如 `mods\zh-CN\Fonts.baf` 会代替游戏的 `Fonts.baf`。以封包命名的文件夹放单个条目：`mods\MyMod\SOLData.baf\MON_Grotesque.sol` 只替换这一个条目，SudekiFix 把各模组的条目按优先级合进 `SudekiFix\cache\` 里的封包副本。`mod.ini` 可以设置启用、优先级和插件，见 `SudekiFix\mods\README.txt`。

- [模组制作说明](docs/MODDING.md)：条目覆盖、`sudeki-modtool` 用法和例子
- [资源格式](docs/FORMATS.md)：封包里各类条目、物品 / 怪物 / 角色数值所在
- [插件接口](docs/PLUGINS.md)：[include/sudekifix_api.h](include/sudekifix_api.h)，第 2 版加了特征扫描、写内存、按键回调、屏幕文字和设置页选项，示例在 [examples/clock_plugin](examples/clock_plugin/)

### 官方模组

源码都在本仓库的 [mods/](mods/) 下，每个模组单独打包、单独编号，解压到游戏目录即可。

| 模组 | 作用 | 需要的 SudekiFix | 下载 |
|---|---|---|---|
| [连招辅助（Combo Assist）](mods/ComboAssist/) | 连招按键稍早也算按准，按键提示与判定一致，收招前按的攻击不丢；不改伤害和招式 | 0.10.1 以上 | [ComboAssist 1.0](https://github.com/jyh9521/Sudeki-Fix/releases/tag/ComboAssist-v1.0) |
| [技能瞄准（Skill Aim）](mods/SkillAim/) | 需要选方向的技能：左摇杆只移动，右摇杆 360 度转动技能范围，按攻击键才释放，其他技能不受影响；两项可以分别关掉 | 0.10.1 以上（0.14.0、0.14.1 除外） | [SkillAim 1.6](https://github.com/jyh9521/Sudeki-Fix/releases/tag/SkillAim-v1.6) |
| [锁定敌人（Lock On）](mods/LockOn/) | 战斗中按 LT 锁定敌人：近战角色（Tal、Buki、Kazel、Nico）一直面向它，左摇杆绕着走，镜头跟在身后，右摇杆换目标；第一人称的 Ailish、Alexine 和 Elco 按住 LT，视角跟着敌人 | 0.10.1 以上 | [LockOn 1.5](https://github.com/jyh9521/Sudeki-Fix/releases/tag/LockOn-v1.5) |
| [队友技能（Companion Skills）](mods/CompanionSkills/) | 战斗中不受控制的队友会自己放已学会的技能、治疗和加状态，照常消耗 SP，没有慢动作和特写；分关、保守、积极三档 | 0.10.1 以上 | [CompanionSkills 1.3](https://github.com/jyh9521/Sudeki-Fix/releases/tag/CompanionSkills-v1.3) |
| [移动速度（Walk Speed）](mods/WalkSpeed/) | 不在战斗中时走路和跑步更快，100% 到 200% 可调，默认 150%；战斗中保持原版 | 0.10.1 以上 | [WalkSpeed 1.0](https://github.com/jyh9521/Sudeki-Fix/releases/tag/WalkSpeed-v1.0) |

这些模组对所有能控制的角色都有效，包括影子世界的 Kazel、Alexine 和 Nico。

简体中文汉化也是一个模组：[Sudeki-CN](https://github.com/jyh9521/Sudeki-CN)。

## 字幕文件

字幕是 UTF-8 的 SubRip（`.srt`）文件，英文版在 `SudekiFix\subtitles\`：每段过场动画一个文件，与 `movies` 里的影片同名；游玩中的语音都在 `voices.srt`，时间行上面写的是声音事件的名字而不是序号，时间从这条语音开始算。

模组把翻译放在自己的 `subtitles\` 文件夹，文件名相同即可。没有翻译的影片和语音显示英文。字体由 `sudekifix_lang.ini` 的 `Font` 指定。

## 构建

需要 Visual Studio 2022 生成工具（x86 MSVC）。

```powershell
powershell -ExecutionPolicy Bypass -File tools/build.ps1     # build\dinput8.dll 与自检程序
build\host.exe build\dinput8.dll                             # 离线检查代理转发
build\keymap_test.exe                                        # 离线检查按键映射
build\menu_test.exe "<游戏目录>\SUDEKI.exe"                   # 离线检查游戏内设置页，不启动游戏
build\pad_test.exe "<游戏目录>\SUDEKI.exe"                    # 离线检查手柄与按键图标
build\ui_test.exe "<游戏目录>\SUDEKI.exe"                     # 离线检查界面比例和大小
build\quit_test.exe "<游戏目录>\SUDEKI.exe"                   # 离线检查 Alt+F4
build\render_test.exe "<游戏目录>\SUDEKI.exe"                 # 离线检查阴影与文本里的图片
build\mainloop_test.exe "<游戏目录>\SUDEKI.exe"               # 离线检查主循环
build\camera_test.exe "<游戏目录>\SUDEKI.exe"                 # 离线检查视野、镜头距离、高帧率修复、防穿模和视角上下调节
build\aim_test.exe "<游戏目录>\SUDEKI.exe"                    # 离线检查第一人称瞄准
build\subtitles_test.exe "<游戏目录>\SUDEKI.exe"              # 离线检查字幕
build\combo_test.exe "<游戏目录>\SUDEKI.exe"                  # 离线检查连招辅助模组
build\skillaim_test.exe "<游戏目录>\SUDEKI.exe"               # 离线检查技能瞄准模组
build\lockon_test.exe "<游戏目录>\SUDEKI.exe"                 # 离线检查锁定敌人模组
build\companion_test.exe "<游戏目录>\SUDEKI.exe"              # 离线检查队友技能模组
build\walk_test.exe "<游戏目录>\SUDEKI.exe"                   # 离线检查移动速度模组
build\baf_test.exe "<游戏目录>"                               # 离线检查封包读写：原版封包重建逐字节一致
build\mods_test.exe                                          # 离线检查模组加载、条目覆盖和缓存
python tools\sudeki-modtool\tests\test_modtool.py "<游戏目录>" # 离线检查模组工具
powershell -ExecutionPolicy Bypass -File tools/package.ps1   # dist\SudekiFix-<版本>.zip
powershell -ExecutionPolicy Bypass -File tools/package-combo.ps1   # dist\ComboAssist-<版本>.zip
powershell -ExecutionPolicy Bypass -File tools/package-skillaim.ps1   # dist\SkillAim-<版本>.zip
powershell -ExecutionPolicy Bypass -File tools/package-lockon.ps1     # dist\LockOn-<版本>.zip
powershell -ExecutionPolicy Bypass -File tools/package-companions.ps1 # dist\CompanionSkills-<版本>.zip
powershell -ExecutionPolicy Bypass -File tools/package-walk.ps1    # dist\WalkSpeed-<版本>.zip
```

## 常见问题

**打开菜单时明显卡顿**：多半是显存不够。游戏打开菜单时会多建一张整屏缓冲，大小随分辨率和抗锯齿倍数增加，4K 加 8 倍抗锯齿时约 253 MB。先把抗锯齿降到 4 倍或 2 倍（重启游戏生效），再把阴影分辨率降到 2048，不要开超采样，并关掉其他占显存的程序。

4K 下的大致占用（估算，没有逐项实测）：8 倍抗锯齿平时约 500 MB，4 倍约一半；4096 阴影约 380 MB，2048 约 100 MB。

## 兼容性

只支持 GOG 英文版 `SUDEKI.exe`（sha256 `8ceb1d3cf667ad906f13252cb5bdf762eb018ebbecb8bffeb92f3b27b0dfbb94`）。启动时会核对代码特征，不匹配就只做 dinput8 转发，不打任何补丁，并在日志里说明。

## 许可

[MIT](LICENSE)。
