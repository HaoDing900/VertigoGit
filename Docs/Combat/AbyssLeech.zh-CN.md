# 渊蛭 Abyss Leech

**一只黏在地上的生物，两种形态：无甲，和披着钙化外壳的。**
外壳的条掉空就永久脱落，之后它就是无甲那只。它是教武器循环的敌人，也是 Combat Lab 里长期留着的回归用敌人。

这份文档讲**规则、为什么、去哪改**，以及**哪些是 placeholder**。
**一个数都不写在这里** —— 条长、血量、破甲秒数、每把武器打甲的倍数，全去
[Balance.generated.md](Balance.generated.md) 第 7 节（「外甲」那两张表）和
[Registry.generated.md](Registry.generated.md) 看，那是从资产实时生成的。
失衡本身的规则看 [Posture.md](Posture.md)，战斗系统的总入口看 [../CombatLevelNote.md](../CombatLevelNote.md)。

---

## 0. 它想教什么

```
压它 ──► 条不动（外壳是蓝的，拳头打不动）
     ──► 换锤子 ──► 蓝条掉得飞快 ──► 外壳碎掉，永久
     ──► 它张开一段时间（白打）
     ──► 换回拳头 ──► 米黄条掉得飞快 ──► 破架 ──► 输出
```

**这个循环不靠任何限制成立，只靠两把武器的性能差**：拳头打外壳几乎没用（不是慢一点，是接近没用 —— 这是设计决定，不是数值没调好），锤子打外壳极快；反过来，打肉体的时候拳头的每秒输出远高于锤子。
玩家不需要被告知，打两下就知道该换什么。

**一次只有一根条**。外壳在的时候只亮蓝条，米黄的失衡条藏在它后面；外壳碎的那一瞬蓝条消失、米黄条接上。所以「条换颜色了」本身就是形态变了的提示，不需要额外 UI —— 这也是为什么不把两根条同时画出来。

---

## 1. 两种形态是两个蓝图，一行数值

`BP_Enm_AbyssLeech`（无甲）和 `BP_Enm_AbyssLeech_Crust`（有甲），都在
`/Game/Characters/Monster/AbyssLeech/`。**有甲那只是无甲那只的子蓝图** —— 调无甲的，两只一起变。

| | 怎么区分 |
|---|---|
| **同一行数值** | `/Game/Characters/DT_EnemyTypes` 的 `AbyssLeech` 行。肉体和外壳的数都在这一行，所以调一次两种形态都变 |
| **有没有壳** | 敌人蓝图 `Posture` 组件上的 `bStartArmored`（只有 Crust 那只勾上） |
| **壳是哪几个部件** | 同一个组件上的 `CrustComponents`（按组件名，现在填 `Crust`）。破甲时这些部件连碰撞一起关掉 |
| **多出来的 mesh** | 子蓝图里的 `Crust` 组件。`Acontia` 两只都有（纯装饰，碰撞已关） |

三个 mesh 同骨架，多出来的两个靠 **leader pose** 跟着主 mesh 走 —— 这件事在
`Anchor` 组件上（`bFollowerMeshesUseLeaderPose`，默认开），不在蓝图连线里：
同骨架、自己没有 leader 的 skeletal mesh 会在 BeginPlay 自动跟上。
所以一个 montage 能同时带动身体、壳和装饰，不用每加一个部件就去改图。

**不要给无甲版和有甲版各开一行。** 两行必然漂移，而且以后改一个数要记得改两处。

**破甲不进存档。** 玩家下次回来这只蛭的壳是完好的，要重新打一次 —— 这是故意的，不是漏了。

---

## 2. 为什么它能黏在地上不动

`UVTGAnchoredBossComponent`，就是悬挂 Boss 用的那个组件，加了一个开关：

- `bAnchorRotation = true`（悬挂 Boss）：位置和朝向全钉死，靠上半身瞄准。
- `bAnchorRotation = false`（渊蛭）：**只钉位置，朝向留给 AI** —— 它不能改变坐标，但要能转过来朝着你打。

它每帧（PrePhysics）把 actor 传送回 BeginPlay 时的位置，并且关掉 movement component。所以重力、推开、失衡的后退位移、连招的跟步，没有一样能把它从原地带走。
**不要**改用「蓝图 Tick 里 SetActorLocation」那种做法：那会和 CMC 抢，表现是抖。

