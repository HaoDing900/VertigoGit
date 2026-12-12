# 教程系统

一句话：**教程 = `DT_Tutorials` 表里的一行。关卡里摆一个 `VTG Tutorial Director`，BPLM 把它 Open 了才会跑。**

> 第一次用？先看 [傻瓜上手](Tutorials.QuickStart.zh-CN.md)。

## 三样东西

| 东西 | 在哪 | 干什么 |
| --- | --- | --- |
| 教程表 | `/Game/Widget/InfoPage/DT_Tutorials` | 一行一条教程。行名就是教程 id |
| 开关 | 关卡里摆的 actor `VTG Tutorial Director`（C++ `AVTGTutorialDirector`，`Source/Vertigo/Public/UI/VTGTutorial.h`） | 打开后：排队、等屏幕空了再弹、自己监听几个战斗时刻。没摆、没打开 = 这一关什么教程都不弹 |
| 看过的记录 | C++ `UVTGTutorialSubsystem` | 只管"看过了"和几个静态蓝图节点，自己不跑任何东西 |
| 两种显示 | 小提示：C++ 搭的，不需要资产；大卡片：借 `WBP_InfoInGame` | 小提示不暂停；卡片暂停 |

## 怎么在一关里打开

1. 把 **VTG Tutorial Director** 拖进关卡（Place Actors 里搜）。一关一个。
2. BPLM 里：`Get Tutorial Director` → `Open`。**放在 Hard Initiate 里**，这样读检查点也会打开（OnStageBegin 读档时不跑）。
3. 想中途停：`Close`（清掉排队、收掉小提示；已经开着的卡片不动）。
4. 换关卡、重开关卡：actor 被销毁，自动关掉。打开状态不存档，每次靠 BPLM 重新 Open。
5. 想限制这一关只出某几条：在 Director 的 **本关教程 Allowed Tutorials** 里填行名。空着 = 全部都可以。

没打开时调 `Show Tutorial` 会返回 false，Output Log 里有一行 `[VTGTutorial] ... ignored` 说明原因。

## 小提示长什么样

照 N3Overlay 里 Action 风格的侧边对白（`SideDialogueContainer`）做，但**是单独搭的**，改 N3Overlay 不会影响它：

- 底图 `/Game/2DArt/UI/Merc_Line`：上下两条水银线，中间左黑右透明的渐变。注意 `Narrative/.../AstroneliPrototype/` 下面有一张同名的，中间是全透明的，别用错。
- 字：NotoSansSC Regular 20（比对白小两号），白 85%，黑描边 2（= `DT_RichText_NarrativeDialogue` 的 Default 行）。
- 位置：屏幕左边，离左边缘 24px，在从上往下 62% 的高度。
- 字太长：超过 560px 自动换行，底图跟着往下长。显示时间至少是 2.5 秒加每个字 0.07 秒。三行以上就该改成卡片。
- 键帽图标高 72px（贴图自带很多透明边；比右下角按键列的 60 大一两号）。
- 参数都在 `VTGTutorial.cpp` 顶上的 `VTGTutorial` 命名空间里。

**按键图标宽度是 0 的坑**：CommonInput 查回来的图标笔刷尺寸是 0×32，直接用就什么都画不出来。所有显示按键图标的地方（HUD、小提示、提示页）都先调 `UVTGInfoInGamePage::FixKeyBrushSize`。排查用控制台 `VTG.KeyIcons`。

## 表里每一列

| 列 | 意思 |
| --- | --- |
| 形式 Style | **Hint** 小提示（角落一行字，不暂停）/ **Card** 大卡片（暂停） |
| 提示文字、按键动作、固定按键 | 只有 Hint 用。按键读玩家当前绑定 |
| 显示秒数 | Hint 最多显示几秒，游戏暂停时不算 |
| 按了就消失 | 勾上：玩家按了那个键，提示 0.6 秒后消失 |
| 卡片页 Card Page | 只有 Card 用。填 `DT_InfoPages` 的行名。**卡片的标题、正文、按键行都写在 Info Page 那两张表里**，跟其他提示页一样 |
| （卡片插图） | 卡片的图写在 `DT_InfoPages` 那一行：**插图 Picture** + **插图宽度**（默认 300，最大 460）。有图时图在右边、正文和按键行变窄；高度按图比例，最高 330 |
| 小图、小图高度 | 只有 Hint 用。小提示左边加一张图，高度默认 120，宽度按图比例 |
| 自动触发 | Director 打开期间自己等这个时刻。见下一节 |
| 接在后面 After | 只有自动触发选"接在另一条后面"时出现：填另一条的行名，那一条弹过并关掉以后开始算延迟 |
| 延迟 Delay | 触发以后等几秒（游戏时间）再排队。只管自动触发，直接调 Show Tutorial 不等 |
| 进教程菜单 | 以后 TAB 里的 Combat Manual 只列"看过的 + 勾了这个的" |

## 自动触发

