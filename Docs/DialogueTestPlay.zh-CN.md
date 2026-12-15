# 试玩对白 · 不走流程，直接从某一句开始

只是开发时用的。想确认一段对白（和它驱动的事件）跑起来对不对，不用再从 sub-stage 一路走过去。

打包版本里这段代码不存在。

---

## 一、使用

### 两个入口

| 在哪 | 右键 | 效果 |
|---|---|---|
| 对白编辑器，任意节点 | **从这句开始试玩（只播对白）** | 直接从这句播 |
| 对白编辑器，任意节点 | **从这句开始试玩 · 走 BPLM 的事件「X」** | 调用当前地图 BPLM 的事件 X，但把它那次 Begin Dialogue 改成从这句开始 |
| BPLM「对白清点」窗口，任意一行 | **试玩：运行事件「X」** | 调用事件 X，从这一行自己的起始节点开始 |
| BPLM「对白清点」窗口，任意一行 | **试玩：只播这段对白** | 直接从这一行的起始节点播 |

### 两种方式的区别

| | 只播对白 | 走 BPLM 事件 |
|---|---|---|
| 对白节点上挂的事件 | 会跑 | 会跑 |
| 对白结束后 BPLM 接着做的事 | **不会跑** | 会跑 |
| 事件里对白之前的那些节点 | 不会跑 | 会跑 |
| 需要地图里有 BPLM | 不需要 | 需要 |

### 什么时候开始播

- **游戏没开**：自动按 Play，用工具栏当前选的 Stage / Sub。Hard Initiate 跑完 **2 秒后**开始试玩（让关卡自己的开场先走）
- **游戏开着**：直接在正在跑的游戏里开始

### 怎么取消

试玩设了以后，Play 旁边会多一个按钮：**「试玩中: … ✕」**。

- 点它 = 取消
- **换地图 = 自动取消**
- **关编辑器 = 自动取消**（只存在内存里，不写任何文件）
- 没取消的话，同一张图里每次 Play 都会再来一遍（方便改完再测）

### 限制

- **世界状态不会自己补齐。** 前面没播的对白设过的变量、挪过的 NPC、打过的勾都没发生。用 Sub-stage 把场景摆到大致位置
- 「事件 X」只能是**不带参数**的自定义事件 / 函数。带参数的不会出现在菜单里
- 对白编辑器的菜单只列**能走到这句**的事件（事件的起始节点顺着对白能到达你点的节点）
- 只管 PIE 进的第一张图。Open Level 之后、读档之后就不管了
- 正在播的对白优先级更高时，「只播对白」会播不出来（屏幕上会有红字）
- **玩家选项节点不能当起点**（Narrative 只能从 NPC 节点开始）。菜单里会是灰的，改点它前后的 NPC 台词
- 没有「忽略对白条件」的开关

### 只播了一句就停了？

后面节点的条件没过。屏幕上会有红字，写着停在哪个节点、是哪条条件挡的。两种情况：

| 条件 | 怎么办 |
|---|---|
| `Dialogue Started From ID`（问的是"这次对白从哪个入口进的"） | 已经自动处理：试玩会找到这句上游最近的入口，条件按那个入口回答。菜单的提示里会写当成从哪进来的 |
| `Cond_PlayedNode` 之类问"之前选过什么"的 | 处理不了，那个选择确实没发生过。从更前面的节点开始试玩，把那个选项自己选一遍 |

### 播到一半卡住不动？

节点上的事件要用一个还不存在的东西。屏幕上会有红字「试玩对白期间蓝图报错」，写着是哪个蓝图、缺什么。

实例（警局 `DialogueNode_NPC_46`「…不行。我得读完这个」，只播对白）：这句播完，后面的节点让 BPLM 重新打开合同 Note。
但 Note 是前面 Corvos 递合同时才创建的，这次没走到那，`NoteComp_0` 是空的 → 打不开 → 流程一直等 Note 关闭 → 卡住。

办法：从更前面开始（这里是走 `CorvosTalk` 事件），让那个东西先被创建出来。

想提前看一句后面挂了什么：

```
-run=VTGStoryGateAudit -Dialogue=<对白路径> -From=<完整节点 ID> -Depth=5
```

每个节点一行：台词、时长、`IF` 条件、`EVENT` 事件、`BOUND` 绑定事件、下一句。

游戏开着时从编辑器窗口点的试玩：焦点还在编辑器上，要先点回游戏画面才能按键翻下一句。

### 怎么确认它在工作

- 屏幕左上角：黄字 `试玩对白: …` = 开始了；红字 = 没播出来，或者马上会停，后面写了原因
- 日志里搜 `VTG DIALOGUE TEST`

---

## 二、维护

### 代码在哪

