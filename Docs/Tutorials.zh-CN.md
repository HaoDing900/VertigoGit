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
| 后续页 More Pages | 只有 Card 用。同一张卡片的第 2、3…页，按顺序填 `DT_InfoPages` 的行名。空着 = 一页。见「多页卡片」 |
| 对白中也弹 Show During Dialogue | 勾上：对白进行中也弹，不等对白结束。同时不守卡片间隔。见「对白里弹教程」 |
| 不守卡片间隔 Ignore Card Gap | 只有 Card 用。勾上：不管上一张卡片刚关多久，轮到就弹 |
| 每次都弹 Show Every Time | 勾上：看过了也照弹（只管 Show Tutorial 调用；自动触发仍然只有一次） |
| （卡片插图） | 卡片的图写在 `DT_InfoPages` 那一行：**插图 Picture** + **插图宽度**（默认 300，最大 460）。有图时图在右边、正文和按键行变窄；高度按图比例，最高 330 |
| 小图、小图高度 | 只有 Hint 用。小提示左边加一张图，高度默认 120，宽度按图比例 |
| 自动触发 | Director 打开期间自己等这个时刻。见下一节 |
| 接在后面 After | 只有自动触发选"接在另一条后面"时出现：填另一条的行名，那一条弹过并关掉以后开始算延迟 |
| 延迟 Delay | 触发以后等几秒（游戏时间）再排队。只管自动触发，直接调 Show Tutorial 不等 |
| 进教程菜单 | 终端 Info > Tutorial 会列出来，默认只列看过的。见 [TerminalInfo](TerminalInfo.zh-CN.md) |

**战斗教程的插图**：贴图在 `/Game/2DArt/UI/Tutorial/T_Tut_*`，哪张图配哪一行、多宽，只看表里那一行。

- 换图：在内容浏览器里对贴图右键 Reimport With New File，表不用动。整批重来用 `Scripts/Tutorials/pictures.py`（只写图和尺寸四列，其余格子核对不变）。只换一张：先设环境变量 `VTG_TUT_PICTURE=T_Tut_Pill`（贴图名，多张用逗号隔开）再跑。
- 英文正文长的卡片（Stance、ArmorStance、AuxPump、AuxPump.Leashed）要用竖的窄图；图一宽，字就会压到 Continue 按钮。换图或改字后用英文看一遍。
- 吃药教程第一页 `Tutorial.Apartment.Story` 用 `T_Tut_Pill`（用户给的 Sa 的图，裁掉了两侧空背景；原图留在 `Scripts/Tutorials/pictures/10_pill_full.png`，不进 git）。
- 序章的 AuxPump 卡不能用带 Leashed/Raw 区别的图。
- `Tutorial.AuxPump.Leashed` 用 `T_Tut_PumpLeashed`，截自用户 2026-12-16 的试玩录像（Leashed 完美闪避放电）。源画面小，偏糊，有更清楚的录像可以直接换。
- `T_Tut_Hearts`、`T_Tut_PumpCharged` 是 2026-12-16 按新的充能条和闪光重拍的。
- 代码里取图一律走 `UVTGInfoInGamePage::LoadPicture`：编辑器里贴图刚加载时是正方形占位图，直接读尺寸会把图压扁。

## 自动触发

| 选项 | 什么时候 |
| --- | --- |
| 第一次有敌人出现 | 有敌人（带 EnemyIdentity 组件：Leech、人类、蛋）醒着、活着、没藏着、没在钻出来，且离 Sa 不超过 **2000**。谁让它出现的都算（对话、关卡、Encounter） |
| 接在另一条后面 | 填的那一条看过了、而且不在屏幕上、不在排队 |
| 第一次进战斗 | Sa 身上的 InCombat 第一次变真 |
| 第一次拿到武器 | 拥有的武器多于拳头（捡起锤子 = 调了 `EquipMeleeWeapon`） |
| 第一次遇到带壳敌人 | 有带壳（`IsArmored`）的敌人醒着、没藏着、没在钻出来，且离 Sa 不超过 **1500**（Project Settings > VTG Tutorials 里改） |
| 第一次漏电（任意） | AuxPump 开始漏电 |
| 第一次漏电·序章 | 同上，但这张图是序章（BPLM 勾了 **Always Leashed Here**，见下） |
| 第一次漏电·Leashed / Raw | 同上，序章之后才算，按当时的药效分 |
| 第一次敌人格挡 | 离 Sa 2000 以内有敌人举手格挡（只有人类敌人会） |
| 第一次完美闪避 | 完美闪避成功 |

