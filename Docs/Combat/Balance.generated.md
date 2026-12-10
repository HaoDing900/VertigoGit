# 平衡真值表（自动生成，别手改）

**这张表回答：现在的数到底是多少、按这些数打起来要多久、以及「打断」现在由什么决定。**

重跑（先关编辑器）：

```
-run=VTGBalance
```

和 [Registry.generated.md](Registry.generated.md) 的分工：生成表印**蓝图里的值**，并逐个旋钮解释它管什么；这张表把这些值和地图里摆着的实例对一遍，并把它们乘开、除开，算成 TTK 和 TTD。两张表都不手写。

---

## 1. Sa：血量与每秒输出

`BP_Player_Sa` 的 `MaxHealth_Normal` = **100**。

**每一招的伤害跟着动画走**，时间也是：接招时刻 = 上一招的 `Attack` 条开口，命中时刻 = 这一招的 `Notify_Damage`。

两个时长，回答的问题不一样：

- **到最后一击**：敌人被压制多久。
- **到能重新起手**：再加上最后一招到 `Move` 条为止的收招。**每秒输出只能除这个**，不然单按一下会显得是全游戏最强的招 —— 一拳 0.18 秒打中，但下一拳不可能 0.18 秒后就出。

### DA_ComboTree_Hammer

| 招式 | 类型 | 伤害 | 顿帧 s | 失衡 | 判定 @s | Attack 条 @s |
|---|---|---|---|---|---|---|
| `H01` | HammerLight | 40 | 0.07 | 35 | 0.43 | 0.82 |
| `H02` | HammerLight | 40 | 0.07 | 35 | 0.31 | 0.66 |
| `H03` | HammerHeavy | 60 | 0.1 | 80 | 0.97 | 1.50 |
| `R01` | RightLight | 10 | 0.07 | 10 | 0.36 | 0.38 |
| `R02` | RightHeavy | 20 | 0.08 | 15 | 0.43 | 0.90 |
| `C01` | HammerCharged | 90 | 0.1 | 200 | 1.03 | 0.00 |

**持续每秒输出前 8 的连段**（重复打这一套、中间用移动收招；`!` = 有一步缺判定或缺条，时间不完整）：

| 连段 | 总伤害 | 到最后一击 s | 到能重新起手 s | **持续每秒** | 终段 |
|---|---|---|---|---|---|
| `LL` | 80 | 1.12 | 1.62 | **49.49** |  |
| `LLRLL` | 170 | 2.98 | 3.47 | **48.93** |  |
| `LLRL` | 130 | 2.29 | 2.79 | **46.55** |  |
| `LRLL` | 130 | 2.32 | 2.81 | **46.18** |  |
| `RLL` | 90 | 1.50 | 2.00 | **45.08** |  |
| `LLLRL` | 190 | 3.79 | 4.30 | **44.22** |  |
| `RLLRL` | 140 | 2.67 | 3.17 | **44.13** |  |
| `RLRLL` | 140 | 2.70 | 3.19 | **43.82** |  |

下面的 TTK 都按 **49.49 每秒**（`LL`）算：理想的不停手，不含靠近、空挥和闪避。实战只会更慢。

### DA_ComboTree_Unarmed

| 招式 | 类型 | 伤害 | 顿帧 s | 失衡 | 判定 @s | Attack 条 @s |
|---|---|---|---|---|---|---|
| `L01` | LeftLight | 10 | 0.07 | 8 | 0.18 | 0.28 |
| `L02` | LeftLight | 10 | 0.07 | 8 | 0.12 | 0.25 |
| `L03` | LeftHeavy | 15 | 0.1 | 20 | 0.26 | 0.45 |
| `R01` | RightLight | 10 | 0.07 | 8 | 0.36 | 0.38 |
| `R02` | RightHeavy | 15 | 0.08 | 12 | 0.43 | 0.90 |
| `C01` | LeftCharged | 22.5 | 0.1 | 50 | 0.23 | 0.00 |

**持续每秒输出前 8 的连段**（重复打这一套、中间用移动收招；`!` = 有一步缺判定或缺条，时间不完整）：

| 连段 | 总伤害 | 到最后一击 s | 到能重新起手 s | **持续每秒** | 终段 |
|---|---|---|---|---|---|
| `LLRLL` | 50 | 1.31 | 1.53 | **32.77** |  |
| `LL` | 20 | 0.40 | 0.62 | **32.49** |  |
| `LRLL` | 40 | 1.06 | 1.28 | **31.37** |  |
| `LLLRL` | 55 | 1.54 | 1.77 | **31** |  |
| `LLL` | 35 | 0.79 | 1.15 | **30.42** | 是 |
| `LRLLL` | 55 | 1.45 | 1.81 | **30.38** | 是 |
| `LLRL` | 40 | 1.09 | 1.32 | **30.27** |  |
| `RLRLL` | 50 | 1.44 | 1.66 | **30.21** |  |

