# Sudeki-Fix 维护入口

《Sudeki》现代化补丁（dinput8 代理）。开始前先读 [README](README.md) 与 [技术说明](docs/TECHNICAL.md)。

- 与汉化解耦：本仓库不含翻译内容，自带的英文字幕除外。汉化在 https://github.com/jyh9521/Sudeki-CN ，作为 `SudekiFix\mods\zh-CN` 模组加载。
- 不改游戏原文件，只改导入表和虚表（D3D9、DirectInput、游戏的 OPTIONS 菜单类）；新增游戏地址写进 `src/game.hpp` 并在 `docs/TECHNICAL.md` 记录依据，能用代码特征核对的要加进 `kSignatures`（只影响菜单的放 `kMenuSignatures`，只影响手柄与图标的放 `kPadSignatures`，只影响 Alt+F4 的放 `kQuitSignatures`）。
- 构建：`tools/build.ps1`（MSVC x86，`/W4 /WX`）；离线检查：`build\host.exe build\dinput8.dll`、`build\keymap_test.exe`、`build\menu_test.exe <SUDEKI.exe 路径>`、`build\pad_test.exe <SUDEKI.exe 路径>`、`build\quit_test.exe <SUDEKI.exe 路径>`、`build\render_test.exe <SUDEKI.exe 路径>`、`build\mainloop_test.exe <SUDEKI.exe 路径>`、`build\camera_test.exe <SUDEKI.exe 路径>`、`build\aim_test.exe <SUDEKI.exe 路径>`、`build\recovery_test.exe <SUDEKI.exe 路径>`、`build\subtitles_test.exe <SUDEKI.exe 路径>`、`build\combo_test.exe <SUDEKI.exe 路径>`、`build\skillaim_test.exe <SUDEKI.exe 路径>`、`build\walk_test.exe <SUDEKI.exe 路径>`、`build\lockon_test.exe <SUDEKI.exe 路径>`、`build\companion_test.exe <SUDEKI.exe 路径>`、`build\baf_test.exe <游戏目录>`、`build\mods_test.exe`、`build\brightness_test.exe`（环境变量 `BRIGHTNESS_TEST_SAMPLES` 设 4 或 8 可测多重采样）、`python tools\sudeki-modtool\tests\test_modtool.py <游戏目录>`。自动化不启动游戏，游戏内验收由人工完成并记录在 `docs/`。
- 插件接口 `include/sudekifix_api.h` 改动要保持二进制兼容：只在结构体末尾追加字段，并递增 `SUDEKIFIX_API_REVISION`；`SUDEKIFIX_API_VERSION` 必须保持 1（已发布的插件如汉化的 zhcn.dll 检查它等于 1，0.10.0 改成 2 后汉化插件拒绝加载）；说明写在 `docs/PLUGINS.md`。
- `mods/ComboAssist` 是随仓库维护的插件模组，独立于补丁本体打包（`tools/package-combo.ps1`）；它用到的游戏地址和依据写在 `docs/COMBOS.md`。
- `mods/SkillAim` 同样单独打包（`tools/package-skillaim.ps1`），地址和依据写在 `docs/SKILLAIM.md`。
- `mods/LockOn` 同样单独打包（`tools/package-lockon.ps1`），地址和依据写在 `docs/LOCKON.md`。
- `mods/CompanionSkills` 同样单独打包（`tools/package-companions.ps1`），地址和依据写在 `docs/COMPANIONSKILLS.md`。
- `mods/WalkSpeed` 同样独立打包（`tools/package-walk.ps1`），地址和依据写在 `docs/WALKSPEED.md`。
- 官方模组都放 `mods/<名称>/`，各带 `README.md` 和 `README.en.md`；单独发布，标签 `<名称>-v<版本>`，发布时用 `gh release create --latest=false`，“最新版本”只留给 SudekiFix 本体（标签 `v<版本>`）。新增或更新模组时同步两份首页 README 的官方模组表。
- `README.md`（中文）与 `README.en.md`（英文，面向 PCGamingWiki 和 GOG 的玩家）内容保持一致，改一份就同步另一份。
- 资源格式的结论写进 `docs/FORMATS.md`，标明已确认还是推断；模组工具 `tools/sudeki-modtool` 的用法写在 `docs/MODDING.md`。
- 提交只用 jyh9521 身份；有修改并通过离线检查就推送到 https://github.com/jyh9521/Sudeki-Fix 。