同一个触发可以挂好几行，按表里的顺序排队。想要固定先后，用"接在另一条后面"串起来。

**每一条什么时候弹、等几秒，单独记在 [TutorialTiming.zh-CN.md](TutorialTiming.zh-CN.md)**（会常改）。

## 什么时候真的弹出来

调用只是**排队**。打开的 Director 每 0.1 秒看一次，屏幕空了才弹：

- 没暂停、没有 Info Page 开着、没在 Narrative 对话里、没有 Level Sequence 在播、有玩家 pawn；
- 小提示一次只显示一条，后面的排队；
- 卡片不等小提示，直接盖上（先把小提示收掉）。
- **两张卡片之间至少隔 20 秒**（从上一张关掉算，游戏时间，Project Settings > VTG Tutorials > 卡片最短间隔）。没到时间的卡片先等，排在它后面的小提示照常出。勾了「不守卡片间隔」或在对白中弹的卡片不等。

所以**对话中途调用也没关系**，默认会等对话结束。要它在对白里当场弹，看下一节。

## 对白里弹教程

对话节点加 Event **VTG Show Tutorial**，填 Tutorial Id，再选 **时机 Timing**：

| 时机 | 什么时候弹 |
| --- | --- |
| 跟教程表 Follow Row（默认） | 看那一行的「对白中也弹」：勾了就现在弹，没勾等对白结束 |
| 现在就弹 Now | 这一句一开始就弹，对白暂停 |
| **选项出现时弹 When Replies Appear** | 等这句说完、玩家的选项出来那一刻再弹。**要在玩家做选择前解释选项，用这个**，挂在选项前面那一句 NPC 台词上。之后没出选项的话，等对白结束再弹 |
| 对白结束后弹 After Dialogue | 等整段对白结束（不管表里勾没勾） |

卡片在对白上面时：

- 游戏暂停，所以台词计时、镜头、语音都停着；关掉卡片后接着走。
- 鼠标和键盘只给卡片，点不到后面的选项。
- 关掉后，鼠标和焦点回到卡片打开前的样子，选项可以接着点（Project Settings > VTG Info Pages > 关闭后恢复输入）。
- 卡片比对白 UI 高一层（Project Settings > VTG Tutorials > 卡片层级，默认 500）。
- 弹出晚一帧：让对白 UI 先把焦点拿好，卡片再接过去，关掉时才还得回去。

蓝图里对应的节点是 **Show Tutorial In Dialogue**（多一个 Timing 引脚）。不在对白里时，四种时机都等于普通的 Show Tutorial。

**出问题先关总开关**：Project Settings > VTG Tutorials > **允许对白中弹教程**。关掉后一律等对白结束，和以前一样。

## 多页卡片

「后续页」填了，就是一张能翻页的卡片：只暂停一次，只算一条教程。

- 按钮在最后一页之前写「下一页 / Next」（跟语言走，不用填），最后一页才是那一页自己的「关闭按钮」文字。
- 第 2 页起，按钮右边多一个「上一页 / Back」。右下角是页码「1 / 3」。
- 也能用方向键左右、A/D、手柄十字键、LB/RB 翻。回车 / 手柄 A 永远是「下一页」。
- 只有最后一页能关。
- 每一页就是 `DT_InfoPages` 的一行，可以有自己的插图和按键行。
- 蓝图直接开：**Show Info Pages**（给一串行名）。

开关都在 **Project Settings > VTG Info Pages**，对所有卡片生效：