下面的 TTK 都按 **32.77 每秒**（`LLRLL`）算：理想的不停手，不含靠近、空挥和闪避。实战只会更慢。

---

## 2. 敌人数值：蓝图里的 vs 地图里摆着的

**两行应该一样。** 蓝图里的值就是游戏里跑的；对不上说明地图实例改了数，见第 6 节。子蓝图改过的组件数值按子蓝图自己的读（不是父蓝图的）。

数值完全相同的实例合成一行，`×N` 是个数。

| 敌人 | 在哪 | HP | 攻击力 | MaxPosture | 架势破后自我硬直 s | `InterruptedBy`（蓝图里填的；挂了 Posture 组件的敌人运行时被第 7 节的格子覆盖） | 受击动画 |
|---|---|---|---|---|---|---|---|
| `BP_Boss_SeaMonster_BackUp` | 类默认 | 1000 | 10 | 1000 | 4 | **空** | AM_EggProducer_GotHit ×4 |
| `BP_Boss_SeaMonster_CombatLab` | 类默认 | 700 | 10 | 1000 | 4 | **空** | AM_EggProducer_GotHit ×4 |
| `BP_Boss_SeaMonster_L3Sewer` | 类默认 | 700 | 10 | 1000 | 4 | **空** | AM_EggProducer_GotHit ×4 |
| `BP_Boss_StrandedStarSpine` | 类默认 | 4000 | 10 | 1000 | 4 | Heavy（NewEnumerator2） | **空** |
| `BP_Enm_AbyssLeech` | 类默认 | 900 | 40 | 100 | 6 | Heavy（NewEnumerator2） | AM_AbyssLeech_Hit_Fwd, AM_AbyssLeech_Hit_Bwd, AM_AbyssLeech_Hit_L, AM_AbyssLeech_Hit_R |
| `BP_Enm_AbyssLeech_Crust` | 类默认 | 900 | 40 | 100 | 6 | Heavy（NewEnumerator2） | AM_AbyssLeech_Hit_Fwd, AM_AbyssLeech_Hit_Bwd, AM_AbyssLeech_Hit_L, AM_AbyssLeech_Hit_R |
| `BP_SeaMonster_Egg` | 类默认 | 150 | 10 | 1000 | 6 | Heavy（NewEnumerator2） | AM_SeaMonsterEgg_GotHit ×4 |
| `BP_Boss_SeaMonster_L3Sewer` | `L_SewerUnderApartment` | 700 | 10 | 1000 | 4 | **空** | AM_EggProducer_GotHit ×4 |
| `BP_SeaMonster_Egg` | `L_SewerUnderApartment` ×9, `CombatLab1` ×5 | 150 | 10 | 1000 | 6 | Heavy（NewEnumerator2） | AM_SeaMonsterEgg_GotHit ×4 |
| `BP_Enm_AbyssLeech` | `CombatLab1` | 900 | 40 | 100 | 6 | Heavy（NewEnumerator2） | AM_AbyssLeech_Hit_Fwd, AM_AbyssLeech_Hit_Bwd, AM_AbyssLeech_Hit_L, AM_AbyssLeech_Hit_R |
| `BP_Enm_AbyssLeech_Crust` | `CombatLab1` | 900 | 40 | 100 | 6 | Heavy（NewEnumerator2） | AM_AbyssLeech_Hit_Fwd, AM_AbyssLeech_Hit_Bwd, AM_AbyssLeech_Hit_L, AM_AbyssLeech_Hit_R |
| `BP_Boss_SeaMonster_CombatLab` | `CombatLab1` | 700 | 10 | 1000 | 4 | **空** | AM_EggProducer_GotHit ×4 |

---

## 3. TTK 与 TTD（只算地图里真的摆着的）

TTK = 这个敌人的 HP / Sa 的持续每秒输出 **32.77**（第 1 节，理想不停手）。TTD = Sa 的 100 点血 / 这一招的伤害。

目标：TTK **8-15 秒**，轻击 **8-12 次**致死，重击 **4-6 次**致死。一招算轻还是算重是设计决定，所以两列都印。

### `BP_Boss_SeaMonster_L3Sewer` —— `L_SewerUnderApartment`

HP 700 → **TTK 21.4 秒**（偏慢）

