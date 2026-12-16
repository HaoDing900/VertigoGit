# Freemove 对白（Play Freemove Dialogue）

边走边听的对白。跟着玩家走，不跟着 trigger 走；被打断不会丢，也不限制玩家速度。

只管用 `Play Freemove Dialogue` 节点播的对白。其他对白（`Begin Dialogue`）行为完全不变。

## 用法

BPLM 里把 `Begin Dialogue` 换成 `Play Freemove Dialogue`：

| 引脚 | 填什么 |
|---|---|
| Dialogue | 对白资产 |
| Start From ID | 起始节点。留空 = 从头 |
| Resume If Interrupted | 被打断后接着说。**默认开**。"这个点过了就不该再播"的对白把它关掉 |
| Priority（高级） | 默认 10 |

## 它做了什么

**1. 停留才听全（要在对白里标）**
在"短版最后一句"的节点上加事件 `VTG Freemove: Short Version Ends Here`。
对白说完这一句就停。玩家在附近（默认 800 厘米内）待够时间（默认 2 秒），才接着说后面的；走出范围，后面的就不说了。
不加这个事件 = 整段一口气播完。事件上可以改 Stay Seconds / Stay Radius。

**1b. 按键才继续（同一个事件上的勾，默认关）**
勾上 `Require Button`：短版说完后不看停留，改成在屏幕下方出一个按键提示，玩家按了才接着说。
提示在这些时候消失，后面的就不说了：超过 Prompt Seconds（默认 8 秒）、走出 Stay Radius。
战斗、别的对白、便签、过场期间提示先藏起来，结束后如果还没超时会再出现。
同一时间只会有一个提示。玩家按了之后就是普通 freemove，被打断照常续播。
用的是独立按键，不是交互键，所以旁边有可交互物也不会抢。

**2. 两段之间留空白**
一段结束后至少隔一会儿才开下一段。正在播时最多留 1 段排队，再来新的就丢掉旧的、留新的。

**3. 走远作废**
排队的、等续播的，玩家离开那个位置太远就不播了。
排队的按触发位置算，等续播的按被打断时的位置算。

**4. 被打断分情况**

| 被打断时 | 结果 |
|---|---|
| 还在第一句 | 空闲后从头重说 |
| 中间 | 空闲后先说一句过渡句（如果配了），再从被打断的那句接上 |
| 已经是最后一句 | 算了，不续 |

**5. 被过场打断就算了**
过场一开始：正在播的 freemove 立刻停掉，排队的、等续播的、等按键的全部作废，过场结束后也不会回来。
"过场" = 玩家输入被锁（`Sa_LockInput`）的同时，有一个不循环的 Level Sequence 在播。
循环的布景 sequence、不锁输入的小动画不算。

**6. 样式自动设（对所有对白生效，不只是这个节点）**
每段对白开播时自动设样式，不用再连 Set Dialogue Style：

| 对白 | 样式 |
|---|---|
| 用 `Play Freemove Dialogue` 播的 | freemove 样式（默认 `Action`），不管资产上怎么勾 |
| 资产上勾了 **Free Movement** 的 | freemove 样式 |
| 没勾的 | 普通样式（默认 `Story`） |
| 节点里手动设了样式的（比如 `Cine`） | 手动的生效，它在自动设之后才跑 |

Free Movement 在对白蓝图 Class Defaults 的最上面，一个带底色的大开关。
固定镜头关卡同一套规则。战斗中也照这套规则设；想让战斗中不动样式，去设置页勾"战斗中不动样式"（默认关）。
用 `Play Freemove Dialogue` 播的对白结束、被打断、短版停下时，还会切回开播前的样式。
旧的手连 Set Dialogue Style 节点不用删，留着不碍事。

检查勾选和手连样式有没有对不上的（只读）：

```
UnrealEditor-Cmd.exe Vertigo.uproject -run=VTGStoryGateAudit -StyleAudit=/Game/Narrative/Dialogues
```

