# 技术说明

地址均指 GOG 版 `SUDEKI.exe`（sha256 `8ceb1d3c…bb94`，映像基址 0x400000），来自静态分析。

## 加载

`SUDEKI.exe` 与 `SudekiLauncher.exe` 都导入 `dinput8.dll`。本补丁以同名代理加载：导出函数转发到系统目录的 `dinput8.dll`；只有宿主是 `SUDEKI.exe` 且代码特征（`src/game.hpp` 的 `kSignatures`）全部匹配时才安装钩子。钩子都是修改游戏模块导入表，或修改虚表（D3D9 对象、DirectInput 设备、游戏的 OPTIONS 菜单类），不改写游戏代码。

## 视频选项

- 0x68c5d0 读取 `%APPDATA%\Sudeki\PlayerOptions.xml`（启动器写入）。0x68bad0 解析命令行（`-Width:` `-Height:` `-Fullscreen:` `-AntiAlias:` `-relax_audio_cap` 等）。
- 两者写进 0x74e670 起的选项块：+0 标志（0x100000 = 全屏），+4 宽，+8 高，+0x18 刷新率，+0x1c MSAA 采样数。没有 PlayerOptions.xml 时是 640×480。
- 0x68d970 创建窗口（类名 `Render Window`），随后 0x68da80 调 0x5dc9d0 初始化渲染器，把选项块复制到 0x74ec98。
- 补丁在游戏创建 `Render Window` 时（选项已读完、渲染器尚未读取）改写选项块。

## 分辨率

渲染器枚举适配器的 X8R8G8B8 显示模式（0x5db610，`GetAdapterModeCount`/`EnumAdapterModes`），0x5dba50 选出与请求尺寸最接近的模式，再把该模式的宽高作为后台缓冲与内部屏幕尺寸（0x5dbf40 写 0x74ec9c/0x74eca0 与呈现参数 0x764280）。补丁在枚举结果末尾追加一个配置尺寸的模式，于是任意分辨率都能被精确选中，游戏内部尺寸也保持一致。

## 窗口与呈现

- 无边框：清除全屏标志，窗口改为 `WS_POPUP` 并铺满主显示器；`SetWindowPlacement` 对渲染窗口不再生效。窗口化时 D3D9 把后台缓冲缩放到窗口客户区。
- `CreateDevice`/`Reset` 时设置 `Windowed`、垂直同步；带 MSAA 创建失败会去掉 MSAA 重试。
- `Present` 前执行帧率上限与插件的帧回调。
- `SetSamplerState`：MINFILTER 为 LINEAR 时改为 ANISOTROPIC，并设置 MAXANISOTROPY。
- 进程设为 Per-Monitor DPI 感知，避免高缩放比例下窗口被系统放大。

## 文件重定向

