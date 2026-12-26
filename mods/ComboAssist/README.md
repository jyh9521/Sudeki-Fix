# 连招辅助（Combo Assist）

[English](README.en.md)

让近战连招的按键判定更宽松，不改伤害、招式和出招速度：

- 连招按键稍早一点也算按准（默认 150 毫秒以内）。原版会把它当成乱按，第三下变成失败招式。快速乱按仍然失败。
- 按键提示只在按键真正有效时闪光。
- 终结技、翻滚、受击快结束时按下的攻击不会丢，动作结束后立即出招。

## 安装

需要 GOG 英文版《Sudeki》和 SudekiFix 0.10.1 以上。从[发布页](https://github.com/jyh9521/Sudeki-Fix/releases/tag/ComboAssist-v1.0)下载 `ComboAssist-1.0.zip`，解压到游戏目录（与 `SUDEKI.exe` 同级）。

卸载：删除 `SudekiFix\mods\ComboAssist` 文件夹。

## 设置

三项都能在 OPTIONS → Sudeki-Fix Options → Mod Options 里单独调整。`mod.ini` 里还能改乱按的判定间隔，`Enabled=0` 关闭整个模组。

## 状态

1.0 通过了离线检查（用游戏自己的连招代码验证），装着全部官方模组做过通关测试，可以通关；没有逐项核对每种情况。遇到问题请到 [Issues](https://github.com/jyh9521/Sudeki-Fix/issues) 反馈，并附上 `SudekiFix\SudekiFix.log`。

原理和依据见 [docs/COMBOS.md](../../docs/COMBOS.md)。