"空闲" = 没暂停、没有对白、没有提示页、不在战斗、玩家输入没被锁（便签、过场、读邮件都会锁输入）。

## 所有数字在一处

Project Settings → Game → **VTG Freemove Dialogue**（存在 `Config/DefaultGame.ini`）：

- 两段之间的间隔、最多排队几段、排队开播前的停顿
- 走远作废的距离
- 续播前的停顿、续播最多等多久、最多续播几次
- 过渡句对白 + 过渡句节点
- 继续键（键盘 / 手柄）
- Freemove 对白样式、普通对白样式、开播时自动设样式、战斗中不动样式

继续键换成别的键时，先确认那个键没被游戏别的功能占用；这个系统只读按键，不会拦住它。
键盘默认 R。R 已有的用途：死亡画面重试（只在死后）、`IMC_Shooter_May1` 的 `IA_Reload`（`PC_Game_VTG` 引用了它）。

提示的样子是 C++ 里搭的（`ShowPrompt`），屏幕下方居中：按键图标 + 文字。
- 字：NotoSansSC Regular 20、黑描边 2（和教程提示那一行一样）。
- 图标高 46（和右下角按键列、跳过过场提示一样）。
- 图标来源：先查 `Content/UI/ControllerData/` 里的按键表（`ControllerData_PC_Keyboard` 等）；
  查不到就按键名找 `Content/Inventory/InventoryXBased/UMG/Textures/Controls/PC/T_<键名>_Key_Dark`；
  再没有就显示 `[键名]`。手柄图标在同级的 `Controls/Gamepad/`。
- 文字原文是 `Continue`（`VTGFreemove` / `ContinuePrompt`），中文"继续对话"在本地化面板里改。

默认值看那个页面，这里不抄。

**过渡句**默认没配。要用：建一个对白（或在 `Base_Freemove` 里）放几句独立的"刚说到哪了"，
每句后面不要再接别的句子，把这几个节点 ID 填进"过渡句节点"，每次随机挑一句。

## 注意

- **续播的那一句会重播它的节点事件。** freemove 的句子上不要挂只能发生一次的事件（给东西、推任务、销毁 actor），放到 trigger 那一侧。
- **按键才继续的短版必须能独立成立。** 关键信息不要放在按键之后；一条街上别放太多。
- **`Short Version Ends Here` 必须是 End 时机**（默认就是，别改成 Start），后面必须还有 NPC 句子。
- 短版停下时，Narrative 会记一次"这段对白播完了"（`PlayedDialogue`）。拿它做条件的话要知道这一点。
- 换地图什么都不带过去，也不进存档。
- 换阶段、进过场前想清空：`Clear Pending Freemove Dialogues`。

## 调试

- `VTG.Freemove`：打印正在播 / 排队 / 等续播 / 等玩家停留的对白，离各自位置多远，画面是否空闲，间隔是否已过。
- `VTG.Freemove clear`：清空队列。
- 丢弃和作废都会在 Output Log 里打一行 `[VTGFreemove] dropped ...`。

## 现在谁在用

- `BPLM_BlackMarket`：六个 freemove 节点全换了（七个事件，DrugCase1/2 共用一个节点）。
- 还没有任何对白加 `Short Version Ends Here`，过渡句也没配。
- 限速：`L4_BlackMarket_Freemove` 里把 `Unused_NoRunning!SlowDownWalk`（现已废弃，设了也没效果） 设成 true 的那个节点已改成 false，节点没删，
  在 `L2_Street_NPC_DialogueNode_NPC_0` 的节点事件最后；要恢复就重新勾上。其他 freemove 资产本来就不开限速。

其他关卡还是旧的 `Begin Dialogue`。要换：

```
UnrealEditor-Cmd.exe Vertigo.uproject -run=VTGStoryGateAudit -UseFreemoveNode=/Game/.../BPLM_Xxx
```

只换"资产名里带 Freemove"的 `Begin Dialogue`，其余列出来不动；可以重复跑。

代码：`Source/Vertigo/Public/Story/VTGFreemoveDialogue.h`。