| 开关 | 默认 | 意思 |
| --- | --- | --- |
| 按钮锁 Button Lock Seconds | 0.3 | 刚打开、刚翻页后，确认按钮这么久点了没反应。防连按攻击把卡片秒关、防连按把几页一口气翻完。0 = 不锁 |
| 允许往回翻 Allow Page Back | 开 | 关掉 = 没有上一页按钮，方向键左也不动 |
| 显示页码 Show Page Counter | 开 | |
| 按键翻页 Page With Keys | 开 | 关掉 = 只能点按钮 |
| 关闭淡出 Close Fade Seconds | 0.15 | 最后一页确认后淡出这么久才消失，期间按键被卡片吃掉，不会漏到后面的对白选项上。0 = 立刻消失 |
| 关闭后恢复输入 Restore Input After Close | 只在对白中恢复 | 不恢复 = 永远切回游戏操作（以前的做法）；总是恢复 = 任何时候都回到打开前 |

**卡片的点击现在归 C++ 管**：`WBP_InfoInGame` 图里 Button_151 的 On Clicked 在运行时被摘掉了（它不管第几页都直接关）。图里的 Event Destruct 还在跑，解除暂停和切回游戏操作仍然是它做的。`Button_151` 和 `CanvasPanel_25` 仍然不能重建。

自检：`-run=VTGAlleyRepair -InfoPagingRuntime`（翻页、按钮锁、各个开关、对白中弹 / 不弹、选项出现时弹、鼠标还回去）。它用的是手搭的世界，**没有真的对白 UI**，所以真游戏里还要点一遍。

## 看过了

- **只存一样东西**：每条教程一个 `PersistentInt`，key 是 `Tutorial.<行名>`，跟着存档走。New Game 自动清空。
- 看过的不会再弹（除非调用时勾 `Even If Seen`，或者那一行勾了「每次都弹」）。
- 弹出那一刻才记"看过"，只调用不算。
- 注意：死了读检查点，如果检查点存在教程之前，教程会再弹一次。

## 蓝图节点

| 节点 | 用途 |
| --- | --- |
| Get Tutorial Director | 拿到这一关的 Director（没摆 = 空） |
| Open / Close / Is Open | 开、关、查 |
| Show Tutorial (Id, Even If Seen) | 弹一条。返回 false = 没打开 / 不在本关名单 / 看过了 / 没这行 |
| Show Tutorial In Dialogue (Id, Timing, Even If Seen) | 同上，多说一句对白进行中怎么办 |
| Hide Tutorial Hint (Id) | 现在就收掉小提示（Id 留空 = 不管哪条都收） |
| Has Seen Tutorial (Id) | 看过没 |
| Get Seen Manual Tutorials | 看过的 + 勾了「进教程菜单」的。终端用的是 Get Manual Tutorials，它还认项目设置里的"全列"开关 |
| Reset Tutorial Seen (Id) | 测试用，Id 留空 = 全部忘掉 |

控制台：`VTG.Tutorial Attack`（不管看没看过，强行弹；卡片仍守卡片间隔）、`VTG.Tutorial now LeashOrRaw`（对白进行中也立刻弹，用来试卡片盖在对白上）、`VTG.Tutorial reset`（全部忘掉）、`VTG.Tutorial open`（打开本关 Director；没摆就临时生成一个，测试用）、`VTG.Tutorial seen Attack`（当作看过，跳过它、后面接着的开始计时）、`VTG.Tutorials 0`（关掉全部教程）。第一场战斗的 Attack 卡片 + 三条小提示由 `Scripts/Tutorials/attack_card.py` 建（取代了 `fight_cards.py` 的三张卡片和更早的 `split_punch_kick.py`）。

## 现在表里有的

写着触发条件的都是自动的，Director 打开以后不用再接别的线：