| 它的招 | 乘数 | **实际伤害** | 打死 Sa 要几下 | 当轻击 | 当重击 |
|---|---|---|---|---|---|
| **Toxic Gas** | 1.2 | **12** | 8.3 | 达标 | 偏慢 |
| **Spawn Eggs** | - | **-** | - | - | - |
| **AcidSpit** | 1.12 | **11.25** | 8.9 | 达标 | 偏慢 |
| **Headbutt** | 2.25 | **22.5** | 4.4 | 偏快 | 达标 |

### `BP_SeaMonster_Egg` —— `L_SewerUnderApartment` ×9, `CombatLab1` ×5

HP 150 → **TTK 4.6 秒**（偏快）

| 它的招 | 乘数 | **实际伤害** | 打死 Sa 要几下 | 当轻击 | 当重击 |
|---|---|---|---|---|---|
| **Gas Burst** | 0.35 | **3.5** | 28.6 | 偏慢 | 偏慢 |
| **冲撞（组件，不是技能）** | - | **10** | 10.0 | 达标 | 偏慢 |
| **毒气（组件，不是技能）** | - | **5** | 20.0 | 偏慢 | 偏慢 |

### `BP_Enm_AbyssLeech` —— `CombatLab1`

HP 900 → **TTK 27.5 秒**（偏慢）

| 它的招 | 乘数 | **实际伤害** | 打死 Sa 要几下 | 当轻击 | 当重击 |
|---|---|---|---|---|---|
| **Tentacle Swing** | 1 | **40** | 2.5 | 偏快 | 偏快 |
| **Shrink Shoot** | 0.6 | **24** | 4.2 | 偏快 | 达标 |

### `BP_Enm_AbyssLeech_Crust` —— `CombatLab1`

HP 900 → **TTK 27.5 秒**（偏慢）

| 它的招 | 乘数 | **实际伤害** | 打死 Sa 要几下 | 当轻击 | 当重击 |
|---|---|---|---|---|---|
| **Tentacle Swing** | 1 | **40** | 2.5 | 偏快 | 偏快 |
| **Shrink Shoot** | 0.6 | **24** | 4.2 | 偏快 | 达标 |

### `BP_Boss_SeaMonster_CombatLab` —— `CombatLab1`

HP 700 → **TTK 21.4 秒**（偏慢）

| 它的招 | 乘数 | **实际伤害** | 打死 Sa 要几下 | 当轻击 | 当重击 |
|---|---|---|---|---|---|
| **Toxic Gas** | 1.2 | **12** | 8.3 | 达标 | 偏慢 |
| **Spawn Eggs** | - | **-** | - | - | - |
| **AcidSpit** | 1.12 | **11.25** | 8.9 | 达标 | 偏慢 |
| **Headbutt** | 2.25 | **22.5** | 4.4 | 偏快 | 达标 |

> 没摆在这三张图里的：`BP_Boss_SeaMonster_BackUp`、`BP_Boss_StrandedStarSpine`。只有类默认值，按它算出的 TTK/TTD 没有意义，不列。

---

## 4. 工具箱自带的架势条（已退役，失衡看第 7 节）

工具箱敌人身上都有 `Posture` / `MaxPosture` / `StunDuration`。**我们不用它**：失衡走我们自己的组件（第 7 节）。一个敌人身上可以有两根我们的条（失衡 + 外甲），但那两根都是 `UVTGPostureComponent` 的，和工具箱这一套没有关系。这一节证明它的唯一入口是 `GetStaggerInfo` 回的 `PostureDamage`，而 Sa 回 0（第 5 节），所以它不会动。

**谁给它赋值、赋的是什么**：

| 在哪 | 变量 | 赋的值 |
|---|---|---|
| `BPC_Boss_Behavior` · `EventGraph` | `Posture` | `Posture` = 接线 ← Get MaxPosture · MaxPosture〔（无参数）〕 |
| `BPC_Boss_Behavior` · `DecreasePosture` | `Posture` | `Posture` = 接线 ← Clamp (Float) · ReturnValue〔`Value` = 接线 ← float - float · ReturnValue；`Min` = `0.0`；`Max` = 接线 ← Get MaxPosture · MaxPosture〕 |

**谁调用架势相关的函数、传了什么**（接线来自纯节点时多展开一层，所以 `Select` 选的是哪几个数也看得到）：

