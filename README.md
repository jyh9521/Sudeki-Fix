# SudekiFix

《Sudeki》（GOG 版，2005 年 PC 版）的现代化补丁。它是一个 `dinput8.dll` 代理，不修改游戏的任何原文件，删掉就能恢复原版。

## 功能

| 功能 | 说明 |
|---|---|
| 无边框窗口 | 默认模式，铺满主显示器，也可选普通窗口或独占全屏 |
| 任意分辨率 | 默认跟随桌面分辨率，也可以指定渲染分辨率，画面会缩放到窗口大小 |
| 抗锯齿 | 2× / 4× / 8× MSAA；显卡不支持时自动关闭 |
| 各向异性过滤 | 最高 16×，按显卡能力取上限 |
| 垂直同步与帧率上限 | 默认 60 帧，因为原版在高帧率下镜头和物理会出问题 |
| 语音速度修复 | 相当于加了 `-relax_audio_cap` 启动参数 |
| 按键映射 | 在 `SudekiFix.ini` 的 `[KeyMap]` 里写 `实际按键=游戏按键`，可以互换、禁用按键，鼠标键和键盘键也能互相映射 |
| 模组加载 | `SudekiFix\mods\<名称>\` 中的文件按原路径替换游戏文件；模组可以附带插件 DLL |

计划中：在游戏自带的 OPTIONS 菜单里加入以上设置项；Hor+ 宽屏视野、UI 按原比例显示。

## 安装

把压缩包内容解压到游戏目录（与 `SUDEKI.exe` 同级），得到：

```
dinput8.dll
SudekiFix\SudekiFix.ini
SudekiFix\mods\
```

正常从 GOG Galaxy 或 `SUDEKI.exe` 启动即可。设置在 `SudekiFix\SudekiFix.ini`，日志写到 `SudekiFix\SudekiFix.log`（游戏目录不可写时写到 `%LOCALAPPDATA%\SudekiFix\`）。

卸载：删除 `dinput8.dll` 和 `SudekiFix` 文件夹。

## 模组

每个子文件夹是一个模组，里面的文件按游戏目录的结构摆放。例如 `mods\zh-CN\Fonts.baf` 会代替游戏的 `Fonts.baf`。`mod.ini` 可以设置启用、优先级和插件，见 `SudekiFix\mods\README.txt`。插件接口在 [include/sudekifix_api.h](include/sudekifix_api.h)。

简体中文汉化就是这样一个模组：[Sudeki-CN](https://github.com/jyh9521/Sudeki-CN)。

## 构建

需要 Visual Studio 2022 生成工具（x86 MSVC）。

```powershell
powershell -ExecutionPolicy Bypass -File tools/build.ps1     # build\dinput8.dll 与自检程序
build\host.exe build\dinput8.dll                             # 离线检查代理转发
powershell -ExecutionPolicy Bypass -File tools/package.ps1   # dist\SudekiFix-<版本>.zip
```

## 兼容性

只支持 GOG 英文版 `SUDEKI.exe`（sha256 `8ceb1d3cf667ad906f13252cb5bdf762eb018ebbecb8bffeb92f3b27b0dfbb94`）。启动时会核对代码特征，不匹配就只做 dinput8 转发，不打任何补丁，并在日志里说明。

## 许可

[MIT](LICENSE)。
