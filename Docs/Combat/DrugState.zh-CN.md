# RAW / LEASHED：锈掉的心

Sa 每天早上选择吃不吃药。吃了是 **LEASHED**，没吃是 **RAW**。

RAW 下她的辅助心脏运转不良，血条右边两颗心**锈掉**：图标换成锈的那张，而且那部分血量容量不可用。
LEASHED 不扣任何东西。

这篇只讲**药效对血量做了什么**。AuxPump 充能和放电是另一套，见 [AuxPump.zh-CN.md](AuxPump.zh-CN.md)。

## 一句话结构

```
GameInstance 的 Leashed?            ← 起床演出写它，这里只读
   ↓ （每帧比对，变了才动）
ApplyDrugState()
   ├─ MaxHealth_Normal = authored × (8 − 锈心数) / 8
   └─ Health 压到新上限以下
   ↓
心条画 8 颗，右边两颗用锈贴图、永远不填
```

**整个惩罚只靠一个数：`MaxHealth_Normal`。**
项目里每一条回血路径本来就停在它那里——蓝图的 `UpdateHealthByItem`、完美闪避的 `HealForPerfectDodge`、
`VTGFistWindComponent` 的战斗外自动回满。所以把它压低就够了，那三处**一行都没改**，也不知道这套存在。

## 当前数值

```
-run=VTGDrugState -Inspect
```

