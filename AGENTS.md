# Sudeki-Fix 维护入口

《Sudeki》现代化补丁（dinput8 代理）。开始前先读 [README](README.md) 与 [技术说明](docs/TECHNICAL.md)。

- 与汉化解耦：本仓库不含翻译内容，自带的英文字幕除外。汉化在 https://github.com/jyh9521/Sudeki-CN ，作为 `SudekiFix\mods\zh-CN` 模组加载。
- 不改游戏原文件，只改导入表和虚表（D3D9、DirectInput、游戏的 OPTIONS 菜单类）；新增游戏地址写进 `src/game.hpp` 并在 `docs/TECHNICAL.md` 记录依据，能用代码特征核对的要加进 `kSignatures`（只影响菜单的放 `kMenuSignatures`，只影响手柄与图标的放 `kPadSignatures`，只影响 Alt+F4 的放 `kQuitSignatures`）。
- 构建：`tools/build.ps1`（MSVC x86，`/W4 /WX`）；离线检查：`build\host.exe build\dinput8.dll`、`build\keymap_test.exe`、`build\menu_test.exe <SUDEKI.exe 路径>`、`build\pad_test.exe <SUDEKI.exe 路径>`、`build\quit_test.exe <SUDEKI.exe 路径>`、`build\render_test.exe <SUDEKI.exe 路径>`、`build\quicksave_test.exe <SUDEKI.exe 路径>`、`build\camera_test.exe <SUDEKI.exe 路径>`、`build\subtitles_test.exe <SUDEKI.exe 路径>`。自动化不启动游戏，游戏内验收由人工完成并记录在 `docs/`。
- 插件接口 `include/sudekifix_api.h` 改动要保持二进制兼容：只在结构体末尾追加字段，并递增 `SUDEKIFIX_API_VERSION`。
- 提交只用 jyh9521 身份；有修改并通过离线检查就推送到 https://github.com/jyh9521/Sudeki-Fix 。
