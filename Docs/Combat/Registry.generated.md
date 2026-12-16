# 战斗注册表（自动生成，别手改）

`-run=VTGCombatRegistry` 从**资产本身**读出来的。手改这个文件没有意义，下次生成就被盖掉。

**要改数值**：在编辑器里改资产 → 重跑生成 → 提交。没有需要同步的文档。

**要追溯历史**：`git log -p Docs/Combat/Registry.generated.md`。每一次调参都是这一个文件上的一个 diff，不用谁去写变更日志。

**规则、为什么、怎么扩展**不在这里，在 [CombatLevelNote.md](../CombatLevelNote.md)。

发现方式是**按约定**而不是按名单，所以新增的东西会自己出现在这里：

| 收录什么 | 靠什么找到 | 没出现在这里说明 |
|---|---|---|
| 敌人 | Blueprint 名字以 `BP_Enm` / `BP_Boss` / `BP_SeaMonster` / `BP_Enemy` 开头 | 命名没跟上约定 |
| 敌人的旋钮 | 它身上任何类名以 `VTG` 开头的组件 | 那个敌人的行为写在蓝图里，不在组件里 |
| 伤害类型（受击表） | 继承 `UDamageType` 的蓝图或 C++ 类 | — |
| 玩家招式 | 攻击模组文件夹里的 `*_Montage` | montage 不在那几个文件夹下 |
| 连招树 | 任何 `UVTGComboTree` 资产 | — |
| 玩家旋钮 | 对组件做反射，按 Category 分组 | 属性没标 `EditAnywhere` |

---

## 1. 玩家手感旋钮

`UVTGPlayerPresentationComponent`，在 `BP_Player_Sa` 上。**改这些不用编译**（组件 Class Defaults）。

*Combat|AuxPump*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `bAuxPumpEnabled` | `True` | C++ 默认 | Off: no charge, no leakage, and none of the feedback. |
| `MaxCharge` | `100.000000` | C++ 默认 | Full. Reaching it is what starts the leakage; it is never exceeded. |
| `NormalHitCharge` | `5.000000` | C++ 默认 | One landed attack that is not a finisher. |
| `HeavyHitCharge` | `10.000000` | C++ 默认 | One landed finisher, or a charge attack - the committed, wound-up hits. |
| `PerfectDodgeCharge` | `15.000000` | C++ 默认 | One perfect dodge. |
| `LeakageGraceSeconds` | `3.000000` | C++ 默认 | Grace before a full pump starts draining, in seconds. |
| `LeakageDecayPerSecond` | `8.000000` | C++ 默认 | How fast a leaking pump drains, per second. |
| `LeashedLeakageDecayPerSecond` | `3.920000` | C++ 默认 | The same drain while LEASHED. |
| `LeakageCue` | `(DataTable="/Script/Engine.DataTable'/Game/Characters/DT_CombatStateCues.DT_CombatStateCues'",RowName="AuxPumpLeakage")` | C++ 默认 | Played on her when the pump starts leaking, and stopped the moment it stops. |
| `LeakageFadeOutSeconds` | `0.500000` | C++ 默认 | How long the leakage's sound takes to fade when it is spent or drains away. |

*Combat|AuxPump|Discharge*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `DischargeRadius` | `350.000000` | C++ 默认 | How far the burst reaches from her, in cm. |
| `DischargePosture` | `40.000000` | C++ 默认 | Posture taken from every enemy in reach, once each. |
| `DischargeDamage` | `0.000000` | C++ 默认 | Health taken from each, through the engine's damage path. |
| `DischargeDamageType` | `BP_DamageType_Default_C` | C++ 默认 | The type DischargeDamage and ArcDamage are dealt as - it is what enemies read as how hard they were hit. |
| `DischargeHitStop` | `0.160000` | C++ 默认 | Freeze on her and on everything the burst reached: a tier of its own, above her heaviest blow's |
| `DischargeCameraPunch` | `1.000000` | C++ 默认 | The camera's FOV punch, in the same units as a landed hit's. |
| `DischargeShake` | `Sudden_Cam_Shake_Slight_C` | C++ 默认 | The third tier of camera shake: every landed hit shakes Sudden_Cam_Shake_Slight at 0. |
| `DischargeShakeScale` | `0.450000` | C++ 默认 |  |
| `DischargeCue` | `(DataTable="/Script/Engine.DataTable'/Game/Characters/DT_CombatStateCues.DT_CombatStateCues'",RowName="AuxPumpDischarge")` | C++ 默认 | The burst itself, played on her. |
| `ShockedCue` | `(DataTable="/Script/Engine.DataTable'/Game/Characters/DT_CombatStateCues.DT_CombatStateCues'",RowName="AuxPumpShocked")` | C++ 默认 | Played on each enemy the burst reached, at the row's Socket/Offset. |

*Combat|AuxPump|Leakage Arc*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `bLeakageArc` | `True` | C++ 默认 | While leaking, a blow she dodges takes ArcPosture off whoever threw it. |
| `ArcPosture` | `10.000000` | C++ 默认 | Posture taken from the attacker, once per dodge. |
| `ArcDamage` | `0.000000` | C++ 默认 | Health taken from the attacker, once per dodge. |
| `ArcHitStop` | `0.060000` | C++ 默认 | Freeze on the attacker an arc stung, about a light hit's. |
| `ArcCue` | `(DataTable="/Script/Engine.DataTable'/Game/Characters/DT_CombatStateCues.DT_CombatStateCues'",RowName="AuxPumpArc")` | C++ 默认 | Played on the attacker an arc stung. |

*Combat|Perfect Dodge*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `PerfectDodgeWindow` | `0.150000` | **蓝图**（C++ 默认 `0.100000`） | Perfect dodge: the reward sub-window inside the authored i-frame window. |
| `PerfectDodgeHealPercent` | `0.200000` | C++ 默认 | Fraction of MaxHealth_Normal one perfect dodge restores. |
| `PerfectDodgeSlowMoScale` | `0.400000` | C++ 默认 | Global time dilation held for the reward. |
| `PerfectDodgeSlowMoDuration` | `0.200000` | C++ 默认 | Slow motion length in real seconds; the timer compensates for the dilation it just applied. |
| `bPerfectDodgeKeepsPlayerSpeed` | `True` | C++ 默认 | Keep the player moving at normal speed while the world around them slows. |
| `PerfectDodgeOverlay` | `MI_Dodge_Hologram` | **蓝图**（C++ 默认 `None`） | Laid over every skeletal mesh on the player for the length of the reward, then taken off again. |
| `PerfectDodgeOverlaySeconds` | `0.250000` | C++ 默认 |  |
| `PerfectDodgeFlash` | `(DataTable="/Script/Engine.DataTable'/Game/Characters/DT_CombatStateCues.DT_CombatStateCues'",RowName="PerfectDodgeFlash")` | **蓝图**（C++ 默认 `()`） | The perfect dodge's own look, two rows of DT_CombatStateCues played on Sa the moment it pays: |
| `PerfectDodgeTrail` | `(DataTable="/Script/Engine.DataTable'/Game/Characters/DT_CombatStateCues.DT_CombatStateCues'",RowName="PerfectDodgeTrail")` | **蓝图**（C++ 默认 `()`） |  |

*Combat|Camera*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `HitPunchFOV` | `4.000000` | C++ 默认 | Combat camera. |
| `HitPunchSeconds` | `0.120000` | C++ 默认 |  |
| `DashMotionBlur` | `1.000000` | C++ 默认 | Motion blur held while the character is dashing or lunging: the reference's background streak. |
| `DashMotionBlurSeconds` | `0.200000` | C++ 默认 |  |
| `DashArmPull` | `0.000000` | C++ 默认 | Spring arm pulled in over the same window. |

*Combat|Hit Light*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `HitLightIntensity` | `12000.000000` | C++ 默认 | The light a landed hit throws: up on the frame of impact, then a fading pool on the ground. |
| `HitLightRadius` | `420.000000` | C++ 默认 |  |
| `HitLightSeconds` | `0.350000` | C++ 默认 |  |
| `HitLightColour` | `(R=1.000000,G=0.720000,B=0.350000,A=1.000000)` | C++ 默认 |  |

*Combat|Lock On*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `bShowLockOn` | `True` | C++ 默认 | Marks whoever the next swing will go to. |
| `LockOnColour` | `(R=1.000000,G=0.150000,B=0.150000,A=0.900000)` | C++ 默认 |  |
| `LockOnScale` | `0.750000` | C++ 默认 | Box size as a fraction of the target's own height on screen. |

*Combat|Off Screen*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `bShowOffScreenWarning` | `True` | C++ 默认 | Off removes the markers entirely. |
| `OffScreenWarningColour` | `(R=1.000000,G=0.100000,B=0.120000,A=1.000000)` | C++ 默认 |  |
| `OffScreenWarningSize` | `34.000000` | C++ 默认 | Half-width of the diamond, in pixels before DPI scaling. |
| `OffScreenWarningMargin` | `60.000000` | C++ 默认 | How far in from the edge it sits, so the marker is never half off the screen itself. |
| `OffScreenWarningHz` | `4.000000` | C++ 默认 | Blinks a second. |
| `OffScreenWarningLinger` | `0.600000` | C++ 默认 | How long a marker stays up after the attack that raised it is over. |

*Combat|Hit Reaction*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `HitBlood` | `NS_BulletHit_Cyan_Mist_SlightRed` | **蓝图**（C++ 默认 `None`） | The spray at the contact point. |
| `HitBloodHeight` | `70.000000` | C++ 默认 | How far up her body the spray sits. |
| `HitBloodScale` | `2.500000` | C++ 默认 | How much to blow the spray up by, so it reads at the distance the camera actually sits at. |
| `HitReactionCooldown` | `0.350000` | C++ 默认 | One reaction per window, however many times she is hit inside it. |

*Combat|Hit Reaction|Montages*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `HitReactFront` | `AM_Sa_HitReact_F` | **蓝图**（C++ 默认 `None`） | Chosen by where the hit came from, relative to the way she is facing. |
| `HitReactBack` | `AM_Sa_HitReact_B` | **蓝图**（C++ 默认 `None`） |  |
| `HitReactLeft` | `AM_Sa_HitReact_L` | **蓝图**（C++ 默认 `None`） |  |
| `HitReactRight` | `AM_Sa_HitReact_R` | **蓝图**（C++ 默认 `None`） |  |
| `HitReactHeavy` | `AM_Sa_HitReact_Heavy` | **蓝图**（C++ 默认 `None`） | A heavy hit (重击) plays this whatever side it came from: she is turned to face the attacker |
| `bPlayHitReactMontage` | `True` | C++ 默认 | Off leaves the shove, the blood and the camera and skips the animation. |

*Combat|Hit Reaction|Daze*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `DazeLook` | `(Saturation=0.250000,HighlightTint=(R=1.400000,G=0.850000,B=0.780000,A=1.000000),MidtoneTint=(R=1.120000,G=0.960000,B=0.950000,A=1.000000),ShadowTint=(R=0.750000,G=1.050000,B=1.150000,A=1.000000),ShadowLift=(R=0.000000,G=0.012000,B=0.018000,A=0.000000),Bloom=2.500000,Vignette=1.100000,Brightness=0.800000,Blur=0.550000,Fringe=2.500000,MotionBlur=1.000000,ZoomFOV=7.000000,ZoomInSeconds=0.200000,SwayDegrees=2.500000,SwayHz=0.800000,InSeconds=0.030000,OutSeconds=0.100000)` | C++ 默认 | The dazed screen a hit can leave: drained red-and-cyan colour, glowing lights, dark edges, out of focus, drifting. |