---

## 2.5 AI 那半边：一张表，两招

它走的是 **Boss AI Toolkit**，和水母 Boss 同一套，没有新东西：

| 什么 | 在哪 |
|---|---|
| **行为树** | 现成的 `BT_BossAI_Stationary`（水母蛋那只在用的那棵），填在 `Boss Behavior` 组件上 |
| **血量、攻击力、索敌半径、出招间隔** | `Boss Behavior` 组件。注意：它是**继承来的组件**，值存在子蓝图自己的覆盖里，去蓝图里看，别去 `BP_Boss_Base` 看 |
| **两招本身** | `DT_Enm_AbyssLeech_Phases` 的 `AbyssLeech_P1` 行 —— 招名、用哪个技能类、判定找哪个 tag、半径、montage、持续、冷却，全在这一行 |
| **四个方向的受击** | 同一行的 `HitReacts`。`Hit_Fwd` 填在 `FrontHit`、`Hit_Bwd` 在 `BackHit`、`L`/`R` 对应左右 —— **方向读反了就在这里对调**，不用动别的 |
| **死亡动画** | `Boss Behavior` 的 `DeathAnim` = `AM_AbyssLeech_Death`（见第 3.5 节） |
| **名字** | `CombatFeedback` 的 `DisplayName`。原文 `Abyss Leech`，中文 `渊蛭`，在手工本地化面板里改（键 `VTG.Enemy` / `AbyssLeech.DisplayName`） |
| **血条 + 失衡条** | `HealthBar` 组件，Widget Class = `WBP_EnemyHealthBar`。**两根条是同一个控件**，这个类一空，两根都不画。满血时本来就藏着，挨第一下才出来 |
| **detect 动画** | 同一行的 `Intro.IntroAnim`。它是「阶段开场」，进战斗时播一次 |
| **动画蓝图** | `ABP_AbyssLeech`：idle 接一个 `DefaultSlot`，就这两个节点。**slot 不是装饰** —— 没有它 montage 没地方播，工具箱的攻击就什么都不动 |

两招都用工具箱现成的技能类，**没有新建技能蓝图**：抽击是 `BP_Ability_Hitbox`，
范围攻击是 `BP_Ability_Area`（`Modifier.X` 就是环的半径）。招式的全部配置都在表里，所以调招不用开蓝图。

> **`ComponentTag` 不是骨头名。** 工具箱的 Hitbox 技能找的是**身上带这个 tag 的组件**，攻击时打开它们的碰撞；
> 一个都找不到就报 `no hitbox`。所以蛭身上有两个球（`TipHitbox` 挂 `Tip`、`NeckHitbox` 挂 `Body_005`），
> **共用一个 tag `Tip`** —— 和水母 Boss 头、脖子两个球共用 `head` 是同一个做法。要改判定大小或位置，改这两个球。

> 碰撞胶囊的大小和 mesh 的 Z 偏移是**按 mesh 的 bounds 算出来的**，不是手填的 ——
> 看着不对就在蓝图里改，别回来改工具。

---

## 3. 攻击判定与时机都在 montage 上

montage 在 `/Game/Characters/Monster/AbyssLeech/Montages/`。

每个攻击 montage 上有一个工具箱自己的 **`Notify_Damage`** 状态，覆盖「真正能打到人」的那几帧。
**这一个 notify 同时被两边读**：工具箱靠它开关 hitbox，我们的失衡系统靠它判断「这一招的第一下什么时候出来」。所以：

- **前摇** = montage 开头到 notify 开始
- **攻击时长** = notify 的长度
- **后摇** = notify 结束到 montage 结束
- 整招快慢 = montage 的 `RateScale`

**在 montage 编辑器里拖那两条边，就是全部的调法。** 不用新建 notify 类，也不用动 C++。

> 以前这里有个静默的坑：失衡系统只认名字里带 `HitCollision` 的 notify（那是人形敌人套件的 `ANS_HitCollision`），
> 所以**所有工具箱敌人的攻击在我们眼里都是「没有判定窗口的 montage」** —— 霸体、受击上限、
> 「被打断后马上再动」全都没生效，而且不报错。现在两个名字都认。

