# 技术说明

地址均指 GOG 版 `SUDEKI.exe`（sha256 `8ceb1d3c…bb94`，映像基址 0x400000），来自静态分析。

## 加载

`SUDEKI.exe` 与 `SudekiLauncher.exe` 都导入 `dinput8.dll`。本补丁以同名代理加载：导出函数转发到系统目录的 `dinput8.dll`；只有宿主是 `SUDEKI.exe` 且代码特征（`src/game.hpp` 的 `kSignatures`）全部匹配时才安装钩子。钩子都是修改游戏模块导入表，或修改 D3D9 对象的虚表，不改写游戏代码。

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

游戏只通过 DirectInput 8 读键盘和鼠标：exe 里有 c_dfDIKeyboard（文件偏移 0x29d6fc）和 c_dfDIMouse（0x29d4f4）两个标准数据格式，不导入 GetAsyncKeyState、GetKeyState、GetKeyboardState，也不处理键盘窗口消息。游戏的动作表（`ac_CharacterAttackWeak` 等，0x6c037c 起）建在这之上。`src/input.cpp` 在代理的 `DirectInput8Create` 返回后挂 `IDirectInput8::CreateDevice`（虚表 3），再对系统键盘和鼠标挂 `GetDeviceState`（9）和 `GetDeviceData`（10）：即时状态按映射重建，缓冲事件改写 `dwOfs`，跨设备的事件转入另一设备的待发队列。`[KeyMap]` 为空时不挂任何钩子。映射核心在 `src/keymap.hpp`，由 `build\keymap_test.exe` 离线测试。

