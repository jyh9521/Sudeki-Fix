# 移动速度（Walk Speed）

[English](README.en.md)

不在战斗中时走路和跑步更快，战斗中保持原版：

- 默认是原版的 150%，可以在 100% 到 200% 之间调整，改了立即生效。
- 整个队伍一起加快，同伴跟得上。动画同步加快，脚步不会打滑。
- 战斗、对话、剧情、攀爬、推东西、开箱子等动作保持原速。

## 安装

需要 GOG 英文版《Sudeki》和 SudekiFix 0.10.1 以上。从[发布页](https://github.com/jyh9521/Sudeki-Fix/releases/tag/WalkSpeed-v1.0)下载 `WalkSpeed-1.0.zip`，解压到游戏目录（与 `SUDEKI.exe` 同级）。

卸载：删除 `SudekiFix\mods\WalkSpeed` 文件夹。

## 设置

OPTIONS → Sudeki-Fix Options → Mod Options 里的“非战斗移动速度”（英文界面是 Walk Speed Out of Combat）。也可以改 `mod.ini` 的 `Speed`，`Enabled=0` 关闭整个模组。

## 状态

1.0 通过了离线检查，装着全部官方模组做过通关测试，可以通关；没有逐项核对每种情况。遇到问题请到 [Issues](https://github.com/jyh9521/Sudeki-Fix/issues) 反馈，写明地点和速度设置，并附上 `SudekiFix\SudekiFix.log`。

原理和依据见 [docs/WALKSPEED.md](../../docs/WALKSPEED.md)。
