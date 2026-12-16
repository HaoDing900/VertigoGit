# AuxPump：充能与漏电

Sa 的辅助心脏在打得好的时候会积蓄电荷。满了就开始**漏电**，等着被花掉。

**不加任何按键，不加任何攻击动画。** 玩家什么都不用管，打和闪就会充。

药效（RAW / LEASHED）看 [DrugState.zh-CN.md](DrugState.zh-CN.md)，那是另一半。

## 一句话结构

```
打中了                          → NoteAttackLanded()  ← PlayMeleeHitFeedback 里，唯一入口
完美闪避拿到奖励                 → AddAuxPumpCharge()  ← TryPerfectDodge 的 payout 上
   ↓
充满 MaxCharge → BeginLeakage()
   ├─ 播 DT_CombatStateCues 的 AuxPumpLeakage（Kept：要停的时候一起停）
   └─ 广播 OnElectricalLeakageReady(bLeashed, bFirstThisSession)
   ↓
漏电中，三件事谁先到算谁：
   ├─ RAW 的下一次命中      → TriggerElectricalDischarge()  ← ChargeForAttack 里
   ├─ LEASHED 的下一次完美闪避 → TriggerElectricalDischarge()  ← TryPerfectDodge 的 payout 上
   └─ Grace 秒后按衰减速度往下掉（RAW: LeakageDecayPerSecond，LEASHED: LeashedLeakageDecayPerSecond） → 掉到 0 → EndLeakage()，广播 Lost
另外：漏电中每次闪避躲掉的一击 → TryLeakageArc()，蹭掉出手的人一点架势，不花电
```

## 充能从哪来

**只有两个来源**，而且两个都复用了已经存在的去重，没有新建管道。

| 事件 | 挂在哪 | 为什么是这里 |
|---|---|---|
| 打中 | `PlayMeleeHitFeedback` 里那一个 `NoteAttackLanded()` | 这是 Sa 所有近战命中的**唯一**汇合点——拳、踢、锤、蓄力全走它，敌人不走。它只在真打到人时才会走到，自带 Targets 列表，所以**一刀扫三个人也只算一次** |
| 完美闪避 | `TryPerfectDodge` 的 payout 分支 | `bPerfectDodgePaid` 已经保证一次闪避只结算一次，充能直接继承那个保险——毒气按 `GasTickInterval` 周期发伤害也刷不到 |

**打空不充能。** `PlayMeleeHitFeedback` 在 Targets 为空时就返回了。

