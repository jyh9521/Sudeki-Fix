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

菜单类是 `UILayerOptionsMenu`（由 RTTI 得到，虚表 0x6d1cb4）。它固定 9 行，每行对应对象里的一个数值，没有可追加行的接口，所以 `src/menu.cpp` 用同样的 9 行翻页：在最后一行再按下就换成下一页的文字。

虚表钩子：1 析构、2 更新、4 建立、6 启用/停用、11 输入、19 释放控件。

| 位置 | 含义 |
|---|---|
| 菜单 +0x4c | 状态，3 = 正在浏览列表 |
| 菜单 +0xa4 | 数据块：文字每条 0x64 字节，10–18 行名，19–27 说明，29 起是数值文字 |
| 菜单 +0xcc + 行×8 | 行类型（0 滑条，1 文字）与数值文字起点 |
| 菜单 +0x114 + 行×4 | 9 个数值；确认时由 0x51ec40 应用，取消时从 +0x138 还原。补丁不改它们 |
| 数据块 +0x13f8 | 列表框；+0x88 当前行，+0xc0/+0xc4 上下箭头 |

调用的游戏函数：0x51d9a0 重填列表、0x51e4a0 刷新各行、0x57d3c0 选中某行、0x5b9fc0 给文字赋值、0x40b140 播放界面音效。它们的开头字节在 `kMenuSignatures` 里核对，不匹配就不加设置页，其他功能照常。

0x51e4a0 按“数据块 + (起点 + 数值低字节 + 0x1d) × 0x64”取数值文字。补丁让自己的缓冲与数据块按 0x64 对齐，再改起点，这样游戏会直接显示补丁的文字。确认、取消、停用菜单或释放控件之前都会先换回游戏自己的页面。

输入事件：类型 5 为按下；按钮 0/2 确认，1/3 返回，6/7/8/9 上下左右，10 说明，11 恢复默认。各动作的默认键取自 `launcherdata\DefaultOptions.xml`。

`build\menu_test.exe` 把 SUDEKI.exe 的映像映射到测试进程（不运行入口点），用替身菜单对象驱动上述真实函数，检查翻页、改值、保存、取消、按键捕获和还原。箭头动画、字形和实际观感只能在游戏里验收。