游戏静态链接的 CRT 通过 `CreateFileA` 打开所有文件（包括 `.baf` 封包和 `sound\Speech\*.sf`）。补丁在启动时索引 `SudekiFix\mods\*\` 下的文件，按优先级合并；只读打开游戏目录内的文件时，如果模组里有同路径文件就改为打开模组文件。`GetFileAttributesExA` 同样重定向。

## 待研究

- 宽屏视野：PCGamingWiki 记录原版为 Vert-。需要找到投影矩阵与 UI 的 640×480 虚拟坐标，再改成 Hor+ 与 UI 居中保比例。
- 鼠标坐标：渲染分辨率与窗口尺寸不同时，菜单鼠标位置可能需要换算。

## ASLR

SUDEKI.exe 的 DllCharacteristics 是 0x8140（含 DYNAMIC_BASE），并带 .reloc，Windows 会把它加载到随机基址。本文与 `src/game.hpp` 的地址都按首选基址 0x400000 记录，运行时一律经 `GameAddr()` 换算；`kSignatures` 里被重定位的 imm32 由 `reloc` 字段标出，核对时按实际基址修正。0.1.0 没处理这一点，特征核对总是失败，所有游戏补丁都没生效。


## 按键映射

游戏只通过 DirectInput 8 读键盘和鼠标：exe 里有 c_dfDIKeyboard（文件偏移 0x29d6fc）和 c_dfDIMouse（0x29d4f4）两个标准数据格式，不导入 GetAsyncKeyState、GetKeyState、GetKeyboardState，也不处理键盘窗口消息。游戏的动作表（`ac_CharacterAttackWeak` 等，0x6c037c 起）建在这之上。`src/input.cpp` 在代理的 `DirectInput8Create` 返回后挂 `IDirectInput8::CreateDevice`（虚表 3），再对系统键盘和鼠标挂 `GetDeviceState`（9）和 `GetDeviceData`（10）：即时状态按映射重建，缓冲事件改写 `dwOfs`，跨设备的事件转入另一设备的待发队列。钩子总是安装，因为菜单里可以随时改键；没有映射时数据原样通过。抬起事件发往按下时的目标键，中途改映射不会卡键。0.2.0 在一次读取多个缓冲事件时会漏读，0.3.0 已修正。映射核心在 `src/keymap.hpp`，由 `build\keymap_test.exe` 离线测试。

## OPTIONS 菜单里的设置页

菜单类是 `UILayerOptionsMenu`（由 RTTI 得到，虚表 0x6d1cb4）。屏幕上固定 9 行，每行对应对象里的一个数值；但列表框本身可以放更多条目并滚动。`src/menu.cpp` 在游戏建好列表后追加第 10 个条目，在它上面确认就把列表换成设置页的条目，设置页里的 Custom Keys 再换成 27 个按键条目。

虚表钩子：1 析构、2 更新、4 建立、6 启用/停用、11 输入、19 释放控件。

| 位置 | 含义 |
|---|---|
| 菜单 +0x4c | 状态，3 = 正在浏览列表 |
| 菜单 +0xa4 | 数据块：文字每条 0x64 字节，10–18 行名，19–27 说明，29 起是数值文字 |
| 菜单 +0xcc + 行×8 | 行类型（0 滑条，1 文字）与数值文字起点 |
| 菜单 +0x114 + 行×4 | 9 个数值；确认时由 0x51ec40 应用，取消时从 +0x138 还原。补丁不改它们 |
| 数据块 +0x13f8 | 列表框；+0x7c 首个可见条目，+0x88 当前条目，+0x98 可见行数，+0xb4 条目数，+0xc0/+0xc4 上下箭头 |

调用的游戏函数：0x51d9a0 重填列表（只在建立菜单时由游戏调用）、0x57d720 清空列表、0x57d7a0 追加条目、0x51e4a0 刷新各行、0x57d3c0 选中某行、0x5b9fc0 给文字赋值、0x40b140 播放界面音效。它们的开头字节在 `kMenuSignatures` 里核对，不匹配就不加设置页，其他功能照常。

0x51e4a0 按“数据块 + (起点 + 数值低字节 + 0x1d) × 0x64”取数值文字。补丁让自己的缓冲与数据块按 0x64 对齐，再改起点，这样游戏会直接显示补丁的文字。0x51e4a0 不考虑滚动，总是把第 0–8 个数值画在第 0–8 行，所以列表滚动后或在补丁页面上，补丁会临时把行类型、数值和当前行换成屏幕上应有的内容，调用一次 0x51e4a0，再立即还原。

说明窗口在打开时按当前行读取行名和说明（0x51dea4），补丁在打开的那一刻把文字放到第 0 行，随后还原。停用菜单或释放控件之前会先保存改动并换回游戏自己的页面。

输入事件：类型 5 为按下；按钮 0/2 确认，1/3 返回，6/7/8/9 上下左右，10 说明，11 恢复默认。各动作的默认键取自 `launcherdata\DefaultOptions.xml`。

`build\menu_test.exe` 把 SUDEKI.exe 的映像映射到测试进程（不运行入口点），用替身菜单对象驱动上述真实函数，检查进出页面、滚动、改值、保存、取消、按键捕获和还原。箭头动画、字形和实际观感只能在游戏里验收。

## 手柄与按键图标

游戏用 XInput 1.2 读手柄，只读 0 号槽位。有三处 `XInputGetState` 调用：

| 地址 | 作用 |
|---|---|
| 0x5c6d11 | 建立手柄设备时调用一次（由 0x68c5b6 加入）；失败就删除设备，本次运行不再读手柄 |
| 0x5c6dd0 | 每帧轮询；包序号变化时才处理 |
| 0x68d3ba | 启动时调用一次，结果传给 0x42af30：已连接就再挂载 `controller.baf`，用其中的手柄图标盖住 `SOLData.baf` 里同名的键盘图标 |

所以原版启动时没识别到手柄，整个运行期间就都是键盘图标。`src/padicons.cpp` 替换导入表里的三个 XInput 函数：

- 没有手柄时返回“已连接、无按键”，设备因此保留，之后连接也能用。使用第一个已连接的槽位；没有手柄时每 2 秒查一次，因为查询空槽位较慢。拔掉手柄时按键会抬起。
- 对 0x68d3ba 这一处（按返回地址 0x68d3c0 识别）总是返回未连接，于是游戏总是载入键盘图标。
- 启动时从玩家的 `controller.baf` 读出与 `SOLData.baf` 内容不同的 22 张图（哈希见 `LoadPadArt` 的比较结果），补丁不附带任何图片。每帧在 `Present` 里遍历游戏的贴图记录，找出这些图对应的 D3D 贴图；最后使用的设备是手柄时，`SetTexture`（虚表 65）改绑手柄版本。

贴图记录：0x763f68 起 32 条链，由临界区 0x764018 保护（查找函数 0x5d84e0）。+0 文件名哈希，或在标志 0x200 时为不带扩展名的名字指针；+4 D3D 贴图；+0x20 标志；+0x30 下一个。`.SQX` 贴图是裸像素，最后一个 dword 是格式字：位 8–15 格式（0x0B 带调色板，0x0C DXT1，0x0F DXT5），位 20–23 宽的对数，位 24–27 高的对数（0x5f54d0）。

设备判定：手柄的按键、扳机、摇杆超过死区，或刚连接时算手柄；键盘上有按键新按下时算键盘。Ctrl、Alt、Shift、Windows、PrtSc、媒体键，以及按住 Ctrl/Alt/Windows 时按的键都不算（`keymap.hpp` 的 `IsGameKey`），鼠标也不算：用手柄的玩家截图、切换窗口时也会按到它们。0.4.0 把这些都算作键盘，而且按住就一直算，所以按下截图快捷键后整套图标会换回键盘。

退出画面（手柄 Back 或 Esc 打开）的底栏 `SUI_Pause_InfoBar`（哈希 0x21d152eb）把 Enter 和 Esc 直接画在图里，`controller.baf` 没有对应的图，原版用手柄也显示键盘按键。`MakeQuitBar` 启动时从玩家的 `SOLData.baf` 读出这张图，用右端的镜像和旁边的空白列盖掉两个键，再叠上 `controller.baf` 的 `SUI_BUTTON_A`、`SUI_BUTTON_B`，作为第 23 张图参与替换。

2026-12-20 重新排查：取 SOLData.baf 里所有带透明区域的调色板贴图（去重后 1435 张）按原尺寸逐张看，并用 Enter、Esc 两个键帽的图样在全部 7092 张贴图里做模板匹配。除上面 22 张和这张底栏外，没有别的图画着按键。

游戏文字支持 `<img filename='SUI_Button_Y' width='32' height='24' shift_y='6'>`。`SUI_BUTTON_A/B/X/Y` 会随设备切换；`SUI_BUTTON_A_H/B_H/X_H/Y_H`、`SUI_BUTTON_START/BACK`、`SUI_BUTTON_TRIGGER_L/R`、`SUI_BUTTON_DPAD` 在两套图里相同，始终是手柄图标。

`build\pad_test.exe` 用替身 XInput 和 Direct3D 检查热插拔、设备判定、图标读取和替换。图标在游戏里的实际观感需要人工验收。

## Alt+F4

游戏的窗口过程（0x68d670）收到 `WM_SYSCOMMAND` 的 `SC_CLOSE` 时直接返回（0x68d818），所以 Alt+F4 没有反应。`src/quit.cpp` 替换导入表里的 `RegisterClassExA`，给 `Render Window` 类换上自己的窗口过程，只处理 `SC_CLOSE`，其余消息交给原过程。

游戏里按 Esc 或手柄 Back 打开的退出画面是 `CPCQuitScreen`，唯一实例在 0x808d68：

| 位置 | 含义 |
|---|---|
| +0x10 | 状态：0 关闭，1 选项列表，2 询问是否返回标题画面，3 询问是否退出到 Windows |
| +0x1c2 | 正在显示 |
| +0x1c4 | 列表当前项 |
| +0x1c8 | 询问时光标是否在“是”上 |
| +0x1cc | 大于 0 才允许打开，由脚本通过 `CPCQuitScreenEnable` 增减 |

0x41dbe0（导出名 `CPCQuitScreenShow`）打开或关闭画面，并暂停或恢复游戏；0x41d8b0 判断此刻能否打开（菜单、对话框、地图等打开时不行）；0x41d780 处理确认，状态 3 选“是”时调用 `exit(0)`。补丁打开画面后把状态直接设为 3。选“否”时游戏会回到状态 1 的列表；如果画面是 Alt+F4 打开的，补丁随即关闭它，直接回到游戏。

不能打开游戏画面时用 `MessageBoxW` 询问，选“是”则 `PostQuitMessage(0)`，与标题画面的退出相同（0x4a06f0）。按住 Alt 时的 F4 不再传给游戏，否则会触发“恢复默认”。

## 阴影

0x6124a0 为全部光源建一组共用的阴影贴图：0x7add64 指向 1024 的一张，0x7add68 起是 512 的两张（数量在 0x7add80），0x7addd0 是使用计数，归零时由 0x612650 释放，换区域时会重建。每张图的记录（0xf0 字节）：

| 位置 | 含义 |
|---|---|
| +0x00 / +0x04 | D24S8 深度贴图 / A8R8G8B8 颜色贴图 |
| +0x08 | 深度表面，只在选项位 0x4000 打开时使用，此时 +0xe6 为 1、+0x00 为空 |
| +0x58 / +0x5c | 宽 / 高；绘制范围（0x62d333）和半像素偏移（0x62d531）都从这里计算 |

0x62cda0 构造（esi=记录，edi=高，栈上=宽），0x62ceb0 析构（esi=记录）。`src/shadows.cpp` 每帧核对尺寸，不符就在原地析构再按目标尺寸构造，记录地址不变，光源持有的指针继续有效。设备重置时游戏按贴图的实际尺寸重建（0x5f6bd0），不需要另外处理。创建失败（显存不足）时退回原版尺寸，本次运行不再尝试。采样方式未改。

## 文本里的图片

`<img filename width height shift_y>` 由 0x59ccc0 解析，节点 +0x28/+0x2c/+0x30 是宽、高、下移量。排版（0x52154d、0x52217a）用标签的宽高；绘制（0x522b6f）却调用贴图虚表第 1 项取图片原尺寸，四边形大小、纵向位置和前进量都用它，所以 64×64 的扳机、十字键、Back 会画大一倍。`src/textimages.cpp` 替换贴图虚表 0x6dd7bc 的第 1 项，只在返回地址是 0x522b71 时按“标签宽 ÷ 图片宽”等比缩小；标签没写宽度或比图片宽时不变。只看宽度是因为 32×32 的 ABXY 标签写的是 32×24，按高度会压扁。