| 在哪 | 函数 | 参数 |
|---|---|---|
| `BP_Boss_Base` · `TakeDamageBoss` | `DecreasePosture` | `self` = 接线 ← Reroute Node · OutputPin〔`InputPin` = 接线 ← Get Boss Behavior · Boss Behavior〕；`Amount` = 接线 ← Select · ReturnValue〔`Option 0` = 接线 ← Get Stagger Info · PostureDamage；`Option 1` = `0.0`；`Index` = 接线 ← Reroute Node · OutputPin〕 |
| `BPC_Boss_Behavior` · `EventGraph` | `OnChangePostureState` | `Stunned` = `false` |
| `BPC_Boss_Behavior` · `DecreasePosture` | `OnChangePostureState` | `Stunned` = `true` |

图是活的，但唯一的入口是上表里 `DecreasePosture` 的 `Amount` = `GetStaggerInfo` 的 `PostureDamage`。Sa 回 0，所以这根条永远满着。**不要让 Sa 回非 0**：那会多出一根谁都不管的条。要给敌人加第二根条（外甲），用第 7 节的 Armor 列。

> 扫了 `/Game/AI/BossAIToolkit`、`/Game/Characters`、`/Game/ThirdPerson/Blueprints` 下的 181 个蓝图（跳过 `BackUp` 文件夹），只看蓝图节点。

---

## 5. HitType：工具箱自带的「冲击等级」

敌人**技能期间**能不能被打断 = 这一下的 HitType 在不在它的 `InterruptedBy` 里（挂了 Posture 组件的敌人，这个数组由第 7 节的格子和窗口每帧写入）。所以要知道三件事：HitType 有哪几档、Sa 的攻击带的是哪一档、Boss 受伤的入口从哪读它。

枚举 `E_HitType`：

| 值 | 名字 |
|---|---|
| 0 | Light（NewEnumerator1） |
| 1 | Heavy（NewEnumerator2） |

**Sa 打敌人用的是哪个伤害类型**（她蓝图里所有施加伤害的调用，看 `DamageTypeClass`）：

| 在哪 | 函数 | 参数 |
|---|---|---|
| `BP_Player_Sa` · `EventGraph` | `ApplyPointDamage` | `DamagedActor` = 接线 ← Reroute Node · OutputPin〔`InputPin` = 接线 ← Reroute Node · OutputPin〕；`BaseDamage` = 接线 ← Get Far Damage · Far Damage〔（无参数）〕；`HitFromDirection` = 接线 ← Reroute Node · OutputPin〔`InputPin` = 接线 ← Reroute Node · OutputPin〕；`HitInfo` = 接线 ← Reroute Node · OutputPin〔`InputPin` = 接线 ← Reroute Node · OutputPin〕；`EventInstigator` = `（空）`；`DamageCauser` = 接线 ← Self-Reference · self〔（无参数）〕；`DamageTypeClass` = `/Game/AI/BossAIToolkit/Blueprints/DamageTypes/BP_DamageType_Default.BP_DamageType_Default_C` |
| `BP_Player_Sa` · `EventGraph` | `ApplyPointDamage` | `DamagedActor` = 接线 ← Reroute Node · OutputPin〔`InputPin` = 接线 ← Reroute Node · OutputPin〕；`BaseDamage` = 接线 ← Get Near Damage · Near Damage〔（无参数）〕；`HitFromDirection` = 接线 ← Reroute Node · OutputPin〔`InputPin` = 接线 ← Reroute Node · OutputPin〕；`HitInfo` = 接线 ← Reroute Node · OutputPin〔`InputPin` = 接线 ← Reroute Node · OutputPin〕；`EventInstigator` = `（空）`；`DamageCauser` = 接线 ← Self-Reference · self〔（无参数）〕；`DamageTypeClass` = `/Game/AI/BossAIToolkit/Blueprints/DamageTypes/BP_DamageType_Default.BP_DamageType_Default_C` |
| `BP_Player_Sa` · `EventGraph` | `ApplyPointDamage` | `DamagedActor` = 接线 ← For Each Loop · Array Element；`BaseDamage` = 接线 ← Get Attack Damage · ReturnValue〔`Actor` = `（空）`〕；`HitFromDirection` = 接线 ← Get Actor Forward Vector · ReturnValue〔（无参数）〕；`HitInfo` = 接线 ← Make Hit Result · ReturnValue〔`bBlockingHit` = `false`；`bInitialOverlap` = `false`；`Time` = `0.0`；`Distance` = `0.0`；`Location` = `0, 0, 0`；`ImpactPoint` = `0, 0, 0`；`Normal` = `0,0,1`；`ImpactNormal` = `0,0,1`；`PhysMat` = `（空）`；`HitActor` = `（空）`；`HitComponent` = `（空）`；`HitBoneName` = `None`；`BoneName` = `None`；`HitItem` = `0`；`ElementIndex` = `0`；`FaceIndex` = `0`；`TraceStart` = `0, 0, 0`；`TraceEnd` = `0, 0, 0`〕；`EventInstigator` = 接线 ← Get Controller · ReturnValue〔（无参数）〕；`DamageCauser` = 接线 ← Self-Reference · self〔（无参数）〕；`DamageTypeClass` = `/Game/AI/BossAIToolkit/Blueprints/DamageTypes/BP_DamageType_Default.BP_DamageType_Default_C` |
| `BP_Player_Sa` · `EventGraph` | `ApplyDamage` | `DamagedActor` = 接线 ← Reroute Node · OutputPin〔`InputPin` = 接线 ← Break Hit Result · HitActor〕；`BaseDamage` = `100.000000`；`EventInstigator` = `（空）`；`DamageCauser` = `（空）`；`DamageTypeClass` = `/Script/Engine.DamageType` |