| 文件 | 管什么 |
|---|---|
| `Source/Vertigo/Public/VTGPIEStart.h` | `FVTGDialogueTest`：试玩请求本身 |
| `Source/Vertigo/Private/VTGDialogueTest.cpp` | 运行时：找对白、播、调 BPLM 事件、换起始节点 |
| `Source/Vertigo/Private/VTGLevelManagerBase.cpp` | `FireLevelReady` 末尾：2 秒后调 `RunAtLevelReady` |
| `Source/Vertigo/Private/Quests/VTGDialogueStartCondition.cpp` | 试玩时把起始节点换回真正的入口（`AliasEntry`） |
| `Source/VertigoEditor/Private/VTGDialogueTestEditor.cpp` | 对白节点右键菜单、工具栏按钮、清空时机 |
| `Source/VertigoEditor/Private/VTGDialogueRefs.cpp` | 对白清点窗口的右键菜单；`FRow::Events` |

### 只在编辑器里存在（正式流程不受影响）

| 保证 | 靠什么 |
|---|---|
| 打包版本里没有这段代码 | 全部包在 `WITH_EDITOR` 里。2026-12-14 编过一次游戏 target：`Vertigo.exe` 里搜不到 `VTG DIALOGUE TEST`，编辑器 DLL 里有 |
| 编辑器里没设试玩时，什么都不做 | 每个入口第一句都是 `if (!bArmed) return` |
| 设了试玩不会忘 | Play 旁边的「试玩中 ✕」；换地图、关编辑器自动清空；不写任何文件 |
| 换起始节点不会误伤正常流程 | 只改「对白类 + 原起始节点」都对得上的那一次调用；事件调用后 20 秒没等到就作废 |
| 不会影响存档 | 试玩不写任何存档数据。但试玩时游戏照常跑，**关卡自己的自动存档照常发生** |

唯一改到正式代码路径的两处，行为都没变：`UNarrativeComponent::BeginDialogue` 多拷了一份参数；
`UVTGDialogueStartCondition` 把一个表达式拆成了几行。

### 动了 forked Narrative 插件

`UNarrativeComponent::EditorPlayParamsHook`（`NarrativeComponent.h` / `.cpp`，只在编辑器构建里存在）。

`BeginDialogue` 开头会调它，让试玩把起始节点换掉。**升级插件会冲掉**，升级前先 diff。

对白编辑器的右键菜单**没有**改插件：是从外面 `ExtendMenu` 加的，节点的 `DialogueNode` 用反射读。
所以插件里图节点的类名（`DialogueGraphNode_NPC` / `_Player` / `_Root`）或 `DialogueNode` 这个属性名改了，菜单会静默消失。

### 自检（不开编辑器）

```
-run=VTGStoryGateAudit -Graph=<BPLM 路径> -Dialogues
```

每行末尾的 `test via:` 就是这次调用能走的事件；`(direct only)` = 只能直接播。
最后一行 `DIALOGUE TEST: N of M` 是汇总。

### 还没在编辑器里验证过的

- 两个右键菜单是否出现
- 工具栏「试玩中」按钮
- 对白真的播出来
- Freemove 对白走事件时的换起始节点（最不确定）

验证完请把这一节删掉。

---

## 三、原理

### 请求放在哪

一个静态的 `FVTGDialogueTest`，和工具栏的 Stage / Sub 选择（`FVTGPIEStart`）是邻居，但**不进设置文件**。

存的是对白类的**路径**而不是指针：对白蓝图一重编，类对象就换了。

### 为什么等到 Hard Initiate 之后 2 秒

Hard Initiate 把关卡摆好，然后关卡自己的开场（淡入、开场白）才开始。太早试玩会和它们抢。

数字只有一处：`FVTGDialogueTest::StartDelay`。游戏已经开着时不等，直接播。

### 「从哪个入口进的」怎么保持不变

`Dialogue Started From ID` 条件读的是这次对白的 StartFromID。从中间开始，StartFromID 就成了中间那个节点，
所有问入口的条件全不过，对白播一句就停。

所以试玩另外记一个 `EntryID`，条件问的时候拿它回答：

- 走 BPLM 事件：就是那个事件原本的起始节点
- 只播对白：这句上游**最近**的一个入口。入口的候选 = 这个对白里所有 `Dialogue Started From ID` 条件提到的 ID，加上当前地图 BPLM 调这个对白用的起始节点

### 换起始节点怎么做到的

走 BPLM 事件时，对白是 BPLM 自己的 Begin Dialogue 节点起的，试玩够不到那个引脚。

所以试玩先记下「这个对白类、原本从 A 开始的那次调用，改成从 B 开始」，再调事件。
Narrative 的 `BeginDialogue` 进来时钩子对上了就改，改一次就失效。

按「类 + 原起始节点」配对，是因为同一个对白资产常常被调很多次（黑市 37 处调用只有 3 个资产），只按类会改错。

### 一次 PIE 只跑一次

`bRanThisSession`：Play 时清零，跑过就置位。这样在游戏里回到同一张图不会又播一遍。