| 选项 | 什么时候 |
| --- | --- |
| 第一次有敌人出现 | 有敌人（带 EnemyIdentity 组件：Leech、人类、蛋）醒着、活着、没藏着、没在钻出来，且离 Sa 不超过 **2000**。谁让它出现的都算（对话、关卡、Encounter） |
| 接在另一条后面 | 填的那一条看过了、而且不在屏幕上、不在排队 |
| 第一次进战斗 | Sa 身上的 InCombat 第一次变真 |
| 第一次拿到武器 | 拥有的武器多于拳头（捡起锤子 = 调了 `EquipMeleeWeapon`） |
| 第一次遇到带壳敌人 | 有带壳（`IsArmored`）的敌人醒着、没藏着、没在钻出来，且离 Sa 不超过 **1500**（Project Settings > VTG Tutorials 里改） |
| 第一次漏电（任意 / Leashed / Raw） | AuxPump 开始漏电 |
| 第一次完美闪避 | 完美闪避成功 |

同一个触发可以挂好几行，按表里的顺序排队。想要固定先后，用"接在另一条后面"串起来。

**每一条什么时候弹、等几秒，单独记在 [TutorialTiming.zh-CN.md](TutorialTiming.zh-CN.md)**（会常改）。

## 什么时候真的弹出来

调用只是**排队**。打开的 Director 每 0.1 秒看一次，屏幕空了才弹：

- 没暂停、没有 Info Page 开着、没在 Narrative 对话里、没有 Level Sequence 在播、有玩家 pawn；
- 小提示一次只显示一条，后面的排队；
- 卡片不等小提示，直接盖上（先把小提示收掉）。

所以**对话中途调用也没关系**，会等对话结束。对话节点里也可以加 Event **VTG Show Tutorial**。

## 看过了

- **只存一样东西**：每条教程一个 `PersistentInt`，key 是 `Tutorial.<行名>`，跟着存档走。New Game 自动清空。
- 看过的不会再弹（除非调用时勾 `Even If Seen`）。
- 弹出那一刻才记"看过"，只调用不算。
- 注意：死了读检查点，如果检查点存在教程之前，教程会再弹一次。

## 蓝图节点

| 节点 | 用途 |
| --- | --- |
| Get Tutorial Director | 拿到这一关的 Director（没摆 = 空） |
| Open / Close / Is Open | 开、关、查 |
| Show Tutorial (Id, Even If Seen) | 弹一条。返回 false = 没打开 / 不在本关名单 / 看过了 / 没这行 |
| Hide Tutorial Hint (Id) | 现在就收掉小提示（Id 留空 = 不管哪条都收） |
| Has Seen Tutorial (Id) | 看过没 |
| Get Seen Manual Tutorials | 给以后的菜单页用 |
| Reset Tutorial Seen (Id) | 测试用，Id 留空 = 全部忘掉 |

控制台：`VTG.Tutorial Combo`（不管看没看过，强行弹）、`VTG.Tutorial reset`（全部忘掉）、`VTG.Tutorial open`（打开本关 Director；没摆就临时生成一个，测试用）、`VTG.Tutorial seen Punch`（当作看过，跳过它、后面接着的开始计时）、`VTG.Tutorials 0`（关掉全部教程）。第一场战斗的三张卡片由 `Scripts/Tutorials/fight_cards.py` 建（之前的 `split_punch_kick.py` 已被它取代）。

## 现在表里有的

全部是自动触发。Director 打开以后不用再接别的线：

| 行 | 形式 | 自动触发 |
| --- | --- | --- |
| Punch | Card → `Tutorial.Punch` | 第一次有敌人出现，等 3 秒 |
| Kick | Card → `Tutorial.Kick` | 接在 Punch 后面，等 2 秒 |
| Charge | Card → `Tutorial.Charge` | 接在 Kick 后面，等 4 秒 |
| Hammer | Hint | 第一次拿到武器 |
| ArmorStance | Card → `Tutorial.ArmorStance` | 第一次遇到带壳敌人 |
| AuxPump | Card → `Tutorial.AuxPump` | 第一次漏电·Leashed |

文字现在是英文原文，中文要在本地化面板里补。

**文字必须照实际系统写**（2026-12-11 核对过）：右键是踢，没有格挡；完美闪避=敌人那一下快打到时闪；AuxPump 靠打中和完美闪避充能，漏电时完美闪避放电（扣架势），闪避躲掉的那一下会电到出手的人。改了战斗系统，记得回来对一遍这几张表。

改文字：直接在编辑器里改表格；或者改 `Scripts/Tutorials/rewrite_wording.py` 再跑，它会**覆盖**里面列出的那几行（其他行不动）。

## L1StorageA

要摆 Director 并在 BPLM 的 Hard Initiate 里 Open（**现在还没摆**）。另外**敌人摆放要满足下面这些，教程才会在对的时候出现**：

- 带壳 Leech 要等捡到锤子后才出来（种子 + 捡锤子时 `Wake Enemies`）。如果它一开始就醒着，且离 Sa 不到 15 米，卡片会提前弹。
- Leech 开场 sequence 播放期间不会弹教程，播完才弹。
- 每个 `BP_LeechWall` 都要填 Encounter（现在那一面是空的）。

## 还没做

- TAB 里的 Combat Manual 页面（数据已经能用 `Get Seen Manual Tutorials` 拿到）。
- "卡住了再提醒一次"（比如 AuxPump 满了很久没用）。
- 重建表的脚本：`Scripts/Tutorials/seed_tutorials.py`（只补缺的行，不会覆盖你改过的），之后再跑 `rewrite_wording.py` 换成现在的文字。