*Combat|Attack Motion*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `LungeDistance` | `260.000000` | C++ 默认 | Scripted forward motion for one attack: the reference closes distance with the swing itself |
| `LungeDuration` | `0.120000` | C++ 默认 | How long the push lasts. |
| `LungeTrail` | `(DataTable="/Script/Engine.DataTable'/Game/Characters/DT_CombatStateCues.DT_CombatStateCues'",RowName="AttackLungeTrail")` | **蓝图**（C++ 默认 `()`） | The streak she leaves while the lunge carries her: a DT_CombatStateCues row (a Niagara trail |
| `LungeStopDistance` | `160.000000` | C++ 默认 | Never close past this distance from the target, so the lunge stops at arm's length. |
| `LungeMaxTargetDistance` | `700.000000` | C++ 默认 | Beyond this the target is out of reach and the attack stays on the spot. |

*Combat|Hit Sound*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `PunchHitSound` | `SC_SaPunchHit_Light` | C++ 默认 | What her punch sounds like when it lands, light (L1 L2 R1) and heavy (L3 R2, the finishers). |
| `PunchHitSoundHeavy` | `SC_SaPunchHit_Heavy` | C++ 默认 |  |

*Combat|Attack Feel*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `HeavyLandedShake` | `Sudden_Cam_Shake_Slight_C` | C++ 默认 | A heavy hit (a finisher) that lands shakes her camera once more, on top of the tiny shake every |
| `HeavyLandedShakeScale` | `0.250000` | C++ 默认 |  |

*HUD*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `HeartFull` | `UI_SaHealth_Filled` | **蓝图**（C++ 默认 `None`） |  |
| `HeartEmpty` | `UI_SaHealth_Empty` | **蓝图**（C++ 默认 `None`） |  |
| `HeartHurt` | `UI_SaHealth_Hurt` | **蓝图**（C++ 默认 `None`） |  |
| `HeartRusty` | `UI_SaHealth_Rust` | C++ 默认 | The rusted form of a heart, for the ones RAW has shut. |
| `HitOverlay` | `InjuredOverlay` | C++ 默认 | Full-screen picture flashed when she is hit (fades out with the hit flash). |
| `HitOverlayOpacity` | `0.350000` | C++ 默认 | How opaque the HitOverlay picture is at the instant of the hit (0-1); it then fades out over the same time as before. |
| `ActionHUDClass` | `WBP_Action_C` | **蓝图**（C++ 默认 `None`） |  |
| `ActionHUDZOrder` | `-10` | C++ 默认 | Below the default viewport layer used by Narrative HUD. |

*Combat|Drug State*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `RawRustyHearts` | `2` | C++ 默认 | How many of the eight hearts RAW rusts shut. |
| `bRawHealthPenalty` | `True` | C++ 默认 | Off: RAW costs nothing. |
| `LeashedFlagName` | `Leashed?` | C++ 默认 | The GameInstance Blueprint bool that says she is medicated. |

> 被打的手感（击退、镜头、硬直、受击无敌）不在这里，按档列在第 4 节的受击表。

### 连招控制 `UVTGCombatComponent`（组件名 `Combat`）

缓冲、四种窗口、连招树的选择。**时机不在这里** —— 在 montage 的窗口条上，见第 5 节。

*Combat|Combo*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `DefaultTree` | `DA_ComboTree_Unarmed` | **蓝图**（C++ 默认 `None`） | Combo tree when nothing more specific matches - empty hands. |
| `WeaponTrees` | `(("SmolHammer", "/Script/Vertigo.VTGComboTree'/Game/Characters/Sa/Anm/Sa_Hammer/DA_ComboTree_Hammer.DA_ComboTree_Hammer'"))` | **蓝图**（C++ 默认 `()`） | Per melee weapon, keyed by the display name of the owner's CurrentMeleeWeapon (E_MeleeType): |

*Combat|Input*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `RightAttackAction` | `IA_AttackRight` | **蓝图**（C++ 默认 `None`） | The right-button attack. |
| `ChargeAction` | `IA_Fire` | **蓝图**（C++ 默认 `None`） | LMB (IA_Fire), read every frame to know whether it is still held. |
| `SwitchWeaponAction` | `IA_SwitchWeapon` | **蓝图**（C++ 默认 `None`） | The weapon switch button (E). |
| `MoveAction` | `IA_Move` | **蓝图**（C++ 默认 `None`） | Read for Move Cancel, so the stick counts even while the Blueprint ignores movement in a swing. |
| `MoveCancelDeadzone` | `0.300000` | C++ 默认 | How far the stick has to be pushed before it cancels a recovery into movement. |
| `MoveCancelBlendOut` | `0.150000` | C++ 默认 | Blend out of the move when movement takes over. |

*Combat|Debug*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `bDebugLog` | `False` | C++ 默认 | Log every request and its result. |

*Combat|Dodge*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `DodgeStartTime` | `0.020000` | C++ 默认 | Every dodge montage starts this far in, in montage seconds (the montage editor's timeline), so the |

*Combat|Blueprint Bridge*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `DodgeFunction` | `DodgeSystem` | C++ 默认 | Plays a dodge, with the Blueprint's own direction choice and gates. |
| `DamageFunction` | `DealPunchDmg` | C++ 默认 | Applies one hit; called when the attack montage's damage notify window opens. |
| `TargetFunction` | `FindNearestEnemy` | C++ 默认 | Picks the target to face; its object output (or CurrentTarget) is the one the swing turns to. |
| `ChainEndFunction` | `ResetCombo` | C++ 默认 | Run when an attack chain ends (not when it moves on to its next move), so the Blueprint's own flags come down. |
| `EquipFunction` | `EquipMeleeWeapon` | C++ 默认 | Equips an E_MeleeType value: shows the mesh, picks the locomotion set, raises the owner's own flags. |
| `WeaponVariable` | `CurrentMeleeWeapon` | C++ 默认 | The owner's byte/enum variable holding what is in her hands. |
| `OwnedWeaponsVariable` | `OwnedMeleeMask` | C++ 默认 | The owner's integer variable holding one bit per owned E_MeleeType value. |

---

## 2. 攻击并发（项目设置 → Game → Attack Concurrency）

`UVTGCombatSettings`，`config` 存盘，**改这些不用编译**。它只决定「谁能出手」，不碰任何单个敌人的行为。

*Attack Concurrency*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `MaxConcurrentAttackers` | `1` | C++ 默认 | How many enemies may have an attack in the air at the same moment. |
| `MinSecondsBetweenAttacks` | `0.650000` | C++ 默认 | Floor on the gap between two different enemies starting an attack. |
| `bRequireAttackerOnScreen` | `True` | C++ 默认 | A melee attack that starts where the player cannot see it is not a fair one. |
| `OnScreenMargin` | `0.050000` | C++ 默认 | How far outside the viewport still counts as on screen, as a fraction of its size. |
| `bHoldWhilePlayerStunned` | `True` | C++ 默认 | No new permission while the player is in hit stun: she cannot answer, so nothing may ask. |
| `bHoldWhilePlayerAttacking` | `False` | C++ 默认 | Off by default, on purpose. |
| `PermissionTimeout` | `6.000000` | C++ 默认 | Permission is dropped after this long whatever happens, so a death mid-swing cannot wedge it. |

*Posture*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `CounterPostureMultiplier` | `1.500000` | C++ 默认 | Posture: hitting an enemy that is mid-attack (its own swing or ability) multiplies the posture |
| `PerfectDodgePostureMultiplier` | `2.000000` | C++ 默认 | Posture: the first hit after a perfect dodge multiplies its posture by this. |
| `PerfectDodgeFollowUpSeconds` | `1.500000` | C++ 默认 | Posture: how long after a perfect dodge that first hit still counts as its follow-up. |

---

## 3. 敌人与它们的旋钮

不含 `/Game/AI/BossAIToolkit` 和 `/Game/Resource` 下的样例 —— 那些是工具箱自带的参考素材，不是这个游戏的敌人。

按命名约定找到 **11** 个。「VTG 组件」为 `—` 的，战斗行为全在蓝图或行为树里，没有可在这里列出的 C++ 旋钮。

| 敌人 | 父类 | VTG 组件 | 路径 |
|---|---|---|---|
| [BP_Boss_SeaMonster_BackUp](#bp_boss_seamonster_backup) | `BP_Boss_Base_C` | `VTGBossHealthBarComponent`, `VTGEnemyAudioComponent`, `VTGEnemyFeedbackComponent`, `BPC_Boss_Behavior_C` | `/Game/Characters/Monster/SeaMonsterBoss/BP_Boss_SeaMonster_BackUp` |
| [BP_Boss_SeaMonster_CombatLab](#bp_boss_seamonster_combatlab) | `BP_Boss_SeaMonster_L3Sewer_C` | `VTGBossHealthBarComponent`, `VTGEnemyAudioComponent`, `VTGEnemyFeedbackComponent`, `VTGAnchoredBossComponent`, `VTGPostureComponent`, `BPC_Boss_Behavior_C` | `/Game/Characters/Monster/SeaMonsterBoss/BP_Boss_SeaMonster_CombatLab` |
| [BP_Boss_SeaMonster_L3Sewer](#bp_boss_seamonster_l3sewer) | `BP_Boss_Base_C` | `VTGBossHealthBarComponent`, `VTGEnemyAudioComponent`, `VTGEnemyFeedbackComponent`, `VTGAnchoredBossComponent`, `VTGPostureComponent`, `BPC_Boss_Behavior_C` | `/Game/Characters/Monster/SeaMonsterBoss/BP_Boss_SeaMonster_L3Sewer` |
| [BP_Boss_StrandedStarSpine](#bp_boss_strandedstarspine) | `BP_Boss_Base_C` | `BPC_Boss_Behavior_C` | `/Game/Characters/Monster/StrandedStarspine/BP_Boss_StrandedStarSpine` |
| [BP_Enm_AbyssLeech](#bp_enm_abyssleech) | `BP_Boss_Base_C` | `VTGEnemyHealthBarComponent`, `VTGEnemyAudioComponent`, `VTGEnemyFeedbackComponent`, `VTGEnemyIdentityComponent`, `VTGAnchoredBossComponent`, `VTGPostureComponent`, `VTGSpawnEmergeComponent`, `VTGLeechColonyComponent`, `BPC_Boss_Behavior_C` | `/Game/Characters/Monster/AbyssLeech/BP_Enm_AbyssLeech` |
| [BP_Enm_AbyssLeech_Crust](#bp_enm_abyssleech_crust) | `BP_Enm_AbyssLeech_C` | `VTGEnemyHealthBarComponent`, `VTGEnemyAudioComponent`, `VTGEnemyFeedbackComponent`, `VTGEnemyIdentityComponent`, `VTGAnchoredBossComponent`, `VTGPostureComponent`, `VTGSpawnEmergeComponent`, `VTGLeechColonyComponent`, `BPC_Boss_Behavior_C` | `/Game/Characters/Monster/AbyssLeech/BP_Enm_AbyssLeech_Crust` |
| [BP_Enm_BarFighter](#bp_enm_barfighter) | `BP_AI_Base_C` | `VTGPostureComponent`, `VTGEnemyIdentityComponent` | `/Game/Characters/NPC/GenericOnes/DrunkBarFightGuy/BP_Enm_BarFighter` |
| [BP_Enm_SteetGoon3_Brosky](#bp_enm_steetgoon3_brosky) | `BP_AI_Base_C` | `VTGPostureComponent`, `VTGEnemyIdentityComponent` | `/Game/Characters/NPC/StreetGoons/BP_Enm_SteetGoon3_Brosky` |
| [BP_Enm_StreetGoon1Misto](#bp_enm_streetgoon1misto) | `BP_AI_Base_C` | `VTGPostureComponent`, `VTGEnemyIdentityComponent` | `/Game/Characters/NPC/StreetGoons/BP_Enm_StreetGoon1Misto` |
| [BP_Enm_StreetGoon2Nara](#bp_enm_streetgoon2nara) | `BP_AI_Base_C` | `VTGPostureComponent`, `VTGEnemyIdentityComponent` | `/Game/Characters/NPC/StreetGoons/BP_Enm_StreetGoon2Nara` |
| [BP_SeaMonster_Egg](#bp_seamonster_egg) | `BP_Boss_Base_C` | `VTGEnemyHealthBarComponent`, `VTGEnemyAudioComponent`, `VTGEnemyFeedbackComponent`, `VTGEnemyIdentityComponent`, `VTGEggKillReporterComponent`, `VTGEggChargeComponent`, `VTGPostureComponent`, `VTGSpawnEmergeComponent`, `BPC_Boss_Behavior_C` | `/Game/Characters/Monster/SeaMonsterBoss/BP_SeaMonster_Egg` |

### BP_Boss_SeaMonster_BackUp

**组件 `VTGBossHealthBarComponent`**

*Boss Health Bar*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `DisplayName` | `NSLOCTEXT("", "DA411B864E95F64276D74EB198486EC4", "目孵巢 (Eyed Broodnest)")` | **蓝图**（C++ 默认 ``） | Name shown above the bar. |
| `BarClass` | `WBP_BossHealthBar_C` | **蓝图**（C++ 默认 `None`） |  |
| `HideDelayAfterDeath` | `2.500000` | C++ 默认 | Seconds the emptied bar stays up after the boss dies. |
| `ViewportZOrder` | `10` | C++ 默认 |  |

*Boss Health Bar|Caustics*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `CausticOverlayMaterial` | `None` | C++ 默认 | Optional translucent material over the remaining health; configured per boss. |
| `CausticOverlayOpacity` | `0.400000` | C++ 默认 |  |

*Boss Health Bar|Source*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `HealthProperty` | `Health` | C++ 默认 | Property names on the health source component (numeric, numeric, bool). |
| `MaxHealthProperty` | `MaxHealth` | C++ 默认 |  |
| `InCombatProperty` | `InCombat` | C++ 默认 |  |

**组件 `VTGEnemyAudioComponent`**

*Enemy Audio|Music*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `MusicTrackId` | `None` | C++ 默认 | Row name in the shared combat-music table (Project Settings -> Vertigo -> VTG Combat Music). |
| `CombatMusic` | `07Cyberpunk_Attack__Cue` | **蓝图**（C++ 默认 `None`） | Set directly instead of MusicTrackId. |
| `MusicVolume` | `0.600000` | C++ 默认 |  |
| `MusicFadeInTime` | `2.000000` | C++ 默认 |  |
| `MusicFadeOutTime` | `3.000000` | C++ 默认 |  |
| `MusicHoldAfterDeath` | `1.500000` | C++ 默认 | Seconds the music keeps playing after the kill before it fades. |

*Enemy Audio|Death*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `DeathSound` | `SC_EggMother_Death` | **蓝图**（C++ 默认 `None`） |  |

*Enemy Audio|Idle*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `IdleSound` | `None` | C++ 默认 | A murmur now and then (a random gap between IdleGapMin and IdleGapMax) while it is alive and out of combat; once the fight is on, |
| `IdleVolume` | `1.000000` | C++ 默认 |  |
| `IdleGapMin` | `6.000000` | C++ 默认 | Random gap between two idle sounds, in seconds. |
| `IdleGapMax` | `12.000000` | C++ 默认 |  |

*Enemy Audio|Source*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `HealthProperty` | `Health` | C++ 默认 | Property names on the health source component (numeric, numeric, bool). |
| `MaxHealthProperty` | `MaxHealth` | C++ 默认 |  |
| `InCombatProperty` | `InCombat` | C++ 默认 |  |

**组件 `VTGEnemyFeedbackComponent`**

*Feedback*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `DisplayName` | `NSLOCTEXT("", "DA411B864E95F64276D74EB198486EC4", "目孵巢 (Eyed Broodnest)")` | **蓝图**（C++ 默认 ``） |  |
| `HitEffect` | `NS_BulletHit_Cyan_Med1` | **蓝图**（C++ 默认 `None`） |  |
| `DeathEffect` | `None` | C++ 默认 |  |
| `HitReactionMontage` | `None` | C++ 默认 |  |
| `HitReactionMinInterval` | `0.200000` | C++ 默认 |  |
| `HitEffectSocketName` | `None` | C++ 默认 | Hit effect on this socket of the mesh. |
| `HitEffectOffset` | `(X=0.000000,Y=0.000000,Z=35.000000)` | C++ 默认 | Where the hit effect plays when no socket is set, in cm in the actor's own frame (X ahead, Z up). |
| `DeathEffectOffset` | `(X=0.000000,Y=0.000000,Z=0.000000)` | C++ 默认 | Where the death effect plays, in cm in the actor's own frame (X ahead, Z up). |

*Combat*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `bEndsSewerCombatOnDeath` | `True` | **蓝图**（C++ 默认 `False`） |  |

*Feedback|Attack Warning*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `WarningEffect` | `None` | C++ 默认 | The alarm over its head while an attack is winding up - the same one the Egg's charge raises, |
| `WarningHeight` | `25.000000` | C++ 默认 | Above the top of the owner's capsule. |
| `WarningScale` | `4.000000` | C++ 默认 | A system built for a bullet hole is too small to read as a telegraph across a room. |
| `WarningPulseSeconds` | `0.220000` | C++ 默认 | Re-fired this often, which reads as an alarm rather than one puff. |
| `bWarnOnlyWhereMarked` | `False` | C++ 默认 | On: only montages carrying a "VTG Attack Warning" window warn, exactly there. |

**组件 `BPC_Boss_Behavior_C`**

*GeneralSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `BossName` | `"Sea Monster"` | **蓝图**（C++ 默认 `Boss Name`） | The display name of this boss AI. |
| `Phases` | `((PhaseID_2_D0CFBC9A474FBE1E22C731B4DBE47B44="SeaMonster_P1"))` | **蓝图**（C++ 默认 `((PhaseID_2_D0CFBC9A474FBE1E22C731B4DBE47B44="Sample_01"))`） | The IDs and triggers for the boss's phases. |
| `CurrentPhaseIndex` | `0` | C++ 默认 |  |
| `CurrentPhaseName` | `None` | C++ 默认 |  |
| `InitialState` | `NewEnumerator0` | C++ 默认 | The initial non-combat state of the AI |
| `CombatTrigger` | `NewEnumerator1` | **蓝图**（C++ 默认 `NewEnumerator0`） | When should the AI enter the combat state? |
| `AutoResetDistance` | `5000.000000` | C++ 默认 | Max distance from start location before the AI resets its combat state and restores health. |
| `PatrolType` | `NewEnumerator0` | C++ 默认 | How the AI behaves when patroling the spline. |
| `PatrolRoute` | `None` | C++ 默认 | Reference to the patrol route actor. |
| `PhasesTable` | `DT_SeaMonster_Phases` | **蓝图**（C++ 默认 `DT_SamplePhases`） | Data table containing the phases for this boss AI |
| `BehaviorTree` | `BT_BossAI_Stationary` | **蓝图**（C++ 默认 `BT_BossAI`） | Behavior Tree to be run by the AI controller for this boss. |
| `UseDeathAnim` | `False` | **蓝图**（C++ 默认 `True`） | Should the AI play the death animation when dead? |
| `DeathAnim` | `AM_Death` | **蓝图**（C++ 默认 `None`） | The death animation to play when UseDeathAnim is true. |
| `AIStorageClass` | `BP_BossAIStorage_C` | C++ 默认 | The class of the actor where we store different actors and information that the AI can interact with. |
| `DebugMode` | `False` | C++ 默认 | Show different debug shapes and information for the boss. |

*AbilitySettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `CurrentAbility` | `None` | C++ 默认 | Current ability reference |
| `CurrentAbilityInfo` | `(Damage_79_045879CF4A32CEC479823994B9FB52C2=(DamageMultiplier_21_2BE0669940D6E9EE92E4A78F5FC7C18D=1.000000,CC_Duration_17_CC8B04D1487B6CEE7FCC3C99DC150045=0.500000,LaunchStrength_31_CBB84A8F4999CD8CE36D3A84BB6B7528=1.000000,HitType_34_50C865354B7B19A57B87129FB9E80E9F=NewEnumerator2),Targeting_80_C3E0562A42DA13AB69A88191173DAD2E=(MaxDistance_10_DB850DAD4E3F0E316EDA76876616FD4B=300.000000),Modifier_68_9F6259774C70A5FB7DE538BB3C951747=(X=1.000000,Y=1.000000,Z=1.000000),Visuals_81_5964BD6B4A908F26C2F56A918B7FB6A2=(),Duration_34_815036DA4DADC4EB735F1FBEEAD1C940=1.000000)` | C++ 默认 | Current ability info |
| `Abilities` | `` | C++ 默认 | The abilities for the boss's current phase |
| `AbilityCooldowns` | `` | C++ 默认 | Array containing ability cooldown timers |
| `MinAbilityInterval` | `0.800000` | **蓝图**（C++ 默认 `0.100000`） | Minimum time before the AI can try using any ability again. |
| `MaxAbilityInterval` | `2.000000` | **蓝图**（C++ 默认 `3.000000`） | Maximum time before the AI can try using any ability again. |
| `CurrentCombo` | `0` | C++ 默认 | Current combo index in the current ability |
| `PlayingAbility` | `False` | C++ 默认 | Is the boss playing an ability? |
| `ActiveAbilities` | `` | C++ 默认 |  |
| `InterruptedBy` | `` | **蓝图**（C++ 默认 `(NewEnumerator2)`） | What types of attacks can interrupt AI abilities and make them play hit reacts. |
| `ShowTelegraphs` | `True` | **蓝图**（C++ 默认 `False`） | Show ability telegraphs when available? |
| `DebugAbilityIndex` | `-1` | C++ 默认 | Make the AI use a certain ability based on the index in it's phase. |
| `TargetTags_Enemy` | `("Player")` | C++ 默认 | Actors with these tags are considered as enemies and can be targeted with such abilities. |
| `TargetTags_Friendly` | `("Minion")` | C++ 默认 | Actors with these tags are considered friendly and can be targeted with such abilities |
| `TargetSearchRadius` | `3000.000000` | **蓝图**（C++ 默认 `5000.000000`） | How far away can the AI search for ability targets. |
| `AbilityExecutionOrder` | `` | C++ 默认 | Optional: Activates abilities based on their order in this array. |
| `AbilityExecutionIndex` | `0` | C++ 默认 |  |
| `FriendlyFire` | `False` | **蓝图**（C++ 默认 `True`） | Should the AI be able to damage allies (actors that have a tag similar to the TargetTags_Friendly) |

*Default*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `HitReacts` | `()` | C++ 默认 |  |
| `CharacterRef` | `None` | C++ 默认 |  |
| `ControllerRef` | `None` | C++ 默认 |  |
| `TargetActor` | `None` | C++ 默认 |  |
| `ShuffledArray` | `` | C++ 默认 |  |
| `CurrentAction` | `NewEnumerator0` | C++ 默认 |  |
| `StartLocation` | `(X=0.000000,Y=0.000000,Z=0.000000)` | C++ 默认 |  |
| `TargetLocation` | `(X=0.000000,Y=0.000000,Z=0.000000)` | C++ 默认 |  |
| `ControlRotation` | `(Pitch=0.000000,Yaw=0.000000,Roll=0.000000)` | C++ 默认 |  |
| `OnPhaseChange` | `()` | C++ 默认 |  |
| `HasAbility` | `False` | C++ 默认 |  |
| `AIStorageRef` | `None` | C++ 默认 |  |
| `InCombat` | `False` | C++ 默认 |  |
| `PatrolSplineIndex` | `0` | C++ 默认 |  |
| `PatrolDirection` | `False` | C++ 默认 |  |
| `EQSContextActor` | `None` | C++ 默认 |  |
| `IsAlive` | `True` | C++ 默认 | Is this boss AI alive? |
| `Telegraphs` | `` | C++ 默认 |  |
| `Resetting` | `False` | C++ 默认 |  |
| `IntroDelay` | `0.000000` | C++ 默认 |  |
| `OnPhaseChangeEnd` | `()` | C++ 默认 |  |
| `OnUseAbility` | `()` | C++ 默认 |  |
| `OnEndAbility` | `()` | C++ 默认 |  |
| `OnDodge` | `()` | C++ 默认 |  |
| `OnBossDeath` | `()` | C++ 默认 |  |
| `OnCombatStateChange` | `()` | C++ 默认 |  |

*MovementSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `RotateBeforeMoving` | `False` | **蓝图**（C++ 默认 `True`） | Should the AI rotate first to face the target before moving to it? |
| `OrientToMovement` | `False` | C++ 默认 |  |
| `AbilityRotationRate` | `120.000000` | **蓝图**（C++ 默认 `540.000000`） | How fast the AI can rotate when it wants to use an ability. |
| `InitialMoveSpeed` | `0.000000` | **蓝图**（C++ 默认 `150.000000`） | Initial non-combat movement speed |
| `CombatMoveSpeed` | `0.000000` | **蓝图**（C++ 默认 `600.000000`） | In-combat movement speed |
| `StrafeMoveSpeed` | `0.000000` | **蓝图**（C++ 默认 `150.000000`） | Strafing movement speed. |
| `WanderDistance` | `500.000000` | C++ 默认 | When Initial state is set to wander, how far away the AI can wander around. |
| `InitialRotationRate` | `60.000000` | **蓝图**（C++ 默认 `90.000000`） | Initial non-combat rotation rate. |
| `CombatRotationRate` | `90.000000` | **蓝图**（C++ 默认 `270.000000`） | In-combat rotation rate |
| `UseAimOffset` | `False` | C++ 默认 | Should the AI use Aim Offsets that are set up in the Anim BP |
| `CircleStrafe` | `False` | **蓝图**（C++ 默认 `True`） | Strafe around the target while waiting for the next ability? |
| `DesiredRange` | `0.000000` | C++ 默认 | If enemy gets to within this range, the boss will try to move away to maintain this range. |
| `CurrentMovementMode` | `MOVE_None` | C++ 默认 |  |
| `MinFlyHeight` | `800.000000` | C++ 默认 | Minimum height the AI can fly to in world space. |
| `MaxFlyHeight` | `99999.000000` | C++ 默认 | Maximum height the AI can fly to in world space. |

*AttributeSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `Health` | `1000.000000` | **蓝图**（C++ 默认 `2500.000000`） | Current health of the AI |
| `MaxHealth` | `1000.000000` | **蓝图**（C++ 默认 `2500.000000`） | Maximum health of the AI |
| `ShowHealthBar` | `True` | C++ 默认 | Should the Boss HP bar be shown? |
| `Posture` | `1000.000000` | **蓝图**（C++ 默认 `100.000000`） | The current stagger amount of the AI. |
| `MaxPosture` | `1000.000000` | **蓝图**（C++ 默认 `100.000000`） | The maximum stagger amount of the AI. |
| `AttackPower` | `10.000000` | **蓝图**（C++ 默认 `50.000000`） | The base damage of the AI. |
| `StunDuration` | `4.000000` | **蓝图**（C++ 默认 `6.000000`） | Self stun duration when posture is 0. |
| `HealthVisDistance` | `3000.000000` | C++ 默认 | Minimum distance between Player and Boss for the HP bar to show up |
| `HealthVisOnCombat` | `True` | **蓝图**（C++ 默认 `False`） | If true, only show the health bar when boss is in combat |

*BlockSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `CanBlock` | `False` | C++ 默认 | Can the AI block attacks? |
| `BlockingAngle` | `45.000000` | C++ 默认 | The angle of blocking attacks, 0 is the center of the AI and blocks nothing. |
| `UseHitboxBlocker` | `False` | C++ 默认 | Should we use the BlockerTag to block using hitboxes instead of angles? |
| `BlockerTag` | `None` | C++ 默认 | When set, finds a component on the AI with this tag and uses that to block attacks. |

*DodgeSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `CanDodge` | `False` | C++ 默认 | Can the AI dodge attacks? |
| `DodgeDuration` | `0.500000` | C++ 默认 | The duration of the dodge action. |
| `DodgeCooldown` | `10.000000` | C++ 默认 | After dodging, how long before the AI can dodge again. |
| `ShouldDodge` | `False` | C++ 默认 |  |
| `DodgeConditions` | `(NewEnumerator1,NewEnumerator2)` | C++ 默认 | When should the AI try to dodge, if it is available. |
| `DodgeDistance` | `250.000000` | C++ 默认 | How far away the AI can dodge towards. |
| `RotateToDodge` | `False` | C++ 默认 | Should the AI rotate towards the dodge location? |
| `HideDuringDodge` | `False` | C++ 默认 | Should the AI's mesh be hidden when dodging? |
| `Directional Dodges` | `()` | C++ 默认 |  |

### BP_Boss_SeaMonster_CombatLab

**组件 `VTGBossHealthBarComponent`**

*Boss Health Bar*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `DisplayName` | `NSLOCTEXT("VTG.Enemies", "EyedBroodnest", "Eyed Broodnest")` | **蓝图**（C++ 默认 ``） | Name shown above the bar. |
| `BarClass` | `WBP_BossHealthBar_C` | **蓝图**（C++ 默认 `None`） |  |
| `HideDelayAfterDeath` | `2.500000` | C++ 默认 | Seconds the emptied bar stays up after the boss dies. |
| `ViewportZOrder` | `10` | C++ 默认 |  |

*Boss Health Bar|Caustics*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `CausticOverlayMaterial` | `MI_BossHealth_SeaMonster` | **蓝图**（C++ 默认 `None`） | Optional translucent material over the remaining health; configured per boss. |
| `CausticOverlayOpacity` | `1.000000` | **蓝图**（C++ 默认 `0.400000`） |  |

*Boss Health Bar|Source*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `HealthProperty` | `Health` | C++ 默认 | Property names on the health source component (numeric, numeric, bool). |
| `MaxHealthProperty` | `MaxHealth` | C++ 默认 |  |
| `InCombatProperty` | `InCombat` | C++ 默认 |  |

**组件 `VTGEnemyAudioComponent`**

*Enemy Audio|Music*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `MusicTrackId` | `SewerBoss` | **蓝图**（C++ 默认 `None`） | Row name in the shared combat-music table (Project Settings -> Vertigo -> VTG Combat Music). |
| `CombatMusic` | `None` | C++ 默认 | Set directly instead of MusicTrackId. |
| `MusicVolume` | `0.600000` | C++ 默认 |  |
| `MusicFadeInTime` | `2.000000` | C++ 默认 |  |
| `MusicFadeOutTime` | `3.000000` | C++ 默认 |  |
| `MusicHoldAfterDeath` | `1.500000` | C++ 默认 | Seconds the music keeps playing after the kill before it fades. |

*Enemy Audio|Death*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `DeathSound` | `SC_EggMother_Death` | **蓝图**（C++ 默认 `None`） |  |

*Enemy Audio|Idle*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `IdleSound` | `None` | C++ 默认 | A murmur now and then (a random gap between IdleGapMin and IdleGapMax) while it is alive and out of combat; once the fight is on, |
| `IdleVolume` | `1.000000` | C++ 默认 |  |
| `IdleGapMin` | `6.000000` | C++ 默认 | Random gap between two idle sounds, in seconds. |
| `IdleGapMax` | `12.000000` | C++ 默认 |  |

*Enemy Audio|Source*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `HealthProperty` | `Health` | C++ 默认 | Property names on the health source component (numeric, numeric, bool). |
| `MaxHealthProperty` | `MaxHealth` | C++ 默认 |  |
| `InCombatProperty` | `InCombat` | C++ 默认 |  |

**组件 `VTGEnemyFeedbackComponent`**

*Feedback*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `DisplayName` | `NSLOCTEXT("", "DA411B864E95F64276D74EB198486EC4", "目孵巢 (Eyed Broodnest)")` | **蓝图**（C++ 默认 ``） |  |
| `HitEffect` | `NS_BulletHit_Cyan_Med1` | **蓝图**（C++ 默认 `None`） |  |
| `DeathEffect` | `None` | C++ 默认 |  |
| `HitReactionMontage` | `AM_EggProducer_GotHit` | **蓝图**（C++ 默认 `None`） |  |
| `HitReactionMinInterval` | `0.200000` | C++ 默认 |  |
| `HitEffectSocketName` | `spine_003` | **蓝图**（C++ 默认 `None`） | Hit effect on this socket of the mesh. |
| `HitEffectOffset` | `(X=0.000000,Y=0.000000,Z=35.000000)` | C++ 默认 | Where the hit effect plays when no socket is set, in cm in the actor's own frame (X ahead, Z up). |
| `DeathEffectOffset` | `(X=0.000000,Y=0.000000,Z=0.000000)` | C++ 默认 | Where the death effect plays, in cm in the actor's own frame (X ahead, Z up). |

*Combat*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `bEndsSewerCombatOnDeath` | `False` | C++ 默认 |  |

*Feedback|Attack Warning*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `WarningEffect` | `NS_Basic_Impact_Red` | **蓝图**（C++ 默认 `None`） | The alarm over its head while an attack is winding up - the same one the Egg's charge raises, |
| `WarningHeight` | `25.000000` | C++ 默认 | Above the top of the owner's capsule. |
| `WarningScale` | `4.000000` | C++ 默认 | A system built for a bullet hole is too small to read as a telegraph across a room. |
| `WarningPulseSeconds` | `0.220000` | C++ 默认 | Re-fired this often, which reads as an alarm rather than one puff. |
| `bWarnOnlyWhereMarked` | `True` | **蓝图**（C++ 默认 `False`） | On: only montages carrying a "VTG Attack Warning" window warn, exactly there. |

**组件 `VTGAnchoredBossComponent`**

*Hanging Boss*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `bAnchorEnabled` | `True` | C++ 默认 |  |
| `bAnchorRotation` | `True` | C++ 默认 | Off: hold the position only and leave rotation alone, so the AI can still turn the body to its target. |
| `bFollowerMeshesUseLeaderPose` | `True` | C++ 默认 | A creature built from several meshes on one skeleton - a body, a shell, a frill - drives the extra |
| `MaxYaw` | `80.000000` | C++ 默认 |  |
| `MaxPitch` | `35.000000` | C++ 默认 |  |
| `AimSpeed` | `5.000000` | C++ 默认 |  |

*Variation*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `YawJitterComponents` | `` | C++ 默认 | A little difference between one placed instance and the next, so a row of them does not look stamped |
| `OptionalComponents` | `` | C++ 默认 | These may also be left out entirely - shown with this chance, hidden (and their collision off) otherwise. |
| `OptionalChance` | `0.700000` | C++ 默认 |  |

**组件 `VTGPostureComponent`**

*Posture*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `EnemyType` | `(DataTable="/Script/Engine.DataTable'/Game/Characters/DT_EnemyTypes.DT_EnemyTypes'",RowName="SewerBoss")` | **蓝图**（C++ 默认 `()`） | Which kind of enemy this is: a row of DT_EnemyTypes. |

*Armor*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `bStartArmored` | `False` | C++ 默认 | This one is wearing its crust: the row's Armor bar is drained before the posture bar, once, for good. |
| `CrustComponents` | `` | C++ 默认 | Components to hide when the shell shatters, by name: the crust mesh and anything attached to it. |

**组件 `BPC_Boss_Behavior_C`**

*GeneralSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `BossName` | `"Sea Monster"` | **蓝图**（C++ 默认 `Boss Name`） | The display name of this boss AI. |
| `Phases` | `((PhaseID_2_D0CFBC9A474FBE1E22C731B4DBE47B44="SeaMonster_P1"))` | **蓝图**（C++ 默认 `((PhaseID_2_D0CFBC9A474FBE1E22C731B4DBE47B44="Sample_01"))`） | The IDs and triggers for the boss's phases. |
| `CurrentPhaseIndex` | `0` | C++ 默认 |  |
| `CurrentPhaseName` | `None` | C++ 默认 |  |
| `InitialState` | `NewEnumerator0` | C++ 默认 | The initial non-combat state of the AI |
| `CombatTrigger` | `NewEnumerator1` | **蓝图**（C++ 默认 `NewEnumerator0`） | When should the AI enter the combat state? |
| `AutoResetDistance` | `5000.000000` | C++ 默认 | Max distance from start location before the AI resets its combat state and restores health. |
| `PatrolType` | `NewEnumerator0` | C++ 默认 | How the AI behaves when patroling the spline. |
| `PatrolRoute` | `None` | C++ 默认 | Reference to the patrol route actor. |
| `PhasesTable` | `DT_SeaMonster_Phases` | **蓝图**（C++ 默认 `DT_SamplePhases`） | Data table containing the phases for this boss AI |
| `BehaviorTree` | `BT_BossAI_Stationary` | **蓝图**（C++ 默认 `BT_BossAI`） | Behavior Tree to be run by the AI controller for this boss. |
| `UseDeathAnim` | `False` | **蓝图**（C++ 默认 `True`） | Should the AI play the death animation when dead? |
| `DeathAnim` | `AM_Death` | **蓝图**（C++ 默认 `None`） | The death animation to play when UseDeathAnim is true. |
| `AIStorageClass` | `BP_BossAIStorage_C` | C++ 默认 | The class of the actor where we store different actors and information that the AI can interact with. |
| `DebugMode` | `False` | C++ 默认 | Show different debug shapes and information for the boss. |

*AbilitySettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `CurrentAbility` | `None` | C++ 默认 | Current ability reference |
| `CurrentAbilityInfo` | `(Damage_79_045879CF4A32CEC479823994B9FB52C2=(DamageMultiplier_21_2BE0669940D6E9EE92E4A78F5FC7C18D=1.000000,CC_Duration_17_CC8B04D1487B6CEE7FCC3C99DC150045=0.500000,LaunchStrength_31_CBB84A8F4999CD8CE36D3A84BB6B7528=1.000000,HitType_34_50C865354B7B19A57B87129FB9E80E9F=NewEnumerator2),Targeting_80_C3E0562A42DA13AB69A88191173DAD2E=(MaxDistance_10_DB850DAD4E3F0E316EDA76876616FD4B=300.000000),Modifier_68_9F6259774C70A5FB7DE538BB3C951747=(X=1.000000,Y=1.000000,Z=1.000000),Visuals_81_5964BD6B4A908F26C2F56A918B7FB6A2=(),Duration_34_815036DA4DADC4EB735F1FBEEAD1C940=1.000000)` | C++ 默认 | Current ability info |
| `Abilities` | `` | C++ 默认 | The abilities for the boss's current phase |
| `AbilityCooldowns` | `` | C++ 默认 | Array containing ability cooldown timers |
| `MinAbilityInterval` | `0.800000` | **蓝图**（C++ 默认 `0.100000`） | Minimum time before the AI can try using any ability again. |
| `MaxAbilityInterval` | `2.000000` | **蓝图**（C++ 默认 `3.000000`） | Maximum time before the AI can try using any ability again. |
| `CurrentCombo` | `0` | C++ 默认 | Current combo index in the current ability |
| `PlayingAbility` | `False` | C++ 默认 | Is the boss playing an ability? |
| `ActiveAbilities` | `` | C++ 默认 |  |
| `InterruptedBy` | `` | **蓝图**（C++ 默认 `(NewEnumerator2)`） | What types of attacks can interrupt AI abilities and make them play hit reacts. |
| `ShowTelegraphs` | `True` | **蓝图**（C++ 默认 `False`） | Show ability telegraphs when available? |
| `DebugAbilityIndex` | `-1` | C++ 默认 | Make the AI use a certain ability based on the index in it's phase. |
| `TargetTags_Enemy` | `("Player")` | C++ 默认 | Actors with these tags are considered as enemies and can be targeted with such abilities. |
| `TargetTags_Friendly` | `("Minion")` | C++ 默认 | Actors with these tags are considered friendly and can be targeted with such abilities |
| `TargetSearchRadius` | `3000.000000` | **蓝图**（C++ 默认 `5000.000000`） | How far away can the AI search for ability targets. |
| `AbilityExecutionOrder` | `` | C++ 默认 | Optional: Activates abilities based on their order in this array. |
| `AbilityExecutionIndex` | `0` | C++ 默认 |  |
| `FriendlyFire` | `False` | **蓝图**（C++ 默认 `True`） | Should the AI be able to damage allies (actors that have a tag similar to the TargetTags_Friendly) |

*Default*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `HitReacts` | `()` | C++ 默认 |  |
| `CharacterRef` | `None` | C++ 默认 |  |
| `ControllerRef` | `None` | C++ 默认 |  |
| `TargetActor` | `None` | C++ 默认 |  |
| `ShuffledArray` | `` | C++ 默认 |  |
| `CurrentAction` | `NewEnumerator0` | C++ 默认 |  |
| `StartLocation` | `(X=0.000000,Y=0.000000,Z=0.000000)` | C++ 默认 |  |
| `TargetLocation` | `(X=0.000000,Y=0.000000,Z=0.000000)` | C++ 默认 |  |
| `ControlRotation` | `(Pitch=0.000000,Yaw=0.000000,Roll=0.000000)` | C++ 默认 |  |
| `OnPhaseChange` | `()` | C++ 默认 |  |
| `HasAbility` | `False` | C++ 默认 |  |
| `AIStorageRef` | `None` | C++ 默认 |  |
| `InCombat` | `False` | C++ 默认 |  |
| `PatrolSplineIndex` | `0` | C++ 默认 |  |
| `PatrolDirection` | `False` | C++ 默认 |  |
| `EQSContextActor` | `None` | C++ 默认 |  |
| `IsAlive` | `True` | C++ 默认 | Is this boss AI alive? |
| `Telegraphs` | `` | C++ 默认 |  |
| `Resetting` | `False` | C++ 默认 |  |
| `IntroDelay` | `0.000000` | C++ 默认 |  |
| `OnPhaseChangeEnd` | `()` | C++ 默认 |  |
| `OnUseAbility` | `()` | C++ 默认 |  |
| `OnEndAbility` | `()` | C++ 默认 |  |
| `OnDodge` | `()` | C++ 默认 |  |
| `OnBossDeath` | `()` | C++ 默认 |  |
| `OnCombatStateChange` | `()` | C++ 默认 |  |

*MovementSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `RotateBeforeMoving` | `False` | **蓝图**（C++ 默认 `True`） | Should the AI rotate first to face the target before moving to it? |
| `OrientToMovement` | `False` | C++ 默认 |  |
| `AbilityRotationRate` | `0.000000` | **蓝图**（C++ 默认 `540.000000`） | How fast the AI can rotate when it wants to use an ability. |
| `InitialMoveSpeed` | `0.000000` | **蓝图**（C++ 默认 `150.000000`） | Initial non-combat movement speed |
| `CombatMoveSpeed` | `0.000000` | **蓝图**（C++ 默认 `600.000000`） | In-combat movement speed |
| `StrafeMoveSpeed` | `0.000000` | **蓝图**（C++ 默认 `150.000000`） | Strafing movement speed. |
| `WanderDistance` | `500.000000` | C++ 默认 | When Initial state is set to wander, how far away the AI can wander around. |
| `InitialRotationRate` | `0.000000` | **蓝图**（C++ 默认 `90.000000`） | Initial non-combat rotation rate. |
| `CombatRotationRate` | `0.000000` | **蓝图**（C++ 默认 `270.000000`） | In-combat rotation rate |
| `UseAimOffset` | `False` | C++ 默认 | Should the AI use Aim Offsets that are set up in the Anim BP |
| `CircleStrafe` | `False` | **蓝图**（C++ 默认 `True`） | Strafe around the target while waiting for the next ability? |
| `DesiredRange` | `0.000000` | C++ 默认 | If enemy gets to within this range, the boss will try to move away to maintain this range. |
| `CurrentMovementMode` | `MOVE_None` | C++ 默认 |  |
| `MinFlyHeight` | `800.000000` | C++ 默认 | Minimum height the AI can fly to in world space. |
| `MaxFlyHeight` | `99999.000000` | C++ 默认 | Maximum height the AI can fly to in world space. |

*AttributeSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `Health` | `700.000000` | **蓝图**（C++ 默认 `2500.000000`） | Current health of the AI |
| `MaxHealth` | `700.000000` | **蓝图**（C++ 默认 `2500.000000`） | Maximum health of the AI |
| `ShowHealthBar` | `True` | C++ 默认 | Should the Boss HP bar be shown? |
| `Posture` | `1000.000000` | **蓝图**（C++ 默认 `100.000000`） | The current stagger amount of the AI. |
| `MaxPosture` | `1000.000000` | **蓝图**（C++ 默认 `100.000000`） | The maximum stagger amount of the AI. |
| `AttackPower` | `10.000000` | **蓝图**（C++ 默认 `50.000000`） | The base damage of the AI. |
| `StunDuration` | `4.000000` | **蓝图**（C++ 默认 `6.000000`） | Self stun duration when posture is 0. |
| `HealthVisDistance` | `3000.000000` | C++ 默认 | Minimum distance between Player and Boss for the HP bar to show up |
| `HealthVisOnCombat` | `True` | **蓝图**（C++ 默认 `False`） | If true, only show the health bar when boss is in combat |

*BlockSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `CanBlock` | `False` | C++ 默认 | Can the AI block attacks? |
| `BlockingAngle` | `45.000000` | C++ 默认 | The angle of blocking attacks, 0 is the center of the AI and blocks nothing. |
| `UseHitboxBlocker` | `False` | C++ 默认 | Should we use the BlockerTag to block using hitboxes instead of angles? |
| `BlockerTag` | `None` | C++ 默认 | When set, finds a component on the AI with this tag and uses that to block attacks. |

*DodgeSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `CanDodge` | `False` | C++ 默认 | Can the AI dodge attacks? |
| `DodgeDuration` | `0.500000` | C++ 默认 | The duration of the dodge action. |
| `DodgeCooldown` | `10.000000` | C++ 默认 | After dodging, how long before the AI can dodge again. |
| `ShouldDodge` | `False` | C++ 默认 |  |
| `DodgeConditions` | `(NewEnumerator1,NewEnumerator2)` | C++ 默认 | When should the AI try to dodge, if it is available. |
| `DodgeDistance` | `250.000000` | C++ 默认 | How far away the AI can dodge towards. |
| `RotateToDodge` | `False` | C++ 默认 | Should the AI rotate towards the dodge location? |
| `HideDuringDodge` | `False` | C++ 默认 | Should the AI's mesh be hidden when dodging? |
| `Directional Dodges` | `()` | C++ 默认 |  |

### BP_Boss_SeaMonster_L3Sewer

**组件 `VTGBossHealthBarComponent`**

*Boss Health Bar*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `DisplayName` | `NSLOCTEXT("VTG.Enemies", "EyedBroodnest", "Eyed Broodnest")` | **蓝图**（C++ 默认 ``） | Name shown above the bar. |
| `BarClass` | `WBP_BossHealthBar_C` | **蓝图**（C++ 默认 `None`） |  |
| `HideDelayAfterDeath` | `2.500000` | C++ 默认 | Seconds the emptied bar stays up after the boss dies. |
| `ViewportZOrder` | `10` | C++ 默认 |  |

*Boss Health Bar|Caustics*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `CausticOverlayMaterial` | `MI_BossHealth_SeaMonster` | **蓝图**（C++ 默认 `None`） | Optional translucent material over the remaining health; configured per boss. |
| `CausticOverlayOpacity` | `1.000000` | **蓝图**（C++ 默认 `0.400000`） |  |

*Boss Health Bar|Source*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `HealthProperty` | `Health` | C++ 默认 | Property names on the health source component (numeric, numeric, bool). |
| `MaxHealthProperty` | `MaxHealth` | C++ 默认 |  |
| `InCombatProperty` | `InCombat` | C++ 默认 |  |

**组件 `VTGEnemyAudioComponent`**

*Enemy Audio|Music*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `MusicTrackId` | `SewerBoss` | **蓝图**（C++ 默认 `None`） | Row name in the shared combat-music table (Project Settings -> Vertigo -> VTG Combat Music). |
| `CombatMusic` | `None` | C++ 默认 | Set directly instead of MusicTrackId. |
| `MusicVolume` | `0.600000` | C++ 默认 |  |
| `MusicFadeInTime` | `2.000000` | C++ 默认 |  |
| `MusicFadeOutTime` | `3.000000` | C++ 默认 |  |
| `MusicHoldAfterDeath` | `1.500000` | C++ 默认 | Seconds the music keeps playing after the kill before it fades. |

*Enemy Audio|Death*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `DeathSound` | `SC_EggMother_Death` | **蓝图**（C++ 默认 `None`） |  |

*Enemy Audio|Idle*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `IdleSound` | `None` | C++ 默认 | A murmur now and then (a random gap between IdleGapMin and IdleGapMax) while it is alive and out of combat; once the fight is on, |
| `IdleVolume` | `1.000000` | C++ 默认 |  |
| `IdleGapMin` | `6.000000` | C++ 默认 | Random gap between two idle sounds, in seconds. |
| `IdleGapMax` | `12.000000` | C++ 默认 |  |

*Enemy Audio|Source*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `HealthProperty` | `Health` | C++ 默认 | Property names on the health source component (numeric, numeric, bool). |
| `MaxHealthProperty` | `MaxHealth` | C++ 默认 |  |
| `InCombatProperty` | `InCombat` | C++ 默认 |  |

**组件 `VTGEnemyFeedbackComponent`**

*Feedback*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `DisplayName` | `NSLOCTEXT("", "DA411B864E95F64276D74EB198486EC4", "目孵巢 (Eyed Broodnest)")` | **蓝图**（C++ 默认 ``） |  |
| `HitEffect` | `NS_BulletHit_Cyan_Med1` | **蓝图**（C++ 默认 `None`） |  |
| `DeathEffect` | `None` | C++ 默认 |  |
| `HitReactionMontage` | `AM_EggProducer_GotHit` | **蓝图**（C++ 默认 `None`） |  |
| `HitReactionMinInterval` | `0.200000` | C++ 默认 |  |
| `HitEffectSocketName` | `spine_003` | **蓝图**（C++ 默认 `None`） | Hit effect on this socket of the mesh. |
| `HitEffectOffset` | `(X=0.000000,Y=0.000000,Z=35.000000)` | C++ 默认 | Where the hit effect plays when no socket is set, in cm in the actor's own frame (X ahead, Z up). |
| `DeathEffectOffset` | `(X=0.000000,Y=0.000000,Z=0.000000)` | C++ 默认 | Where the death effect plays, in cm in the actor's own frame (X ahead, Z up). |

*Combat*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `bEndsSewerCombatOnDeath` | `True` | **蓝图**（C++ 默认 `False`） |  |

*Feedback|Attack Warning*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `WarningEffect` | `NS_Basic_Impact_Red` | **蓝图**（C++ 默认 `None`） | The alarm over its head while an attack is winding up - the same one the Egg's charge raises, |
| `WarningHeight` | `25.000000` | C++ 默认 | Above the top of the owner's capsule. |
| `WarningScale` | `4.000000` | C++ 默认 | A system built for a bullet hole is too small to read as a telegraph across a room. |
| `WarningPulseSeconds` | `0.220000` | C++ 默认 | Re-fired this often, which reads as an alarm rather than one puff. |
| `bWarnOnlyWhereMarked` | `True` | **蓝图**（C++ 默认 `False`） | On: only montages carrying a "VTG Attack Warning" window warn, exactly there. |

**组件 `VTGAnchoredBossComponent`**

*Hanging Boss*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `bAnchorEnabled` | `True` | C++ 默认 |  |
| `bAnchorRotation` | `True` | C++ 默认 | Off: hold the position only and leave rotation alone, so the AI can still turn the body to its target. |
| `bFollowerMeshesUseLeaderPose` | `True` | C++ 默认 | A creature built from several meshes on one skeleton - a body, a shell, a frill - drives the extra |
| `MaxYaw` | `80.000000` | C++ 默认 |  |
| `MaxPitch` | `35.000000` | C++ 默认 |  |
| `AimSpeed` | `5.000000` | C++ 默认 |  |

*Variation*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `YawJitterComponents` | `` | C++ 默认 | A little difference between one placed instance and the next, so a row of them does not look stamped |
| `OptionalComponents` | `` | C++ 默认 | These may also be left out entirely - shown with this chance, hidden (and their collision off) otherwise. |
| `OptionalChance` | `0.700000` | C++ 默认 |  |

**组件 `VTGPostureComponent`**

*Posture*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `EnemyType` | `(DataTable="/Script/Engine.DataTable'/Game/Characters/DT_EnemyTypes.DT_EnemyTypes'",RowName="SewerBoss")` | **蓝图**（C++ 默认 `()`） | Which kind of enemy this is: a row of DT_EnemyTypes. |

*Armor*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `bStartArmored` | `False` | C++ 默认 | This one is wearing its crust: the row's Armor bar is drained before the posture bar, once, for good. |
| `CrustComponents` | `` | C++ 默认 | Components to hide when the shell shatters, by name: the crust mesh and anything attached to it. |

**组件 `BPC_Boss_Behavior_C`**

*GeneralSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `BossName` | `"Sea Monster"` | **蓝图**（C++ 默认 `Boss Name`） | The display name of this boss AI. |
| `Phases` | `((PhaseID_2_D0CFBC9A474FBE1E22C731B4DBE47B44="SeaMonster_P1"))` | **蓝图**（C++ 默认 `((PhaseID_2_D0CFBC9A474FBE1E22C731B4DBE47B44="Sample_01"))`） | The IDs and triggers for the boss's phases. |
| `CurrentPhaseIndex` | `0` | C++ 默认 |  |
| `CurrentPhaseName` | `None` | C++ 默认 |  |
| `InitialState` | `NewEnumerator0` | C++ 默认 | The initial non-combat state of the AI |
| `CombatTrigger` | `NewEnumerator2` | **蓝图**（C++ 默认 `NewEnumerator0`） | When should the AI enter the combat state? |
| `AutoResetDistance` | `5000.000000` | C++ 默认 | Max distance from start location before the AI resets its combat state and restores health. |
| `PatrolType` | `NewEnumerator0` | C++ 默认 | How the AI behaves when patroling the spline. |
| `PatrolRoute` | `None` | C++ 默认 | Reference to the patrol route actor. |
| `PhasesTable` | `DT_SeaMonster_Phases` | **蓝图**（C++ 默认 `DT_SamplePhases`） | Data table containing the phases for this boss AI |
| `BehaviorTree` | `BT_BossAI_Stationary` | **蓝图**（C++ 默认 `BT_BossAI`） | Behavior Tree to be run by the AI controller for this boss. |
| `UseDeathAnim` | `False` | **蓝图**（C++ 默认 `True`） | Should the AI play the death animation when dead? |
| `DeathAnim` | `AM_Death` | **蓝图**（C++ 默认 `None`） | The death animation to play when UseDeathAnim is true. |
| `AIStorageClass` | `BP_BossAIStorage_C` | C++ 默认 | The class of the actor where we store different actors and information that the AI can interact with. |
| `DebugMode` | `False` | C++ 默认 | Show different debug shapes and information for the boss. |

*AbilitySettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `CurrentAbility` | `None` | C++ 默认 | Current ability reference |
| `CurrentAbilityInfo` | `(Damage_79_045879CF4A32CEC479823994B9FB52C2=(DamageMultiplier_21_2BE0669940D6E9EE92E4A78F5FC7C18D=1.000000,CC_Duration_17_CC8B04D1487B6CEE7FCC3C99DC150045=0.500000,LaunchStrength_31_CBB84A8F4999CD8CE36D3A84BB6B7528=1.000000,HitType_34_50C865354B7B19A57B87129FB9E80E9F=NewEnumerator2),Targeting_80_C3E0562A42DA13AB69A88191173DAD2E=(MaxDistance_10_DB850DAD4E3F0E316EDA76876616FD4B=300.000000),Modifier_68_9F6259774C70A5FB7DE538BB3C951747=(X=1.000000,Y=1.000000,Z=1.000000),Visuals_81_5964BD6B4A908F26C2F56A918B7FB6A2=(),Duration_34_815036DA4DADC4EB735F1FBEEAD1C940=1.000000)` | C++ 默认 | Current ability info |
| `Abilities` | `` | C++ 默认 | The abilities for the boss's current phase |
| `AbilityCooldowns` | `` | C++ 默认 | Array containing ability cooldown timers |
| `MinAbilityInterval` | `0.800000` | **蓝图**（C++ 默认 `0.100000`） | Minimum time before the AI can try using any ability again. |
| `MaxAbilityInterval` | `2.000000` | **蓝图**（C++ 默认 `3.000000`） | Maximum time before the AI can try using any ability again. |
| `CurrentCombo` | `0` | C++ 默认 | Current combo index in the current ability |
| `PlayingAbility` | `False` | C++ 默认 | Is the boss playing an ability? |
| `ActiveAbilities` | `` | C++ 默认 |  |
| `InterruptedBy` | `` | **蓝图**（C++ 默认 `(NewEnumerator2)`） | What types of attacks can interrupt AI abilities and make them play hit reacts. |
| `ShowTelegraphs` | `True` | **蓝图**（C++ 默认 `False`） | Show ability telegraphs when available? |
| `DebugAbilityIndex` | `-1` | C++ 默认 | Make the AI use a certain ability based on the index in it's phase. |
| `TargetTags_Enemy` | `("Player")` | C++ 默认 | Actors with these tags are considered as enemies and can be targeted with such abilities. |
| `TargetTags_Friendly` | `("Minion")` | C++ 默认 | Actors with these tags are considered friendly and can be targeted with such abilities |
| `TargetSearchRadius` | `3000.000000` | **蓝图**（C++ 默认 `5000.000000`） | How far away can the AI search for ability targets. |
| `AbilityExecutionOrder` | `` | C++ 默认 | Optional: Activates abilities based on their order in this array. |
| `AbilityExecutionIndex` | `0` | C++ 默认 |  |
| `FriendlyFire` | `False` | **蓝图**（C++ 默认 `True`） | Should the AI be able to damage allies (actors that have a tag similar to the TargetTags_Friendly) |

*Default*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `HitReacts` | `()` | C++ 默认 |  |
| `CharacterRef` | `None` | C++ 默认 |  |
| `ControllerRef` | `None` | C++ 默认 |  |
| `TargetActor` | `None` | C++ 默认 |  |
| `ShuffledArray` | `` | C++ 默认 |  |
| `CurrentAction` | `NewEnumerator0` | C++ 默认 |  |
| `StartLocation` | `(X=0.000000,Y=0.000000,Z=0.000000)` | C++ 默认 |  |
| `TargetLocation` | `(X=0.000000,Y=0.000000,Z=0.000000)` | C++ 默认 |  |
| `ControlRotation` | `(Pitch=0.000000,Yaw=0.000000,Roll=0.000000)` | C++ 默认 |  |
| `OnPhaseChange` | `()` | C++ 默认 |  |
| `HasAbility` | `False` | C++ 默认 |  |
| `AIStorageRef` | `None` | C++ 默认 |  |
| `InCombat` | `False` | C++ 默认 |  |
| `PatrolSplineIndex` | `0` | C++ 默认 |  |
| `PatrolDirection` | `False` | C++ 默认 |  |
| `EQSContextActor` | `None` | C++ 默认 |  |
| `IsAlive` | `True` | C++ 默认 | Is this boss AI alive? |
| `Telegraphs` | `` | C++ 默认 |  |
| `Resetting` | `False` | C++ 默认 |  |
| `IntroDelay` | `0.000000` | C++ 默认 |  |
| `OnPhaseChangeEnd` | `()` | C++ 默认 |  |
| `OnUseAbility` | `()` | C++ 默认 |  |
| `OnEndAbility` | `()` | C++ 默认 |  |
| `OnDodge` | `()` | C++ 默认 |  |
| `OnBossDeath` | `()` | C++ 默认 |  |
| `OnCombatStateChange` | `()` | C++ 默认 |  |

*MovementSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `RotateBeforeMoving` | `False` | **蓝图**（C++ 默认 `True`） | Should the AI rotate first to face the target before moving to it? |
| `OrientToMovement` | `False` | C++ 默认 |  |
| `AbilityRotationRate` | `0.000000` | **蓝图**（C++ 默认 `540.000000`） | How fast the AI can rotate when it wants to use an ability. |
| `InitialMoveSpeed` | `0.000000` | **蓝图**（C++ 默认 `150.000000`） | Initial non-combat movement speed |
| `CombatMoveSpeed` | `0.000000` | **蓝图**（C++ 默认 `600.000000`） | In-combat movement speed |
| `StrafeMoveSpeed` | `0.000000` | **蓝图**（C++ 默认 `150.000000`） | Strafing movement speed. |
| `WanderDistance` | `500.000000` | C++ 默认 | When Initial state is set to wander, how far away the AI can wander around. |
| `InitialRotationRate` | `0.000000` | **蓝图**（C++ 默认 `90.000000`） | Initial non-combat rotation rate. |
| `CombatRotationRate` | `0.000000` | **蓝图**（C++ 默认 `270.000000`） | In-combat rotation rate |
| `UseAimOffset` | `False` | C++ 默认 | Should the AI use Aim Offsets that are set up in the Anim BP |
| `CircleStrafe` | `False` | **蓝图**（C++ 默认 `True`） | Strafe around the target while waiting for the next ability? |
| `DesiredRange` | `0.000000` | C++ 默认 | If enemy gets to within this range, the boss will try to move away to maintain this range. |
| `CurrentMovementMode` | `MOVE_None` | C++ 默认 |  |
| `MinFlyHeight` | `800.000000` | C++ 默认 | Minimum height the AI can fly to in world space. |
| `MaxFlyHeight` | `99999.000000` | C++ 默认 | Maximum height the AI can fly to in world space. |

*AttributeSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `Health` | `700.000000` | **蓝图**（C++ 默认 `2500.000000`） | Current health of the AI |
| `MaxHealth` | `700.000000` | **蓝图**（C++ 默认 `2500.000000`） | Maximum health of the AI |
| `ShowHealthBar` | `True` | C++ 默认 | Should the Boss HP bar be shown? |
| `Posture` | `1000.000000` | **蓝图**（C++ 默认 `100.000000`） | The current stagger amount of the AI. |
| `MaxPosture` | `1000.000000` | **蓝图**（C++ 默认 `100.000000`） | The maximum stagger amount of the AI. |
| `AttackPower` | `10.000000` | **蓝图**（C++ 默认 `50.000000`） | The base damage of the AI. |
| `StunDuration` | `4.000000` | **蓝图**（C++ 默认 `6.000000`） | Self stun duration when posture is 0. |
| `HealthVisDistance` | `3000.000000` | C++ 默认 | Minimum distance between Player and Boss for the HP bar to show up |
| `HealthVisOnCombat` | `True` | **蓝图**（C++ 默认 `False`） | If true, only show the health bar when boss is in combat |

*BlockSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `CanBlock` | `False` | C++ 默认 | Can the AI block attacks? |
| `BlockingAngle` | `45.000000` | C++ 默认 | The angle of blocking attacks, 0 is the center of the AI and blocks nothing. |
| `UseHitboxBlocker` | `False` | C++ 默认 | Should we use the BlockerTag to block using hitboxes instead of angles? |
| `BlockerTag` | `None` | C++ 默认 | When set, finds a component on the AI with this tag and uses that to block attacks. |

*DodgeSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `CanDodge` | `False` | C++ 默认 | Can the AI dodge attacks? |
| `DodgeDuration` | `0.500000` | C++ 默认 | The duration of the dodge action. |
| `DodgeCooldown` | `10.000000` | C++ 默认 | After dodging, how long before the AI can dodge again. |
| `ShouldDodge` | `False` | C++ 默认 |  |
| `DodgeConditions` | `(NewEnumerator1,NewEnumerator2)` | C++ 默认 | When should the AI try to dodge, if it is available. |
| `DodgeDistance` | `250.000000` | C++ 默认 | How far away the AI can dodge towards. |
| `RotateToDodge` | `False` | C++ 默认 | Should the AI rotate towards the dodge location? |
| `HideDuringDodge` | `False` | C++ 默认 | Should the AI's mesh be hidden when dodging? |
| `Directional Dodges` | `()` | C++ 默认 |  |

### BP_Boss_StrandedStarSpine

**组件 `BPC_Boss_Behavior_C`**

*GeneralSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `BossName` | `StrandedStarspine` | **蓝图**（C++ 默认 `Boss Name`） | The display name of this boss AI. |
| `Phases` | `((PhaseID_2_D0CFBC9A474FBE1E22C731B4DBE47B44="StarSpine_Stranded",NextPhaseTrigger_11_662BA70B4CA6BF8972A50DBF50C82C46=NewEnumerator1,ValueX_9_02D63061480F2E3D0550639A6992AAC8=30.000000),(PhaseID_2_D0CFBC9A474FBE1E22C731B4DBE47B44="StarSpine_Phase2"))` | **蓝图**（C++ 默认 `((PhaseID_2_D0CFBC9A474FBE1E22C731B4DBE47B44="Sample_01"))`） | The IDs and triggers for the boss's phases. |
| `CurrentPhaseIndex` | `0` | C++ 默认 |  |
| `CurrentPhaseName` | `None` | C++ 默认 |  |
| `InitialState` | `NewEnumerator0` | C++ 默认 | The initial non-combat state of the AI |
| `CombatTrigger` | `NewEnumerator1` | **蓝图**（C++ 默认 `NewEnumerator0`） | When should the AI enter the combat state? |
| `AutoResetDistance` | `5000.000000` | C++ 默认 | Max distance from start location before the AI resets its combat state and restores health. |
| `PatrolType` | `NewEnumerator0` | C++ 默认 | How the AI behaves when patroling the spline. |
| `PatrolRoute` | `None` | C++ 默认 | Reference to the patrol route actor. |
| `PhasesTable` | `DT_SamplePhases` | C++ 默认 | Data table containing the phases for this boss AI |
| `BehaviorTree` | `BT_BossAI` | C++ 默认 | Behavior Tree to be run by the AI controller for this boss. |
| `UseDeathAnim` | `True` | C++ 默认 | Should the AI play the death animation when dead? |
| `DeathAnim` | `ANM_StrandedStarSpine_Death_Montage` | **蓝图**（C++ 默认 `None`） | The death animation to play when UseDeathAnim is true. |
| `AIStorageClass` | `BP_BossAIStorage_C` | C++ 默认 | The class of the actor where we store different actors and information that the AI can interact with. |
| `DebugMode` | `False` | C++ 默认 | Show different debug shapes and information for the boss. |

*AbilitySettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `CurrentAbility` | `None` | C++ 默认 | Current ability reference |
| `CurrentAbilityInfo` | `(Damage_79_045879CF4A32CEC479823994B9FB52C2=(DamageMultiplier_21_2BE0669940D6E9EE92E4A78F5FC7C18D=1.000000,CC_Duration_17_CC8B04D1487B6CEE7FCC3C99DC150045=0.500000,LaunchStrength_31_CBB84A8F4999CD8CE36D3A84BB6B7528=1.000000,HitType_34_50C865354B7B19A57B87129FB9E80E9F=NewEnumerator2),Targeting_80_C3E0562A42DA13AB69A88191173DAD2E=(MaxDistance_10_DB850DAD4E3F0E316EDA76876616FD4B=300.000000),Modifier_68_9F6259774C70A5FB7DE538BB3C951747=(X=1.000000,Y=1.000000,Z=1.000000),Visuals_81_5964BD6B4A908F26C2F56A918B7FB6A2=(),Duration_34_815036DA4DADC4EB735F1FBEEAD1C940=1.000000)` | C++ 默认 | Current ability info |
| `Abilities` | `` | C++ 默认 | The abilities for the boss's current phase |
| `AbilityCooldowns` | `` | C++ 默认 | Array containing ability cooldown timers |
| `MinAbilityInterval` | `0.500000` | **蓝图**（C++ 默认 `0.100000`） | Minimum time before the AI can try using any ability again. |
| `MaxAbilityInterval` | `8.000000` | **蓝图**（C++ 默认 `3.000000`） | Maximum time before the AI can try using any ability again. |
| `CurrentCombo` | `0` | C++ 默认 | Current combo index in the current ability |
| `PlayingAbility` | `False` | C++ 默认 | Is the boss playing an ability? |
| `ActiveAbilities` | `` | C++ 默认 |  |
| `InterruptedBy` | `(NewEnumerator2)` | C++ 默认 | What types of attacks can interrupt AI abilities and make them play hit reacts. |
| `ShowTelegraphs` | `True` | **蓝图**（C++ 默认 `False`） | Show ability telegraphs when available? |
| `DebugAbilityIndex` | `-1` | C++ 默认 | Make the AI use a certain ability based on the index in it's phase. |
| `TargetTags_Enemy` | `("Player")` | C++ 默认 | Actors with these tags are considered as enemies and can be targeted with such abilities. |
| `TargetTags_Friendly` | `("Minion")` | C++ 默认 | Actors with these tags are considered friendly and can be targeted with such abilities |
| `TargetSearchRadius` | `4000.000000` | **蓝图**（C++ 默认 `5000.000000`） | How far away can the AI search for ability targets. |
| `AbilityExecutionOrder` | `` | C++ 默认 | Optional: Activates abilities based on their order in this array. |
| `AbilityExecutionIndex` | `0` | C++ 默认 |  |
| `FriendlyFire` | `True` | C++ 默认 | Should the AI be able to damage allies (actors that have a tag similar to the TargetTags_Friendly) |

*Default*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `HitReacts` | `()` | C++ 默认 |  |
| `CharacterRef` | `None` | C++ 默认 |  |
| `ControllerRef` | `None` | C++ 默认 |  |
| `TargetActor` | `None` | C++ 默认 |  |
| `ShuffledArray` | `` | C++ 默认 |  |
| `CurrentAction` | `NewEnumerator0` | C++ 默认 |  |
| `StartLocation` | `(X=0.000000,Y=0.000000,Z=0.000000)` | C++ 默认 |  |
| `TargetLocation` | `(X=0.000000,Y=0.000000,Z=0.000000)` | C++ 默认 |  |
| `ControlRotation` | `(Pitch=0.000000,Yaw=0.000000,Roll=0.000000)` | C++ 默认 |  |
| `OnPhaseChange` | `()` | C++ 默认 |  |
| `HasAbility` | `False` | C++ 默认 |  |
| `AIStorageRef` | `None` | C++ 默认 |  |
| `InCombat` | `True` | **蓝图**（C++ 默认 `False`） |  |
| `PatrolSplineIndex` | `0` | C++ 默认 |  |
| `PatrolDirection` | `False` | C++ 默认 |  |
| `EQSContextActor` | `None` | C++ 默认 |  |
| `IsAlive` | `True` | C++ 默认 | Is this boss AI alive? |
| `Telegraphs` | `` | C++ 默认 |  |
| `Resetting` | `False` | C++ 默认 |  |
| `IntroDelay` | `0.000000` | C++ 默认 |  |
| `OnPhaseChangeEnd` | `()` | C++ 默认 |  |
| `OnUseAbility` | `()` | C++ 默认 |  |
| `OnEndAbility` | `()` | C++ 默认 |  |
| `OnDodge` | `()` | C++ 默认 |  |
| `OnBossDeath` | `()` | C++ 默认 |  |
| `OnCombatStateChange` | `()` | C++ 默认 |  |

*MovementSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `RotateBeforeMoving` | `True` | C++ 默认 | Should the AI rotate first to face the target before moving to it? |
| `OrientToMovement` | `False` | C++ 默认 |  |
| `AbilityRotationRate` | `30.000000` | **蓝图**（C++ 默认 `540.000000`） | How fast the AI can rotate when it wants to use an ability. |
| `InitialMoveSpeed` | `150.000000` | C++ 默认 | Initial non-combat movement speed |
| `CombatMoveSpeed` | `600.000000` | C++ 默认 | In-combat movement speed |
| `StrafeMoveSpeed` | `150.000000` | C++ 默认 | Strafing movement speed. |
| `WanderDistance` | `500.000000` | C++ 默认 | When Initial state is set to wander, how far away the AI can wander around. |
| `InitialRotationRate` | `30.000000` | **蓝图**（C++ 默认 `90.000000`） | Initial non-combat rotation rate. |
| `CombatRotationRate` | `270.000000` | C++ 默认 | In-combat rotation rate |
| `UseAimOffset` | `False` | C++ 默认 | Should the AI use Aim Offsets that are set up in the Anim BP |
| `CircleStrafe` | `True` | C++ 默认 | Strafe around the target while waiting for the next ability? |
| `DesiredRange` | `200.000000` | **蓝图**（C++ 默认 `0.000000`） | If enemy gets to within this range, the boss will try to move away to maintain this range. |
| `CurrentMovementMode` | `MOVE_None` | C++ 默认 |  |
| `MinFlyHeight` | `800.000000` | C++ 默认 | Minimum height the AI can fly to in world space. |
| `MaxFlyHeight` | `99999.000000` | C++ 默认 | Maximum height the AI can fly to in world space. |

*AttributeSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `Health` | `4000.000000` | **蓝图**（C++ 默认 `2500.000000`） | Current health of the AI |
| `MaxHealth` | `4000.000000` | **蓝图**（C++ 默认 `2500.000000`） | Maximum health of the AI |
| `ShowHealthBar` | `True` | C++ 默认 | Should the Boss HP bar be shown? |
| `Posture` | `1000.000000` | **蓝图**（C++ 默认 `100.000000`） | The current stagger amount of the AI. |
| `MaxPosture` | `1000.000000` | **蓝图**（C++ 默认 `100.000000`） | The maximum stagger amount of the AI. |
| `AttackPower` | `10.000000` | **蓝图**（C++ 默认 `50.000000`） | The base damage of the AI. |
| `StunDuration` | `4.000000` | **蓝图**（C++ 默认 `6.000000`） | Self stun duration when posture is 0. |
| `HealthVisDistance` | `3000.000000` | C++ 默认 | Minimum distance between Player and Boss for the HP bar to show up |
| `HealthVisOnCombat` | `True` | **蓝图**（C++ 默认 `False`） | If true, only show the health bar when boss is in combat |

*BlockSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `CanBlock` | `False` | C++ 默认 | Can the AI block attacks? |
| `BlockingAngle` | `45.000000` | C++ 默认 | The angle of blocking attacks, 0 is the center of the AI and blocks nothing. |
| `UseHitboxBlocker` | `False` | C++ 默认 | Should we use the BlockerTag to block using hitboxes instead of angles? |
| `BlockerTag` | `None` | C++ 默认 | When set, finds a component on the AI with this tag and uses that to block attacks. |

*DodgeSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `CanDodge` | `False` | C++ 默认 | Can the AI dodge attacks? |
| `DodgeDuration` | `0.500000` | C++ 默认 | The duration of the dodge action. |
| `DodgeCooldown` | `10.000000` | C++ 默认 | After dodging, how long before the AI can dodge again. |
| `ShouldDodge` | `False` | C++ 默认 |  |
| `DodgeConditions` | `(NewEnumerator1,NewEnumerator2)` | C++ 默认 | When should the AI try to dodge, if it is available. |
| `DodgeDistance` | `250.000000` | C++ 默认 | How far away the AI can dodge towards. |
| `RotateToDodge` | `False` | C++ 默认 | Should the AI rotate towards the dodge location? |
| `HideDuringDodge` | `False` | C++ 默认 | Should the AI's mesh be hidden when dodging? |
| `Directional Dodges` | `()` | C++ 默认 |  |

### BP_Enm_AbyssLeech

**组件 `VTGEnemyHealthBarComponent`**

*Enemy Health Bar*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `UpdateEventName` | `UpdateHealthUI` | C++ 默认 | Widget event called with (CurrentHealth, MaxHealth) whenever health changes. |
| `HideDelayAfterDeath` | `0.600000` | C++ 默认 | Seconds the emptied bar stays up after the kill. |
| `bPlaceAboveOwner` | `True` | C++ 默认 | Move the bar to just above the owner's bounds at BeginPlay. |
| `HeightAboveOwner` | `25.000000` | C++ 默认 | Gap between the top of the owner and the bar, when Place Above Owner is on. |

*Enemy Health Bar|Source*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `HealthProperty` | `Health` | C++ 默认 | Property names on the health source component (numeric, numeric). |
| `MaxHealthProperty` | `MaxHealth` | C++ 默认 |  |

**组件 `VTGEnemyAudioComponent`**

*Enemy Audio|Music*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `MusicTrackId` | `None` | C++ 默认 | Row name in the shared combat-music table (Project Settings -> Vertigo -> VTG Combat Music). |
| `CombatMusic` | `None` | C++ 默认 | Set directly instead of MusicTrackId. |
| `MusicVolume` | `0.600000` | C++ 默认 |  |
| `MusicFadeInTime` | `2.000000` | C++ 默认 |  |
| `MusicFadeOutTime` | `3.000000` | C++ 默认 |  |
| `MusicHoldAfterDeath` | `1.500000` | C++ 默认 | Seconds the music keeps playing after the kill before it fades. |

*Enemy Audio|Death*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `DeathSound` | `None` | C++ 默认 |  |

*Enemy Audio|Idle*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `IdleSound` | `PS_DK_BST22_BEASTIARIUM_ALIEN_INSECT_idle_calm_03` | **蓝图**（C++ 默认 `None`） | A murmur now and then (a random gap between IdleGapMin and IdleGapMax) while it is alive and out of combat; once the fight is on, |
| `IdleVolume` | `0.500000` | **蓝图**（C++ 默认 `1.000000`） |  |
| `IdleGapMin` | `6.000000` | C++ 默认 | Random gap between two idle sounds, in seconds. |
| `IdleGapMax` | `12.000000` | C++ 默认 |  |

*Enemy Audio|Source*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `HealthProperty` | `Health` | C++ 默认 | Property names on the health source component (numeric, numeric, bool). |
| `MaxHealthProperty` | `MaxHealth` | C++ 默认 |  |
| `InCombatProperty` | `InCombat` | C++ 默认 |  |

**组件 `VTGEnemyFeedbackComponent`**

*Feedback*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `DisplayName` | `NSLOCTEXT("VTG.Enemy", "AbyssLeech.DisplayName", "Abyss Leech")` | **蓝图**（C++ 默认 ``） |  |
| `HitEffect` | `NS_BulletHit_Cyan_Med1` | **蓝图**（C++ 默认 `None`） |  |
| `DeathEffect` | `NS_BrainBurst_Cyan` | **蓝图**（C++ 默认 `None`） |  |
| `HitReactionMontage` | `None` | C++ 默认 |  |
| `HitReactionMinInterval` | `0.200000` | C++ 默认 |  |
| `HitEffectSocketName` | `None` | C++ 默认 | Hit effect on this socket of the mesh. |
| `HitEffectOffset` | `(X=0.000000,Y=0.000000,Z=35.000000)` | C++ 默认 | Where the hit effect plays when no socket is set, in cm in the actor's own frame (X ahead, Z up). |
| `DeathEffectOffset` | `(X=0.000000,Y=0.000000,Z=0.000000)` | C++ 默认 | Where the death effect plays, in cm in the actor's own frame (X ahead, Z up). |

*Combat*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `bEndsSewerCombatOnDeath` | `False` | C++ 默认 |  |

*Feedback|Attack Warning*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `WarningEffect` | `NS_Basic_Impact_Red` | **蓝图**（C++ 默认 `None`） | The alarm over its head while an attack is winding up - the same one the Egg's charge raises, |
| `WarningHeight` | `15.000000` | **蓝图**（C++ 默认 `25.000000`） | Above the top of the owner's capsule. |
| `WarningScale` | `4.000000` | C++ 默认 | A system built for a bullet hole is too small to read as a telegraph across a room. |
| `WarningPulseSeconds` | `0.220000` | C++ 默认 | Re-fired this often, which reads as an alarm rather than one puff. |
| `bWarnOnlyWhereMarked` | `False` | C++ 默认 | On: only montages carrying a "VTG Attack Warning" window warn, exactly there. |

**组件 `VTGEnemyIdentityComponent`**

*Enemy UI*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `FallbackName` | `NSLOCTEXT("VTG", "EnemyNameFallback", "Enemy")` | C++ 默认 |  |
| `HideAfterIdleSeconds` | `4.000000` | C++ 默认 | Seconds without a hit or lock-on before the overhead bar hides. |
| `HideFadeSeconds` | `0.300000` | C++ 默认 | How long the hide fade takes. |

**组件 `VTGAnchoredBossComponent`**

*Hanging Boss*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `bAnchorEnabled` | `True` | C++ 默认 |  |
| `bAnchorRotation` | `False` | **蓝图**（C++ 默认 `True`） | Off: hold the position only and leave rotation alone, so the AI can still turn the body to its target. |
| `bFollowerMeshesUseLeaderPose` | `True` | C++ 默认 | A creature built from several meshes on one skeleton - a body, a shell, a frill - drives the extra |
| `MaxYaw` | `80.000000` | C++ 默认 |  |
| `MaxPitch` | `35.000000` | C++ 默认 |  |
| `AimSpeed` | `5.000000` | C++ 默认 |  |

*Variation*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `YawJitterComponents` | `("BaseGoo_AbyssLeech")` | **蓝图**（C++ 默认 ``） | A little difference between one placed instance and the next, so a row of them does not look stamped |
| `OptionalComponents` | `("Acontia")` | **蓝图**（C++ 默认 ``） | These may also be left out entirely - shown with this chance, hidden (and their collision off) otherwise. |
| `OptionalChance` | `0.700000` | C++ 默认 |  |

**组件 `VTGPostureComponent`**

*Posture*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `EnemyType` | `(DataTable="/Script/Engine.DataTable'/Game/Characters/DT_EnemyTypes.DT_EnemyTypes'",RowName="AbyssLeech")` | **蓝图**（C++ 默认 `()`） | Which kind of enemy this is: a row of DT_EnemyTypes. |

*Armor*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `bStartArmored` | `False` | C++ 默认 | This one is wearing its crust: the row's Armor bar is drained before the posture bar, once, for good. |
| `CrustComponents` | `` | C++ 默认 | Components to hide when the shell shatters, by name: the crust mesh and anything attached to it. |

**组件 `VTGSpawnEmergeComponent`**

*Spawn*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `Style` | `(DataTable="/Script/Engine.DataTable'/Game/Characters/DT_SpawnEmerge.DT_SpawnEmerge'",RowName="LeechGoo")` | **蓝图**（C++ 默认 `()`） | Row of DT_SpawnEmerge. |

**组件 `VTGLeechColonyComponent`**

*Leech Colony*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `SmallLeechClass` | `BP_SmallLeech_C` | **蓝图**（C++ 默认 `None`） | What grows. BP_SmallLeech. Empty = no colony. |
| `Seed` | `0` | C++ 默认 | Any number. Change it to get a different layout for this one big leech; the same number gives the same layout. |
| `bPreviewInEditor` | `True` | C++ 默认 | Draw the layout in the level editor while the big leech is selected. |

*Leech Colony|Count*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `MinCount` | `3` | C++ 默认 | How many: a random number between these two (both included). |
| `MaxCount` | `6` | C++ 默认 |  |

*Leech Colony|Placement*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `MinDistance` | `110.000000` | C++ 默认 | Closest a small leech stands to the big one's centre, in cm. |
| `MaxDistance` | `220.000000` | C++ 默认 | Farthest, in cm. |
| `MinSpacing` | `60.000000` | C++ 默认 | No two small leeches closer together than this, in cm (centre to centre). |
| `ArcDegrees` | `360.000000` | C++ 默认 | How much of the circle around the big leech they may use, in degrees. |
| `ArcDirection` | `0.000000` | C++ 默认 | Middle of that arc, in degrees from the big leech's front (0 = in front, 90 = its right, 180 = behind). |

*Leech Colony|Look*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `MinScale` | `0.500000` | **蓝图**（C++ 默认 `0.400000`） | Size of each, as a share of the big leech: random between these two. |
| `MaxScale` | `0.750000` | **蓝图**（C++ 默认 `0.600000`） |  |

*Leech Colony|Death*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `DeathStagger` | `0.500000` | C++ 默认 | When the big leech dies, each small one waits a random 0. |

**组件 `BPC_Boss_Behavior_C`**

*GeneralSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `BossName` | `Abyss Leech` | **蓝图**（C++ 默认 `Boss Name`） | The display name of this boss AI. |
| `Phases` | `((PhaseID_2_D0CFBC9A474FBE1E22C731B4DBE47B44="AbyssLeech_P1"))` | **蓝图**（C++ 默认 `((PhaseID_2_D0CFBC9A474FBE1E22C731B4DBE47B44="Sample_01"))`） | The IDs and triggers for the boss's phases. |
| `CurrentPhaseIndex` | `0` | C++ 默认 |  |
| `CurrentPhaseName` | `None` | C++ 默认 |  |
| `InitialState` | `NewEnumerator0` | C++ 默认 | The initial non-combat state of the AI |
| `CombatTrigger` | `NewEnumerator0` | C++ 默认 | When should the AI enter the combat state? |
| `AutoResetDistance` | `5000.000000` | C++ 默认 | Max distance from start location before the AI resets its combat state and restores health. |
| `PatrolType` | `NewEnumerator0` | C++ 默认 | How the AI behaves when patroling the spline. |
| `PatrolRoute` | `None` | C++ 默认 | Reference to the patrol route actor. |
| `PhasesTable` | `DT_Enm_AbyssLeech_Phases` | **蓝图**（C++ 默认 `DT_SamplePhases`） | Data table containing the phases for this boss AI |
| `BehaviorTree` | `BT_BossAI_Stationary` | **蓝图**（C++ 默认 `BT_BossAI`） | Behavior Tree to be run by the AI controller for this boss. |
| `UseDeathAnim` | `False` | **蓝图**（C++ 默认 `True`） | Should the AI play the death animation when dead? |
| `DeathAnim` | `AM_AbyssLeech_Death` | **蓝图**（C++ 默认 `None`） | The death animation to play when UseDeathAnim is true. |
| `AIStorageClass` | `BP_BossAIStorage_C` | C++ 默认 | The class of the actor where we store different actors and information that the AI can interact with. |
| `DebugMode` | `False` | C++ 默认 | Show different debug shapes and information for the boss. |

*AbilitySettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `CurrentAbility` | `None` | C++ 默认 | Current ability reference |
| `CurrentAbilityInfo` | `(Damage_79_045879CF4A32CEC479823994B9FB52C2=(DamageMultiplier_21_2BE0669940D6E9EE92E4A78F5FC7C18D=1.000000,CC_Duration_17_CC8B04D1487B6CEE7FCC3C99DC150045=0.500000,LaunchStrength_31_CBB84A8F4999CD8CE36D3A84BB6B7528=1.000000,HitType_34_50C865354B7B19A57B87129FB9E80E9F=NewEnumerator2),Targeting_80_C3E0562A42DA13AB69A88191173DAD2E=(MaxDistance_10_DB850DAD4E3F0E316EDA76876616FD4B=300.000000),Modifier_68_9F6259774C70A5FB7DE538BB3C951747=(X=1.000000,Y=1.000000,Z=1.000000),Visuals_81_5964BD6B4A908F26C2F56A918B7FB6A2=(),Duration_34_815036DA4DADC4EB735F1FBEEAD1C940=1.000000)` | C++ 默认 | Current ability info |
| `Abilities` | `` | C++ 默认 | The abilities for the boss's current phase |
| `AbilityCooldowns` | `` | C++ 默认 | Array containing ability cooldown timers |
| `MinAbilityInterval` | `0.500000` | **蓝图**（C++ 默认 `0.100000`） | Minimum time before the AI can try using any ability again. |
| `MaxAbilityInterval` | `1.500000` | **蓝图**（C++ 默认 `3.000000`） | Maximum time before the AI can try using any ability again. |
| `CurrentCombo` | `0` | C++ 默认 | Current combo index in the current ability |
| `PlayingAbility` | `False` | C++ 默认 | Is the boss playing an ability? |
| `ActiveAbilities` | `` | C++ 默认 |  |
| `InterruptedBy` | `(NewEnumerator2)` | C++ 默认 | What types of attacks can interrupt AI abilities and make them play hit reacts. |
| `ShowTelegraphs` | `True` | **蓝图**（C++ 默认 `False`） | Show ability telegraphs when available? |
| `DebugAbilityIndex` | `-1` | C++ 默认 | Make the AI use a certain ability based on the index in it's phase. |
| `TargetTags_Enemy` | `("Player")` | C++ 默认 | Actors with these tags are considered as enemies and can be targeted with such abilities. |
| `TargetTags_Friendly` | `("Minion")` | C++ 默认 | Actors with these tags are considered friendly and can be targeted with such abilities |
| `TargetSearchRadius` | `2500.000000` | **蓝图**（C++ 默认 `5000.000000`） | How far away can the AI search for ability targets. |
| `AbilityExecutionOrder` | `` | C++ 默认 | Optional: Activates abilities based on their order in this array. |
| `AbilityExecutionIndex` | `0` | C++ 默认 |  |
| `FriendlyFire` | `True` | C++ 默认 | Should the AI be able to damage allies (actors that have a tag similar to the TargetTags_Friendly) |

*Default*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `HitReacts` | `()` | C++ 默认 |  |
| `CharacterRef` | `None` | C++ 默认 |  |
| `ControllerRef` | `None` | C++ 默认 |  |
| `TargetActor` | `None` | C++ 默认 |  |
| `ShuffledArray` | `` | C++ 默认 |  |
| `CurrentAction` | `NewEnumerator0` | C++ 默认 |  |
| `StartLocation` | `(X=0.000000,Y=0.000000,Z=0.000000)` | C++ 默认 |  |
| `TargetLocation` | `(X=0.000000,Y=0.000000,Z=0.000000)` | C++ 默认 |  |
| `ControlRotation` | `(Pitch=0.000000,Yaw=0.000000,Roll=0.000000)` | C++ 默认 |  |
| `OnPhaseChange` | `()` | C++ 默认 |  |
| `HasAbility` | `False` | C++ 默认 |  |
| `AIStorageRef` | `None` | C++ 默认 |  |
| `InCombat` | `False` | C++ 默认 |  |
| `PatrolSplineIndex` | `0` | C++ 默认 |  |
| `PatrolDirection` | `False` | C++ 默认 |  |
| `EQSContextActor` | `None` | C++ 默认 |  |
| `IsAlive` | `True` | C++ 默认 | Is this boss AI alive? |
| `Telegraphs` | `` | C++ 默认 |  |
| `Resetting` | `False` | C++ 默认 |  |
| `IntroDelay` | `0.000000` | C++ 默认 |  |
| `OnPhaseChangeEnd` | `()` | C++ 默认 |  |
| `OnUseAbility` | `()` | C++ 默认 |  |
| `OnEndAbility` | `()` | C++ 默认 |  |
| `OnDodge` | `()` | C++ 默认 |  |
| `OnBossDeath` | `()` | C++ 默认 |  |
| `OnCombatStateChange` | `()` | C++ 默认 |  |

*MovementSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `RotateBeforeMoving` | `False` | **蓝图**（C++ 默认 `True`） | Should the AI rotate first to face the target before moving to it? |
| `OrientToMovement` | `False` | C++ 默认 |  |
| `AbilityRotationRate` | `0.000000` | **蓝图**（C++ 默认 `540.000000`） | How fast the AI can rotate when it wants to use an ability. |
| `InitialMoveSpeed` | `0.000000` | **蓝图**（C++ 默认 `150.000000`） | Initial non-combat movement speed |
| `CombatMoveSpeed` | `0.000000` | **蓝图**（C++ 默认 `600.000000`） | In-combat movement speed |
| `StrafeMoveSpeed` | `0.000000` | **蓝图**（C++ 默认 `150.000000`） | Strafing movement speed. |
| `WanderDistance` | `500.000000` | C++ 默认 | When Initial state is set to wander, how far away the AI can wander around. |
| `InitialRotationRate` | `0.000000` | **蓝图**（C++ 默认 `90.000000`） | Initial non-combat rotation rate. |
| `CombatRotationRate` | `0.000000` | **蓝图**（C++ 默认 `270.000000`） | In-combat rotation rate |
| `UseAimOffset` | `False` | C++ 默认 | Should the AI use Aim Offsets that are set up in the Anim BP |
| `CircleStrafe` | `False` | **蓝图**（C++ 默认 `True`） | Strafe around the target while waiting for the next ability? |
| `DesiredRange` | `0.000000` | C++ 默认 | If enemy gets to within this range, the boss will try to move away to maintain this range. |
| `CurrentMovementMode` | `MOVE_None` | C++ 默认 |  |
| `MinFlyHeight` | `800.000000` | C++ 默认 | Minimum height the AI can fly to in world space. |
| `MaxFlyHeight` | `99999.000000` | C++ 默认 | Maximum height the AI can fly to in world space. |

*AttributeSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `Health` | `100.000000` | **蓝图**（C++ 默认 `2500.000000`） | Current health of the AI |
| `MaxHealth` | `100.000000` | **蓝图**（C++ 默认 `2500.000000`） | Maximum health of the AI |
| `ShowHealthBar` | `False` | **蓝图**（C++ 默认 `True`） | Should the Boss HP bar be shown? |
| `Posture` | `100.000000` | C++ 默认 | The current stagger amount of the AI. |
| `MaxPosture` | `100.000000` | C++ 默认 | The maximum stagger amount of the AI. |
| `AttackPower` | `40.000000` | **蓝图**（C++ 默认 `50.000000`） | The base damage of the AI. |
| `StunDuration` | `6.000000` | C++ 默认 | Self stun duration when posture is 0. |
| `HealthVisDistance` | `3000.000000` | C++ 默认 | Minimum distance between Player and Boss for the HP bar to show up |
| `HealthVisOnCombat` | `False` | C++ 默认 | If true, only show the health bar when boss is in combat |

*BlockSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `CanBlock` | `False` | C++ 默认 | Can the AI block attacks? |
| `BlockingAngle` | `45.000000` | C++ 默认 | The angle of blocking attacks, 0 is the center of the AI and blocks nothing. |
| `UseHitboxBlocker` | `False` | C++ 默认 | Should we use the BlockerTag to block using hitboxes instead of angles? |
| `BlockerTag` | `None` | C++ 默认 | When set, finds a component on the AI with this tag and uses that to block attacks. |

*DodgeSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `CanDodge` | `False` | C++ 默认 | Can the AI dodge attacks? |
| `DodgeDuration` | `0.500000` | C++ 默认 | The duration of the dodge action. |
| `DodgeCooldown` | `10.000000` | C++ 默认 | After dodging, how long before the AI can dodge again. |
| `ShouldDodge` | `False` | C++ 默认 |  |
| `DodgeConditions` | `(NewEnumerator1,NewEnumerator2)` | C++ 默认 | When should the AI try to dodge, if it is available. |
| `DodgeDistance` | `250.000000` | C++ 默认 | How far away the AI can dodge towards. |
| `RotateToDodge` | `False` | C++ 默认 | Should the AI rotate towards the dodge location? |
| `HideDuringDodge` | `False` | C++ 默认 | Should the AI's mesh be hidden when dodging? |
| `Directional Dodges` | `()` | C++ 默认 |  |

### BP_Enm_AbyssLeech_Crust

**组件 `VTGEnemyHealthBarComponent`**

*Enemy Health Bar*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `UpdateEventName` | `UpdateHealthUI` | C++ 默认 | Widget event called with (CurrentHealth, MaxHealth) whenever health changes. |
| `HideDelayAfterDeath` | `0.600000` | C++ 默认 | Seconds the emptied bar stays up after the kill. |
| `bPlaceAboveOwner` | `True` | C++ 默认 | Move the bar to just above the owner's bounds at BeginPlay. |
| `HeightAboveOwner` | `25.000000` | C++ 默认 | Gap between the top of the owner and the bar, when Place Above Owner is on. |

*Enemy Health Bar|Source*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `HealthProperty` | `Health` | C++ 默认 | Property names on the health source component (numeric, numeric). |
| `MaxHealthProperty` | `MaxHealth` | C++ 默认 |  |

**组件 `VTGEnemyAudioComponent`**

*Enemy Audio|Music*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `MusicTrackId` | `None` | C++ 默认 | Row name in the shared combat-music table (Project Settings -> Vertigo -> VTG Combat Music). |
| `CombatMusic` | `None` | C++ 默认 | Set directly instead of MusicTrackId. |
| `MusicVolume` | `0.600000` | C++ 默认 |  |
| `MusicFadeInTime` | `2.000000` | C++ 默认 |  |
| `MusicFadeOutTime` | `3.000000` | C++ 默认 |  |
| `MusicHoldAfterDeath` | `1.500000` | C++ 默认 | Seconds the music keeps playing after the kill before it fades. |

*Enemy Audio|Death*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `DeathSound` | `None` | C++ 默认 |  |

*Enemy Audio|Idle*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `IdleSound` | `PS_DK_BST22_BEASTIARIUM_ALIEN_INSECT_idle_calm_03` | **蓝图**（C++ 默认 `None`） | A murmur now and then (a random gap between IdleGapMin and IdleGapMax) while it is alive and out of combat; once the fight is on, |
| `IdleVolume` | `0.500000` | **蓝图**（C++ 默认 `1.000000`） |  |
| `IdleGapMin` | `6.000000` | C++ 默认 | Random gap between two idle sounds, in seconds. |
| `IdleGapMax` | `12.000000` | C++ 默认 |  |

*Enemy Audio|Source*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `HealthProperty` | `Health` | C++ 默认 | Property names on the health source component (numeric, numeric, bool). |
| `MaxHealthProperty` | `MaxHealth` | C++ 默认 |  |
| `InCombatProperty` | `InCombat` | C++ 默认 |  |

**组件 `VTGEnemyFeedbackComponent`**

*Feedback*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `DisplayName` | `NSLOCTEXT("VTG.Enemy", "AbyssLeech.DisplayName", "Abyss Leech")` | **蓝图**（C++ 默认 ``） |  |
| `HitEffect` | `NS_BulletHit_Cyan_Med1` | **蓝图**（C++ 默认 `None`） |  |
| `DeathEffect` | `NS_BrainBurst_Cyan` | **蓝图**（C++ 默认 `None`） |  |
| `HitReactionMontage` | `None` | C++ 默认 |  |
| `HitReactionMinInterval` | `0.200000` | C++ 默认 |  |
| `HitEffectSocketName` | `None` | C++ 默认 | Hit effect on this socket of the mesh. |
| `HitEffectOffset` | `(X=0.000000,Y=0.000000,Z=35.000000)` | C++ 默认 | Where the hit effect plays when no socket is set, in cm in the actor's own frame (X ahead, Z up). |
| `DeathEffectOffset` | `(X=0.000000,Y=0.000000,Z=0.000000)` | C++ 默认 | Where the death effect plays, in cm in the actor's own frame (X ahead, Z up). |

*Combat*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `bEndsSewerCombatOnDeath` | `False` | C++ 默认 |  |

*Feedback|Attack Warning*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `WarningEffect` | `NS_Basic_Impact_Red` | **蓝图**（C++ 默认 `None`） | The alarm over its head while an attack is winding up - the same one the Egg's charge raises, |
| `WarningHeight` | `15.000000` | **蓝图**（C++ 默认 `25.000000`） | Above the top of the owner's capsule. |
| `WarningScale` | `4.000000` | C++ 默认 | A system built for a bullet hole is too small to read as a telegraph across a room. |
| `WarningPulseSeconds` | `0.220000` | C++ 默认 | Re-fired this often, which reads as an alarm rather than one puff. |
| `bWarnOnlyWhereMarked` | `False` | C++ 默认 | On: only montages carrying a "VTG Attack Warning" window warn, exactly there. |

**组件 `VTGEnemyIdentityComponent`**

*Enemy UI*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `FallbackName` | `NSLOCTEXT("VTG", "EnemyNameFallback", "Enemy")` | C++ 默认 |  |
| `HideAfterIdleSeconds` | `4.000000` | C++ 默认 | Seconds without a hit or lock-on before the overhead bar hides. |
| `HideFadeSeconds` | `0.300000` | C++ 默认 | How long the hide fade takes. |

**组件 `VTGAnchoredBossComponent`**

*Hanging Boss*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `bAnchorEnabled` | `True` | C++ 默认 |  |
| `bAnchorRotation` | `False` | **蓝图**（C++ 默认 `True`） | Off: hold the position only and leave rotation alone, so the AI can still turn the body to its target. |
| `bFollowerMeshesUseLeaderPose` | `True` | C++ 默认 | A creature built from several meshes on one skeleton - a body, a shell, a frill - drives the extra |
| `MaxYaw` | `80.000000` | C++ 默认 |  |
| `MaxPitch` | `35.000000` | C++ 默认 |  |
| `AimSpeed` | `5.000000` | C++ 默认 |  |

*Variation*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `YawJitterComponents` | `("BaseGoo_AbyssLeech")` | **蓝图**（C++ 默认 ``） | A little difference between one placed instance and the next, so a row of them does not look stamped |
| `OptionalComponents` | `("Acontia")` | **蓝图**（C++ 默认 ``） | These may also be left out entirely - shown with this chance, hidden (and their collision off) otherwise. |
| `OptionalChance` | `0.700000` | C++ 默认 |  |

**组件 `VTGPostureComponent`**

*Posture*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `EnemyType` | `(DataTable="/Script/Engine.DataTable'/Game/Characters/DT_EnemyTypes.DT_EnemyTypes'",RowName="AbyssLeech")` | **蓝图**（C++ 默认 `()`） | Which kind of enemy this is: a row of DT_EnemyTypes. |

*Armor*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `bStartArmored` | `True` | **蓝图**（C++ 默认 `False`） | This one is wearing its crust: the row's Armor bar is drained before the posture bar, once, for good. |
| `CrustComponents` | `("Crust")` | **蓝图**（C++ 默认 ``） | Components to hide when the shell shatters, by name: the crust mesh and anything attached to it. |

**组件 `VTGSpawnEmergeComponent`**

*Spawn*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `Style` | `(DataTable="/Script/Engine.DataTable'/Game/Characters/DT_SpawnEmerge.DT_SpawnEmerge'",RowName="LeechGoo")` | **蓝图**（C++ 默认 `()`） | Row of DT_SpawnEmerge. |

**组件 `VTGLeechColonyComponent`**

*Leech Colony*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `SmallLeechClass` | `BP_SmallLeech_C` | **蓝图**（C++ 默认 `None`） | What grows. BP_SmallLeech. Empty = no colony. |
| `Seed` | `0` | C++ 默认 | Any number. Change it to get a different layout for this one big leech; the same number gives the same layout. |
| `bPreviewInEditor` | `True` | C++ 默认 | Draw the layout in the level editor while the big leech is selected. |

*Leech Colony|Count*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `MinCount` | `3` | C++ 默认 | How many: a random number between these two (both included). |
| `MaxCount` | `6` | C++ 默认 |  |

*Leech Colony|Placement*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `MinDistance` | `110.000000` | C++ 默认 | Closest a small leech stands to the big one's centre, in cm. |
| `MaxDistance` | `220.000000` | C++ 默认 | Farthest, in cm. |
| `MinSpacing` | `60.000000` | C++ 默认 | No two small leeches closer together than this, in cm (centre to centre). |
| `ArcDegrees` | `360.000000` | C++ 默认 | How much of the circle around the big leech they may use, in degrees. |
| `ArcDirection` | `0.000000` | C++ 默认 | Middle of that arc, in degrees from the big leech's front (0 = in front, 90 = its right, 180 = behind). |

*Leech Colony|Look*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `MinScale` | `0.500000` | **蓝图**（C++ 默认 `0.400000`） | Size of each, as a share of the big leech: random between these two. |
| `MaxScale` | `0.750000` | **蓝图**（C++ 默认 `0.600000`） |  |

*Leech Colony|Death*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `DeathStagger` | `0.500000` | C++ 默认 | When the big leech dies, each small one waits a random 0. |

**组件 `BPC_Boss_Behavior_C`**

*GeneralSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `BossName` | `Abyss Leech` | **蓝图**（C++ 默认 `Boss Name`） | The display name of this boss AI. |
| `Phases` | `((PhaseID_2_D0CFBC9A474FBE1E22C731B4DBE47B44="AbyssLeech_P1"))` | **蓝图**（C++ 默认 `((PhaseID_2_D0CFBC9A474FBE1E22C731B4DBE47B44="Sample_01"))`） | The IDs and triggers for the boss's phases. |
| `CurrentPhaseIndex` | `0` | C++ 默认 |  |
| `CurrentPhaseName` | `None` | C++ 默认 |  |
| `InitialState` | `NewEnumerator0` | C++ 默认 | The initial non-combat state of the AI |
| `CombatTrigger` | `NewEnumerator0` | C++ 默认 | When should the AI enter the combat state? |
| `AutoResetDistance` | `5000.000000` | C++ 默认 | Max distance from start location before the AI resets its combat state and restores health. |
| `PatrolType` | `NewEnumerator0` | C++ 默认 | How the AI behaves when patroling the spline. |
| `PatrolRoute` | `None` | C++ 默认 | Reference to the patrol route actor. |
| `PhasesTable` | `DT_Enm_AbyssLeech_Phases` | **蓝图**（C++ 默认 `DT_SamplePhases`） | Data table containing the phases for this boss AI |
| `BehaviorTree` | `BT_BossAI_Stationary` | **蓝图**（C++ 默认 `BT_BossAI`） | Behavior Tree to be run by the AI controller for this boss. |
| `UseDeathAnim` | `False` | **蓝图**（C++ 默认 `True`） | Should the AI play the death animation when dead? |
| `DeathAnim` | `AM_AbyssLeech_Death` | **蓝图**（C++ 默认 `None`） | The death animation to play when UseDeathAnim is true. |
| `AIStorageClass` | `BP_BossAIStorage_C` | C++ 默认 | The class of the actor where we store different actors and information that the AI can interact with. |
| `DebugMode` | `False` | C++ 默认 | Show different debug shapes and information for the boss. |

*AbilitySettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `CurrentAbility` | `None` | C++ 默认 | Current ability reference |
| `CurrentAbilityInfo` | `(Damage_79_045879CF4A32CEC479823994B9FB52C2=(DamageMultiplier_21_2BE0669940D6E9EE92E4A78F5FC7C18D=1.000000,CC_Duration_17_CC8B04D1487B6CEE7FCC3C99DC150045=0.500000,LaunchStrength_31_CBB84A8F4999CD8CE36D3A84BB6B7528=1.000000,HitType_34_50C865354B7B19A57B87129FB9E80E9F=NewEnumerator2),Targeting_80_C3E0562A42DA13AB69A88191173DAD2E=(MaxDistance_10_DB850DAD4E3F0E316EDA76876616FD4B=300.000000),Modifier_68_9F6259774C70A5FB7DE538BB3C951747=(X=1.000000,Y=1.000000,Z=1.000000),Visuals_81_5964BD6B4A908F26C2F56A918B7FB6A2=(),Duration_34_815036DA4DADC4EB735F1FBEEAD1C940=1.000000)` | C++ 默认 | Current ability info |
| `Abilities` | `` | C++ 默认 | The abilities for the boss's current phase |
| `AbilityCooldowns` | `` | C++ 默认 | Array containing ability cooldown timers |
| `MinAbilityInterval` | `0.500000` | **蓝图**（C++ 默认 `0.100000`） | Minimum time before the AI can try using any ability again. |
| `MaxAbilityInterval` | `1.500000` | **蓝图**（C++ 默认 `3.000000`） | Maximum time before the AI can try using any ability again. |
| `CurrentCombo` | `0` | C++ 默认 | Current combo index in the current ability |
| `PlayingAbility` | `False` | C++ 默认 | Is the boss playing an ability? |
| `ActiveAbilities` | `` | C++ 默认 |  |
| `InterruptedBy` | `(NewEnumerator2)` | C++ 默认 | What types of attacks can interrupt AI abilities and make them play hit reacts. |
| `ShowTelegraphs` | `True` | **蓝图**（C++ 默认 `False`） | Show ability telegraphs when available? |
| `DebugAbilityIndex` | `-1` | C++ 默认 | Make the AI use a certain ability based on the index in it's phase. |
| `TargetTags_Enemy` | `("Player")` | C++ 默认 | Actors with these tags are considered as enemies and can be targeted with such abilities. |
| `TargetTags_Friendly` | `("Minion")` | C++ 默认 | Actors with these tags are considered friendly and can be targeted with such abilities |
| `TargetSearchRadius` | `2500.000000` | **蓝图**（C++ 默认 `5000.000000`） | How far away can the AI search for ability targets. |
| `AbilityExecutionOrder` | `` | C++ 默认 | Optional: Activates abilities based on their order in this array. |
| `AbilityExecutionIndex` | `0` | C++ 默认 |  |
| `FriendlyFire` | `True` | C++ 默认 | Should the AI be able to damage allies (actors that have a tag similar to the TargetTags_Friendly) |

*Default*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `HitReacts` | `()` | C++ 默认 |  |
| `CharacterRef` | `None` | C++ 默认 |  |
| `ControllerRef` | `None` | C++ 默认 |  |
| `TargetActor` | `None` | C++ 默认 |  |
| `ShuffledArray` | `` | C++ 默认 |  |
| `CurrentAction` | `NewEnumerator0` | C++ 默认 |  |
| `StartLocation` | `(X=0.000000,Y=0.000000,Z=0.000000)` | C++ 默认 |  |
| `TargetLocation` | `(X=0.000000,Y=0.000000,Z=0.000000)` | C++ 默认 |  |
| `ControlRotation` | `(Pitch=0.000000,Yaw=0.000000,Roll=0.000000)` | C++ 默认 |  |
| `OnPhaseChange` | `()` | C++ 默认 |  |
| `HasAbility` | `False` | C++ 默认 |  |
| `AIStorageRef` | `None` | C++ 默认 |  |
| `InCombat` | `False` | C++ 默认 |  |
| `PatrolSplineIndex` | `0` | C++ 默认 |  |
| `PatrolDirection` | `False` | C++ 默认 |  |
| `EQSContextActor` | `None` | C++ 默认 |  |
| `IsAlive` | `True` | C++ 默认 | Is this boss AI alive? |
| `Telegraphs` | `` | C++ 默认 |  |
| `Resetting` | `False` | C++ 默认 |  |
| `IntroDelay` | `0.000000` | C++ 默认 |  |
| `OnPhaseChangeEnd` | `()` | C++ 默认 |  |
| `OnUseAbility` | `()` | C++ 默认 |  |
| `OnEndAbility` | `()` | C++ 默认 |  |
| `OnDodge` | `()` | C++ 默认 |  |
| `OnBossDeath` | `()` | C++ 默认 |  |
| `OnCombatStateChange` | `()` | C++ 默认 |  |

*MovementSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `RotateBeforeMoving` | `False` | **蓝图**（C++ 默认 `True`） | Should the AI rotate first to face the target before moving to it? |
| `OrientToMovement` | `False` | C++ 默认 |  |
| `AbilityRotationRate` | `0.000000` | **蓝图**（C++ 默认 `540.000000`） | How fast the AI can rotate when it wants to use an ability. |
| `InitialMoveSpeed` | `0.000000` | **蓝图**（C++ 默认 `150.000000`） | Initial non-combat movement speed |
| `CombatMoveSpeed` | `0.000000` | **蓝图**（C++ 默认 `600.000000`） | In-combat movement speed |
| `StrafeMoveSpeed` | `0.000000` | **蓝图**（C++ 默认 `150.000000`） | Strafing movement speed. |
| `WanderDistance` | `500.000000` | C++ 默认 | When Initial state is set to wander, how far away the AI can wander around. |
| `InitialRotationRate` | `0.000000` | **蓝图**（C++ 默认 `90.000000`） | Initial non-combat rotation rate. |
| `CombatRotationRate` | `0.000000` | **蓝图**（C++ 默认 `270.000000`） | In-combat rotation rate |
| `UseAimOffset` | `False` | C++ 默认 | Should the AI use Aim Offsets that are set up in the Anim BP |
| `CircleStrafe` | `False` | **蓝图**（C++ 默认 `True`） | Strafe around the target while waiting for the next ability? |
| `DesiredRange` | `0.000000` | C++ 默认 | If enemy gets to within this range, the boss will try to move away to maintain this range. |
| `CurrentMovementMode` | `MOVE_None` | C++ 默认 |  |
| `MinFlyHeight` | `800.000000` | C++ 默认 | Minimum height the AI can fly to in world space. |
| `MaxFlyHeight` | `99999.000000` | C++ 默认 | Maximum height the AI can fly to in world space. |

*AttributeSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `Health` | `300.000000` | **蓝图**（C++ 默认 `2500.000000`） | Current health of the AI |
| `MaxHealth` | `300.000000` | **蓝图**（C++ 默认 `2500.000000`） | Maximum health of the AI |
| `ShowHealthBar` | `False` | **蓝图**（C++ 默认 `True`） | Should the Boss HP bar be shown? |
| `Posture` | `100.000000` | C++ 默认 | The current stagger amount of the AI. |
| `MaxPosture` | `100.000000` | C++ 默认 | The maximum stagger amount of the AI. |
| `AttackPower` | `40.000000` | **蓝图**（C++ 默认 `50.000000`） | The base damage of the AI. |
| `StunDuration` | `6.000000` | C++ 默认 | Self stun duration when posture is 0. |
| `HealthVisDistance` | `3000.000000` | C++ 默认 | Minimum distance between Player and Boss for the HP bar to show up |
| `HealthVisOnCombat` | `False` | C++ 默认 | If true, only show the health bar when boss is in combat |

*BlockSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `CanBlock` | `False` | C++ 默认 | Can the AI block attacks? |
| `BlockingAngle` | `45.000000` | C++ 默认 | The angle of blocking attacks, 0 is the center of the AI and blocks nothing. |
| `UseHitboxBlocker` | `False` | C++ 默认 | Should we use the BlockerTag to block using hitboxes instead of angles? |
| `BlockerTag` | `None` | C++ 默认 | When set, finds a component on the AI with this tag and uses that to block attacks. |

*DodgeSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `CanDodge` | `False` | C++ 默认 | Can the AI dodge attacks? |
| `DodgeDuration` | `0.500000` | C++ 默认 | The duration of the dodge action. |
| `DodgeCooldown` | `10.000000` | C++ 默认 | After dodging, how long before the AI can dodge again. |
| `ShouldDodge` | `False` | C++ 默认 |  |
| `DodgeConditions` | `(NewEnumerator1,NewEnumerator2)` | C++ 默认 | When should the AI try to dodge, if it is available. |
| `DodgeDistance` | `250.000000` | C++ 默认 | How far away the AI can dodge towards. |
| `RotateToDodge` | `False` | C++ 默认 | Should the AI rotate towards the dodge location? |
| `HideDuringDodge` | `False` | C++ 默认 | Should the AI's mesh be hidden when dodging? |
| `Directional Dodges` | `()` | C++ 默认 |  |

### BP_Enm_BarFighter

**组件 `VTGPostureComponent`**

*Posture*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `EnemyType` | `(DataTable="/Script/Engine.DataTable'/Game/Characters/DT_EnemyTypes.DT_EnemyTypes'",RowName="Human")` | **蓝图**（C++ 默认 `()`） | Which kind of enemy this is: a row of DT_EnemyTypes. |

*Armor*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `bStartArmored` | `False` | C++ 默认 | This one is wearing its crust: the row's Armor bar is drained before the posture bar, once, for good. |
| `CrustComponents` | `` | C++ 默认 | Components to hide when the shell shatters, by name: the crust mesh and anything attached to it. |

**组件 `VTGEnemyIdentityComponent`**

*Enemy UI*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `FallbackName` | `NSLOCTEXT("VTG", "EnemyNameFallback", "Enemy")` | C++ 默认 |  |
| `HideAfterIdleSeconds` | `4.000000` | C++ 默认 | Seconds without a hit or lock-on before the overhead bar hides. |
| `HideFadeSeconds` | `0.300000` | C++ 默认 | How long the hide fade takes. |

### BP_Enm_SteetGoon3_Brosky

**组件 `VTGPostureComponent`**

*Posture*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `EnemyType` | `(DataTable="/Script/Engine.DataTable'/Game/Characters/DT_EnemyTypes.DT_EnemyTypes'",RowName="HumanBat")` | **蓝图**（C++ 默认 `()`） | Which kind of enemy this is: a row of DT_EnemyTypes. |

*Armor*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `bStartArmored` | `False` | C++ 默认 | This one is wearing its crust: the row's Armor bar is drained before the posture bar, once, for good. |
| `CrustComponents` | `` | C++ 默认 | Components to hide when the shell shatters, by name: the crust mesh and anything attached to it. |

**组件 `VTGEnemyIdentityComponent`**

*Enemy UI*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `FallbackName` | `NSLOCTEXT("VTG", "EnemyNameFallback", "Enemy")` | C++ 默认 |  |
| `HideAfterIdleSeconds` | `4.000000` | C++ 默认 | Seconds without a hit or lock-on before the overhead bar hides. |
| `HideFadeSeconds` | `0.300000` | C++ 默认 | How long the hide fade takes. |

### BP_Enm_StreetGoon1Misto

**组件 `VTGPostureComponent`**

*Posture*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `EnemyType` | `(DataTable="/Script/Engine.DataTable'/Game/Characters/DT_EnemyTypes.DT_EnemyTypes'",RowName="Human")` | **蓝图**（C++ 默认 `()`） | Which kind of enemy this is: a row of DT_EnemyTypes. |

*Armor*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `bStartArmored` | `False` | C++ 默认 | This one is wearing its crust: the row's Armor bar is drained before the posture bar, once, for good. |
| `CrustComponents` | `` | C++ 默认 | Components to hide when the shell shatters, by name: the crust mesh and anything attached to it. |

**组件 `VTGEnemyIdentityComponent`**

*Enemy UI*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `FallbackName` | `NSLOCTEXT("VTG", "EnemyNameFallback", "Enemy")` | C++ 默认 |  |
| `HideAfterIdleSeconds` | `4.000000` | C++ 默认 | Seconds without a hit or lock-on before the overhead bar hides. |
| `HideFadeSeconds` | `0.300000` | C++ 默认 | How long the hide fade takes. |

### BP_Enm_StreetGoon2Nara

**组件 `VTGPostureComponent`**

*Posture*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `EnemyType` | `(DataTable="/Script/Engine.DataTable'/Game/Characters/DT_EnemyTypes.DT_EnemyTypes'",RowName="Human")` | **蓝图**（C++ 默认 `()`） | Which kind of enemy this is: a row of DT_EnemyTypes. |

*Armor*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `bStartArmored` | `False` | C++ 默认 | This one is wearing its crust: the row's Armor bar is drained before the posture bar, once, for good. |
| `CrustComponents` | `` | C++ 默认 | Components to hide when the shell shatters, by name: the crust mesh and anything attached to it. |

**组件 `VTGEnemyIdentityComponent`**

*Enemy UI*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `FallbackName` | `NSLOCTEXT("VTG", "EnemyNameFallback", "Enemy")` | C++ 默认 |  |
| `HideAfterIdleSeconds` | `4.000000` | C++ 默认 | Seconds without a hit or lock-on before the overhead bar hides. |
| `HideFadeSeconds` | `0.300000` | C++ 默认 | How long the hide fade takes. |

### BP_SeaMonster_Egg

**组件 `VTGEnemyHealthBarComponent`**

*Enemy Health Bar*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `UpdateEventName` | `UpdateHealthUI` | C++ 默认 | Widget event called with (CurrentHealth, MaxHealth) whenever health changes. |
| `HideDelayAfterDeath` | `0.600000` | C++ 默认 | Seconds the emptied bar stays up after the kill. |
| `bPlaceAboveOwner` | `True` | C++ 默认 | Move the bar to just above the owner's bounds at BeginPlay. |
| `HeightAboveOwner` | `25.000000` | C++ 默认 | Gap between the top of the owner and the bar, when Place Above Owner is on. |

*Enemy Health Bar|Source*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `HealthProperty` | `Health` | C++ 默认 | Property names on the health source component (numeric, numeric). |
| `MaxHealthProperty` | `MaxHealth` | C++ 默认 |  |

**组件 `VTGEnemyAudioComponent`**

*Enemy Audio|Music*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `MusicTrackId` | `None` | C++ 默认 | Row name in the shared combat-music table (Project Settings -> Vertigo -> VTG Combat Music). |
| `CombatMusic` | `None` | C++ 默认 | Set directly instead of MusicTrackId. |
| `MusicVolume` | `0.600000` | C++ 默认 |  |
| `MusicFadeInTime` | `2.000000` | C++ 默认 |  |
| `MusicFadeOutTime` | `3.000000` | C++ 默认 |  |
| `MusicHoldAfterDeath` | `1.500000` | C++ 默认 | Seconds the music keeps playing after the kill before it fades. |

*Enemy Audio|Death*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `DeathSound` | `SC_SeaEgg_Death` | **蓝图**（C++ 默认 `None`） |  |

*Enemy Audio|Idle*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `IdleSound` | `PS_DK_BST13_BEASTIARIUM_WAITOGR_idle_03` | **蓝图**（C++ 默认 `None`） | A murmur now and then (a random gap between IdleGapMin and IdleGapMax) while it is alive and out of combat; once the fight is on, |
| `IdleVolume` | `0.500000` | **蓝图**（C++ 默认 `1.000000`） |  |
| `IdleGapMin` | `6.000000` | C++ 默认 | Random gap between two idle sounds, in seconds. |
| `IdleGapMax` | `12.000000` | C++ 默认 |  |

*Enemy Audio|Source*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `HealthProperty` | `Health` | C++ 默认 | Property names on the health source component (numeric, numeric, bool). |
| `MaxHealthProperty` | `MaxHealth` | C++ 默认 |  |
| `InCombatProperty` | `InCombat` | C++ 默认 |  |

**组件 `VTGEnemyFeedbackComponent`**

*Feedback*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `DisplayName` | `NSLOCTEXT("", "CA652174415E655F9AF882A8E03DEC03", "眼囊 (Blight Eye)")` | **蓝图**（C++ 默认 ``） |  |
| `HitEffect` | `NS_BulletHit_Cyan_Med1` | **蓝图**（C++ 默认 `None`） |  |
| `DeathEffect` | `NS_BrainBurst_Cyan` | **蓝图**（C++ 默认 `None`） |  |
| `HitReactionMontage` | `None` | C++ 默认 |  |
| `HitReactionMinInterval` | `0.200000` | C++ 默认 |  |
| `HitEffectSocketName` | `None` | C++ 默认 | Hit effect on this socket of the mesh. |
| `HitEffectOffset` | `(X=0.000000,Y=0.000000,Z=35.000000)` | C++ 默认 | Where the hit effect plays when no socket is set, in cm in the actor's own frame (X ahead, Z up). |
| `DeathEffectOffset` | `(X=0.000000,Y=0.000000,Z=0.000000)` | C++ 默认 | Where the death effect plays, in cm in the actor's own frame (X ahead, Z up). |

*Combat*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `bEndsSewerCombatOnDeath` | `False` | C++ 默认 |  |

*Feedback|Attack Warning*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `WarningEffect` | `None` | C++ 默认 | The alarm over its head while an attack is winding up - the same one the Egg's charge raises, |
| `WarningHeight` | `25.000000` | C++ 默认 | Above the top of the owner's capsule. |
| `WarningScale` | `4.000000` | C++ 默认 | A system built for a bullet hole is too small to read as a telegraph across a room. |
| `WarningPulseSeconds` | `0.220000` | C++ 默认 | Re-fired this often, which reads as an alarm rather than one puff. |
| `bWarnOnlyWhereMarked` | `False` | C++ 默认 | On: only montages carrying a "VTG Attack Warning" window warn, exactly there. |

**组件 `VTGEnemyIdentityComponent`**

*Enemy UI*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `FallbackName` | `NSLOCTEXT("VTG", "EnemyNameFallback", "Enemy")` | C++ 默认 |  |
| `HideAfterIdleSeconds` | `4.000000` | C++ 默认 | Seconds without a hit or lock-on before the overhead bar hides. |
| `HideFadeSeconds` | `0.300000` | C++ 默认 | How long the hide fade takes. |

**组件 `VTGEggChargeComponent`**

*Egg Charge|Range*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `NoticeRadius` | `1100.000000` | C++ 默认 | Inside this, the Egg notices you. |
| `MinimumRadius` | `180.000000` | C++ 默认 | Closer than this and ramming is pointless; it waits instead of shoving you around. |
| `HeightTolerance` | `300.000000` | C++ 默认 | How far above or below the Egg still counts as the same floor. |
| `Cooldown` | `3.000000` | C++ 默认 | From the end of one attack to the earliest start of the next. |
| `bRequireInCombat` | `False` | C++ 默认 | The Egg can be left asleep until the toolkit says the fight started. |
| `bRequireLineOfSight` | `True` | C++ 默认 | Must it see you? One line trace, and only once the distance check already passed. |
| `WatchInterval` | `0.300000` | **蓝图**（C++ 默认 `0.150000`） | How often Idle looks around. |
| `ChargeChance` | `1.000000` | **蓝图**（C++ 默认 `0.750000`） | How often the Egg takes the charge when it could, instead of leaving the turn to Gas Burst. |
| `RerollSeconds` | `1.000000` | C++ 默认 |  |
| `bObeyAttackDirector` | `True` | C++ 默认 | Ask the attack director before charging, and hand the turn back when it ends. |

*Egg Charge|Timing*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `NoticeSeconds` | `0.350000` | C++ 默认 | Warning only: nothing has moved yet. |
| `WindupSeconds` | `0.450000` | C++ 默认 | Spinning and venting, still tracking you. |
| `ChargeSeconds` | `0.550000` | C++ 默认 | The longest a charge can last before it gives up and recovers. |
| `ChargeDistance` | `500.000000` | **蓝图**（C++ 默认 `750.000000`） | How far it covers in that time, if nothing stops it. |
| `RecoverSeconds` | `1.200000` | C++ 默认 | Wide open for this long afterwards. |
| `PostAttackGap` | `1.000000` | C++ 默认 | How long after a charge lands before the toolkit may start its next ability. |
| `WindupSpinRate` | `420.000000` | C++ 默认 | Degrees a second while winding up, and while charging. |
| `ChargeSpinRate` | `1440.000000` | C++ 默认 |  |
| `TrackingRate` | `220.000000` | C++ 默认 | How fast it turns to face you while winding up. |

*Egg Charge|Damage*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `ImpactHealthPercent` | `0.100000` | C++ 默认 | Impact and the acid it bursts, together, as a share of the player's max health. |
| `GasHealthPercent` | `0.050000` | C++ 默认 | The cloud left behind, as a share of max health, paid at most GasDamageTimes. |
| `ContactRadius` | `60.000000` | **蓝图**（C++ 默认 `77.000000`） | How close the Egg has to get for the charge to count as having run into you and stop. |
| `ImpactRadius` | `150.000000` | **蓝图**（C++ 默认 `450.000000`） | The acid burst around the impact point. |
| `GasRadius` | `100.000000` | **蓝图**（C++ 默认 `727.000000`） | The cloud: how big, how long it lasts, how often it checks, and how many times it can bite. |
| `GasSeconds` | `0.700000` | **蓝图**（C++ 默认 `2.500000`） |  |
| `GasTickInterval` | `0.500000` | **蓝图**（C++ 默认 `0.700000`） |  |
| `GasDamageTimes` | `1` | C++ 默认 |  |
| `PlayerMaxHealthProperty` | `MaxHealth_Normal` | C++ 默认 | Falls back to 100 if the player has no MaxHealth_Normal to read. |
| `ImpactDamageType` | `DT_EggImpact_C` | **蓝图**（C++ 默认 `BP_DamageType_Default_C`） | The ram and the cloud it leaves are different kinds of damage, and Sa reads the difference: |
| `GasDamageType` | `BP_DamageType_Default_C` | C++ 默认 |  |

*Egg Charge|Interrupt*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `WindupInterruptDamage` | `1.000000` | C++ 默认 | While warning or winding up, this much damage in one hit calls the whole thing off. |
| `ChargeInterruptDamage` | `25.000000` | C++ 默认 | Once it is travelling it is committed, and only a real hit stops it. |
| `InterruptCooldown` | `1.500000` | C++ 默认 | An interrupted attack waits this long instead of the full cooldown. |
| `bLaunchEndsCharge` | `True` | C++ 默认 | Knocked off the ground - launched - always ends a charge, whatever the damage was. |

*Egg Charge|Effects*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `GasSystem` | `NS_Egg_ToxicGas_Small` | C++ 默认 | Vented from the Egg through windup and charge, then left behind at the impact. |
| `AcidBurst` | `NS_BulletHit_GreenErosion_Egg` | **蓝图**（C++ 默认 `NS_BulletHit_GreenErosion_Small`） | One shot, at the contact point. |
| `AcidBurstScale` | `10.000000` | **蓝图**（C++ 默认 `3.800000`） | How much to blow the two systems up by, so the picture covers the radius it damages. |
| `GasScale` | `3.800000` | C++ 默认 |  |
| `WarningEffect` | `NS_Basic_Impact_Red` | C++ 默认 | Over its head while it is about to charge, in place of the placeholder "!". |
| `WarningHeight` | `15.000000` | **蓝图**（C++ 默认 `35.000000`） | Above the top of its capsule. |
| `WarningPulseSeconds` | `0.220000` | C++ 默认 | 0 fires it once and lets it play out. |
| `WarningScale` | `4.000000` | C++ 默认 | A generic impact system is built for a bullet hole, not for a telegraph seen across a room. |
| `bShowWarning` | `True` | C++ 默认 | Off leaves the attack alone and drops the warning, for driving your own from OnEggChargeState. |

*Egg Charge|Placement*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `ImpactOffset` | `(X=0.000000,Y=0.000000,Z=0.000000)` | C++ 默认 | Where the ram lands, relative to where the Egg stopped (or the point it ran into). |
| `bImpactOnGround` | `True` | C++ 默认 | Put the landing point on the floor under it, so the acid and the cloud sit on the ground instead of at the Egg's middle. |
| `AcidOffset` | `(X=5.000000,Y=0.000000,Z=80.000000)` | **蓝图**（C++ 默认 `(X=0.000000,Y=0.000000,Z=0.000000)`） | The acid picture, from the landing point. |
| `GasPoolOffset` | `(X=0.000000,Y=0.000000,Z=10.000000)` | **蓝图**（C++ 默认 `(X=0.000000,Y=0.000000,Z=0.000000)`） | The left-behind cloud's picture, from the landing point. |
| `VentGasOffset` | `(X=0.000000,Y=0.000000,Z=0.000000)` | C++ 默认 | The gas it vents while winding up and charging, from its centre. |

*Egg Charge|Waiting*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `bSteerWhileWaiting` | `True` | C++ 默认 | While it is waiting for a turn, drift to a distance instead of standing there. |
| `ChargeRange` | `450.000000` | C++ 默认 | Where it wants to stand when it is free to charge: inside its reach, with room to accelerate. |
| `WaitRange` | `750.000000` | C++ 默认 | Where it hangs back to when the turn belongs to someone else. |

**组件 `VTGPostureComponent`**

*Posture*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `EnemyType` | `(DataTable="/Script/Engine.DataTable'/Game/Characters/DT_EnemyTypes.DT_EnemyTypes'",RowName="Egg")` | **蓝图**（C++ 默认 `()`） | Which kind of enemy this is: a row of DT_EnemyTypes. |

*Armor*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `bStartArmored` | `False` | C++ 默认 | This one is wearing its crust: the row's Armor bar is drained before the posture bar, once, for good. |
| `CrustComponents` | `` | C++ 默认 | Components to hide when the shell shatters, by name: the crust mesh and anything attached to it. |

**组件 `VTGSpawnEmergeComponent`**

*Spawn*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `Style` | `(DataTable="/Script/Engine.DataTable'/Game/Characters/DT_SpawnEmerge.DT_SpawnEmerge'",RowName="EggGoo")` | **蓝图**（C++ 默认 `()`） | Row of DT_SpawnEmerge. |

**组件 `BPC_Boss_Behavior_C`**

*GeneralSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `BossName` | `"Sea Monster Egg"` | **蓝图**（C++ 默认 `Boss Name`） | The display name of this boss AI. |
| `Phases` | `((PhaseID_2_D0CFBC9A474FBE1E22C731B4DBE47B44="SeaMonsterEgg_P1"))` | **蓝图**（C++ 默认 `((PhaseID_2_D0CFBC9A474FBE1E22C731B4DBE47B44="Sample_01"))`） | The IDs and triggers for the boss's phases. |
| `CurrentPhaseIndex` | `0` | C++ 默认 |  |
| `CurrentPhaseName` | `None` | C++ 默认 |  |
| `InitialState` | `NewEnumerator0` | C++ 默认 | The initial non-combat state of the AI |
| `CombatTrigger` | `NewEnumerator0` | C++ 默认 | When should the AI enter the combat state? |
| `AutoResetDistance` | `5000.000000` | C++ 默认 | Max distance from start location before the AI resets its combat state and restores health. |
| `PatrolType` | `NewEnumerator0` | C++ 默认 | How the AI behaves when patroling the spline. |
| `PatrolRoute` | `None` | C++ 默认 | Reference to the patrol route actor. |
| `PhasesTable` | `DT_SeaMonster_Phases` | **蓝图**（C++ 默认 `DT_SamplePhases`） | Data table containing the phases for this boss AI |
| `BehaviorTree` | `BT_BossAI_Stationary` | **蓝图**（C++ 默认 `BT_BossAI`） | Behavior Tree to be run by the AI controller for this boss. |
| `UseDeathAnim` | `True` | C++ 默认 | Should the AI play the death animation when dead? |
| `DeathAnim` | `AM_SeaMonsterEgg_Death` | **蓝图**（C++ 默认 `None`） | The death animation to play when UseDeathAnim is true. |
| `AIStorageClass` | `BP_BossAIStorage_C` | C++ 默认 | The class of the actor where we store different actors and information that the AI can interact with. |
| `DebugMode` | `False` | C++ 默认 | Show different debug shapes and information for the boss. |

*AbilitySettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `CurrentAbility` | `None` | C++ 默认 | Current ability reference |
| `CurrentAbilityInfo` | `(Damage_79_045879CF4A32CEC479823994B9FB52C2=(DamageMultiplier_21_2BE0669940D6E9EE92E4A78F5FC7C18D=1.000000,CC_Duration_17_CC8B04D1487B6CEE7FCC3C99DC150045=0.500000,LaunchStrength_31_CBB84A8F4999CD8CE36D3A84BB6B7528=1.000000,HitType_34_50C865354B7B19A57B87129FB9E80E9F=NewEnumerator2),Targeting_80_C3E0562A42DA13AB69A88191173DAD2E=(MaxDistance_10_DB850DAD4E3F0E316EDA76876616FD4B=300.000000),Modifier_68_9F6259774C70A5FB7DE538BB3C951747=(X=1.000000,Y=1.000000,Z=1.000000),Visuals_81_5964BD6B4A908F26C2F56A918B7FB6A2=(),Duration_34_815036DA4DADC4EB735F1FBEEAD1C940=1.000000)` | C++ 默认 | Current ability info |
| `Abilities` | `` | C++ 默认 | The abilities for the boss's current phase |
| `AbilityCooldowns` | `` | C++ 默认 | Array containing ability cooldown timers |
| `MinAbilityInterval` | `0.500000` | **蓝图**（C++ 默认 `0.100000`） | Minimum time before the AI can try using any ability again. |
| `MaxAbilityInterval` | `1.500000` | **蓝图**（C++ 默认 `3.000000`） | Maximum time before the AI can try using any ability again. |
| `CurrentCombo` | `0` | C++ 默认 | Current combo index in the current ability |
| `PlayingAbility` | `False` | C++ 默认 | Is the boss playing an ability? |
| `ActiveAbilities` | `` | C++ 默认 |  |
| `InterruptedBy` | `(NewEnumerator2)` | C++ 默认 | What types of attacks can interrupt AI abilities and make them play hit reacts. |
| `ShowTelegraphs` | `True` | **蓝图**（C++ 默认 `False`） | Show ability telegraphs when available? |
| `DebugAbilityIndex` | `-1` | C++ 默认 | Make the AI use a certain ability based on the index in it's phase. |
| `TargetTags_Enemy` | `("Player")` | C++ 默认 | Actors with these tags are considered as enemies and can be targeted with such abilities. |
| `TargetTags_Friendly` | `("Minion")` | C++ 默认 | Actors with these tags are considered friendly and can be targeted with such abilities |
| `TargetSearchRadius` | `2500.000000` | **蓝图**（C++ 默认 `5000.000000`） | How far away can the AI search for ability targets. |
| `AbilityExecutionOrder` | `` | C++ 默认 | Optional: Activates abilities based on their order in this array. |
| `AbilityExecutionIndex` | `0` | C++ 默认 |  |
| `FriendlyFire` | `False` | **蓝图**（C++ 默认 `True`） | Should the AI be able to damage allies (actors that have a tag similar to the TargetTags_Friendly) |

*Default*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `HitReacts` | `()` | C++ 默认 |  |
| `CharacterRef` | `None` | C++ 默认 |  |
| `ControllerRef` | `None` | C++ 默认 |  |
| `TargetActor` | `None` | C++ 默认 |  |
| `ShuffledArray` | `` | C++ 默认 |  |
| `CurrentAction` | `NewEnumerator0` | C++ 默认 |  |
| `StartLocation` | `(X=0.000000,Y=0.000000,Z=0.000000)` | C++ 默认 |  |
| `TargetLocation` | `(X=0.000000,Y=0.000000,Z=0.000000)` | C++ 默认 |  |
| `ControlRotation` | `(Pitch=0.000000,Yaw=0.000000,Roll=0.000000)` | C++ 默认 |  |
| `OnPhaseChange` | `()` | C++ 默认 |  |
| `HasAbility` | `False` | C++ 默认 |  |
| `AIStorageRef` | `None` | C++ 默认 |  |
| `InCombat` | `False` | C++ 默认 |  |
| `PatrolSplineIndex` | `0` | C++ 默认 |  |
| `PatrolDirection` | `False` | C++ 默认 |  |
| `EQSContextActor` | `None` | C++ 默认 |  |
| `IsAlive` | `True` | C++ 默认 | Is this boss AI alive? |
| `Telegraphs` | `` | C++ 默认 |  |
| `Resetting` | `False` | C++ 默认 |  |
| `IntroDelay` | `0.000000` | C++ 默认 |  |
| `OnPhaseChangeEnd` | `()` | C++ 默认 |  |
| `OnUseAbility` | `()` | C++ 默认 |  |
| `OnEndAbility` | `()` | C++ 默认 |  |
| `OnDodge` | `()` | C++ 默认 |  |
| `OnBossDeath` | `()` | C++ 默认 |  |
| `OnCombatStateChange` | `()` | C++ 默认 |  |

*MovementSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `RotateBeforeMoving` | `False` | **蓝图**（C++ 默认 `True`） | Should the AI rotate first to face the target before moving to it? |
| `OrientToMovement` | `False` | C++ 默认 |  |
| `AbilityRotationRate` | `0.000000` | **蓝图**（C++ 默认 `540.000000`） | How fast the AI can rotate when it wants to use an ability. |
| `InitialMoveSpeed` | `0.000000` | **蓝图**（C++ 默认 `150.000000`） | Initial non-combat movement speed |
| `CombatMoveSpeed` | `0.000000` | **蓝图**（C++ 默认 `600.000000`） | In-combat movement speed |
| `StrafeMoveSpeed` | `0.000000` | **蓝图**（C++ 默认 `150.000000`） | Strafing movement speed. |
| `WanderDistance` | `500.000000` | C++ 默认 | When Initial state is set to wander, how far away the AI can wander around. |
| `InitialRotationRate` | `0.000000` | **蓝图**（C++ 默认 `90.000000`） | Initial non-combat rotation rate. |
| `CombatRotationRate` | `0.000000` | **蓝图**（C++ 默认 `270.000000`） | In-combat rotation rate |
| `UseAimOffset` | `False` | C++ 默认 | Should the AI use Aim Offsets that are set up in the Anim BP |
| `CircleStrafe` | `False` | **蓝图**（C++ 默认 `True`） | Strafe around the target while waiting for the next ability? |
| `DesiredRange` | `0.000000` | C++ 默认 | If enemy gets to within this range, the boss will try to move away to maintain this range. |
| `CurrentMovementMode` | `MOVE_None` | C++ 默认 |  |
| `MinFlyHeight` | `800.000000` | C++ 默认 | Minimum height the AI can fly to in world space. |
| `MaxFlyHeight` | `99999.000000` | C++ 默认 | Maximum height the AI can fly to in world space. |

*AttributeSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `Health` | `150.000000` | **蓝图**（C++ 默认 `2500.000000`） | Current health of the AI |
| `MaxHealth` | `150.000000` | **蓝图**（C++ 默认 `2500.000000`） | Maximum health of the AI |
| `ShowHealthBar` | `False` | **蓝图**（C++ 默认 `True`） | Should the Boss HP bar be shown? |
| `Posture` | `1000.000000` | **蓝图**（C++ 默认 `100.000000`） | The current stagger amount of the AI. |
| `MaxPosture` | `1000.000000` | **蓝图**（C++ 默认 `100.000000`） | The maximum stagger amount of the AI. |
| `AttackPower` | `10.000000` | **蓝图**（C++ 默认 `50.000000`） | The base damage of the AI. |
| `StunDuration` | `6.000000` | C++ 默认 | Self stun duration when posture is 0. |
| `HealthVisDistance` | `3000.000000` | C++ 默认 | Minimum distance between Player and Boss for the HP bar to show up |
| `HealthVisOnCombat` | `False` | C++ 默认 | If true, only show the health bar when boss is in combat |

*BlockSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `CanBlock` | `False` | C++ 默认 | Can the AI block attacks? |
| `BlockingAngle` | `45.000000` | C++ 默认 | The angle of blocking attacks, 0 is the center of the AI and blocks nothing. |
| `UseHitboxBlocker` | `False` | C++ 默认 | Should we use the BlockerTag to block using hitboxes instead of angles? |
| `BlockerTag` | `None` | C++ 默认 | When set, finds a component on the AI with this tag and uses that to block attacks. |

*DodgeSettings*

| 参数 | 生效值 | 谁定的 | 说明 |
|---|---|---|---|
| `CanDodge` | `False` | C++ 默认 | Can the AI dodge attacks? |
| `DodgeDuration` | `0.500000` | C++ 默认 | The duration of the dodge action. |
| `DodgeCooldown` | `10.000000` | C++ 默认 | After dodging, how long before the AI can dodge again. |
| `ShouldDodge` | `False` | C++ 默认 |  |
| `DodgeConditions` | `(NewEnumerator1,NewEnumerator2)` | C++ 默认 | When should the AI try to dodge, if it is available. |
| `DodgeDistance` | `250.000000` | C++ 默认 | How far away the AI can dodge towards. |
| `RotateToDodge` | `False` | C++ 默认 | Should the AI rotate towards the dodge location? |
| `HideDuringDodge` | `False` | C++ 默认 | Should the AI's mesh be hidden when dodging? |
| `Directional Dodges` | `()` | C++ 默认 |  |

---

## 4. 受击表：主角被打的三档

手感**看伤害类型，不看伤害量**（伤害量只管扣血）。改数值 / 给新攻击归档：`BP_Player_Sa` → `VTGPlayerPresentation` 组件 → **Combat | Hit Table**。

| 档 | 击退 cm | 硬直 s（0 = 不播受击、不打断） | 受击无敌 s | 镜头 FOV 冲击 | 镜头拉近 cm | 震屏 |
|---|---|---|---|---|---|---|
| **重击** `HeavyHit` | 170 | 1.50 | 1.52 | 1.96 | 80 | （无） x0.53 |
| **普通击** `NormalHit` | 105 | 0.58 | 0.60 | 1.22 | 50 | （无） x0.33 |
| **轻击** `LightHit` | 0 | 0.00 | 0.00 | 0.22 | 0 | （无） x0.08 |

每个伤害类型落在哪一档（`HitWeights` 里的条目覆盖它和它的子类；没有条目的：继承 `UVTGImpactDamageType` 算普通击，其余算轻击）：

| 伤害类型 | 哪来的 | 档 | 依据 |
|---|---|---|---|
| `DamageType` | C++ | 轻击 | 默认 |
| `VTGImpactDamageType` | C++ | **普通击** | 默认 |
| `BP_DamageType_Bleed_C` | 蓝图 | 轻击 | 默认 |
| `BP_DamageType_Default_C` | 蓝图 | 轻击 | 默认 |
| `BP_DamageType_Fire_C` | 蓝图 | 轻击 | 默认 |
| `BP_DamageType_HeavyStrike_C` | 蓝图 | **重击** | 表里登记 |
| `BP_DamageType_Overtime_C` | 蓝图 | 轻击 | 默认 |
| `BP_DamageType_Poison_C` | 蓝图 | 轻击 | 默认 |
| `BP_DamageType_Strike_C` | 蓝图 | **普通击** | 表里登记 |
| `BP_DamageType_Unblockable_C` | 蓝图 | 轻击 | 默认 |
| `DamageTypeMelee_C` | 蓝图 | 轻击 | 默认 |
| `DT_EggImpact_C` | 蓝图 | **普通击** | 表里登记 |

> **坑**：Sa 的 `Event Point Damage` 把伤害类型 Cast 到工具箱的 `BI_DamageType` 接口，**Cast 失败的分支赋值字面量 0**。所以一个纯 C++ 伤害类型打在她身上是 0 血。新伤害类型必须是**蓝图**且继承 `BP_DamageType_Default`，再到受击表里归档。

---

## 5. 玩家招式与 montage 上的窗口

连招、取消、预输入都是**在 montage 上用 notify 画出来的**，不是蓝图里的数字。所以这张表就是「这一招现在到底授权了什么」—— 空的 Windows 列 = 那一招还没被作者标过。

### 连招树

改连招 = 改这个资产（`Moves` 默认规则、`Overrides` 特例、`AttackTypes` 伤害）；下面每张表都是从它读出来的。`下一招` 里没有某个键 = 那个键接不上（播完后摇）；没有自己键的 = 终段。窗口时间是 montage 秒（未除 RateScale），`@x` = 从 x 开到结尾。

一招「能打到什么」分三处，各有唯一来源：**威力**（伤害/顿帧/失衡/范围）在 `AttackTypes`；**时机**（Buffer/Attack/Dodge/Move 窗口）在 montage 的 notify 条上；**命中中心**是 montage 上 `6 Hit VFX` 条的 Socket——运行时先在武器自己的 mesh 上找这个 socket，所以锤子的 `Head` 是每把锤子自己的锤头，换 mesh 不用改数。范围写 0 = 这招还没调过，沿用蓝图 `FindMeleeTargets` 原本的半径。

#### DA_ComboTree_Hammer

`/Game/Characters/Sa/Anm/Sa_Hammer/DA_ComboTree_Hammer` —— 起手 `H01`, `R01`, `C01`

| Id | 键 | Montage | 攻击类型 | 命中中心 | 下一招 | Buffer | Attack | Dodge | Move |
|---|---|---|---|---|---|---|---|---|---|
| `H01` | L | `Hammer_Attack_2Combo_1_Root_Montage` | HammerLight | `Head` | H02, R01, C01 | @0.66 | @0.82 | @0.90 | @0.93 |
| `H02` | L | `Hammer_Attack_2Combo_2_Root_Montage` | HammerLight | `Head` | H03, R01, C01 | @0.53 | @0.66 | @0.73 | @0.80 |
| `H03` | L | `Hammer_Attack_Infinite_1_Montage` | HammerHeavy | `Head` | R01, C01（终段） | @1.35 | @1.50 | @1.66 | @1.77 |
| `R01` | R | `Combat_Sa_Kick_Combo02_1_Inplace_Montage` | RightLight | `foot_r` | R02, H01, C01 | @0.38 | @0.38 | @0.76 | @0.97 |
| `R02` | R | `Combat_Sa_Kick_Combo02_2_Inplace_Montage` | RightHeavy | `foot_l` | H01, C01（终段） | @0.79 | @0.90 | @1.05 | @1.16 |
| `C01` | C | `ANM_Sa_Charged_Hammer_Attack_3Combo_1_RM_Montage` | HammerCharged | `Head` | R01（终段） | @1.35 | @0.00-0.84 | @0.00-0.84 | @1.78 |

攻击类型（伤害跟着**动画**走：哪个 move 拥有那个 montage，就用它的类型）：

| 类型 | 伤害 | 顿帧 s | 失衡 | 范围 cm | 来源 |
|---|---|---|---|---|---|
| `HammerLight` | 40.0 | 0.07 | 35.0 | 沿用蓝图 | 手填 |
| `HammerHeavy` | 60.0 | 0.10 | 80.0 | 沿用蓝图 | 手填 |
| `RightLight` | 10.0 | 0.07 | 10.0 | 沿用蓝图 | 手填 |
| `RightHeavy` | 20.0 | 0.08 | 15.0 | 沿用蓝图 | 手填 |
| `HammerCharged` | 90.0 | 0.10 | 200.0 | 沿用蓝图 | = `HammerHeavy` 伤害×1.5 失衡×2.5 |

蓄力（`Charge`，按住 LMB）：开。按住 0.20s 起算蓄力，再 0.80s 蓄满；右键攻击期间**清零**，自己的攻击到 Attack 条之前不计时。只有蓄满松手才出 `C` 招。

重复递减：同一个圈前 3 圈全额，之后每圈 ×0.75，最低 ×0.40。缓冲有效时间：关（只看 Buffer 条）。

特例（Overrides，从连段开头完整匹配）：

（没有）

**连招清单**（全部合法的 1–5 次输入，共 139 条；`*` = 这一下被特例改过；更长的用 `-run=VTGCombo -Resolve=LLLRRLLL` 查）：

| 输入 | 逻辑动作 | 实际动画 | Override | 终段 | 可接 | 重复 |
|---|---|---|---|---|---|---|
| `L` | H01 | H01 |  |  | L/R/C |  |
| `R` | R01 | R01 |  |  | L/R/C |  |
| `C` | C01 | C01 |  | ✅ | R |  |
| `LL` | H01 > H02 | H01 > H02 |  |  | L/R/C |  |
| `LR` | H01 > R01 | H01 > R01 |  |  | L/R/C |  |
| `LC` | H01 > C01 | H01 > C01 |  | ✅ | R |  |
| `RL` | R01 > H01 | R01 > H01 |  |  | L/R/C |  |
| `RR` | R01 > R02 | R01 > R02 |  | ✅ | L/C |  |
| `RC` | R01 > C01 | R01 > C01 |  | ✅ | R |  |
| `CR` | C01 > R01 | C01 > R01 |  |  | L/R/C |  |
| `LLL` | H01 > H02 > H03 | H01 > H02 > H03 |  | ✅ | R/C |  |
| `LLR` | H01 > H02 > R01 | H01 > H02 > R01 |  |  | L/R/C |  |
| `LLC` | H01 > H02 > C01 | H01 > H02 > C01 |  | ✅ | R |  |
| `LRL` | H01 > R01 > H01 | H01 > R01 > H01 |  |  | L/R/C |  |
| `LRR` | H01 > R01 > R02 | H01 > R01 > R02 |  | ✅ | L/C |  |
| `LRC` | H01 > R01 > C01 | H01 > R01 > C01 |  | ✅ | R |  |
| `LCR` | H01 > C01 > R01 | H01 > C01 > R01 |  |  | L/R/C |  |
| `RLL` | R01 > H01 > H02 | R01 > H01 > H02 |  |  | L/R/C |  |
| `RLR` | R01 > H01 > R01 | R01 > H01 > R01 |  |  | L/R/C |  |
| `RLC` | R01 > H01 > C01 | R01 > H01 > C01 |  | ✅ | R |  |
| `RRL` | R01 > R02 > H01 | R01 > R02 > H01 |  |  | L/R/C |  |
| `RRC` | R01 > R02 > C01 | R01 > R02 > C01 |  | ✅ | R |  |
| `RCR` | R01 > C01 > R01 | R01 > C01 > R01 |  |  | L/R/C |  |
| `CRL` | C01 > R01 > H01 | C01 > R01 > H01 |  |  | L/R/C |  |
| `CRR` | C01 > R01 > R02 | C01 > R01 > R02 |  | ✅ | L/C |  |
| `CRC` | C01 > R01 > C01 | C01 > R01 > C01 |  | ✅ | R |  |
| `LLLR` | H01 > H02 > H03 > R01 | H01 > H02 > H03 > R01 |  |  | L/R/C |  |
| `LLLC` | H01 > H02 > H03 > C01 | H01 > H02 > H03 > C01 |  | ✅ | R |  |
| `LLRL` | H01 > H02 > R01 > H01 | H01 > H02 > R01 > H01 |  |  | L/R/C |  |
| `LLRR` | H01 > H02 > R01 > R02 | H01 > H02 > R01 > R02 |  | ✅ | L/C |  |
| `LLRC` | H01 > H02 > R01 > C01 | H01 > H02 > R01 > C01 |  | ✅ | R |  |
| `LLCR` | H01 > H02 > C01 > R01 | H01 > H02 > C01 > R01 |  |  | L/R/C |  |
| `LRLL` | H01 > R01 > H01 > H02 | H01 > R01 > H01 > H02 |  |  | L/R/C |  |
| `LRLR` | H01 > R01 > H01 > R01 | H01 > R01 > H01 > R01 |  |  | L/R/C | 第 2 圈 ×1.00 |
| `LRLC` | H01 > R01 > H01 > C01 | H01 > R01 > H01 > C01 |  | ✅ | R |  |
| `LRRL` | H01 > R01 > R02 > H01 | H01 > R01 > R02 > H01 |  |  | L/R/C |  |
| `LRRC` | H01 > R01 > R02 > C01 | H01 > R01 > R02 > C01 |  | ✅ | R |  |
| `LRCR` | H01 > R01 > C01 > R01 | H01 > R01 > C01 > R01 |  |  | L/R/C |  |
| `LCRL` | H01 > C01 > R01 > H01 | H01 > C01 > R01 > H01 |  |  | L/R/C |  |
| `LCRR` | H01 > C01 > R01 > R02 | H01 > C01 > R01 > R02 |  | ✅ | L/C |  |
| `LCRC` | H01 > C01 > R01 > C01 | H01 > C01 > R01 > C01 |  | ✅ | R |  |
| `RLLL` | R01 > H01 > H02 > H03 | R01 > H01 > H02 > H03 |  | ✅ | R/C |  |
| `RLLR` | R01 > H01 > H02 > R01 | R01 > H01 > H02 > R01 |  |  | L/R/C |  |
| `RLLC` | R01 > H01 > H02 > C01 | R01 > H01 > H02 > C01 |  | ✅ | R |  |
| `RLRL` | R01 > H01 > R01 > H01 | R01 > H01 > R01 > H01 |  |  | L/R/C | 第 2 圈 ×1.00 |
| `RLRR` | R01 > H01 > R01 > R02 | R01 > H01 > R01 > R02 |  | ✅ | L/C |  |
| `RLRC` | R01 > H01 > R01 > C01 | R01 > H01 > R01 > C01 |  | ✅ | R |  |
| `RLCR` | R01 > H01 > C01 > R01 | R01 > H01 > C01 > R01 |  |  | L/R/C |  |
| `RRLL` | R01 > R02 > H01 > H02 | R01 > R02 > H01 > H02 |  |  | L/R/C |  |
| `RRLR` | R01 > R02 > H01 > R01 | R01 > R02 > H01 > R01 |  |  | L/R/C |  |
| `RRLC` | R01 > R02 > H01 > C01 | R01 > R02 > H01 > C01 |  | ✅ | R |  |
| `RRCR` | R01 > R02 > C01 > R01 | R01 > R02 > C01 > R01 |  |  | L/R/C |  |
| `RCRL` | R01 > C01 > R01 > H01 | R01 > C01 > R01 > H01 |  |  | L/R/C |  |
| `RCRR` | R01 > C01 > R01 > R02 | R01 > C01 > R01 > R02 |  | ✅ | L/C |  |
| `RCRC` | R01 > C01 > R01 > C01 | R01 > C01 > R01 > C01 |  | ✅ | R | 第 2 圈 ×1.00 |
| `CRLL` | C01 > R01 > H01 > H02 | C01 > R01 > H01 > H02 |  |  | L/R/C |  |
| `CRLR` | C01 > R01 > H01 > R01 | C01 > R01 > H01 > R01 |  |  | L/R/C |  |
| `CRLC` | C01 > R01 > H01 > C01 | C01 > R01 > H01 > C01 |  | ✅ | R |  |
| `CRRL` | C01 > R01 > R02 > H01 | C01 > R01 > R02 > H01 |  |  | L/R/C |  |
| `CRRC` | C01 > R01 > R02 > C01 | C01 > R01 > R02 > C01 |  | ✅ | R |  |
| `CRCR` | C01 > R01 > C01 > R01 | C01 > R01 > C01 > R01 |  |  | L/R/C | 第 2 圈 ×1.00 |
| `LLLRL` | H01 > H02 > H03 > R01 > H01 | H01 > H02 > H03 > R01 > H01 |  |  | L/R/C |  |
| `LLLRR` | H01 > H02 > H03 > R01 > R02 | H01 > H02 > H03 > R01 > R02 |  | ✅ | L/C |  |
| `LLLRC` | H01 > H02 > H03 > R01 > C01 | H01 > H02 > H03 > R01 > C01 |  | ✅ | R |  |
| `LLLCR` | H01 > H02 > H03 > C01 > R01 | H01 > H02 > H03 > C01 > R01 |  |  | L/R/C |  |
| `LLRLL` | H01 > H02 > R01 > H01 > H02 | H01 > H02 > R01 > H01 > H02 |  |  | L/R/C |  |
| `LLRLR` | H01 > H02 > R01 > H01 > R01 | H01 > H02 > R01 > H01 > R01 |  |  | L/R/C | 第 2 圈 ×1.00 |
| `LLRLC` | H01 > H02 > R01 > H01 > C01 | H01 > H02 > R01 > H01 > C01 |  | ✅ | R |  |
| `LLRRL` | H01 > H02 > R01 > R02 > H01 | H01 > H02 > R01 > R02 > H01 |  |  | L/R/C |  |
| `LLRRC` | H01 > H02 > R01 > R02 > C01 | H01 > H02 > R01 > R02 > C01 |  | ✅ | R |  |
| `LLRCR` | H01 > H02 > R01 > C01 > R01 | H01 > H02 > R01 > C01 > R01 |  |  | L/R/C |  |
| `LLCRL` | H01 > H02 > C01 > R01 > H01 | H01 > H02 > C01 > R01 > H01 |  |  | L/R/C |  |
| `LLCRR` | H01 > H02 > C01 > R01 > R02 | H01 > H02 > C01 > R01 > R02 |  | ✅ | L/C |  |
| `LLCRC` | H01 > H02 > C01 > R01 > C01 | H01 > H02 > C01 > R01 > C01 |  | ✅ | R |  |
| `LRLLL` | H01 > R01 > H01 > H02 > H03 | H01 > R01 > H01 > H02 > H03 |  | ✅ | R/C |  |
| `LRLLR` | H01 > R01 > H01 > H02 > R01 | H01 > R01 > H01 > H02 > R01 |  |  | L/R/C |  |
| `LRLLC` | H01 > R01 > H01 > H02 > C01 | H01 > R01 > H01 > H02 > C01 |  | ✅ | R |  |
| `LRLRL` | H01 > R01 > H01 > R01 > H01 | H01 > R01 > H01 > R01 > H01 |  |  | L/R/C | 第 3 圈 ×1.00 |
| `LRLRR` | H01 > R01 > H01 > R01 > R02 | H01 > R01 > H01 > R01 > R02 |  | ✅ | L/C |  |
| `LRLRC` | H01 > R01 > H01 > R01 > C01 | H01 > R01 > H01 > R01 > C01 |  | ✅ | R |  |
| `LRLCR` | H01 > R01 > H01 > C01 > R01 | H01 > R01 > H01 > C01 > R01 |  |  | L/R/C |  |
| `LRRLL` | H01 > R01 > R02 > H01 > H02 | H01 > R01 > R02 > H01 > H02 |  |  | L/R/C |  |
| `LRRLR` | H01 > R01 > R02 > H01 > R01 | H01 > R01 > R02 > H01 > R01 |  |  | L/R/C |  |
| `LRRLC` | H01 > R01 > R02 > H01 > C01 | H01 > R01 > R02 > H01 > C01 |  | ✅ | R |  |
| `LRRCR` | H01 > R01 > R02 > C01 > R01 | H01 > R01 > R02 > C01 > R01 |  |  | L/R/C |  |
| `LRCRL` | H01 > R01 > C01 > R01 > H01 | H01 > R01 > C01 > R01 > H01 |  |  | L/R/C |  |
| `LRCRR` | H01 > R01 > C01 > R01 > R02 | H01 > R01 > C01 > R01 > R02 |  | ✅ | L/C |  |
| `LRCRC` | H01 > R01 > C01 > R01 > C01 | H01 > R01 > C01 > R01 > C01 |  | ✅ | R | 第 2 圈 ×1.00 |
| `LCRLL` | H01 > C01 > R01 > H01 > H02 | H01 > C01 > R01 > H01 > H02 |  |  | L/R/C |  |
| `LCRLR` | H01 > C01 > R01 > H01 > R01 | H01 > C01 > R01 > H01 > R01 |  |  | L/R/C |  |
| `LCRLC` | H01 > C01 > R01 > H01 > C01 | H01 > C01 > R01 > H01 > C01 |  | ✅ | R |  |
| `LCRRL` | H01 > C01 > R01 > R02 > H01 | H01 > C01 > R01 > R02 > H01 |  |  | L/R/C |  |
| `LCRRC` | H01 > C01 > R01 > R02 > C01 | H01 > C01 > R01 > R02 > C01 |  | ✅ | R |  |
| `LCRCR` | H01 > C01 > R01 > C01 > R01 | H01 > C01 > R01 > C01 > R01 |  |  | L/R/C | 第 2 圈 ×1.00 |
| `RLLLR` | R01 > H01 > H02 > H03 > R01 | R01 > H01 > H02 > H03 > R01 |  |  | L/R/C |  |
| `RLLLC` | R01 > H01 > H02 > H03 > C01 | R01 > H01 > H02 > H03 > C01 |  | ✅ | R |  |
| `RLLRL` | R01 > H01 > H02 > R01 > H01 | R01 > H01 > H02 > R01 > H01 |  |  | L/R/C |  |
| `RLLRR` | R01 > H01 > H02 > R01 > R02 | R01 > H01 > H02 > R01 > R02 |  | ✅ | L/C |  |
| `RLLRC` | R01 > H01 > H02 > R01 > C01 | R01 > H01 > H02 > R01 > C01 |  | ✅ | R |  |
| `RLLCR` | R01 > H01 > H02 > C01 > R01 | R01 > H01 > H02 > C01 > R01 |  |  | L/R/C |  |
| `RLRLL` | R01 > H01 > R01 > H01 > H02 | R01 > H01 > R01 > H01 > H02 |  |  | L/R/C |  |
| `RLRLR` | R01 > H01 > R01 > H01 > R01 | R01 > H01 > R01 > H01 > R01 |  |  | L/R/C | 第 3 圈 ×1.00 |
| `RLRLC` | R01 > H01 > R01 > H01 > C01 | R01 > H01 > R01 > H01 > C01 |  | ✅ | R |  |
| `RLRRL` | R01 > H01 > R01 > R02 > H01 | R01 > H01 > R01 > R02 > H01 |  |  | L/R/C |  |
| `RLRRC` | R01 > H01 > R01 > R02 > C01 | R01 > H01 > R01 > R02 > C01 |  | ✅ | R |  |
| `RLRCR` | R01 > H01 > R01 > C01 > R01 | R01 > H01 > R01 > C01 > R01 |  |  | L/R/C |  |
| `RLCRL` | R01 > H01 > C01 > R01 > H01 | R01 > H01 > C01 > R01 > H01 |  |  | L/R/C |  |
| `RLCRR` | R01 > H01 > C01 > R01 > R02 | R01 > H01 > C01 > R01 > R02 |  | ✅ | L/C |  |
| `RLCRC` | R01 > H01 > C01 > R01 > C01 | R01 > H01 > C01 > R01 > C01 |  | ✅ | R |  |
| `RRLLL` | R01 > R02 > H01 > H02 > H03 | R01 > R02 > H01 > H02 > H03 |  | ✅ | R/C |  |
| `RRLLR` | R01 > R02 > H01 > H02 > R01 | R01 > R02 > H01 > H02 > R01 |  |  | L/R/C |  |
| `RRLLC` | R01 > R02 > H01 > H02 > C01 | R01 > R02 > H01 > H02 > C01 |  | ✅ | R |  |
| `RRLRL` | R01 > R02 > H01 > R01 > H01 | R01 > R02 > H01 > R01 > H01 |  |  | L/R/C | 第 2 圈 ×1.00 |
| `RRLRR` | R01 > R02 > H01 > R01 > R02 | R01 > R02 > H01 > R01 > R02 |  | ✅ | L/C |  |
| `RRLRC` | R01 > R02 > H01 > R01 > C01 | R01 > R02 > H01 > R01 > C01 |  | ✅ | R |  |
| `RRLCR` | R01 > R02 > H01 > C01 > R01 | R01 > R02 > H01 > C01 > R01 |  |  | L/R/C |  |
| `RRCRL` | R01 > R02 > C01 > R01 > H01 | R01 > R02 > C01 > R01 > H01 |  |  | L/R/C |  |
| `RRCRR` | R01 > R02 > C01 > R01 > R02 | R01 > R02 > C01 > R01 > R02 |  | ✅ | L/C |  |
| `RRCRC` | R01 > R02 > C01 > R01 > C01 | R01 > R02 > C01 > R01 > C01 |  | ✅ | R | 第 2 圈 ×1.00 |
| `RCRLL` | R01 > C01 > R01 > H01 > H02 | R01 > C01 > R01 > H01 > H02 |  |  | L/R/C |  |
| `RCRLR` | R01 > C01 > R01 > H01 > R01 | R01 > C01 > R01 > H01 > R01 |  |  | L/R/C |  |
| `RCRLC` | R01 > C01 > R01 > H01 > C01 | R01 > C01 > R01 > H01 > C01 |  | ✅ | R |  |
| `RCRRL` | R01 > C01 > R01 > R02 > H01 | R01 > C01 > R01 > R02 > H01 |  |  | L/R/C |  |
| `RCRRC` | R01 > C01 > R01 > R02 > C01 | R01 > C01 > R01 > R02 > C01 |  | ✅ | R |  |
| `RCRCR` | R01 > C01 > R01 > C01 > R01 | R01 > C01 > R01 > C01 > R01 |  |  | L/R/C | 第 3 圈 ×1.00 |
| `CRLLL` | C01 > R01 > H01 > H02 > H03 | C01 > R01 > H01 > H02 > H03 |  | ✅ | R/C |  |
| `CRLLR` | C01 > R01 > H01 > H02 > R01 | C01 > R01 > H01 > H02 > R01 |  |  | L/R/C |  |
| `CRLLC` | C01 > R01 > H01 > H02 > C01 | C01 > R01 > H01 > H02 > C01 |  | ✅ | R |  |
| `CRLRL` | C01 > R01 > H01 > R01 > H01 | C01 > R01 > H01 > R01 > H01 |  |  | L/R/C | 第 2 圈 ×1.00 |
| `CRLRR` | C01 > R01 > H01 > R01 > R02 | C01 > R01 > H01 > R01 > R02 |  | ✅ | L/C |  |
| `CRLRC` | C01 > R01 > H01 > R01 > C01 | C01 > R01 > H01 > R01 > C01 |  | ✅ | R |  |
| `CRLCR` | C01 > R01 > H01 > C01 > R01 | C01 > R01 > H01 > C01 > R01 |  |  | L/R/C |  |
| `CRRLL` | C01 > R01 > R02 > H01 > H02 | C01 > R01 > R02 > H01 > H02 |  |  | L/R/C |  |
| `CRRLR` | C01 > R01 > R02 > H01 > R01 | C01 > R01 > R02 > H01 > R01 |  |  | L/R/C |  |
| `CRRLC` | C01 > R01 > R02 > H01 > C01 | C01 > R01 > R02 > H01 > C01 |  | ✅ | R |  |
| `CRRCR` | C01 > R01 > R02 > C01 > R01 | C01 > R01 > R02 > C01 > R01 |  |  | L/R/C |  |
| `CRCRL` | C01 > R01 > C01 > R01 > H01 | C01 > R01 > C01 > R01 > H01 |  |  | L/R/C |  |
| `CRCRR` | C01 > R01 > C01 > R01 > R02 | C01 > R01 > C01 > R01 > R02 |  | ✅ | L/C |  |
| `CRCRC` | C01 > R01 > C01 > R01 > C01 | C01 > R01 > C01 > R01 > C01 |  | ✅ | R | 第 3 圈 ×1.00 |

#### DA_ComboTree_Unarmed

`/Game/Characters/Sa/Anm/Combat/DA_ComboTree_Unarmed` —— 起手 `L01`, `R01`, `C01`

| Id | 键 | Montage | 攻击类型 | 命中中心 | 下一招 | Buffer | Attack | Dodge | Move |
|---|---|---|---|---|---|---|---|---|---|
| `L01` | L | `ANM_Sa_FightFist09_Inplace_Montage` | LeftLight | `hand_l` | L02, R01, C01 | @0.24 | @0.28 | @0.33 | @0.41 |
| `L02` | L | `ANM_Sa_FistFight0` | LeftLight | `hand_l` | L03, R01, C01 | @0.21 | @0.25 | @0.30 | @0.34 |
| `L03` | L | `ANM_Sa_FightFist03_Inplace1_Montage` | LeftHeavy | `hand_l` | R01, C01（终段） | @0.39 | @0.45 | @0.53 | @0.62 |
| `R01` | R | `Combat_Sa_Kick_Combo02_1_Inplace_Montage` | RightLight | `foot_r` | R02, L01, C01 | @0.38 | @0.38 | @0.76 | @0.97 |
| `R02` | R | `Combat_Sa_Kick_Combo02_2_Inplace_Montage` | RightHeavy | `foot_l` | L01, C01（终段） | @0.79 | @0.90 | @1.05 | @1.16 |
| `C01` | C | `ANM_Sa_Charged_Fist11_1_Root_Montage` | LeftCharged | `hand_r` | R01（终段） | @0.36 | @0.00-0.14 | @0.00-0.14 | @0.59 |

攻击类型（伤害跟着**动画**走：哪个 move 拥有那个 montage，就用它的类型）：

| 类型 | 伤害 | 顿帧 s | 失衡 | 范围 cm | 来源 |
|---|---|---|---|---|---|
| `LeftLight` | 10.0 | 0.07 | 8.0 | 沿用蓝图 | 手填 |
| `LeftHeavy` | 15.0 | 0.10 | 20.0 | 沿用蓝图 | 手填 |
| `RightLight` | 10.0 | 0.07 | 8.0 | 沿用蓝图 | 手填 |
| `RightHeavy` | 15.0 | 0.08 | 12.0 | 沿用蓝图 | 手填 |
| `LeftCharged` | 22.5 | 0.10 | 50.0 | 沿用蓝图 | = `LeftHeavy` 伤害×1.5 失衡×2.5 |

蓄力（`Charge`，按住 LMB）：开。按住 0.20s 起算蓄力，再 0.80s 蓄满；右键攻击期间**继续蓄**。只有蓄满松手才出 `C` 招。

重复递减：同一个圈前 3 圈全额，之后每圈 ×0.75，最低 ×0.40。缓冲有效时间：关（只看 Buffer 条）。

特例（Overrides，从连段开头完整匹配）：

（没有）

**连招清单**（全部合法的 1–5 次输入，共 139 条；`*` = 这一下被特例改过；更长的用 `-run=VTGCombo -Resolve=LLLRRLLL` 查）：

| 输入 | 逻辑动作 | 实际动画 | Override | 终段 | 可接 | 重复 |
|---|---|---|---|---|---|---|
| `L` | L01 | L01 |  |  | L/R/C |  |
| `R` | R01 | R01 |  |  | L/R/C |  |
| `C` | C01 | C01 |  | ✅ | R |  |
| `LL` | L01 > L02 | L01 > L02 |  |  | L/R/C |  |
| `LR` | L01 > R01 | L01 > R01 |  |  | L/R/C |  |
| `LC` | L01 > C01 | L01 > C01 |  | ✅ | R |  |
| `RL` | R01 > L01 | R01 > L01 |  |  | L/R/C |  |
| `RR` | R01 > R02 | R01 > R02 |  | ✅ | L/C |  |
| `RC` | R01 > C01 | R01 > C01 |  | ✅ | R |  |
| `CR` | C01 > R01 | C01 > R01 |  |  | L/R/C |  |
| `LLL` | L01 > L02 > L03 | L01 > L02 > L03 |  | ✅ | R/C |  |
| `LLR` | L01 > L02 > R01 | L01 > L02 > R01 |  |  | L/R/C |  |
| `LLC` | L01 > L02 > C01 | L01 > L02 > C01 |  | ✅ | R |  |
| `LRL` | L01 > R01 > L01 | L01 > R01 > L01 |  |  | L/R/C |  |
| `LRR` | L01 > R01 > R02 | L01 > R01 > R02 |  | ✅ | L/C |  |
| `LRC` | L01 > R01 > C01 | L01 > R01 > C01 |  | ✅ | R |  |
| `LCR` | L01 > C01 > R01 | L01 > C01 > R01 |  |  | L/R/C |  |
| `RLL` | R01 > L01 > L02 | R01 > L01 > L02 |  |  | L/R/C |  |
| `RLR` | R01 > L01 > R01 | R01 > L01 > R01 |  |  | L/R/C |  |
| `RLC` | R01 > L01 > C01 | R01 > L01 > C01 |  | ✅ | R |  |
| `RRL` | R01 > R02 > L01 | R01 > R02 > L01 |  |  | L/R/C |  |
| `RRC` | R01 > R02 > C01 | R01 > R02 > C01 |  | ✅ | R |  |
| `RCR` | R01 > C01 > R01 | R01 > C01 > R01 |  |  | L/R/C |  |
| `CRL` | C01 > R01 > L01 | C01 > R01 > L01 |  |  | L/R/C |  |
| `CRR` | C01 > R01 > R02 | C01 > R01 > R02 |  | ✅ | L/C |  |
| `CRC` | C01 > R01 > C01 | C01 > R01 > C01 |  | ✅ | R |  |
| `LLLR` | L01 > L02 > L03 > R01 | L01 > L02 > L03 > R01 |  |  | L/R/C |  |
| `LLLC` | L01 > L02 > L03 > C01 | L01 > L02 > L03 > C01 |  | ✅ | R |  |
| `LLRL` | L01 > L02 > R01 > L01 | L01 > L02 > R01 > L01 |  |  | L/R/C |  |
| `LLRR` | L01 > L02 > R01 > R02 | L01 > L02 > R01 > R02 |  | ✅ | L/C |  |
| `LLRC` | L01 > L02 > R01 > C01 | L01 > L02 > R01 > C01 |  | ✅ | R |  |
| `LLCR` | L01 > L02 > C01 > R01 | L01 > L02 > C01 > R01 |  |  | L/R/C |  |
| `LRLL` | L01 > R01 > L01 > L02 | L01 > R01 > L01 > L02 |  |  | L/R/C |  |
| `LRLR` | L01 > R01 > L01 > R01 | L01 > R01 > L01 > R01 |  |  | L/R/C | 第 2 圈 ×1.00 |
| `LRLC` | L01 > R01 > L01 > C01 | L01 > R01 > L01 > C01 |  | ✅ | R |  |
| `LRRL` | L01 > R01 > R02 > L01 | L01 > R01 > R02 > L01 |  |  | L/R/C |  |
| `LRRC` | L01 > R01 > R02 > C01 | L01 > R01 > R02 > C01 |  | ✅ | R |  |
| `LRCR` | L01 > R01 > C01 > R01 | L01 > R01 > C01 > R01 |  |  | L/R/C |  |
| `LCRL` | L01 > C01 > R01 > L01 | L01 > C01 > R01 > L01 |  |  | L/R/C |  |
| `LCRR` | L01 > C01 > R01 > R02 | L01 > C01 > R01 > R02 |  | ✅ | L/C |  |
| `LCRC` | L01 > C01 > R01 > C01 | L01 > C01 > R01 > C01 |  | ✅ | R |  |
| `RLLL` | R01 > L01 > L02 > L03 | R01 > L01 > L02 > L03 |  | ✅ | R/C |  |
| `RLLR` | R01 > L01 > L02 > R01 | R01 > L01 > L02 > R01 |  |  | L/R/C |  |
| `RLLC` | R01 > L01 > L02 > C01 | R01 > L01 > L02 > C01 |  | ✅ | R |  |
| `RLRL` | R01 > L01 > R01 > L01 | R01 > L01 > R01 > L01 |  |  | L/R/C | 第 2 圈 ×1.00 |
| `RLRR` | R01 > L01 > R01 > R02 | R01 > L01 > R01 > R02 |  | ✅ | L/C |  |
| `RLRC` | R01 > L01 > R01 > C01 | R01 > L01 > R01 > C01 |  | ✅ | R |  |
| `RLCR` | R01 > L01 > C01 > R01 | R01 > L01 > C01 > R01 |  |  | L/R/C |  |
| `RRLL` | R01 > R02 > L01 > L02 | R01 > R02 > L01 > L02 |  |  | L/R/C |  |
| `RRLR` | R01 > R02 > L01 > R01 | R01 > R02 > L01 > R01 |  |  | L/R/C |  |
| `RRLC` | R01 > R02 > L01 > C01 | R01 > R02 > L01 > C01 |  | ✅ | R |  |
| `RRCR` | R01 > R02 > C01 > R01 | R01 > R02 > C01 > R01 |  |  | L/R/C |  |
| `RCRL` | R01 > C01 > R01 > L01 | R01 > C01 > R01 > L01 |  |  | L/R/C |  |
| `RCRR` | R01 > C01 > R01 > R02 | R01 > C01 > R01 > R02 |  | ✅ | L/C |  |
| `RCRC` | R01 > C01 > R01 > C01 | R01 > C01 > R01 > C01 |  | ✅ | R | 第 2 圈 ×1.00 |
| `CRLL` | C01 > R01 > L01 > L02 | C01 > R01 > L01 > L02 |  |  | L/R/C |  |
| `CRLR` | C01 > R01 > L01 > R01 | C01 > R01 > L01 > R01 |  |  | L/R/C |  |
| `CRLC` | C01 > R01 > L01 > C01 | C01 > R01 > L01 > C01 |  | ✅ | R |  |
| `CRRL` | C01 > R01 > R02 > L01 | C01 > R01 > R02 > L01 |  |  | L/R/C |  |
| `CRRC` | C01 > R01 > R02 > C01 | C01 > R01 > R02 > C01 |  | ✅ | R |  |
| `CRCR` | C01 > R01 > C01 > R01 | C01 > R01 > C01 > R01 |  |  | L/R/C | 第 2 圈 ×1.00 |
| `LLLRL` | L01 > L02 > L03 > R01 > L01 | L01 > L02 > L03 > R01 > L01 |  |  | L/R/C |  |
| `LLLRR` | L01 > L02 > L03 > R01 > R02 | L01 > L02 > L03 > R01 > R02 |  | ✅ | L/C |  |
| `LLLRC` | L01 > L02 > L03 > R01 > C01 | L01 > L02 > L03 > R01 > C01 |  | ✅ | R |  |
| `LLLCR` | L01 > L02 > L03 > C01 > R01 | L01 > L02 > L03 > C01 > R01 |  |  | L/R/C |  |
| `LLRLL` | L01 > L02 > R01 > L01 > L02 | L01 > L02 > R01 > L01 > L02 |  |  | L/R/C |  |
| `LLRLR` | L01 > L02 > R01 > L01 > R01 | L01 > L02 > R01 > L01 > R01 |  |  | L/R/C | 第 2 圈 ×1.00 |
| `LLRLC` | L01 > L02 > R01 > L01 > C01 | L01 > L02 > R01 > L01 > C01 |  | ✅ | R |  |
| `LLRRL` | L01 > L02 > R01 > R02 > L01 | L01 > L02 > R01 > R02 > L01 |  |  | L/R/C |  |
| `LLRRC` | L01 > L02 > R01 > R02 > C01 | L01 > L02 > R01 > R02 > C01 |  | ✅ | R |  |
| `LLRCR` | L01 > L02 > R01 > C01 > R01 | L01 > L02 > R01 > C01 > R01 |  |  | L/R/C |  |
| `LLCRL` | L01 > L02 > C01 > R01 > L01 | L01 > L02 > C01 > R01 > L01 |  |  | L/R/C |  |
| `LLCRR` | L01 > L02 > C01 > R01 > R02 | L01 > L02 > C01 > R01 > R02 |  | ✅ | L/C |  |
| `LLCRC` | L01 > L02 > C01 > R01 > C01 | L01 > L02 > C01 > R01 > C01 |  | ✅ | R |  |
| `LRLLL` | L01 > R01 > L01 > L02 > L03 | L01 > R01 > L01 > L02 > L03 |  | ✅ | R/C |  |
| `LRLLR` | L01 > R01 > L01 > L02 > R01 | L01 > R01 > L01 > L02 > R01 |  |  | L/R/C |  |
| `LRLLC` | L01 > R01 > L01 > L02 > C01 | L01 > R01 > L01 > L02 > C01 |  | ✅ | R |  |
| `LRLRL` | L01 > R01 > L01 > R01 > L01 | L01 > R01 > L01 > R01 > L01 |  |  | L/R/C | 第 3 圈 ×1.00 |
| `LRLRR` | L01 > R01 > L01 > R01 > R02 | L01 > R01 > L01 > R01 > R02 |  | ✅ | L/C |  |
| `LRLRC` | L01 > R01 > L01 > R01 > C01 | L01 > R01 > L01 > R01 > C01 |  | ✅ | R |  |
| `LRLCR` | L01 > R01 > L01 > C01 > R01 | L01 > R01 > L01 > C01 > R01 |  |  | L/R/C |  |
| `LRRLL` | L01 > R01 > R02 > L01 > L02 | L01 > R01 > R02 > L01 > L02 |  |  | L/R/C |  |
| `LRRLR` | L01 > R01 > R02 > L01 > R01 | L01 > R01 > R02 > L01 > R01 |  |  | L/R/C |  |
| `LRRLC` | L01 > R01 > R02 > L01 > C01 | L01 > R01 > R02 > L01 > C01 |  | ✅ | R |  |
| `LRRCR` | L01 > R01 > R02 > C01 > R01 | L01 > R01 > R02 > C01 > R01 |  |  | L/R/C |  |
| `LRCRL` | L01 > R01 > C01 > R01 > L01 | L01 > R01 > C01 > R01 > L01 |  |  | L/R/C |  |
| `LRCRR` | L01 > R01 > C01 > R01 > R02 | L01 > R01 > C01 > R01 > R02 |  | ✅ | L/C |  |
| `LRCRC` | L01 > R01 > C01 > R01 > C01 | L01 > R01 > C01 > R01 > C01 |  | ✅ | R | 第 2 圈 ×1.00 |
| `LCRLL` | L01 > C01 > R01 > L01 > L02 | L01 > C01 > R01 > L01 > L02 |  |  | L/R/C |  |
| `LCRLR` | L01 > C01 > R01 > L01 > R01 | L01 > C01 > R01 > L01 > R01 |  |  | L/R/C |  |
| `LCRLC` | L01 > C01 > R01 > L01 > C01 | L01 > C01 > R01 > L01 > C01 |  | ✅ | R |  |
| `LCRRL` | L01 > C01 > R01 > R02 > L01 | L01 > C01 > R01 > R02 > L01 |  |  | L/R/C |  |
| `LCRRC` | L01 > C01 > R01 > R02 > C01 | L01 > C01 > R01 > R02 > C01 |  | ✅ | R |  |
| `LCRCR` | L01 > C01 > R01 > C01 > R01 | L01 > C01 > R01 > C01 > R01 |  |  | L/R/C | 第 2 圈 ×1.00 |
| `RLLLR` | R01 > L01 > L02 > L03 > R01 | R01 > L01 > L02 > L03 > R01 |  |  | L/R/C |  |
| `RLLLC` | R01 > L01 > L02 > L03 > C01 | R01 > L01 > L02 > L03 > C01 |  | ✅ | R |  |
| `RLLRL` | R01 > L01 > L02 > R01 > L01 | R01 > L01 > L02 > R01 > L01 |  |  | L/R/C |  |
| `RLLRR` | R01 > L01 > L02 > R01 > R02 | R01 > L01 > L02 > R01 > R02 |  | ✅ | L/C |  |
| `RLLRC` | R01 > L01 > L02 > R01 > C01 | R01 > L01 > L02 > R01 > C01 |  | ✅ | R |  |
| `RLLCR` | R01 > L01 > L02 > C01 > R01 | R01 > L01 > L02 > C01 > R01 |  |  | L/R/C |  |
| `RLRLL` | R01 > L01 > R01 > L01 > L02 | R01 > L01 > R01 > L01 > L02 |  |  | L/R/C |  |
| `RLRLR` | R01 > L01 > R01 > L01 > R01 | R01 > L01 > R01 > L01 > R01 |  |  | L/R/C | 第 3 圈 ×1.00 |
| `RLRLC` | R01 > L01 > R01 > L01 > C01 | R01 > L01 > R01 > L01 > C01 |  | ✅ | R |  |
| `RLRRL` | R01 > L01 > R01 > R02 > L01 | R01 > L01 > R01 > R02 > L01 |  |  | L/R/C |  |
| `RLRRC` | R01 > L01 > R01 > R02 > C01 | R01 > L01 > R01 > R02 > C01 |  | ✅ | R |  |
| `RLRCR` | R01 > L01 > R01 > C01 > R01 | R01 > L01 > R01 > C01 > R01 |  |  | L/R/C |  |
| `RLCRL` | R01 > L01 > C01 > R01 > L01 | R01 > L01 > C01 > R01 > L01 |  |  | L/R/C |  |
| `RLCRR` | R01 > L01 > C01 > R01 > R02 | R01 > L01 > C01 > R01 > R02 |  | ✅ | L/C |  |
| `RLCRC` | R01 > L01 > C01 > R01 > C01 | R01 > L01 > C01 > R01 > C01 |  | ✅ | R |  |
| `RRLLL` | R01 > R02 > L01 > L02 > L03 | R01 > R02 > L01 > L02 > L03 |  | ✅ | R/C |  |
| `RRLLR` | R01 > R02 > L01 > L02 > R01 | R01 > R02 > L01 > L02 > R01 |  |  | L/R/C |  |
| `RRLLC` | R01 > R02 > L01 > L02 > C01 | R01 > R02 > L01 > L02 > C01 |  | ✅ | R |  |
| `RRLRL` | R01 > R02 > L01 > R01 > L01 | R01 > R02 > L01 > R01 > L01 |  |  | L/R/C | 第 2 圈 ×1.00 |
| `RRLRR` | R01 > R02 > L01 > R01 > R02 | R01 > R02 > L01 > R01 > R02 |  | ✅ | L/C |  |
| `RRLRC` | R01 > R02 > L01 > R01 > C01 | R01 > R02 > L01 > R01 > C01 |  | ✅ | R |  |
| `RRLCR` | R01 > R02 > L01 > C01 > R01 | R01 > R02 > L01 > C01 > R01 |  |  | L/R/C |  |
| `RRCRL` | R01 > R02 > C01 > R01 > L01 | R01 > R02 > C01 > R01 > L01 |  |  | L/R/C |  |
| `RRCRR` | R01 > R02 > C01 > R01 > R02 | R01 > R02 > C01 > R01 > R02 |  | ✅ | L/C |  |
| `RRCRC` | R01 > R02 > C01 > R01 > C01 | R01 > R02 > C01 > R01 > C01 |  | ✅ | R | 第 2 圈 ×1.00 |
| `RCRLL` | R01 > C01 > R01 > L01 > L02 | R01 > C01 > R01 > L01 > L02 |  |  | L/R/C |  |
| `RCRLR` | R01 > C01 > R01 > L01 > R01 | R01 > C01 > R01 > L01 > R01 |  |  | L/R/C |  |
| `RCRLC` | R01 > C01 > R01 > L01 > C01 | R01 > C01 > R01 > L01 > C01 |  | ✅ | R |  |
| `RCRRL` | R01 > C01 > R01 > R02 > L01 | R01 > C01 > R01 > R02 > L01 |  |  | L/R/C |  |
| `RCRRC` | R01 > C01 > R01 > R02 > C01 | R01 > C01 > R01 > R02 > C01 |  | ✅ | R |  |
| `RCRCR` | R01 > C01 > R01 > C01 > R01 | R01 > C01 > R01 > C01 > R01 |  |  | L/R/C | 第 3 圈 ×1.00 |
| `CRLLL` | C01 > R01 > L01 > L02 > L03 | C01 > R01 > L01 > L02 > L03 |  | ✅ | R/C |  |
| `CRLLR` | C01 > R01 > L01 > L02 > R01 | C01 > R01 > L01 > L02 > R01 |  |  | L/R/C |  |
| `CRLLC` | C01 > R01 > L01 > L02 > C01 | C01 > R01 > L01 > L02 > C01 |  | ✅ | R |  |
| `CRLRL` | C01 > R01 > L01 > R01 > L01 | C01 > R01 > L01 > R01 > L01 |  |  | L/R/C | 第 2 圈 ×1.00 |
| `CRLRR` | C01 > R01 > L01 > R01 > R02 | C01 > R01 > L01 > R01 > R02 |  | ✅ | L/C |  |
| `CRLRC` | C01 > R01 > L01 > R01 > C01 | C01 > R01 > L01 > R01 > C01 |  | ✅ | R |  |
| `CRLCR` | C01 > R01 > L01 > C01 > R01 | C01 > R01 > L01 > C01 > R01 |  |  | L/R/C |  |
| `CRRLL` | C01 > R01 > R02 > L01 > L02 | C01 > R01 > R02 > L01 > L02 |  |  | L/R/C |  |
| `CRRLR` | C01 > R01 > R02 > L01 > R01 | C01 > R01 > R02 > L01 > R01 |  |  | L/R/C |  |
| `CRRLC` | C01 > R01 > R02 > L01 > C01 | C01 > R01 > R02 > L01 > C01 |  | ✅ | R |  |
| `CRRCR` | C01 > R01 > R02 > C01 > R01 | C01 > R01 > R02 > C01 > R01 |  |  | L/R/C |  |
| `CRCRL` | C01 > R01 > C01 > R01 > L01 | C01 > R01 > C01 > R01 > L01 |  |  | L/R/C |  |
| `CRCRR` | C01 > R01 > C01 > R01 > R02 | C01 > R01 > C01 > R01 > R02 |  | ✅ | L/C |  |
| `CRCRC` | C01 > R01 > C01 > R01 > C01 | C01 > R01 > C01 > R01 > C01 |  | ✅ | R | 第 3 圈 ×1.00 |

### Unarmed (FistFight + Kick)

`/Game/Characters/Sa/Anm/Combat` —— 12 个 montage

| Montage | 长度 | slot | notify 窗口 |
|---|---|---|---|
| `ANM_Sa_Charged_Fist11_1_Root_Montage` | 1.40s | DefaultSlot | VTGInterruptibleNotify @0.00+0.22<br>**Attack** @0.00+0.14<br>**Dodge** @0.00+0.14<br>VTGChargeHoldNotify @0.13<br>TimedNiagaraEffect @0.16+0.20<br>VTGHitEffectNotify @0.18+0.30<br>PlaySound @0.22<br>PlaySound @0.23<br>Notify_Damage_C @0.23+0.10<br>VTGInterruptibleNotify @0.32+1.08<br>**Buffer** @0.36+1.04<br>**Attack** @0.42+0.98<br>**Dodge** @0.50+0.90<br>**Move** @0.59+0.81 |
| `ANM_Sa_Charged_Hammer_Attack_3Combo_1_RM_Montage` | 3.17s | DefaultSlot | VTGInterruptibleNotify @0.00+1.02<br>**Attack** @0.00+0.84<br>**Dodge** @0.00+0.84<br>VTGChargeHoldNotify @0.83<br>TimedNiagaraEffect @0.86+0.47<br>VTGHitEffectNotify @0.98+0.47<br>Notify_Damage_C @1.03+0.27<br>VTGInterruptibleNotify @1.29+1.88<br>**Buffer** @1.35+1.82<br>**Attack** @1.51+1.66<br>**Dodge** @1.66+1.51<br>**Move** @1.78+1.39 |
| `ANM_Sa_Fight_Idle_Inplace_Montage` | 2.00s | DefaultSlot, UpperSlot | **（没有）** |
| `ANM_Sa_FightFist02_2b_Inplace1_Montage` | 0.92s | DefaultSlot | Notify_Damage_C @0.05+0.04<br>ANS_ComboWindow_C @0.20+0.71 |
| `ANM_Sa_FightFist03_Inplace1_Montage` | 1.47s | DefaultSlot | VTGInterruptibleNotify @0.00+0.26<br>TimedNiagaraEffect @0.08+0.24<br>VTGHitEffectNotify @0.21+0.31<br>PlaySound @0.25<br>PlaySound @0.25<br>Notify_Damage_C @0.26+0.11<br>VTGInterruptibleNotify @0.37+1.10<br>**Buffer** @0.39+1.07<br>**Attack** @0.45+1.01<br>**Dodge** @0.53+0.94<br>**Move** @0.62+0.85 |
| `ANM_Sa_FightFist09_Inplace_Montage` | 1.20s | DefaultSlot | VTGInterruptibleNotify @0.00+0.18<br>TimedNiagaraEffect @0.00+0.24<br>VTGHitEffectNotify @0.13+0.26<br>PlaySound @0.17<br>PlaySound @0.18<br>Notify_Damage_C @0.18+0.06<br>VTGInterruptibleNotify @0.24+0.96<br>**Buffer** @0.24+0.96<br>**Attack** @0.28+0.92<br>**Dodge** @0.33+0.87<br>**Move** @0.41+0.79 |
| `ANM_Sa_FistFight0` | 0.77s | DefaultSlot | TimedNiagaraEffect @0.00+0.18<br>VTGInterruptibleNotify @0.00+0.12<br>VTGHitEffectNotify @0.07+0.26<br>PlaySound @0.10<br>PlaySound @0.11<br>Notify_Damage_C @0.12+0.06<br>VTGInterruptibleNotify @0.19+0.58<br>**Buffer** @0.21+0.55<br>**Attack** @0.25+0.52<br>**Dodge** @0.30+0.47<br>**Move** @0.34+0.43 |
| `Combat_Sa_Kick02_Inplace_Montage` | 2.00s | DefaultSlot | Notify_Damage_C @0.75+0.12<br>**Buffer** @0.75+1.25<br>**Dodge** @0.87+1.13<br>**Attack** @0.92+1.08<br>**Move** @1.12+0.88 |
| `Combat_Sa_Kick03_Inplace_Montage` | 2.03s | DefaultSlot | Notify_Damage_C @0.76+0.12<br>**Buffer** @0.76+1.27<br>**Dodge** @0.88+1.15<br>**Attack** @0.93+1.10<br>**Move** @1.13+0.90 |
| `Combat_Sa_Kick04_Inplace_Montage` | 2.50s | DefaultSlot | Notify_Damage_C @0.95+0.12<br>**Buffer** @0.95+1.55<br>**Dodge** @1.07+1.43<br>**Attack** @1.12+1.38<br>**Move** @1.32+1.18 |
| `Combat_Sa_Kick_Combo02_1_Inplace_Montage` | 2.00s | DefaultSlot | VTGInterruptibleNotify @0.00+0.31<br>TimedNiagaraEffect @0.18+0.24<br>PlaySound @0.18<br>VTGHitEffectNotify @0.31+0.32<br>Notify_Damage_C @0.36+0.12<br>**Buffer** @0.38+1.62<br>**Attack** @0.38+1.62<br>VTGInterruptibleNotify @0.63+1.37<br>**Dodge** @0.76+1.24<br>**Move** @0.97+1.03 |
| `Combat_Sa_Kick_Combo02_2_Inplace_Montage` | 2.10s | DefaultSlot | VTGInterruptibleNotify @0.00+0.38<br>TimedNiagaraEffect @0.25+0.24<br>PlaySound @0.25<br>VTGHitEffectNotify @0.38+0.32<br>Notify_Damage_C @0.43+0.12<br>VTGInterruptibleNotify @0.70+1.40<br>**Buffer** @0.79+1.31<br>**Attack** @0.90+1.20<br>**Dodge** @1.05+1.05<br>**Move** @1.16+0.94 |

### Hammer

`/Game/Characters/Sa/Anm/Sa_Hammer` —— 4 个 montage

| Montage | 长度 | slot | notify 窗口 |
|---|---|---|---|
| `Hammer_Attack_2Combo_1_Root_Montage` | 1.73s | DefaultSlot | VTGInterruptibleNotify @0.00+0.51<br>TimedNiagaraEffect @0.25+0.24<br>VTGHitEffectNotify @0.38+0.46<br>Notify_Damage_C @0.43+0.19<br>VTGInterruptibleNotify @0.62+1.11<br>**Buffer** @0.66+1.07<br>**Attack** @0.82+0.91<br>**Dodge** @0.90+0.84<br>**Move** @0.93+0.80 |
| `Hammer_Attack_2Combo_2_Root_Montage` | 1.67s | DefaultSlot | VTGInterruptibleNotify @0.00+0.33<br>TimedNiagaraEffect @0.13+0.24<br>VTGHitEffectNotify @0.26+0.54<br>Notify_Damage_C @0.31+0.19<br>VTGInterruptibleNotify @0.50+1.17<br>**Buffer** @0.53+1.13<br>**Attack** @0.66+1.01<br>**Dodge** @0.73+0.94<br>**Move** @0.80+0.87 |
| `Hammer_Attack_7Combos_1_To_2_Root_Montage` | 2.67s | DefaultSlot | Notify_Damage_C @1.13+0.38<br>ANS_ComboWindow_C @1.54+1.13 |
| `Hammer_Attack_Infinite_1_Montage` | 3.03s | DefaultSlot | VTGInterruptibleNotify @0.00+0.98<br>TimedNiagaraEffect @0.79+0.24<br>VTGHitEffectNotify @0.92+0.55<br>Notify_Damage_C @0.97+0.33<br>VTGInterruptibleNotify @1.29+1.75<br>**Buffer** @1.35+1.68<br>**Attack** @1.50+1.53<br>**Dodge** @1.66+1.37<br>**Move** @1.77+1.26 |

### Dodge

`/Game/Characters/Sa/Anm/Dodge` —— 6 个 montage

| Montage | 长度 | slot | notify 窗口 |
|---|---|---|---|
| `ANM_Sa_Dodge_B2_Montage` | 1.00s | DefaultSlot | Notify_Sa_DodgeInvincible_C @0.08+0.48 |
| `ANM_Sa_Dodge_B_Montage` | 1.17s | DefaultSlot | PlaySound @0.01<br>VTGDodgeInvincibleNotify @0.04+0.46<br>PlaySound @0.12<br>**Buffer** @0.13+1.04<br>**Attack** @0.56+0.61<br>**Move** @0.62+0.55<br>**Dodge** @0.67+0.50 |
| `ANM_Sa_Dodge_F2_Montage` | 1.11s | DefaultSlot | PlaySound @0.01<br>VTGDodgeInvincibleNotify @0.04+0.46<br>**Buffer** @0.08+1.03<br>**Attack** @0.52+0.59<br>**Move** @0.56+0.55<br>**Dodge** @0.59+0.52 |
| `ANM_Sa_Dodge_F_Montage` | 0.79s | DefaultSlot | PlaySound @0.08<br>Notify_Sa_DodgeInvincible_C @0.11+0.04 |
| `ANM_Sa_Dodge_L_Montage` | 0.79s | DefaultSlot | PlaySound @0.08<br>VTGDodgeInvincibleNotify @0.08+0.42<br>**Buffer** @0.08+0.70<br>**Attack** @0.50+0.29<br>**Move** @0.50+0.29<br>**Dodge** @0.59+0.20 |
| `ANM_Sa_Dodge_R_Montage` | 0.79s | DefaultSlot | PlaySound @0.08<br>VTGDodgeInvincibleNotify @0.08+0.42<br>**Buffer** @0.08+0.70<br>**Attack** @0.50+0.29<br>**Move** @0.50+0.29<br>**Dodge** @0.59+0.20 |

### Get hit

`/Game/Characters/Sa/Anm/GetHit` —— 6 个 montage

| Montage | 长度 | slot | notify 窗口 |
|---|---|---|---|
| `AM_Sa_HitReact_B` | 1.17s | DefaultSlot | **（没有）** |
| `AM_Sa_HitReact_F` | 1.17s | DefaultSlot | **（没有）** |
| `AM_Sa_HitReact_Heavy` | 2.60s | DefaultSlot | **（没有）** |
| `AM_Sa_HitReact_L` | 1.17s | DefaultSlot | **（没有）** |
| `AM_Sa_HitReact_R` | 1.17s | DefaultSlot | **（没有）** |
| `Sa_GetHit_FL_Inplace1_Montage` | 1.17s | DefaultSlot | **（没有）** |

> **同一个 slot group 只允许一个 montage** —— Sequencer 和 `NE_PlayMontage_Start` 会互踢。

---

## 6. Boss 技能表（工具箱相位表）

**敌人的每一招都在这里**，不在组件上：范围、伤害、冷却、持续全是表里的字段。

**伤害是乘数，不是定值** —— 实际伤害 = 该 Boss 的 `AttackPower` × `DamageMultiplier`。`AttackPower` 在它的 `Boss Behavior` 组件上（第 3 节逐个列了）。

「实际伤害」一列按**用这张表的那个敌人自己的** `AttackPower` 乘出来；几个敌人共用一张表就各列一个。

`Modifier` 是一个 FVector，**含义由 ability 类决定**（对 `BP_Ability_Area` 这种范围技，X 就是半径）。改完开 hitbox 叠加层看红圈验证。

### DT_Enm_AbyssLeech_Phases

`/Game/Characters/Monster/AbyssLeech/DT_Enm_AbyssLeech_Phases`

**相位 `AbyssLeech_P1`** —— Abyss Leech

| 招式 | ability 类 | 伤害乘数 | **实际伤害** | 射程 Min/Max | `Modifier` | 持续 | 冷却 | 起手延迟 |
|---|---|---|---|---|---|---|---|---|
| **Tentacle Swing** | `BP_Ability_Hitbox_C` | `1.000000` | **40**（`BP_Enm_AbyssLeech`）<br>**40**（`BP_Enm_AbyssLeech_Crust`） | 0.000000 / 420.000000 | `(X=1.000000,Y=1.000000,Z=1.000000)` | 7.240000 | 4.000000 | 0.000000 |
| **Shrink Shoot** | `BP_Ability_Area_C` | `0.600000` | **24**（`BP_Enm_AbyssLeech`）<br>**24**（`BP_Enm_AbyssLeech_Crust`） | 0.000000 / 230.000000 | `(X=230.000000,Y=1.000000,Z=1.000000)` | 4.760000 | 7.000000 | 0.790000 |

每招的伤害类型 / 受击类型 / 击飞力 / CC 以及 DoT（`Damage.Duration` 与 `Damage.PerTickMultiplier`）也在同一行里，上面的表没全列 —— 在编辑器里展开那一行看。

### DT_SeaMonster_Phases

`/Game/Characters/Monster/SeaMonsterBoss/DT_SeaMonster_Phases`

**相位 `SeaMonster_P1`** —— 目孵巢 (Eyed Broodnest)

| 招式 | ability 类 | 伤害乘数 | **实际伤害** | 射程 Min/Max | `Modifier` | 持续 | 冷却 | 起手延迟 |
|---|---|---|---|---|---|---|---|---|
| **Toxic Gas** | `BP_Ability_Area_C` | `1.200000` | **12**（`BP_Boss_SeaMonster_BackUp`）<br>**12**（`BP_Boss_SeaMonster_CombatLab`）<br>**12**（`BP_Boss_SeaMonster_L3Sewer`）<br>**12**（`BP_SeaMonster_Egg`） | 0.000000 / 900.000000 | `(X=484.030000,Y=1.000000,Z=1.000000)` | 4.000000 | 11.111111 | 0.600000 |
| **Spawn Eggs** | `BP_Ability_SpawnEggs_C` | `0.000000` | 不造成伤害<br>不造成伤害<br>不造成伤害<br>不造成伤害 | 0.000000 / 1100.000000 | `(X=3.000000,Y=1.000000,Z=1.000000)` | 3.500000 | 25.000000 | 0.000000 |
| **AcidSpit** | `BP_Ability_Projectile_C` | `1.125000` | **11.25**（`BP_Boss_SeaMonster_BackUp`）<br>**11.25**（`BP_Boss_SeaMonster_CombatLab`）<br>**11.25**（`BP_Boss_SeaMonster_L3Sewer`）<br>**11.25**（`BP_SeaMonster_Egg`） | 450.000000 / 3600.000000 | `(X=1.000000,Y=0.000000,Z=0.000000)` | 3.000000 | 7.000000 | 0.000000 |
| **Headbutt** | `BP_Ability_Hitbox_C` | `2.250000` | **22.5**（`BP_Boss_SeaMonster_BackUp`）<br>**22.5**（`BP_Boss_SeaMonster_CombatLab`）<br>**22.5**（`BP_Boss_SeaMonster_L3Sewer`）<br>**22.5**（`BP_SeaMonster_Egg`） | 0.000000 / 180.000000 | `(X=1.000000,Y=1.000000,Z=1.000000)` | 2.700000 | 3.000000 | 0.000000 |

每招的伤害类型 / 受击类型 / 击飞力 / CC 以及 DoT（`Damage.Duration` 与 `Damage.PerTickMultiplier`）也在同一行里，上面的表没全列 —— 在编辑器里展开那一行看。

**相位 `SeaMonsterEgg_P1`** —— 眼囊 (Blight Eye)

| 招式 | ability 类 | 伤害乘数 | **实际伤害** | 射程 Min/Max | `Modifier` | 持续 | 冷却 | 起手延迟 |
|---|---|---|---|---|---|---|---|---|
| **Gas Burst** | `BP_Ability_Area_C` | `0.350000` | **3.5**（`BP_Boss_SeaMonster_BackUp`）<br>**3.5**（`BP_Boss_SeaMonster_CombatLab`）<br>**3.5**（`BP_Boss_SeaMonster_L3Sewer`）<br>**3.5**（`BP_SeaMonster_Egg`） | 0.000000 / 200.000000 | `(X=180.000000,Y=1.000000,Z=1.000000)` | 3.300000 | 6.000000 | 0.800000 |

每招的伤害类型 / 受击类型 / 击飞力 / CC 以及 DoT（`Damage.Duration` 与 `Damage.PerTickMultiplier`）也在同一行里，上面的表没全列 —— 在编辑器里展开那一行看。

---

## 7. Boss AI Toolkit 的技能蓝图

上面那张表里 `ability 类` 一列指向的就是这些。每施放一次 spawn 一个技能 actor、结束就销毁，所以 **actor 寿命 == 这一招**。屏幕外预警就是靠这一点挂在 `BP_BossAbility_Base` 上的，26 个子类自动覆盖。

共 **26** 个：

- `BP_Ability_Area`
- `BP_Ability_Beam`
- `BP_Ability_Charge`
- `BP_Ability_Charge_Circular`
- `BP_Ability_Cone`
- `BP_Ability_Direct`
- `BP_Ability_Dive`
- `BP_Ability_DodgeAway`
- `BP_Ability_DoNothing`
- `BP_Ability_Donut`
- `BP_Ability_EnergyBalls`
- `BP_Ability_Flamethrower`
- `BP_Ability_Grab`
- `BP_Ability_Heal_Self`
- `BP_Ability_Heal_Self_Overtime`
- `BP_Ability_Hitbox`
- `BP_Ability_Leap`
- `BP_Ability_Projectile`
- `BP_Ability_Projectile_Circle`
- `BP_Ability_Projectile_Grid`
- `BP_Ability_Projectile_Homing`
- `BP_Ability_RangedArea`
- `BP_Ability_Summon`
- `BP_Ability_TweenTo`
- `BP_Ability_Wave_Ring`
- `BP_BossAbility_Base`
