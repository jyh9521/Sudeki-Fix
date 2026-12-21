# 插件接口

模组可以附带一个 32 位 DLL，在 `mod.ini` 的 `[Mod]` 里写 `Plugin=xxx.dll`。SudekiFix 在游戏创建窗口、补丁装好之后加载它，调用它导出的：

```c
extern "C" __declspec(dllexport) BOOL __cdecl SudekiFixModInit(const SudekiFixApi* api);
```

返回 `FALSE` 时插件被卸载，它注册的回调和选项一并撤销。头文件是 [include/sudekifix_api.h](../include/sudekifix_api.h)（发布包里在 `SudekiFix\include\`），纯 C 接口，任何能生成 x86 DLL 的编译器都能用。`api` 指针在游戏运行期间一直有效，可以保存。

## 版本与兼容

| 修订（`SUDEKIFIX_API_REVISION`） | SudekiFix | 内容 |
|---|---|---|
| 1 | 0.1.0 起 | 日志、读 `[Settings]`、帧回调、替换导入表 |
| 2 | 0.10.0 起 | 游戏基址与 RVA、特征扫描、安全写内存、按键回调、屏幕文字、设置页选项、写 `[Settings]` |

`api_version` 是二进制接口版本，一直是 1，只有接口不再兼容时才会改；插件可以照旧检查 `api->api_version == SUDEKIFIX_API_VERSION`。（0.10.0 曾把它改成 2，检查它等于 1 的已发布插件——包括汉化的 zhcn.dll——因此拒绝加载，0.10.1 已改回。）新增功能只递增修订号。

字段只在结构体末尾追加。用第 2 版字段前用 `SUDEKIFIX_HAS(api, 字段)` 检查：旧版 SudekiFix 传来的结构体更短，`struct_size` 不够时宏返回假。按第 1 版编译的插件在新版里照常工作。

## 第 1 版

| 字段 | 说明 |
|---|---|
| `game_dir` / `mod_dir` | 游戏目录、本模组目录，带结尾 `\` |
| `log(fmt, ...)` | 写入 `SudekiFix.log`，前面会加时间 |
| `get_int(api, key, 默认)` / `get_string(...)` | 读本模组 `mod.ini` 的 `[Settings]` |
| `add_frame_callback(cb, user)` | 每帧 `Present` 之前调用，参数是 D3D9 设备 |
| `hook_import(dll, 函数, 新指针)` | 替换 `SUDEKI.exe` 导入表里的函数，返回原指针 |

## 第 2 版

### 地址

- `game_base`：`SUDEKI.exe` 的实际基址。游戏开了 ASLR，每次启动都不同。
- `game_address(rva)`：反汇编工具里看到的地址按 0x400000 为基址，减掉 0x400000 就是 RVA。例如 0x68c376 → `game_address(0x28c376)`。

### 特征扫描

`find_pattern("8B 0D ?? ?? ?? ?? 85 C9", after)` 在 `SUDEKI.exe` 映像的各节里找字节特征，`?` 或 `??` 匹配任意字节。`after` 为 `NULL` 从头找，否则从 `after` 之后找，用来遍历多个匹配。找不到返回 `NULL`。特征写错时日志里有提示。

只有一个 GOG 版本，直接用地址也行；特征的好处是能确认找到的确实是想改的那段代码，改错版本时不会写坏内存。

### 写内存

`write_memory(地址, 字节, 长度)` 临时解除写保护，写完恢复原保护并刷新指令缓存，代码段也能写。地址不在已提交内存时返回 `FALSE`。

### 按键

`add_key_callback(cb, user)`：`cb(key, down, user)`，`key` 是 Windows 虚拟键码（`VK_F11`、`'A'`、`VK_LBUTTON`），按下 `down = 1`，抬起 `down = 0`。每帧查询一次，只在游戏窗口在前台时报告；游戏照样收到这个键。

### 屏幕文字

`draw_text(api, slot, device, 文字, 样式)` 只在帧回调里调用。文字用 Windows 字体画，所以任何语言都能显示；字体取模组 `sudekifix_lang.ini` 的 `Font`，与字幕相同。`slot` 区分同一插件的多段文字；空文字释放该段的贴图。样式 `SudekiFixTextStyle` 的位置和大小都按屏幕的比例：

| 字段 | 说明 |
|---|---|
| `struct_size` | `sizeof(SudekiFixTextStyle)` |
| `size` | 字高占屏幕高度的比例，如 `1.0f / 32` |
| `top` / `bottom` | 第一行顶端；`bottom` 非 0 时改为最后一行底端 |
| `width` | 超过这个宽度就换行，如 `0.8f` |
| `alpha` | 0–255 |

文字水平居中。贴图只在文字、大小或分辨率变化时重画。

### 设置页选项

在 `SudekiFixModInit` 里调用 `add_option(api, &选项)`。有插件加了选项时，游戏 OPTIONS → Sudeki-Fix Options 的最后多一行 **Mod Options**，进去就是所有插件的选项。左右键改值，F3 看说明，F4 恢复默认，返回时保存到该模组 `mod.ini` 的 `[Settings]`，然后调用 `changed(新值, user)`。

| 字段 | 说明 |
|---|---|
| `key` | `[Settings]` 里的键名 |
| `name` / `info` | 行名、F3 说明（`info` 可为 `NULL`） |
| `min` / `max` / `step` | 可选值：`min`、`min + step` …… `max`，到头会循环 |
| `default_value` | F4 恢复的值 |
| `labels` | `NULL` 时显示数字；否则每个可选值一个文字 |
| `changed` / `user` | 值改动并保存后的回调，可为 `NULL` |

字符串会被复制，传局部变量也可以。行名可以用 `sudekifix_lang.ini` 之外的任何语言，按插件自己的需要选择。

`set_int(api, key, 值)` 把整数写进本模组的 `[Settings]`，比如快捷键切换后记住状态。

## 示例

[examples/clock_plugin](../examples/clock_plugin/) 在画面顶端显示时钟：两个设置页选项（开关、大小）、F11 切换并保存、屏幕文字、一次只读的特征扫描。`tools/build.ps1` 会编译它（`build\clock_plugin.dll`），用来确认头文件能被独立的 DLL 使用。安装：

```
SudekiFix\mods\Clock\clock_plugin.dll
SudekiFix\mods\Clock\mod.ini        （examples\clock_plugin\mod.ini）
```

单独编译（x86 开发者命令提示符）：

```
cl /nologo /LD /O2 /MT /utf-8 /I include examples\clock_plugin\clock_plugin.cpp /Fe:clock_plugin.dll user32.lib
```

## 注意

- 回调都在游戏的渲染线程里调用，不要在里面长时间阻塞。
- 写游戏内存前先用特征确认位置；SudekiFix 自己改的地址见 [TECHNICAL.md](TECHNICAL.md) 和 `src/game.hpp`，不要重复改。
- 插件只在 `[Mods] Enable=1` 且模组 `Enabled=1` 时加载，按 `Priority` 从低到高。
