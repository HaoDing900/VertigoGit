# 战斗声音：在哪调

数值只在资产里，这里只说位置。改完都**不用编译**。

## 打击声的音量和音高：两个 Sound Class

`/Game/SFX/Combat/` 下两个 Sound Class，打开改 **Properties → Volume / Pitch**：

| Sound Class | 管谁 |
|---|---|
| `SCL_CombatHit_Light` | Sa 的轻击（L1 L2 R1）+ 敌人打出来的打击声 |
| `SCL_CombatHit_Heavy` | Sa 的重击（收尾技：L3 R2） |

想让某个新的打击声跟着统一调 → 把它的 **Sound Class** 设成上面其中一个。
**坑**：Sound Cue 自己的 Sound Class 会盖过它里面 wave 的，设在 cue 上。

## Sa 打中时放哪个声音

`BP_Player_Sa` 的 `DealPunchDmg` 里，`Spawn Sound at Location` 的 Sound 接的是
`Get Punch Hit Sound`。它按「这一下是不是收尾技」从 `VTGPlayerPresentation` 组件的
**Combat | Hit Sound** 两个槽里挑：

- `Punch Hit Sound` → `SC_SaPunchHit_Light`
- `Punch Hit Sound Heavy` → `SC_SaPunchHit_Heavy`

两个 cue 放同一个 wave，只是挂的 Sound Class 不同。换声音：换 cue 里的 wave，或者换槽。

## 蓄力的声音

- **蓄力中**：`DT_CombatStateCues` 的 `ChargeLoop` 行（`Charging_Cue`，和 `NS_Charging` 一起）。蓄满那一刻停。
- **蓄满**：`ChargeReady` 行（`ChargeComplete`，和 `NS_ChargeComplete` 一起）。
- **挥动**：和同武器重击一样，在蓄力 montage 上。拳头是从 L03 抄过去的两个 `PlaySound`；锤子重击本来就没有挥动声，所以蓄力锤也没有。
- **打中**：和重击同一个（蓄力招是收尾技，`Get Punch Hit Sound` 自动挑重的）。
- `ChargeStart` / `ChargeRelease` / `ChargeImpact` 三行留空，想加再填。

## 敌人打中 Sa 的声音

`punch_general_body_impact_02`（wave）和 `punch_general_body_impact_03_Cue`
已挂 `SCL_CombatHit_Light`。

## 踢的风声（RMB）

在 montage 上，**直接拖动 notify 改时机**：

- 轻踢 `Combat_Sa_Kick_Combo02_1_Inplace_Montage`
- 重踢 `Combat_Sa_Kick_Combo02_2_Inplace_Montage`

都是 `PlaySound` notify，默认放在拖尾（Trail）开始那一刻，跟着角色走。

## 敌人自己发出的声音（渊蛭、水母蛋）

**跟着动作的声音全在 montage 上**，是 `PlaySound` notify（轨道 `VTG Sound`）：拖它改时机，
点开改 `Volume Multiplier` / `Pitch Multiplier`，换 `Sound` 换声音。

| 敌人 | 什么时候 | montage | 声音 |
|---|---|---|---|
| 渊蛭 | 发现玩家 | `AM_AbyssLeech_Detect` 开头 | `ALIEN_INSECT_pain_02` |
| 渊蛭 | 抽击前（起手） | `AM_AbyssLeech_AttackSwing` 开头 | `ALIEN_INSECT_attack_03` |
| 渊蛭 | 抽击，每一下 | `AM_AbyssLeech_AttackSwing` 两个判定窗口开始处各一个 | `SW_Leech_Slash` |
| 渊蛭 | 范围攻击前 | `AM_AbyssLeech_ShrinkShoot` 开头 | `ALIEN_INSECT_death_02` |
| 渊蛭 | 破甲 / 破架后的硬直 | `AM_AbyssLeech_YieldNRecover` 开头（两种破共用这段，所以都会叫） | `ALIEN_INSECT_pain_02` |
| 渊蛭 | 死 | `AM_AbyssLeech_Death` 开头 | `ALIEN_INSECT_pain_03` |
| 水母蛋 | Gas Burst 前 | `AM_SeaMonsterEgg_ReleaseGas` 开头（0.8s 那个是放气声，原来就有） | `WAITOGR_idle_angry_01` |

同一个 montage 上还有特效 notify（轨道 `VTG Effect`）：渊蛭抽击的拖尾 `NS_LeechAttack_Trail` 挂在 `Tip` 骨头上
（判定球也挂在这根骨头），从第一下前 0.15s 到最后一下结束；范围攻击的 `NS_LeechAOE` 放进了你原来摆在
`ShrinkShoot` 0.62s 的那个空 `VTGAttackEffectNotify` 里。抽击 1.00s 处那个空的 `VTGAttackEffectNotify` 没动。

**待机声不能放 montage**（待机是 AnimBP 的状态，不是 montage），所以在敌人的 `Enemy Audio` 组件 → **Enemy Audio | Idle**：

- `Idle Sound`：渊蛭 `ALIEN_INSECT_idle_calm_03`，水母蛋 `WAITOGR_idle_03`
- `Idle Volume`：两个都是 0.5
- `Idle Gap Min / Max`：两次之间随机隔多久（默认 6–12 秒）

**只在没发现玩家时**（`InCombat` 为假）随机播，跟着它走；一打起来就停，打完重新等一整个间隔。
几只摆在一起不会同时叫（第一声在一个间隔里随机落）。

**距离衰减**：上面这些 wave 原来都没有，等于全图满音量都听得到。工具给它们挂了 `SA_General`
（和水母蛋原有的 cue 一样）。换新声音时记得也挂一个，没有就会全图都听见。

打中敌人时溅出来的血 / 碎石、破架 / 破甲的声音特效，见 [HitEffects.zh-CN.md](HitEffects.zh-CN.md)。

## 完美闪避的声音

`DT_CombatStateCues` 的 `PerfectDodgeFlash` 行 → **Sound / Volume / Pitch**。
`BP_Player_Sa` 里 `PerfectDodge_SlowMo` 后面那个 `Spawn Sound at Location` 留空，
填了就会响两次。

## 重击打中时的震屏

`VTGPlayerPresentation` → **Combat | Attack Feel**：

- `Heavy Landed Shake`：用哪个 Camera Shake
- `Heavy Landed Shake Scale`：幅度，填 0 就关掉

只在 Sa 的收尾技**打中**时触发，打空不震。三档震屏（普通 / 收尾技 / AuxPump 放电）的对照见
[AuxPump.zh-CN.md 的「震屏三档」](AuxPump.zh-CN.md#震屏三档)。

## 工具

```
-run=VTGCombatAudio -Inspect   只读：列出上面这些现在是什么
-run=VTGCombatAudio -Apply     只补缺的，不改你调过的值；备份在 Scripts/CombatAudio/Backup
-run=VTGCombatAudio            只跑检查
```