会打出 authored 上限、每颗心多少血、RAW 的上限和损失。**这里不抄数**（[为什么](../CombatLevelNote.md#48-生成表靠约定发现东西不靠名单)）。

## 旋钮在哪

`BP_Player_Sa` → 组件 `VTGPlayerPresentation` → Class Defaults → **Combat | Drug State**：

| 参数 | 含义 |
|---|---|
| `RawRustyHearts` | RAW 锈掉几颗心。改成 1 或 0 立刻生效，不用编译 |
| `bRawHealthPenalty` | 关掉 = RAW 不扣血，其余照常 |
| `LeashedFlagName` | GameInstance 上那个 bool 的名字，默认 `Leashed?` |

锈的贴图在 **HUD** 分组的 `HeartRusty`，C++ 默认指向 `UI_SaHealth_Rust`，不填也能跑。

当前生效值去 [Registry.generated.md](Registry.generated.md) 第 1 节看。

## 为什么是每帧 clamp，不是在该扣的时候扣

能把血顶到上限之上的时刻**顺序不归我们管**：

- 读档的**最后一步**是裸写 `Health`，`VTGSaveCoordinator` 那一行没有任何 clamp；
- 战斗外回血跑在它自己的定时器上；
- `Leashed?` 由哪张图的 BPLM 写、什么时候写，是那张图的事，完全可能晚于第一场战斗。

这三个谁都可能落在上限降下来之后，而且各需要一个补丁。
改成每帧 clamp，代价是对**这一帧本来就要读给心条用的两个数**做一次比较，
换来的是这个顺序问题不再存在，而不是被回答三遍。

它执行的也不是新规矩，是 [规矩 3](../CombatLevelNote.md#3-回血不能超过-maxhealth_normal)。

## 为什么心条拿到的是 authored 上限

`UVTGPlayerHearts` 画 8 颗，`GetHeartFill = Health / MaxHealth × 8 − Index`。
如果把**压低后**的上限喂给它，75 血 ÷ 75 上限 × 8 = 8 颗全满 —— 看起来什么都没少。

所以组件喂的是 `GetBaseMaxHealth()`（authored 的那个），
外加 `RustyCount`，让右边两颗换成锈贴图当底。一颗心永远是同样大的一块，
锈掉的那两颗读起来才是「容量被拿走了」而不是「整条变短了」。

## 边界情况

- **锈心数不会叠加。** authored 上限只在第一次 `ApplyDrugState` 时捕获一次。
  每次重读的话，第二个 RAW 的早上会从 75 再砍四分之一变成 56。
- **退出 RAW 不白送血。** 上限还回去，当前血量原样不动。
- **GameInstance 上没有 `Leashed?`** （手搭的测试世界、单独打开一张图）→ 按 LEASHED 算。
  回退必须是「不扣东西」的那一边，否则一个变量没接上会表现成血条有 bug。
- **`Leashed?` 中途变化**一帧内就生效，边沿触发。起床演出、读档、切图、你在 PIE 里手改，走的是同一条路。
- **没有血量上限提升系统。** 真要加（剧情里升血上限），authored 上限的捕获逻辑得先改，
  否则会把升上去的血压回来。

- **序章固定 LEASHED。** L1StorageA、L2Bar、L2 街的 BPLM 勾了 `Always Leashed Here`，每次进图（含读档）把 `Leashed?` 写成 true。

## 存档

药效状态本身不存——`Leashed?` 在 GameInstance 上，存档已经自动快照它（`CaptureGameInstanceValues`）。
`MaxHealth_Normal` 不进存档，每次 `ApplyDrugState` 重算。

**战斗内资源（以后的 AuxPump 充能）千万别放这两个地方**，放上去会自动被存、而且没人会提醒你：

- `UVTGPlayerProgressComponent` —— 它上面每一个 `SaveGame` 属性都被整体序列化，它的注释就是在邀请你加；
- GameInstance 的蓝图变量 —— `CaptureValueProperties` 是通杀式抓取。

放 `VTGPlayerPresentationComponent` 上，存档系统从来不读它。
这条有回归钉着（见下），不是靠记性。

## 编辑器里切 RAW / LEASHED 测试

**Vertigo 菜单 → Drug State (combat test)**，三选一：

| 选项 | 控制台 | 效果 |
|---|---|---|
| Follow the save (Leashed?) — 默认 | `VTG.DrugOverride -1` | 照 GameInstance 的 `Leashed?` |
| Force LEASHED | `VTG.DrugOverride 1` | 强制吃过药 |
| Force RAW | `VTG.DrugOverride 0` | 强制没吃药 |

- **只改战斗读到的值**（`IsLeashed()`），**从不写 `Leashed?`**。存档里还是真实的选择；
  剧情蓝图自己读 `Leashed?` 的地方也不受影响。
- 下一帧生效，战斗中切也行：锈心、血上限、充能清零，和真的换药走同一条路。
- **不记忆**：每次开编辑器都回到「跟随存档」。开着覆盖时屏幕上有一行橙字 `DRUG OVERRIDE: ...`。
- **Standalone 是另一个进程，菜单管不到**，在游戏里按 `~` 输控制台命令。
- 发布版（Shipping）里这个变量不存在，`GetDrugOverride()` 永远返回 -1。

## 工具与回归

```
-run=VTGDrugState            # Inspect + Tests
-run=VTGDrugState -Inspect   # 只读：旋钮、每颗心多少血、RAW 损失多少
-run=VTGDrugState -Tests     # 临时游戏世界里跑真实的药效切换
```

只读，没有 `-Apply`——惩罚整个住在 C++ 旋钮里，没有要写进资产的东西。

**断言条数会随改动增长，所以这里不写数字**，跑一次看 `failures=0`。

覆盖的东西：LEASHED 不动上限、RAW 按比例压低、血量跟着降、
锈心数不叠加、退 RAW 不回血、penalty 关掉就不扣、缺 `Leashed?` 当吃过药、
**读档后那一下越界的血在下一帧被压回来**、
测试开关（强制 RAW / LEASHED 都生效且**不写 `Leashed?`**、非法值不算覆盖、清掉后跟回存档）、
以及两条存档守卫：`UVTGPlayerProgressComponent` 的 `SaveGame` 属性集合必须正好是已知那四个，
`UVTGPlayerPresentationComponent` 必须一个都没有。

期望值全部从 authored 上限和 `RawRustyHearts` 推出来，不写死，所以调旋钮不会把回归变成假警报。
`Leashed?` 这个名字也在测里——改了 GameInstance 上的变量名，这里会炸，而不是惩罚悄悄不生效。

**没有进游戏试玩。**

## 改了什么

C++（`Source/Vertigo`）：

- `Combat/VTGCombatPresentation.h/.cpp` —
  `UVTGPlayerHearts` 加 `Rusty` 贴图和 `RustyCount`，`NativePaint` 右边几颗换底图；
  `UVTGPlayerPresentationComponent` 加 Drug State 那三个旋钮、四个查询、`ApplyDrugState()`、
  `ClampHealthToMax()`、`UpdateDrugState()`（在 tick 里，**本地控制器判断之前**——能存多少血是 gameplay 不是 HUD）；
  `VTG.DrugOverride` 控制台变量和 `GetDrugOverride()`，覆盖时屏幕提示。

`Source/VertigoEditor`：

- `VTGDrugStateCommandlet.h/.cpp` — 新增，只读 + 回归。
- `VTGSaveDevMenu.h/.cpp/.inl` — Vertigo 菜单加 Drug State 三个单选，及其回归（`-run=VTGAlleyRepair -SaveDevMenu`）。

**蓝图一处没改，资产一个没动。**