**每个伤害类型带着什么**（HitType 和架势伤害挂在伤害类型上，敌人受伤时用 `Get Stagger Info` 读）：

| 伤害类型 | HitType / 架势 |
|---|---|
| `BP_DamageType_Bleed` | （没有 HitType / 架势字段） |
| `BP_DamageType_Default` | （没有 HitType / 架势字段） |
| `BP_DamageType_Fire` | （没有 HitType / 架势字段） |
| `BP_DamageType_HeavyStrike` | （没有 HitType / 架势字段） |
| `BP_DamageType_Overtime` | （没有 HitType / 架势字段） |
| `BP_DamageType_Poison` | （没有 HitType / 架势字段） |
| `BP_DamageType_Strike` | （没有 HitType / 架势字段） |
| `BP_DamageType_Unblockable` | （没有 HitType / 架势字段） |
| `DamageTypeMelee` | （没有 HitType / 架势字段） |
| `DT_EggImpact` | （没有 HitType / 架势字段） |

**工具箱在哪读它**（所有对 `*Stagger*`、`*HitReact*` 的调用）：

| 在哪 | 函数 | 参数 |
|---|---|---|
| `BP_Boss_Base` · `TakeDamageBoss` | `GetStaggerInfo` | `self` = 接线 ← Get DamageCauser · DamageCauser〔（无参数）〕 |
| `BP_Boss_Base` · `TakeDamageBoss` | `PlayHitReact` | `self` = 接线 ← Reroute Node · OutputPin〔`InputPin` = 接线 ← Reroute Node · OutputPin〕；`HitLocation` = 接线 ← Reroute Node · OutputPin〔`InputPin` = 接线 ← Reroute Node · OutputPin〕；`HitBone` = 接线 ← Reroute Node · OutputPin〔`InputPin` = 接线 ← Reroute Node · OutputPin〕；`HitType` = 接线 ← Get LocHitType · LocHitType〔（无参数）〕；`Blocking` = 接线 ← Reroute Node · OutputPin〔`InputPin` = 接线 ← Reroute Node · OutputPin〕 |
| `BP_Player_BossAIToolkit` · `TakeDamage` | `OnHitReact` | `Blocking` = 接线 ← Get Blocked · Blocked〔（无参数）〕 |

**谁回答 `GetStaggerInfo`**（`BI_Ability` 接口；没实现的 actor 被问到时回的是零值 = Light、架势 0）：

| 蓝图 | 返回 |
|---|---|
| `BI_Ability` | `PostureDamage` = `0.0`；`HitType` = `NewEnumerator1` |
| `BP_Ability_DoNothing` | `PostureDamage` = `0.0`；`HitType` = `NewEnumerator1` |
| `BP_BossAbility_Base` | `PostureDamage` = 接线 ← float * float · ReturnValue〔`A` = 接线 ← Get Final Damage · FinalDamage〔（无参数）〕；`B` = `0.200000`〕；`HitType` = 接线 ← Break F_BossAbilityDamage · HitType_34_50C865354B7B19A57B87129FB9E80E9F〔`F_BossAbilityDamage` = 接线 ← Break F_BossAbility · Damage_79_045879CF4A32CEC479823994B9FB52C2〔`F_BossAbility` = 接线 ← Get AbilityInfo · AbilityInfo〕〕 |
| `BP_Player_BossAIToolkit` | `PostureDamage` = 接线 ← Select · ReturnValue〔`NewEnumerator1` = `8.000000`；`NewEnumerator2` = `15.000000`；`Index` = 接线 ← Get AttackType · AttackType〔（无参数）〕〕；`HitType` = 接线 ← Reroute Node · OutputPin〔`InputPin` = 接线 ← Get AttackType · AttackType〔（无参数）〕〕 |
| `BP_Player_Sa` | `PostureDamage` = `0.0`；`HitType` = `NewEnumerator1` |
| `BP_Player_Sa` | `PostureDamage` = `0.0`；`HitType` = `NewEnumerator2` |