### 判定打在哪根骨头上

骨架 `AbyssLeech_Skeleton`：`Root → Body → Body_001..005 → Tip`，以及 `TentacleRoot` 下面六条触须
（`Tentacle1_L/R_001..004`、`Tentacle2_L/R_005..009`、`Tentacle3_L/R_005..009`）。

| 招式 | 判定 | 为什么 |
|---|---|---|
| **AttackSwing** 触须抽击 | `TipHitbox`（`Tip`）+ `NeckHitbox`（`Body_005`），tag 都是 `Tip` | 就是头顶那一段，动画上也是它打到人 |
| **ShrinkShoot** 范围攻击 | 以它自己为圆心的一个环（`ComponentTag` 留空），半径 = 触须射出去最远的地方 | **不挂六个末端球**：玩家读不出六条触须之间的缝，站在缝里不掉血会被当成 bug。圆心留空就是 actor 本身 —— 它不能离开原地，那里就是触须根部。半径（`Modifier.X`，也就是地上红圈）按触须实际伸多远定：`-run=VTGLeechReach` 逐帧蒙皮量 mesh，打到那一刻 178、最远 226（1.80s），取略大一点；数值看 Balance 第 7 节，改了重量一次 |

> 两招打在 Sa 身上都是**普通击**（伤害类型 `BP_DamageType_Strike`）：会推开她、硬直、在可打断窗口里停掉她的招。
> 以前用的是工具箱默认类型，那是轻击，所以锤子能顶着它一直抡。规则见 [SaInterrupt.zh-CN.md](SaInterrupt.zh-CN.md)。
>
> 反过来，Sa 能不能停下它的招：**有壳时打不断，破壳后只有收尾技能打断**，而且只在起手和收招的
> `VTG Interruptible` 窗口里。格子在 `DT_EnemyTypes` 的 `AbyssLeech` 行，规则见 [EnemyInterrupt.zh-CN.md](EnemyInterrupt.zh-CN.md)。

### 速度：montage 的 `RateScale` 全是 1

动画都是 25 fps 做的，**按原速播**。之前上过 2.5~4.5 倍的占位速率，25 帧的关键帧被挤着播，看起来就是抽搐 —— 已经全部调回 1。
一挥 7 秒多是慢，但它本来就是个慢慢蓄力的东西，前摇长、头顶有警示（见下），玩家读得出来。
嫌慢就改 montage 的 `RateScale` 或者拖判定窗口，**工具不会再改回去**（它只会替换它自己当年写的那个占位值）。

### 发动攻击前头顶的警示

和水母蛋冲撞前同一个特效（`NS_Basic_Impact_Red`，一闪一闪）。设置在 `CombatFeedback` 的 **Attack Warning** 一组；`WarningEffect` 空着就是关。

**没有人需要去「调用」它。** 失衡组件每一帧看当前的攻击 montage，按下面的规则决定亮不亮：

- **montage 上有 `VTG Attack Warning` 窗口**（Add Notify State → VTG Attack Warning）：警示**正好在这个窗口里亮**。
  想提早、推迟、拉长、缩短，就在 montage 编辑器里拖它的两条边。**放几个就各亮各的**，中间是暗的——抽两下就放两个。
  `AM_AbyssLeech_AttackSwing` 现在有两个：1.09–2.24 秒、3.40–3.80 秒（各自结束在那一下的判定开始处）。
- 注意别放成 `VTG Attack Effect`：那是播特效的瞬时 notify，`Effect` 空着就什么都不做，和警示无关。
- **没有这个窗口**（另外两个攻击 montage）：从 montage 开头亮到第一个判定窗口（`Notify_Damage`）开始，
  也就是**正好等于前摇**。改了 `RateScale` 或者拖了判定窗口，它自己就跟着对。

两种情况屏幕外的红菱形都一起亮。别的敌人 `WarningEffect` 都是空的，所以它们没有变化；
这个窗口放在别的敌人的 montage 上，只要它也有失衡组件和填了 `WarningEffect` 的 `CombatFeedback` 就一样起作用。

---

## 3.5 受击、屈服、死亡

全部用你做的 `Animation/Hit/` 里那五个，没有改源动画，只是包成 montage：

