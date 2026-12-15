# 终端 Info 页

按 TAB 打开终端，默认停在 **Info > Quest**。有没读的新邮件时，还是直接进邮件。

| 选项 | 内容 |
|---|---|
| Quest | 原来的任务页，原样搬过来 |
| Character | 空着，只有一句 No Character. |
| Tutorial | 左边教程标题，右边内容。多页教程接着往下排 |

操作：鼠标点；W/S 或上下换选项；D 进教程列表，A 退回来；PageUp/PageDown 或手柄右摇杆滚正文。Q/E 仍然是换大页。

## 让一张教程出现在 Tutorial 里

`DT_Tutorials` 那一行勾 **进教程菜单 / In Manual**（默认不勾）。只对大卡片有效，小提示不列。

文字不用再写一遍，直接读 `DT_InfoPages` / `DT_InfoPageLines`。

默认只列**玩家看过的**。"看过"跟着存档走，New Game 会清空。
想改成勾了就全列：Project Settings > VTG Tutorials > **教程菜单也列没看过的**。

## 改排版

打开 `WB_TabWidget_Quest`（名字没改，内容已经是 Info 页）。

- 左边菜单：`InfoMenu`。三个右侧面板：`SectionQuest` / `SectionCharacter` / `SectionTutorial`。
- Character 以后的内容放进 `SectionCharacter`，把 `CharacterEmpty` 删掉。
- 字分三级：左菜单最大最粗（全大写，在 Designer 里调），教程标题列表中等，右边说明最小。后两级的字号在 `VTGTerminalInfoPage.cpp` 开头。
- 选中的颜色在 Class Defaults > Terminal Info。
- `Menu…`、`Section…`、`Tutorial…` 这些名字代码在用，别改名。
- 按钮的 Is Focusable 保持不勾，勾了 Q/E 会失灵。
- 要藏任务就藏 `SectionQuest`，别直接藏任务日志：No Quest. 是看日志的显隐决定出不出来的。

## 字体

终端、教程、Info Page 和 Action HUD 用 **Archivo**，中文自动用 Noto Sans 补。字体在 `/Game/Fonts/Archivo`。

- 武器盘和右下角 Switch 那行还是 Noto。对白、暂停菜单等其他界面也没动。
- 在这些界面里加新文字，选 `Archivo-…_Font`，别直接选没有 `_Font` 的那个。
- 行高在字体资产的 Ascend / Descend Overridden 里调（现在 16 / -5）；改了会影响所有这些界面。
- Info Page 的大标题贴着分隔线，位置在 `WBP_InfoInGame` 的 `InfoTitleBox`。

## 给维护的人

- 代码：`VTGTerminalInfoPage`；按键从 `VTGTerminalWidget` 转过来。
- 大页序号没变，Info 还是 1。TAB 的默认页在 `BP_Player_Sa` 的 Open Inventory（Active Tab Index = 1）。
- 检查：`-run=VTGAlleyRepair -TerminalInfo -VerifyOnly`；跑一遍真终端用 `-TerminalInfo -Runtime`，加 `-Preview -AllowCommandletRendering` 会截图到 `Scripts/TerminalInfo`。
- 字体检查：`-run=VTGAlleyRepair -ArchivoUI -VerifyOnly`；去掉 `-VerifyOnly` 会把漏掉的 Noto 换成 Archivo。代码里统一用 `VTGUIFont::Get`。