**HitType 变量在哪被赋值**（攻击的冲击等级要改变任何事，都得在这里进来）：

| 在哪 | 变量 | 赋的值 |
|---|---|---|
| `BP_Boss_Base` · `TakeDamageBoss` | `LocHitType` | `LocHitType` = 接线 ← Get Stagger Info · HitType |

---

## 6. 地图实例覆盖（应该是空的）

规矩：**战斗数值写在蓝图里，不在地图里的实例上改。** 这样打开蓝图看到的就是游戏里跑的。下面每一行都是地图偷偷改掉的一个数：蓝图里写一个，游戏里跑另一个，而且以后改蓝图它也不跟着变。

修法：数值写进蓝图，再在地图里那个实例的属性上右键 → Reset to Default。只看数值：实例上的名字、Stage 这类是「摆在哪、哪一段醒来」，本来就该每个实例不同。

**没有。** 地图里每个战斗角色的数都和它的蓝图一致：打开蓝图看到的就是游戏里跑的。

---

## 7. 失衡：我们自己的那根条

规则和公式见 [Posture.md](Posture.md)。数字住四处，每个只有一份：

- **Sa 每一下打多少**：连招树 `AttackTypes` 的 `Posture`（第 1 节的「失衡」列）。
- **情况加成**：项目设置 → Game → Vertigo Combat → Posture。
- **敌人这边**（条、回复、破架、格挡、还手、受击动画）：`/Game/Characters/DT_EnemyTypes`，一行一种敌人；敌人蓝图的 `Posture` 组件只选行名。

情况加成：**反击**（敌人正在出招时打中）×1.5；**完美闪避后的第一下**（1.5 秒内）×2。下面的秒数都不含加成：理想的不停手、不反击。

`DA_ComboTree_Hammer` 压失衡最快的连段：`LLL`，一套 150 失衡 / 3.25 s = **每秒 46.13**。

`DA_ComboTree_Unarmed` 压失衡最快的连段：`LLL`，一套 36 失衡 / 1.15 s = **每秒 31.29**。

**敌人类型**（`DT_EnemyTypes`）。破架秒数 = 条长 / 那套连段的每秒失衡；一直压着打，回复永远等不到开始。

| 类型 | 条长 | 停手几秒开始回 | 每秒回 | 破了 | 持续 s | 显示条 | Hammer 破架 s | Unarmed 破架 s | 谁用 |
|---|---|---|---|---|---|---|---|---|---|
| `Human` | 80 | 1.5 | 30 | Execution | 2 | 是 | **1.73** | **2.56** | `BP_Enm_BarFighter`, `BP_Enm_StreetGoon1Misto`, `BP_Enm_StreetGoon2Nara` |
| `Egg` | 100 | 1.5 | 30 | Free Hits | 2 | 否 | **2.17** | **3.20** | `BP_SeaMonster_Egg` |
| `SewerBoss` | 250 | 2 | 25 | Free Hits | 2.5 | 是 | **5.42** | **7.99** | `BP_Boss_SeaMonster_CombatLab`, `BP_Boss_SeaMonster_L3Sewer` |
| `HumanBat` | 80 | 1.5 | 30 | Execution | 2 | 是 | **1.73** | **2.56** | `BP_Enm_SteetGoon3_Brosky` |
| `AbyssLeech` | 70 | 1.2 | 35 | Free Hits | 4.3 | 是 | **1.52** | **2.24** | `BP_Enm_AbyssLeech`, `BP_Enm_AbyssLeech_Crust` |

**每个挂了失衡的敌人：先破架还是先打死**（都按空手最快的连段算）。破架时间比 TTK 还长，这只敌人就等于没有失衡。

| 敌人 | 类型 | HP | 空手 TTK s | 空手破架 s | 先 |
|---|---|---|---|---|---|
| `BP_Boss_SeaMonster_CombatLab` | `SewerBoss` | 700 | 23.01 | 7.99 | 破架 |
| `BP_Boss_SeaMonster_L3Sewer` | `SewerBoss` | 700 | 23.01 | 7.99 | 破架 |
| `BP_Enm_AbyssLeech` | `AbyssLeech` | 900 | 29.58 | 2.24 | 破架 |
| `BP_Enm_AbyssLeech_Crust` | `AbyssLeech` | 900 | 29.58 | 2.24 | 破架 |
| `BP_Enm_BarFighter` | `Human` | 200 | 6.57 | 2.56 | 破架 |
| `BP_Enm_SteetGoon3_Brosky` | `HumanBat` | 100 | 3.29 | 2.56 | 破架 |
| `BP_Enm_StreetGoon1Misto` | `Human` | 100 | 3.29 | 2.56 | 破架 |
| `BP_Enm_StreetGoon2Nara` | `Human` | 100 | 3.29 | 2.56 | 破架 |
| `BP_SeaMonster_Egg` | `Egg` | 150 | 4.93 | 3.20 | 破架 |