| 行 | 形式 | 自动触发 |
| --- | --- | --- |
| Attack | Card，两页：`Tutorial.Attack`（连招）→ `Tutorial.Stance`（失衡） | 第一次有敌人出现，等 3 秒 |
| Punch | Hint | 接在 Attack 后面，等 2 秒 |
| Kick | Hint | 接在 Punch 后面，等 1.5 秒 |
| Dodge | Hint，直接说清楚完美闪避是什么、会回血 | 接在 Kick 后面，等 1.5 秒 |
| Charge | Hint | 接在 Dodge 后面，等 1.5 秒 |
| Hammer | Hint | 无。L1StorageA 的 BPLM 手动调 |
| ArmorStance | Card → `Tutorial.ArmorStance`，只讲破甲（行名沿用旧的） | 第一次遇到带壳敌人 |
| AuxPump | Card → `Tutorial.AuxPump`，**序章版，不能提 Leashed / Raw（剧透）** | 第一次漏电·序章 |
| AuxPumpLeashed | Card → `Tutorial.AuxPump.Leashed` | 第一次漏电·Leashed |
| AuxPumpRaw | Card → `Tutorial.AuxPump.Raw` | 第一次漏电·Raw |
| Guard | Hint | 第一次敌人格挡。实际第一次会在 L2 街上 |
| LeashOrRaw | Card，两页：`Tutorial.Apartment.Story` → `Tutorial.Apartment.Combat`，勾了「对白中也弹」 | 无。要从对白调（见下） |
| EarlyEnding | Hint，左边带「!」小图 `T_UI_Warning`，勾了「对白中也弹」，显示 10 秒 | 无。警察局签合同对白调（见下） |

### 哪些图有 Director

L1StorageA、L2Bar、L2_StreetOutsideBar、警察局、SaApartment、L_SewerUnderApartment、BlackMarketStreet。除了警察局只放 EarlyEnding，名单都空着（= 全部允许）。
L2Bar、L2 街、下水道、黑市街的 Director 和 BPLM 接线由 `-run=VTGAlleyRepair -TutorialLevels` 建，`-VerifyOnly` 只检查，`-Runtime` 测序章开关和三张 AuxPump 卡各自什么时候弹。

### 序章固定 Leashed

L1StorageA、L2Bar、L2 街的 BPLM 在 Class Defaults 勾了 **Always Leashed Here (prologue)**。每次进图（读档也算）都把 GameInstance 的 `Leashed?` 写成 true；Director 也看它来决定用序章版的 AuxPump 卡。别的图不要勾，会盖掉玩家的选择。

### 批量改文字和中文

`Docs/TutorialText/TutorialText.xlsx`：所有教程文字、中文、形式、页数、时机。黄色格子可以改。先关编辑器，然后：

```
"G:/Epic/UE_5.3/Engine/Binaries/ThirdParty/Python3/Win64/python.exe" Scripts/TutorialText/tutorial_text.py export
"G:/Epic/UE_5.3/Engine/Binaries/ThirdParty/Python3/Win64/python.exe" Scripts/TutorialText/tutorial_text.py import <文件.xlsx> [--check]
```

英文写回三张表，中文写进翻译表并编译语言文件。导出之后又在编辑器里改过的同一条会报冲突、什么都不写。`Scripts/Tutorials/` 里的旧脚本（包括 `combat_polish.py`）会写回它们自己的旧文字，**不要再跑**。

### EarlyEnding（有些选择会提前结局）

起因：很多玩家在警察局拒签、看完 alt ending 回到主菜单，以为游戏就到这了。

- 形式：小提示（不暂停、不挡选项操作），左边一个琥珀色三角「!」（`/Game/2DArt/UI/T_UI_Warning`，高 80）。
- 弹的时机：`L3PoliceStation_Still` 的 **NPC_147**（「继续读 / 签署 / 拒绝」三个选项挂的那一句）上有 **VTG Show Tutorial**，Id = `EarlyEnding`，时机 = 选项出现时弹。
- 只弹一次（选「继续读」绕回来、读检查点回来都不会再弹）。
- 警察局地图里摆了 `VTG_TutorialDirector`，本关教程只填了 `EarlyEnding`；`BPLM_PoliceStation` 的 Hard Initiate 第一步就 Open。
- 怎么建的：`Scripts/EarlyEndingHint/install.py`（导入图标、表行、对白事件、Director；图标是 `make_warning_icon.ps1` 画的）+ `-run=VTGAlleyRepair -PoliceEarlyEnding`（BPLM 接线，`-VerifyOnly` 只检查）。`verify.py` 从磁盘读回来核对。
- 改文字、秒数、图标大小：都在 `DT_Tutorials` 的 `EarlyEnding` 行。最早做成过暂停的大卡片，已换掉，`DT_InfoPages` 里那一行也删了。
- 没在真游戏里点过。

