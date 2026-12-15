# Demo / 正式版开关

一套内容，两种顺序。Demo 和正式版用同一批关卡、蓝图、对白，只靠一个开关 **Is Demo** 区分。

Demo 在 L4 黑市小巷结束：冲突 → Philip 追问旧案 → 壁画 → 凝视墙洞 → 切黑 → VERTIGO Logo → 愿望单。

## 开关在哪

| 场合 | 怎么设 |
|---|---|
| 打包 | Project Settings > Game > **VTG Edition** > 「这是 Demo」 |
| 编辑器里试 | Play 旁边的 **版本** 下拉（只影响这台机器，不改工程设置） |
| 命令行 | `-VTGDemo` / `-VTGFull` |
| 控制台 | `VTG.Demo 1` / `0` / `-1`（-1 = 跟工程设置） |

优先级：命令行 > 控制台（下拉设的就是它）> 工程设置。

它是"这是哪个版本"，不是进度：不进存档，不放 GameInstance。

## 差异放在哪（规矩）

**不要在 BPLM 里到处插 Is Demo 分支。** 差异只放在三个地方：

| 差异 | 放哪 | 怎么做 |
|---|---|---|
| 哪些东西 Demo 里没有 / 只有 Demo 有 | 摆件自己 | Details 面板 Demo 栏勾 **Gone In Demo** 或 **Demo Only** |
| 对白里走哪条路 | 对白节点 | 加条件 **Is Demo**（勾 Not = 只有正式版） |
| Demo 结尾 | 对白事件 / 蓝图节点 | **VTG Play Demo Ending** / `Play Demo Ending` |

BPLM 里确实要分的地方，用蓝图节点 `Is Demo`。全项目目前只有一处（见下）。

### Gone In Demo / Demo Only

- 五个 Smart 父蓝图自带这两个勾：`BPA_0SmartTrigger`、`BPA_SmartProp`、`BPA_StageBlockingVolume`、`BP_0CameraLockPoint`、`BP_0ISXInteractiveCollision`。
- 其他任何 actor（普通 mesh、NPC）：在 Actor > Tags 里加 `GoneInDemo` 或 `DemoOnly`，效果一样。
- 每次进图（正常进、读档、检查点复活）都在 Hard Initiate **之前**删掉不属于这个版本的 actor，不进存档。
- 注意：BPLM 里如果有变量指着被删的 actor，用之前要 Is Valid。

## 黑市现在的接法

| 位置 | 改了什么 | Demo | 正式版 |
|---|---|---|---|
| 小巷对白 NPC_208（冲突的最后一句，开闸/狗链两条路都到这） | 加事件 VTG Play Freemove Dialogue (Demo) | 接着播旧案追问（`L4_BlackMarket_Freemove` NPC_6）；播完之前壁画不出互动提示 | 不播；仍由出小巷的 trigger 播 |
| 小巷对白「不看」选项 | 加条件 Is Demo (Not) | 没有这个选项 | 照旧 |
| 小巷对白 NPC_81（播 `NLS_L4Hole`） | 加事件 VTG Play Demo Ending（End） | 这句结束时切黑 | 照旧接 Philip 打断 |
| `BPLM_BlackMarket` > `L4_AlleyBowerbirdISXVer` | `Ready to Leave the Alley` 前加 Is Demo 分支 | 不开小巷出口、不存 `ReadyToLeaveAlley` 检查点 | 照旧 |

壁画是怎么锁的：事件上的 **Hold Back Actor (BPLM variable)** 填了 `L4_ISXColo_AlleyBowerbird_0`。对白在播、排队、等续播期间，那个 actor 整体没有碰撞；对白播完或被作废（走太远、等太久）就恢复，所以不会锁死。这个字段别的对白也能用。

Demo 里最后一个检查点是 `ConflictEnded`，所以结尾回主菜单后点 Continue 会回到冲突刚结束。

BPLM 里加的节点气泡注释以 `[VTG Edition]` 开头，搜这个能找到。

## 结尾画面

`Play Demo Ending` 那一帧：切黑 + 暂停游戏（画面、演出、游戏内声音一起停）→ Logo → 按钮（愿望单 / 回主菜单）。按钮出来之前玩家什么都按不了。

全部在 Project Settings > Game > VTG Edition > Demo Ending：

- 时间：切黑到 Logo、Logo 淡入、Logo 到按钮、按钮淡入
- Logo 图（留空 = 文字 VERTIGO 顶着）、Logo 宽度
- 切黑声音、Logo 声音
- 愿望单地址（留空时按钮点了没反应，日志有警告）
- 按钮文字（中/英）

## 还没做的

- **Demo 专用的墙洞演出**：现在用的还是正式版的 `NLS_L4Hole`。新 sequence 做好后，在小巷对白里复制 NPC_81，新节点加条件 Is Demo、换 sequence、带上 VTG Play Demo Ending；原 NPC_81 加条件 Is Demo (Not) 并删掉它上面的 Demo Ending 事件。
- **通行权限**：教会旧址、药店、未完成互动还没勾 Gone In Demo；Demo 专用挡路 volume 还没摆。
- **Cook 清单**：`Config/DemoReleaseMaps.txt` 和 `MapsToCook` 还是 15 张图到 L6，见 `Docs/DemoRelease.md`。
- L6 结尾的 `DemoEnd` 信息页还在（Demo 走不到那）。

## 检查

```
UnrealEditor-Cmd.exe Vertigo.uproject -run=VTGEdition
```

只读，确认上面表里的每一项都还在。加 `-Apply` 会把缺的补上（可重复跑，备份在 `Scripts/Edition/Backup/`）。对白节点被重排、改名后它会报错并且什么都不改。

代码：`Source/Vertigo/Public/Story/VTGEdition.h`、`Source/VertigoEditor/Private/VTGEditionCommandlet.cpp`。