注：这里的空手 TTK 用的是**压失衡最快那套**的伤害，所以可能和第 3 节（按伤害最快那套）略有不同。

**格挡与还手**（`DT_EnemyTypes` 的 Guard 列）。一串里挨够「几下后举手」，就举手格挡：正面打来的不掉血（按武器漏一点）、不受击，但失衡照扣还乘倍数。举手的姿势出现后过了「举手多久还手」，失衡还没空，就还手。还手起手到拳头生效那一刻是霸体：挨打不停、照吃失衡（还算反击加成）。霸体秒数 = 还手动画里第一个 `ANS_HitCollision` 的开始 / 动画速率。

| 类型 | 几下后举手 | 一串的最大间隔 s | 举手多久还手 s | 格挡失衡 × | 收尾技打格挡 × | 还手动画 | 霸体 s |
|---|---|---|---|---|---|---|---|
| `Human` | 3 | 1 | 0.8 | 1.25 | 2.5 | `A_UnarmedFightingAnimationsV1_2_IP1_Montage` | 0.23 |
| `Egg` | 不格挡 | | | | | | |
| `SewerBoss` | 不格挡 | | | | | | |
| `HumanBat` | 3 | 1 | 0.8 | 1.25 | 2.5 | `PrimaryAttack_C_Slow_Montage` | 0.17 |
| `AbyssLeech` | 不格挡 | | | | | | |

挡住时漏过去多少伤害，看 Sa 手里的武器（连招树的 `GuardDamageScale`）：`DA_ComboTree_Hammer` 0%，`DA_ComboTree_Unarmed` 0%。

**外甲**（`DT_EnemyTypes` 的 Armor 列）。有甲的个体（敌人蓝图 `Posture` 组件上的 `bStartArmored`）先掉这根蓝条：它**永不回复**，空了外甲就永久脱落、敌人张开一段时间，之后按同一行的无甲数值继续打。有甲期间默认不受击。两种形态共用一行，所以调一次就两边都变。

| 类型 | 甲条 | 破甲张开 s | 有甲不受击 | 破甲动画 | Hammer 破甲 s | Unarmed 破甲 s |
|---|---|---|---|---|---|---|
| `AbyssLeech` | 420 | 4 | 是 | `AM_AbyssLeech_YieldNRecover` | **3.64** | **53.69** |

每把武器对外甲的两个数（连招树的 `ArmorPostureScale` / `ArmorDamageScale`）：**失衡倍数**决定上面那几列，**伤害倍数**决定有甲时能打进去多少血。

| 武器 | 打甲失衡 × | 打甲伤害 × |
|---|---|---|
| `DA_ComboTree_Hammer` | 2.5 | 50% |
| `DA_ComboTree_Unarmed` | 0.25 | 10% |

**敌人出招时能不能被打断**（`DT_EnemyTypes` 的 Interrupt 两列 + 招式 montage 上的 `VTG Interruptible`）。窗口里按格子算，窗口外（出手那一段）什么都打不断；没窗口的 montage 整段按格子。工具箱敌人蓝图里的 `InterruptedBy` 运行时被这两样覆盖，填了也不算。格子只管「打断」：人类的出招霸体、举手格挡、还手照常叠在上面，任何一个说不行就不行。

| 类型 | 有甲时 | 没甲 / 破甲后 | 用它的敌人 |
|---|---|---|---|
| `Human` | （没甲） | 任何一下 | `BP_Enm_BarFighter` `BP_Enm_StreetGoon1Misto` `BP_Enm_StreetGoon2Nara` |
| `Egg` | （没甲） | **只有收尾技** | `BP_SeaMonster_Egg` |
| `SewerBoss` | （没甲） | **打不断** | `BP_Boss_SeaMonster_CombatLab` `BP_Boss_SeaMonster_L3Sewer` |
| `HumanBat` | （没甲） | 任何一下 | `BP_Enm_SteetGoon3_Brosky` |
| `AbyssLeech` | **打不断** | **只有收尾技** | `BP_Enm_AbyssLeech` `BP_Enm_AbyssLeech_Crust` |