**一次攻击只充一次，不是一个伤害窗口一次。** 一个 montage 可以挂不止一个 `Notify_Damage`，
每一个都会走到 `DealPunchDmg`、因此都会走到这里（[规矩 17](../CombatLevelNote.md#17-攻击的伤害由组件转发)）。
去重的 key 是 `UVTGCombatComponent::GetAttackInstanceId()`——同一次挥击的 montage 实例 id。

### 蓄力算重击

`IsHeavyHit()`（连招树的收尾技）**或** `IsChargeAttack()` 都按 `HeavyHitCharge` 算。

**没有去动 `IsHeavyHit` 本身。** 它同时还管着敌人能不能被打断（[规矩 18](../CombatLevelNote.md#18-敌人能不能被打断表格的格子--montage-的窗口)）、
打击音效挑哪个、收尾技落地的额外镜头震。把蓄力塞进它会把那三样一起静默改掉。

## 漏电状态

| | |
|---|---|
| 进入 | 充满 `MaxCharge` 的那一刻，**一次** |
| 表现 | `DT_CombatStateCues` 的 `AuxPumpLeakage` 行，用 `PlayStateCueKept` 播 |
| 退出 | **放电（花掉）**、衰减到 0、死亡、战斗结束、换药效、`bAuxPumpEnabled` 关掉、组件 EndPlay |

满着的时候再打中**不会再播一次** Ready，也不会把衰减往后推（已经满了，`AddAuxPumpCharge` 直接返回）。

### 为什么衰减只在漏电时跑

充能过程中**从不**衰减。边充边掉的话，打得慢的玩家永远充不满——
那就从奖励变成了惩罚，正好惩罚到最需要这个奖励的人。

`LeakageGraceSeconds` 是满了之后的宽限，宽限内不掉。
没有宽限的话奖励可能在玩家来得及用之前就过期了，读起来像系统在骗人，而不像一个计时器。

衰减本身跑在组件**已有的 tick** 上，没有新增定时器、没有新增 tick。

## 放电（Electrical Discharge）

| | RAW | LEASHED |
|---|---|---|
| 什么时候放 | 漏电中**下一次打中人** | 漏电中**下一次完美闪避** |
| 另一条路 | 完美闪避不放（照常拿奖励，不充也不花） | 打中人不放（满着，不再充） |

两条路走**同一个** `TriggerElectricalDischarge()`：

1. **先花掉**：充能清零、漏电停掉（`EndLeakage(true)`）。放电引起的任何连锁——最后一个敌人倒下战斗结束、破架、死亡事件——看到的都已经是空的，不可能再花一次，也不会被报成 Lost。
2. 以她为圆心 `DischargeRadius` 找人（`FindMeleeTargets`，和她每一拳同一个搜索，**hitbox 叠加层上自动画出这个球**）。
3. 每个人**只算一次**：扣 `DischargePosture` 架势、播 `ShockedCue`；`DischargeDamage` > 0 才扣血。
4. 在她身上播 `DischargeCue`、镜头 FOV 冲一下；打中了人就让她和被打中的人一起顿帧 `DischargeHitStop`（见下面「顿帧分档」）。
5. 广播 `OnElectricalDischarge(bLeashed, TargetsHit)`。

**原本那一拳照打。** RAW 放电是加在命中之上的，不是替换——`DealPunchDmg` 在走到这里之前已经把伤害结算完了。
被打中的那个人也在圆里，会再吃一次放电；拳头本身不会被算两次。

**装满的那一拳不会自己把电花掉。** 一次挥击的第二个伤害窗口在去重那一步就被挡了（同一个 `GetAttackInstanceId`），
所以要等**下一次**挥击。

**放电不会反过来充能。** `bDischarging` 守着：放电期间 `AddAuxPumpCharge` 直接返回，`TriggerElectricalDischarge` 不重入。

### 为什么扣架势不扣血

架势是敌人抗性规则的全部：`ApplyPosture` 自己会处理「这个敌人不吃架势」「已经破架了」「先扣外甲再扣条」。
放电完全照她拳头的规则走，不另写一套。

血默认 0：放电是让敌人**破架**的工具，不是另一种伤害来源。要它扣血，填 `DischargeDamage`，
走 `DischargeDamageType`（默认工具箱的 `BP_DamageType_Default`——所有敌人本来就从这一家读伤害）。

**没挂 `VTGPostureComponent` 的敌人**：只播 `ShockedCue`，什么都不扣（除非开了 `DischargeDamage`）。

`-Inspect` 会算出**每种敌人从满架势要几次放电 / 几次电弧才破**。

## 漏电电弧（Leakage Arc）

漏电期间，她**闪避躲掉的每一击**，蹭掉出手那个人 `ArcPosture` 架势。**不花电。**

| 规则 | 为什么 |
|---|---|
| 固定数值，不按对方伤害算 | 名字和数值都不能让人以为是「反伤」 |
| 一次闪避只蹭一次 | `SetDodgeInvincible(true)` 重新上膛，和完美闪避的 `bPerfectDodgePaid` 同一个节奏 |
| 轻击类（毒气、酸池）不蹭 | 那是站在危险里，不是谁出的手；不挡的话每个毒气 tick 都蹭，而它的 causer 通常就是 Boss |
| 投射物蹭扔的人 | causer 没有架势组件、又不能受伤时，改找它的 Instigator / Owner |
| 不打断 | 敌人出手那一段永远不在可打断窗口里（[规矩 18](../CombatLevelNote.md#18-敌人能不能被打断表格的格子--montage-的窗口)），电弧正好落在那一段 |
| 漏电本身的衰减就是上限 | 不另设次数 |
| **没有范围** | 不搜索、没有 hitbox，直接认那一击的出手人。多远都行——能打到她的人就够得着 |
| RAW、LEASHED 都有 | 只看在不在漏电，不看药效 |
| 只冻出手的人 | 被蹭的人顿帧 `ArcHitStop`；她正在闪避，冻她会让闪避卡一下 |

**特效落在哪**：电弧没有真正的落点（她躲开了，什么都没打中），
所以 `ArcSparkPoint()` 算一个：**出手人胶囊朝向她的那一侧表面、和她腰部（胶囊中心）一样高**
——一道电从她身上跳过去会落的位置。用胶囊不用 mesh，人类和 Boss 都落在体表而不是身体里。
朝向指着她。播一次，不跟随。

LEASHED 完美闪避那一下：放电先走（蓝图的 `Event PointDamage` 在引擎的 `OnTakeAnyDamage` 之前），漏电已经停了，所以**不会再额外蹭一次**。

挂在 `HandleOwnerDamaged`：闪避窗口**故意不动** `bCanBeDamaged`（[规矩 6](../CombatLevelNote.md#6-无敌窗口有两套机制故意不同)），所以躲掉的一击照样会走到这个事件。

### 顺手修掉的：躲掉的一击不再播受击

同样因为规矩 6，躲掉的一击以前也会走到下面的 `PlayHitReaction`——血不掉（蓝图那条分支挡了），
但**受击动画、血花、被推开会照播**。现在 `bDodgeInvincible` 时蹭完电弧直接返回。
对从来不走 `ApplyDamage` 的 C++ 伤害（蛋的冲撞自己先问 `IsDodgeInvincible`）没有影响。

## 旋钮在哪

`BP_Player_Sa` → 组件 `VTGPlayerPresentation` → Class Defaults → **Combat | AuxPump**。

**当前生效值去 [Registry.generated.md](Registry.generated.md) 第 1 节看**，这里不抄。各自的含义：

| 参数 | 含义 |
|---|---|
| `bAuxPumpEnabled` | 整套开关。关掉会顺手把正在漏的电停掉 |
| `MaxCharge` | 充满是多少 |
| `NormalHitCharge` | 一次普通命中 |
| `HeavyHitCharge` | 一次收尾技或蓄力命中 |
| `PerfectDodgeCharge` | 一次完美闪避 |
| `LeakageGraceSeconds` | 满了之后多久才开始掉 |
| `LeakageDecayPerSecond` | RAW 掉多快。0 = 永远等着 |
| `LeashedLeakageDecayPerSecond` | LEASHED 掉多快。约为 RAW 的一半：完美闪避要等敌人出手，比命中难凑 |
| `LeakageCue` | 漏电的样子和声音，指向 `DT_CombatStateCues` 的一行 |
| `LeakageFadeOutSeconds` | 漏电结束（放电或漏完）时声音淡出几秒 |

**Combat | AuxPump | Discharge**

| 参数 | 含义 |
|---|---|
| `DischargeRadius` | 放电范围，cm |
| `DischargePosture` | 范围内每个敌人扣多少架势 |
| `DischargeDamage` | 每个敌人扣多少血。默认 0 |
| `DischargeDamageType` | 扣血时用的伤害类型（电弧也用它） |
| `DischargeHitStop` | 放电的顿帧秒数，要比她最重的一招长（见「顿帧分档」） |
| `DischargeCameraPunch` | 镜头 FOV 冲一下，和命中同一个单位 |
| `DischargeShake` / `DischargeShakeScale` | 震屏第三档，默认 `Sudden_Cam_Shake_Slight` × 0.45（见下面「震屏三档」） |
| `DischargeCue` | 放电本身，`AuxPumpDischarge` 行 |
| `ShockedCue` | 被放电打中的敌人身上播什么，`AuxPumpShocked` 行 |

**Combat | AuxPump | Leakage Arc**

| 参数 | 含义 |
|---|---|
| `bLeakageArc` | 电弧开关 |
| `ArcPosture` | 每次闪避蹭掉多少架势 |
| `ArcDamage` | 每次闪避蹭掉多少血。默认 0 |
| `ArcHitStop` | 被蹭的人顿帧多久，跟轻击差不多。只冻对方，不冻她 |
| `ArcCue` | 被蹭的人身上播什么，`AuxPumpArc` 行（位置由代码算，行里的 Socket/Offset/Follow 不读） |

```
-run=VTGDrugState -Inspect
```
会顺带算出**充满要几下**（普通 / 重击 / 完美闪避各几次）和**满了能撑多久**。
一场战斗如果比这还短，奖励就永远不会出现，那时候要动的是上面这些数。

## 表现

### 震屏三档

都是同一个 `Sudden_Cam_Shake_Slight`，只差幅度：

| 档 | 幅度 | 在哪改 |
|---|---|---|
| 每次打中 | 0.05–0.1（按顿帧轻重） | `BP_Player_Sa` 的 `DealPunchDmg` 里 `PlayMeleeHitFeedback` 节点的 `CameraShakeScale` |
| 收尾技打中 | 上面那下 + 0.25 | 组件 **Combat \| Attack Feel** 的 `HeavyLandedShakeScale` |
| 放电 | 0.45 | 组件 **Combat \| AuxPump \| Discharge** 的 `DischargeShakeScale` |

- RAW 放电是被一拳触发的，那一拳自己的震屏也会播，叠在一起。
- LEASHED 放电在完美闪避那一刻，**刚好进慢动作**：震屏跟着世界时间走，会被拉慢、变成慢慢晃。
- 放电没电到人也震（电已经放出去了）。回归钉着「放电比收尾技震得重」。

### 顿帧分档

| 档 | 冻谁 | 在哪改 |
|---|---|---|
| 电弧 | 只冻被蹭的人，跟轻击差不多 | 组件 **Combat \| AuxPump \| Leakage Arc** 的 `ArcHitStop` |
| 她的每一招 | 她和被打中的人 | 连招树 `AttackTypes` 每行的 `HitStop` |
| 放电 | 她和所有被电到的人，比她最重的一招还长 | 组件 **Combat \| AuxPump \| Discharge** 的 `DischargeHitStop` |

- 放电没电到人就不冻。
- RAW 放电和触发它的那一拳会叠在一起。**两段顿帧叠上时取更晚结束的那个**：短的不会把长的提前解冻，长的会把短的延长（`ApplyHitStop`，所有顿帧都走它）。
- 回归钉着「放电比连招树里最重的一招冻得久」「电弧不比最轻的一招久」「电弧不冻她」。

漏电的样子在 `DT_CombatStateCues` 的 **`AuxPumpLeakage`** 行，字段说明见
[Posture.md 第 7 节](Posture.md#7-状态反馈表-dt_combatstatecues)。

| 行 | 什么时候 | 特效 | 声音 | 多久 | bFollow |
|---|---|---|---|---|---|
| `AuxPumpLeakage` | 条充满 | `NS_Sa_ElectrictyCharged` | `SFX_AuxPumpLeakageReady_Combat` | 到放电或漏完；声音按 `LeakageFadeOutSeconds` 淡出 | 开 |
| `AuxPumpDischarge` | 放电那一下 | `NS_Sa_ElectrictyDischarge` | `LeakageAttack` | 特效自己结束 | 关（留在放电的位置） |
| `AuxPumpShocked` | 放电打中的每个敌人 | `NS_ElectricHit_Large` | — | `Seconds` 1.0（特效本身循环，靠这个停） | 开（挂敌人身上，位置用 Socket/Offset） |
| `AuxPumpArc` | 电弧蹭到的出手人 | `NS_ElectricHit_Small` | `ElectrictyLeaked_Cue` | `Seconds` 0.6，每 `FlickerInterval` 0.12 秒再播一次 = 闪 5 下 | 不读（位置见「特效落在哪」） |

- **想闪久一点 / 快一点**：改那一行的 `Seconds` / `FlickerInterval`，不用编译。小的要比大的先停，回归里钉着。
- **漏电声音淡出多久**：组件 **Combat | AuxPump** 的 `LeakageFadeOutSeconds`（默认 0.5）。
  声音资产本身不循环的话，它播完就停，不会撑满整个漏电。

行不在、或者整行是空的，都只是什么都不播，不会报错也不会坏。
行是 `-run=VTGDrugState -ApplyCues` 建的：**已经填了的格子不动，只补空格子。**

### HUD 上的充能条

心条下面：左边是泵的图标，条从它的大圆里伸出来，**图标和条一起出现、一起消失**（有充能才画）。条和底槽是圆角（半径 = 高度的一半）；满了的边缘电光在圆角开始弯的地方截止。

- 条一直是蓝色。**满了（在漏）**：条的上下边缘有白色电光从泵那头往外跑，边线微微闪。以前满了变黄，2026-12-15 去掉，白光在黄条上看不出来。
- 图标：`/Game/2DArt/UI/Combat/CombatUI_AuxPump`（256×256，带 mip，屏幕上约 72px）。换图在组件 **HUD** 的 `AuxPumpIcon`。导入脚本 `Scripts/AuxPumpHUD/import_icon.py`。
- `AuxPump` 这几个字：每场战斗只在条第一次出现时显示，停一会儿淡出；同一场里放完电再充不会再出现。停多久在组件 **HUD** 的 `AuxPumpNameSeconds`，0 = 从不显示。
- 包边：`M_AuxPump_Trim`，细金属边加里面的暗槽，纯算出来的，不用贴图。粗细 `Thickness`，颜色 `LightColor` / `DarkColor`。
- 蓝条里的水光：`M_AuxPump_Caustic`，淡淡叠在蓝色上，复用海怪血条的 `T_SeaMonsterCaustic`，没有新贴图。浓淡 `Strength`，纹路大小 `TileSize`，快慢 `FlowSpeed`。
- 这两个材质在 `/Game/2DArt/UI/Combat`，可以直接改参数。`Scripts/AuxPumpHUD/build_materials.sh` 会删掉重建，**手调的值会丢**。组件 **HUD** 的 `AuxPumpTrim` / `AuxPumpCaustic` 清空就是没有。
- 位置、大小、流光的快慢都在 `UVTGPlayerHearts::PaintAuxPump`，和心条同一套画法，**没有新控件、没有动控件树**
  （[不要动 `CanvasPanel_25` / `Button_151`](../CombatLevelNote.md)）。

### 漏电时身上那道大闪光

`NS_Sa_ElectrictyCharged` 的 `Flare` 发射器，约每秒闪一次。每次的长、宽、时长都随机，亮着的时候会转（方向随机）。
在特效资产的 User Parameters 里调，不用编译：

| 参数 | 含义 |
|---|---|
| `FlareScaleMin` / `FlareScaleMax` | 长和宽各自在这两个倍数之间随机 |
| `FlareSpin` | 最快转多少（度/秒）。0 = 不转 |
| `Lifetime_Flare` | 基准时长，实际是它的 0.9–1.9 倍 |

接线由 `-run=VTGAuxPumpFlare` 做（可重复跑，不覆盖调过的参数；`-Inspect` 只读）。

## 教学接口

```cpp
OnElectricalLeakageReady(bool bLeashed, bool bFirstThisSession)
OnElectricalLeakageLost()                         // 只在漏完白费时；花掉了不会报
OnElectricalDischarge(bool bLeashed, int32 TargetsHit)
```

`TriggerElectricalDischarge()` 也是 `BlueprintCallable`，教学或调试键可以直接放一次（不在漏电就什么都不做）。

都是 `BlueprintAssignable`，在 `VTGPlayerPresentation` 组件上。

plan 里要的 `OnFirstRawLeakageReady` / `OnFirstLeashedLeakageReady` **不是两个新委托**，
是上面那一个读两个参数：`bFirstThisSession && !bLeashed` 和 `bFirstThisSession && bLeashed`。
多两个委托只会多两个要保持同步的东西。

`bFirstThisSession` 是**每个组件实例一次**，也就是每关一次、每次读档一次——
因为充能本身不存档，没有「整个存档生涯第一次」这个概念可用。
真要做到一周目只提示一次，用 `PersistentInts` 存一个标记，那是教学系统的事，不是这里的。

## 不存档，而且存不进去

充能**不跨战斗、不进存档**，战斗结束清零（和 `VTGFistWindComponent` 战斗外回血同一个时机）。

它是战斗内资源。存进去就要处理「读档时漏电半开」这种边角，而且玩家会在一场新战斗开头
莫名其妙地满着，原因他从没见过。

**结构上就存不进去**：它住在 `VTGPlayerPresentationComponent` 上，存档协调器从来不读这个组件
（它只读 progress 组件、GameInstance 的变量、和 `IVTGSaveable` 的 actor），而且这里没有任何 `SaveGame` 标记。

这条有回归钉着，不是靠记性——见 [DrugState.zh-CN.md 的存档一节](DrugState.zh-CN.md#存档)。

## 清零的七个时刻

放电（花掉）在 `TriggerElectricalDischarge` 里；其余全在 `UpdateAuxPump` / `ResetAuxPump` 里，一条路：

- 放电
- 死亡（`IsDead?` 或 Health ≤ 0）
- 战斗结束（`InCombat` 由真变假）
- 换药效（`ApplyDrugState` 里，**只在真的变了的时候**）
- 漏完
- `bAuxPumpEnabled` 被关掉
- 组件 `EndPlay`（切图、读档、销毁）

最后一个和完美闪避在 `EndPlay` 里强制恢复时间膨胀是同一个理由：
漏电在她身上挂着一个 Niagara 和一个音效，没有别的东西会回来停它们。

## 还没做

- **没进游戏试玩。** 充能速度、宽限、衰减、放电半径、架势数值都要在 `CombatLab1` 实测再调。
  放电半径开 hitbox 叠加层看那个球。

## 工具与回归

```
-run=VTGDrugState             # Inspect + Tests
-run=VTGDrugState -Inspect    # 只读：旋钮、充满要几下、满了能撑多久、每种敌人几次放电破架、cue 行有没有
-run=VTGDrugState -Tests      # 临时游戏世界里跑真实的充能、漏电、放电、电弧
-run=VTGDrugState -ApplyCues  # 写：缺的话补上四行 cue（已有的不动，空特效格会补）
```

**断言条数会随改动增长，所以这里不写数字**，跑一次看 `failures=0`。

覆盖的东西：命中充能、重击充更多、**同一次攻击的第二个伤害窗口不充**、下一次攻击照充、
`NoteAttackLanded` 自己能从组件问出招式和轻重、永不超过 `MaxCharge`、
充满只播一次 Ready、满着再打不重复播、
宽限内不掉、宽限过了才掉、漏完只广播一次 Lost、LEASHED 按自己的速度掉且比 RAW 慢、**正在充的时候永远不掉**、
战斗结束清零、死亡清零、换药效清零、开关关掉会停掉正在漏的电且拒绝新充能。

放电与电弧：RAW 命中放电、**装满的那一拳的第二个窗口不放**、RAW 完美闪避不放、
LEASHED 完美闪避放电、LEASHED 命中不放、放电清空且不报 Lost、放完从空开始重新充、
不漏电时手动放电无效、每个敌人只吃一次且永远不电到她自己、扣的正好是 `DischargePosture`、
放电打中的每个人播 `AuxPumpShocked`、电弧播 `AuxPumpArc` 且**落在出手人朝她那一侧、她的高度**、两行都有内容、
三个声音都填了、大的会停、小的比大的先停且会闪不止一下；
没漏电不蹭、轻击不蹭、蹭的正好是 `ArcPosture`、一次闪避只蹭一次、蹭电不花电、投射物蹭扔的人、
**躲掉的一击不播受击**而且走伤害事件也能蹭、没躲掉的一击照播受击且不蹭。
顿帧：放电比连招树里最重的一招久、电弧不比最轻的一招久、电弧冻对方不冻她且按时解冻、短顿帧不提前解冻长的、长的会延长短的。

期望值全部从旋钮推出来，不写死，所以调数不会把回归变成假警报。

## 改了什么

C++（`Source/Vertigo`）：

- `Combat/VTGCombatComponent.h` — 加 `GetAttackInstanceId()`，一次挥击的 key。
- `Combat/VTGCombatPresentation.h/.cpp` — 组件上加 AuxPump / Discharge / Leakage Arc 三组旋钮、三个委托、
  `AddAuxPumpCharge()` / `NoteAttackLanded()` / `ChargeForAttack()` / `ResetAuxPump()` /
  `UpdateAuxPump()` / `BeginLeakage()` / `EndLeakage()` /
  `TriggerElectricalDischarge()` / `ResolveDischarge()` / `ShockTarget()` / `TryLeakageArc()`；
  `UVTGPlayerHearts` 加 `Charge` / `ChargeMax` / `bLeaking` 和心条下面那条线；
  `TryPerfectDodge` 的 payout 上：LEASHED 漏电就放电，否则充能；`SetDodgeInvincible(true)` 给电弧重新上膛；
  `HandleOwnerDamaged` 里躲掉的一击蹭电弧并直接返回；`EndPlay` 里 `ResetAuxPump()`。
- `Combat/VTGCombatStatics.cpp` — `PlayMeleeHitFeedback` 里加一行 `NoteAttackLanded()`。

`Source/VertigoEditor`：

- `VTGDrugStateCommandlet.h/.cpp` — 加 AuxPump 的 Inspect、回归和 `-ApplyCues`。

资产：`DT_CombatStateCues` 加了四行 `AuxPumpLeakage` / `AuxPumpDischarge` / `AuxPumpShocked` / `AuxPumpArc`。**蓝图一处没改。**