### LeashOrRaw（吃不吃药）

卡片和表行是 `Scripts/Tutorials/leash_raw_card.py` 建的。SaApartment 里的三处接线是 `-run=VTGAlleyRepair -AptPillTutorial` 接的（`-VerifyOnly` 只检查不改，`-Dump` 只打印吃药那段对白的结构）：

1. `SaApartment` 地图里有一个 **VTG_TutorialDirector**，摆在 BPLM 旁边。「本关教程」空着 = 全部允许。
2. `BPLM_SaApartment` 的 HardInitiate：事件 → Director 有效？→ `Open` → 原来的 stage Switch。放在 Switch 前面，所以每个 stage、读检查点都会打开。Director 被删了也不会卡住关卡初始化。
3. 对白 `L3_SaApartmentD1` 的 **`NPC_22`**（拿着药、没有台词、后面挂「吃 / 不吃」两个选项的那一句）上有 Event VTG Show Tutorial：`LeashOrRaw`，Timing = 选项出现时弹。

吃药那段的形状（`BPLM_SaApartment` 的 TakeMedicine? 从 `NPC_80` 开始）：`NPC_80 → … → NPC_88 → NPC_22 →（吃 / 不吃）→ 几句台词 →（确认 / 反悔）`，确认落到 `NPC_91`（Set Leashed）或 `NPC_103`（Set Raw），反悔回到 `NPC_88`。所以反悔会再经过 `NPC_22`，但卡片看过了不会再弹。

2026-12-15 在 `SaApartment` 的 `L3Apt_Day1Morning` 里实跑过（中英文）：两个选项出来时弹，盖在对白上，两页翻得动，关掉后选项还在。走到水池按 F 和用鼠标 / 键盘真点选项没试，是脚本直接调 BPLM 的 `TakeMedicine?` 和按钮点击。

公寓专用的两页，文字都在 `DT_InfoPages`，**现在是占位文字，等用户改**：第一页 `Tutorial.Apartment.Story` 写 Leashed / Raw 在剧情里的作用；第二页 `Tutorial.Apartment.Combat` 只点一下战斗里也不同（Leashed 满血、靠闪避；Raw 血少、靠进攻）。建卡脚本重跑不会覆盖改过的文字和开关。

这张卡只弹一次。想每天早上选的时候都弹，勾那一行的「每次都弹」。

改了表的列以后：这个文件夹里更早的脚本（`attack_card.py` 等）不认识新加的四列，重跑会把它们改写的那几行的新列清回默认。

文字现在是英文原文，中文要在本地化面板里补。

**文字必须照实际系统写**（2026-12-11 核对过）：右键是踢，没有格挡；完美闪避=敌人那一下快打到时闪；AuxPump 靠打中和完美闪避充能，漏电时完美闪避放电（扣架势），闪避躲掉的那一下会电到出手的人。改了战斗系统，记得回来对一遍这几张表。

改文字：直接在编辑器里改表格；或者改 `Scripts/Tutorials/rewrite_wording.py` 再跑，它会**覆盖**里面列出的那几行（其他行不动）。

## L1StorageA

Director 已摆，BPLM 在 `Init_Stage_A_Sub2` 里 Open（Hard Initiate 调它）。**敌人摆放要满足下面这些，教程才会在对的时候出现**：

- 带壳 Leech 要等捡到锤子后才出来（种子 + 捡锤子时 `Wake Enemies`）。如果它一开始就醒着，且离 Sa 不到 15 米，卡片会提前弹。
- Leech 开场 sequence 播放期间不会弹教程，播完才弹。
- 每个 `BP_LeechWall` 都要填 Encounter（现在那一面是空的）。

## 还没做

- "卡住了再提醒一次"（比如 AuxPump 满了很久没用）。
- 重建表的脚本：`Scripts/Tutorials/seed_tutorials.py`（只补缺的行，不会覆盖你改过的），之后再跑 `rewrite_wording.py` 换成现在的文字。