| 招式 montage | 谁用 | 长 s | 出手 s | 可打断窗口 s |
|---|---|---|---|---|
| `AM_EggProducer_AcidSpit` | `BP_Boss_SeaMonster_CombatLab` `BP_Boss_SeaMonster_L3Sewer` `BP_SeaMonster_Egg` | 2.62 | 0.85–1.50 | 0.00–0.85，1.50–2.62 |
| `AM_EggProducer_Headbutt` | `BP_Boss_SeaMonster_CombatLab` `BP_Boss_SeaMonster_L3Sewer` `BP_SeaMonster_Egg` | 2.62 | 0.79–1.10 | 0.00–0.79，1.22–2.62 |
| `AM_AbyssLeech_AttackSwing` | `BP_Enm_AbyssLeech` `BP_Enm_AbyssLeech_Crust` | 7.24 | 2.24–4.26 | 4.34–7.24 |
| `AM_AbyssLeech_ShrinkShoot` | `BP_Enm_AbyssLeech` `BP_Enm_AbyssLeech_Crust` | 4.76 | 1.41–1.94 | 1.97–4.76 |
| `A_UnarmedFightingAnimationsV1_10_IP_Montage` | `BP_Enm_BarFighter` `BP_Enm_SteetGoon3_Brosky` `BP_Enm_StreetGoon1Misto` `BP_Enm_StreetGoon2Nara` | 3.80 | 0.26–2.42 | 0.00–0.26，2.42–3.80 |
| `A_UnarmedFightingAnimationsV1_2_IP1_Montage` | `BP_Enm_BarFighter` `BP_Enm_SteetGoon3_Brosky` `BP_Enm_StreetGoon1Misto` `BP_Enm_StreetGoon2Nara` | 1.33 | 0.32–1.15 | 0.00–0.32，1.15–1.33 |
| `A_UnarmedFightingAnimationsV1_7_IP_Montage` | `BP_Enm_BarFighter` `BP_Enm_SteetGoon3_Brosky` `BP_Enm_StreetGoon1Misto` `BP_Enm_StreetGoon2Nara` | 2.40 | 0.50–1.63 | 0.00–0.50，1.63–2.40 |
| `PrimaryAttack_C_Slow_Montage` | `BP_Enm_SteetGoon3_Brosky` | 1.06 | 0.17–0.34 | 0.00–0.17，0.34–1.06 |
| `PrimaryAttack_D_Slow_Montage` | `BP_Enm_SteetGoon3_Brosky` | 1.22 | 0.15–0.34 | 0.00–0.15，0.34–1.22 |

**被打、破架、破甲时的样子**（`DT_EnemyTypes` 的 Hit Effect 两列 + `BreakCue` / `ArmorBreakCue`）。受击特效是 `DT_HitEffects` 的一行，在 Sa 每一下打中的位置播；收尾技换成同名 `.Large` 那一行（那一行有内容时）。受击特效空着 = 用敌人 `Combat Feedback` 组件上的 `HitEffect`（旧做法）。破架空着 = `DefaultGlassBreak`。

| 类型 | 受击 | 有甲时受击 | 破架 | 破甲 |
|---|---|---|---|---|
| `Human` | （Combat Feedback 的） | （没甲） | `DefaultGlassBreak`（默认） | （没甲） |
| `Egg` | `Blood.Cyan.Mid` | （没甲） | `DefaultGlassBreak`（默认） | （没甲） |
| `SewerBoss` | （Combat Feedback 的） | （没甲） | `DefaultGlassBreak`（默认） | （没甲） |
| `HumanBat` | （Combat Feedback 的） | （没甲） | `DefaultGlassBreak`（默认） | （没甲） |
| `AbyssLeech` | `Blood.Cyan.Mid` | `Impact.Rock` | `DefaultGlassBreak`（默认） | `ArmorBreak_Rock` |

| 受击分类（`DT_HitEffects` 的行） | 特效 | 声音 | 大小 | 停止发射 s |
|---|---|---|---|---|
| `Blood.Cyan.Mid` | `NS_BulletHit_Cyan_Med1` | — | 1.00 | 0.30 |
| `Blood.Cyan.Large` | （空） | — | 1.00 | 自己结束 |
| `Blood.Red.Mid` | `NS_BulletHit_Med` | — | 1.00 | 0.30 |
| `Blood.Red.Large` | `NS_BulletHit_High` | — | 1.00 | 0.30 |
| `Impact.Rock` | `NS_Impact_RockNSmoke` | — | 1.00 | 2.00 |
| `Impact.Wave` | （空） | — | 1.00 | 自己结束 |
| `Other` | （空） | — | 1.00 | 自己结束 |