| montage | 来源 | 用在哪 |
|---|---|---|
| `AM_AbyssLeech_Hit_Fwd/Bwd/L/R` | 四个方向的 hit（0.2s 挨打、0.5s 开始恢复） | 表里的 `HitReacts` |
| `AM_AbyssLeech_YieldNRecover` | YieldNRecover 整段 | **两种破** 都播它：外壳碎（`ArmorBreakMontage`）和失衡破架（`BreakMontage`） |
| `AM_AbyssLeech_Death` | 同一段，在 **1.8s** 放一个 ragdoll notify | 死亡 |

**破的持续时间 = 这段动画的长度**（`BreakSeconds` 和 `ArmorBreakSeconds` 都等于它）。短了，它还在软着 AI 就开始动，
下一招会把起身那段（4.17s 起）掐掉；长了，它站起来以后还呆着。动画改长改短，把这两个数跟着改。
它们都在 `DT_EnemyTypes` 那一行，现在的值看 Balance 第 7 节。觉得白打时间太长，**剪 montage**，别只改秒数。

**死亡是「从 Body 往上」软掉。** 那个 ragdoll notify 是水母蛋死亡用的同一个类（`UVTGEggRagdollNotify`），
加了一个 `FromBone`：空着是整个 mesh 软掉（蛋），填了骨头就只有它和它下面的骨头交给物理，别的停在动画最后那一帧 ——
所以底座还长在地上，上半截倒下去。要从别的骨头开始，改 notify 上的 `FromBone`。
**物理资产会直接决定它倒得好不好看**，你调 `AbyssLeech_PhysicsAsset` 的时候拿死亡试。

**声音和特效**：被打时有壳溅碎石（`Impact.Rock`）、没壳溅青血（`Blood.Cyan.Mid`，和蛋一样），壳碎播 `ArmorBreak_Rock`，
破架是默认的玻璃碎 —— 见 [HitEffects.zh-CN.md](HitEffects.zh-CN.md)。发现玩家、抽击、范围攻击、硬直、死亡的叫声和抽击拖尾都是
montage 上的 notify，待机声在 `Enemy Audio` 组件上 —— 见 [CombatAudio.zh-CN.md](CombatAudio.zh-CN.md)。

---

## 3.6 每一只长得都不太一样

`Anchor` 组件的 **Variation** 一组：

| 字段 | 现在填的 | 意思 |
|---|---|---|
| `YawJitterComponents` | `BaseGoo_AbyssLeech` | 这些部件绕 Z 随机转一个角度 |
| `OptionalComponents` | `Acontia` | 这些部件可能整个不出现（连碰撞一起） |
| `OptionalChance` | 0.7 | 出现的几率 |

**随机数的种子是这只 actor 的名字**，不是位置也不是每次开游戏重摇。所以：同一只蛭每次进关卡、读档以后都长一样；
在 Outliner 里改名不会变（改的是标签不是名字）；删了重新摆一只才会变。
想在编辑器视口里直接看到每只的样子，在蓝图 Construction Script 里调一下 `Apply Variation` —— 它是确定的，视口里看到的就是游戏里的。

**身边那圈小渊蛭**是 `LeechColony` 组件生成的，数量、距离、大小每只都不一样，见 [SmallLeech.zh-CN.md](SmallLeech.zh-CN.md)。

> **Acontia 只随机出现，不转。** 一开始它也转过，看着别扭（它用 leader pose 跟着身体动，组件转了角度，
> 等于在转过的坐标系里复制身体的姿势），2026-12-07 拿掉了。工具会把旧的 `Acontia` 那一项从
> `YawJitterComponents` 里删掉，以后不会再加回去。

---

## 4. 外壳是怎么实现的（以及为什么是这样）

全部在 `UVTGPostureComponent` 里，**没有新组件**。

| 发生什么 | 在哪 |
|---|---|
| 壳在的时候，失衡打在蓝条上，米黄条一点不动 | `ApplyPosture` 先看 `IsArmored()` |
| 这一下对壳值多少 | 连招树的 `ArmorPostureScale`（每把武器一个数，不是每一招一个数） |
| 壳在的时候能打进去多少血 | 连招树的 `ArmorDamageScale` |
| 壳在的时候不受击 | 行里的 `bArmorBlocksHitReact`（两条路都生效，见下面第三条） |
| 壳碎 | `BreakArmor()`：停住、播破甲动画、隐藏 `CrustComponents`、广播 `OnArmorBroken` |
| 壳永不回复 | 蓝条根本没有回复字段。碎了 `bArmorBroken` 永久为真 |

### 三个要知道的实现决定

**一、破甲靠「停掉 montage」来关闭攻击判定。**
`PauseBrain()` 只暂停行为树，**停不了已经在播的技能** —— 破甲那一刻它的触须可能正在挥。
所以 `BreakArmor()` 会 `StopAnimMontage()`：判定窗口是 montage 上的 notify 状态，montage 一停，窗口的 `NotifyEnd` 就触发，hitbox 关掉。
破甲结束时还会 `RestartBrain()`，因为工具箱的攻击任务可能还在等那个被砍断的技能走完。

**二、外壳的减伤是「先扣掉再还回来」。**
工具箱的伤害走 `BP_Boss_Base.TakeDamageBoss`，**不经过** `ResolveIncomingHit`（那是人形套件的，从 `BP_AI_Base` 调的）；
而我们挂的 `OnTakeAnyDamage` 是在血已经扣完之后才响。
所以 `HandleAnyDamage` 把壳该吸收掉的那部分血**在同一帧里加回去**（`GiveBackHealth`，永远不超上限）。
血条是 tick 轮询的，加回去发生在下一次 tick 之前，所以看不到跳。
**这是故意选的**，代价是：如果以后有别的东西在同一帧里读血量，它会读到没减免的那个值。

**三、壳挡下的那一下，受击动画在出来之前就被吞掉。**
工具箱是在 `TakeDamageBoss` 里直接播受击的，C++ 插不到它前面，而且它可能比我们的 `HandleAnyDamage` 早，也可能晚。
所以两种顺序都处理：壳挡下一下时，**已经开始的**受击当场停掉；**接下来 0.1 秒内开始的**受击一开始就停掉。
「受击」的判断用的是失衡系统已有的规矩：没有判定窗口的 montage、刚开始播（≤0.1s）、又不是两个破的动画。
所以它挥到一半挨打不会停（那是攻击），进场的 detect 动画也不会被打断（它早就开始了）。

---

## 5. 现在是 placeholder 的东西

**这些不算完成。** 都是为了能在 Combat Lab 里先跑起来。

| 什么 | 现在是 | 要换成 |
|---|---|---|
| **判定窗口位置** | 按动画长度的比例摆的默认值 | 你拖。时机以你为准 |
| **判定球大小** | `TipHitbox` 40、`NeckHitbox` 45（半径） | 开着 hitbox 叠加层看一眼再调 |
| **血量 / 攻击力 / 索敌半径** | `Boss Behavior` 上随手填的 | 你定 |
| **两招的伤害倍数、冷却、持续、环半径** | 表里随手填的 | 你定 |
| **锤子的每秒输出** | 还比拳头略高一点 | 见下 |

### 锤子还没改完的那一半

你要的是「锤子失衡效率高于拳头、DPS 远低于拳头、单下伤害高于拳头、极易被抓前后摇」。

- **失衡效率** 已经改了：`HammerLight` / `HammerHeavy` 的 `Posture` 提了一倍多，现在锤子压失衡比拳头快。
- **单下伤害** 本来就高得多，没动。
- **DPS 远低于拳头 + 易被抓前后摇** 没动：这两件事都住在**动画时长**里，不在数值里。
  按 [CombatLevelNote](../CombatLevelNote.md) 的规矩，**时机以你为准**，所以我没去改 montage 的 `RateScale` 或 notify 位置。
  要做的话：把锤子三招的后摇（`Attack` 条到 `Move` 条那一段）拉长，每秒输出自己就掉下来，同时也就变得好抓了。

---

## 6. 还没做的部分

| 缺什么 | 说明 |
|---|---|
| **旧的破甲占位** | `AM_AbyssLeech_ArmorBreak`（idle 做的）已经没人用了，可以删 |
| **受击方向** | `Hit_Fwd` 是「被从前面打」还是「往前倒」，我按前者填的。进游戏从背后打一下，看反没反 |
| **转身对着玩家** | 它不能动但要能转。`Anchor` 的 `bAnchorRotation` 已经关了（朝向交给 AI），`AbilityRotationRate` 也是抄的水母蛋，但**没在游戏里验过** —— 第一次进 Combat Lab 先看这个 |
| **物理资产** | `AbyssLeech_Crust_PhysicsAsset` 还是导进来的样子；`AbyssLeech_Acontia_PhysicsAsset` 可以直接删（装饰件碰撞已经关了，它现在不起作用） |
| **装饰个体 / 群落** | `BP_AbyssLeech_Deco`、`BP_AbyssLeech_Colony` 和那套低面数资产都没开始 |
| **中途刷出来** | 已经会从水滩里钻出来（先冒 Base Goo，再钻出身体，见 [SpawnEmerge.zh-CN.md](SpawnEmerge.zh-CN.md)），关卡里摆的不钻。想让它开局藏着、到时候钻出来：放进一个勾了 `Start Hidden` 的战斗区（种子，见 [EncounterClear.zh-CN.md](EncounterClear.zh-CN.md) 1.5 节）。还没在游戏里试过渊蛭的种子，只试过蛋 |

---

## 7. 工具

```powershell
& "G:\Epic\UE_5.3\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "G:\Epic\Unreal projects\VertigoGit\Vertigo.uproject" -run=VTGAbyssLeech -unattended -nopause -nosplash -NullRHI
```

只读。印出骨骼、每个动画多长、每个 montage 的速率和判定窗口、工具箱那边的字段名、`DT_EnemyTypes` 现有的行，
以及**两个敌人蓝图真正带着的值**和 `DT_Enm_AbyssLeech_Phases` 的整行。
**改完 montage 之后用它确认窗口真的在你以为的位置** —— 一个被钳到动画末尾的 notify 看起来是存在的，但等于没有。
继承组件那部分也值得一看：详情面板上的值和蓝图实际存的不是一回事（见
[Balance.generated.md](Balance.generated.md) 第 6 节）。

```powershell
& "G:\Epic\UE_5.3\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "G:\Epic\Unreal projects\VertigoGit\Vertigo.uproject" -run=VTGAbyssLeech -Apply -unattended -nopause -nosplash -NullRHI
```

建缺的东西：血条控件上的蓝条、`DT_EnemyTypes` 的行、全部 montage（攻击、受击、屈服、死亡）和判定窗口、每把武器打甲的两个数、
`ABP_AbyssLeech`、`DT_Enm_AbyssLeech_Phases`、两个敌人蓝图；然后**补**已有蓝图缺的东西（血条控件类、名字和中文、
判定球、警示、死亡动画、随机外观），只补空的，你手加的部件（比如 Base Goo）和你改过的值都不碰。
**跑第二次什么都不会变**，而且东西一旦存在就是你的了，`-Apply` 不会盖掉你调的数
（只会修一个指不到东西的破甲动画引用）。要让它重写 `DT_EnemyTypes` 那一行，先 `-Reset`；
要让它重建别的资产，在编辑器里删掉那个资产再 `-Apply`。

```powershell
& "G:\Epic\UE_5.3\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "G:\Epic\Unreal projects\VertigoGit\Vertigo.uproject" -run=VTGLeechReach -unattended -nopause -nosplash -NullRHI
```

只读。把 mesh 按 ShrinkShoot 逐帧蒙皮，印出每个时刻触须离中心最远多远（水平），和 montage 上 notify 的时间。
换了动画或 mesh 之后用它重量范围攻击的半径。加 `-ApplyRadius=230` 会把这个数写进 Shrink Shoot 的
`Modifier.X`（伤害半径 = 地上红圈）和 `Targeting.MaxDistance`（离太远就不放），写前备份到 `Scripts/LeechReach/Backup`。
**不要为了改半径跑 `-Apply`**：那个会重建整张相位表。

改完任何数值，重跑生成表：

```powershell
& "G:\Epic\UE_5.3\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "G:\Epic\Unreal projects\VertigoGit\Vertigo.uproject" -run=VTGBalance -unattended -nopause -nosplash -NullRHI
```
