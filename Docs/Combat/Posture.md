# 失衡、格挡与还手 完整手册

一直压着敌人打，他头上那根细条（失衡）就会掉。

- **人类敌人连续挨几下后会抬手格挡**：第一下一定打得中，从第二下起每一下都有几率让他举手，越往后几率越高，挨够一定下数就一定举手。正面打来的不掉血，但失衡掉得更快，身上会闪一下防御全息。
- **举手后你还接着打**：他的条还够多，就**把 Sa 推开**（Sa 不掉血，短暂动不了），**马上接一套还手连招**；条已经不多了，他只能硬挡，这时继续压就能破架。你不打了，他举手一会儿也会自己还手。
- 还手连招是还手那一招再接几招他自己的招式，每一招**起手都是霸体**，他会边起手边转向你、往前跟一步。
- **他自己出招时，第一拳打出去之后也是霸体**，一直到这一招结束。起手那段还能打断。**被打断后他不会傻站着等**，受击一结束就重新出手。
- **受击有上限**：短时间里被打出硬直太多次，他就不再受击，下一招从起手开始就是霸体。
- 失衡掉空了（**破架**），他会有一段时间动不了，同时播一声玻璃碎和一团玻璃碎片。条从空慢慢涨回来，涨满他就恢复——涨的这段就是你的输出窗口。
- 停手一会儿，条会自己回满。

所以战斗的节奏是：**你压 → 他挡 → 条多他推开你反打（闪开他的连招），条少你就压到破架 → 再压。** 满状态的敌人不能无脑连到死，要先磨他的条。

**这份文档只讲规则和「去哪改」，不写数字。** 现在的数、每种敌人几秒破架、还手起手有多快，看 [Balance.generated.md](Balance.generated.md) 第 7 节，或跑 `-run=VTGPosture`。

---

## 0. 速查：我想改 X，去哪改

全部改完**都不用编译**，保存资产就生效。

> **有些敌人在这根条前面还有一根：外甲（蓝色）。** 同一个 `Posture` 组件、同一行数值，字段在那一行的 Armor 分组里，
> 规则和「哪些是 placeholder」在 [AbyssLeech.zh-CN.md](AbyssLeech.zh-CN.md)。
> 下面讲的全是外壳已经没了（或者这只敌人本来就没壳）之后的事。

### 敌人这边：`/Game/Characters/DT_EnemyTypes` 那一行

| 我想改 | 字段 |
|---|---|
| 条有多长 | `MaxPosture` |
| 停手几秒开始回 / 回得多快 | `RegenDelay` / `RegenPerSecond` |
| 破架停多久 | `BreakSeconds` |
| 破了以后是白打还是处决，或者根本不吃失衡 | `Break` |
| 破架时播的动画 / 声音+特效 | `BreakMontage` / `BreakCue`（空着 = `DefaultGlassBreak`） |
| 被打时溅出什么（血、碎石） | Hit Effect 两列，见 [HitEffects.zh-CN.md](HitEffects.zh-CN.md) |
| 破架时往后滑多远 / 滑多久（0 = 不滑） | `BreakPushDistance` / `BreakPushSeconds` |
| 要不要显示细条 | `bShowPostureBar` |
| **最晚挨几下一定格挡**（0 = 永远不格挡） | `GuardAfterHits` |
| **提前格挡的几率**：第二下的几率 / 之后每多一下加多少（都 0 = 只在第 `GuardAfterHits` 下举手） | `GuardChance` / `GuardChanceStep` |
| **出招霸体**：第一拳出去后挨打不停 / 第一次扛住时的声音+特效 | `bAttackArmor` / `AttackArmorCue` |
| 两下之间隔多久就不算「一串」了 | `GuardHitGap` |
| **举手多久还手**（还手的早晚） | `GuardSeconds` |
| 打在格挡上，失衡乘多少 | `GuardPostureMultiplier` |
| **收尾技**打在格挡上，失衡乘多少（代替上一个） | `GuardFinisherPostureMultiplier` |
| 格挡动画 | `GuardMontage` |
| 还手用哪一招（留空 = 只格挡不还手） | `CounterMontage` |
| 挡住时的声音+特效 / 开始还手时的声音+特效 | `GuardCue` / `ArmorCue` |
| **条还剩多少（比例）以上，挡住就推开 Sa 马上还手**（0 = 从不推，只等 `GuardSeconds`） | `PushOffAbove` |
| 举手后挡住几下才推 | `PushOffAfterBlocks` |
| Sa 被推多远 / 多久不能动 / 推的声音+特效 | `PushOffDistance` / `PushOffStun` / `PushOffCue` |
| **还手连招**：接哪些招 / 接几招（最少、最多，随机） | `FollowUps` / `FollowUpsMin`、`FollowUpsMax` |
| 上一招拳脚打完后多久接下一招（越小越连） | `FollowUpGap` |
| 每招起手时跟到离 Sa 多近 / 跟得多快（0 = 原地出招） | `ComboReach` / `ComboStepSpeed` |
| **受击上限**：多少秒内被打出几次硬直就不再受击（0 = 没上限） | `PoiseWindow` / `PoiseAfterReactions` |
| 不受击后最多撑多久等他出招 / 那一刻的声音+特效 | `PoiseSeconds` / `PoiseCue` |
| 从前/后/左/右挨打的受击动画（留空 = 敌人自己那一个） | `HitFront` / `HitBack` / `HitLeft` / `HitRight` |

### Sa 这边

| 我想改 | 去哪 | 字段 |
|---|---|---|
| 某一招打多少失衡 | 连招树 `DA_ComboTree_Unarmed` / `DA_ComboTree_Hammer` → `AttackTypes` | `Posture`（和 `Damage` 并排） |
| 同一套反复打的衰减 | 同一个连招树 → `Repetition` | `FreeLaps` / `DecayPerLap` / `DecayFloor`（和伤害共用） |
| **打在格挡上漏过去多少伤害**（按武器） | 同一个连招树 → `Guard` | `GuardDamageScale`（0 = 不掉血，1 = 全掉） |
| 反击加成（敌人出招时打中） | 项目设置 → Game → Vertigo Combat → **Posture** | `CounterPostureMultiplier` |
| 完美闪避后第一下的加成 / 时限 | 同上 | `PerfectDodgePostureMultiplier` / `PerfectDodgeFollowUpSeconds` |

### 其他

| 我想改 | 去哪 |
|---|---|
| 破架、格挡、还手的声音/特效本身 | `/Game/Characters/DT_CombatStateCues` 对应的那一行（第 7 节） |
| 细条的颜色、粗细 | `WBP_EnemyHealthBar` 里的 `ProgressBar_Posture`（粗细见第 8 节的限制） |
| 挡住时身上闪的全息 / 闪多久 | `DT_CombatStateCues` 的 `GuardBlock` 行 → `Overlay` / `OverlaySeconds` |
| 人类敌人每挨一下定住多久（顿帧） | `BP_AI_Base` 事件图里 `HitStop` 节点的 `Duration`（带镜头震动的 `HitStop+CamShake` 是另一个） |
| 人类敌人出完一招后停多久再出下一招 | 敌人蓝图 → `AIBehaviorsComponent` → `Melee Next Attack Delay`（四个人类敌人各一份） |
| 某个敌人是哪一种 | 敌人蓝图上的 `Posture` 组件 → `EnemyType` |

**原则：每个数只有一份。** 敌人蓝图上的组件只选行名，自己不放数。同一种敌人改一行就全改了。

**同一种敌人里有人要还手早、有人要还手晚**：**加一行**（例如 `Human_Drunk`、`Human_Thug`），不要在关卡里单独改某一只。一行一种节奏，以后才找得到、对得上。

---

## 1. 每一下扣多少失衡

```
扣的失衡 = 这招攻击类型的 Posture
         × 重复衰减（和伤害同一套）
         × 反击加成      ← 敌人正在出招时打中（他还手的起手和出拳也算）
         × 完美闪避加成  ← 完美闪避后、时限内的第一下
         × 格挡倍数      ← 打在他的格挡上（收尾技用另一个更大的倍数）
```

- **只有 Sa 正在出招时打中的才算。** 判定：伤害来源身上有 `VTGCombatComponent`，并且当前动作是攻击。毒雾、蛋的冲撞、敌人误伤都不扣失衡，也不会让人类举手。
- **反击**怎么认：
  - AI Behavior System 的敌人（`BP_AI_Base`）：`BP_AIBehaviorsComponent.CurrentState` = 攻击中，或者他正在还手。
  - Boss AI Toolkit 的敌人：`BPC_Boss_Behavior.IsPlayingAbility()`。
- **完美闪避加成只给一下**：第一下打中谁，谁就吃到加成，然后用掉。
- **想加一个新的失衡来源**（比如专门破防的技能）：调敌人身上组件的 `ApplyPosture(数量)`。

## 2. 条、回复、破架

1. **开局是满的。** 条显示的是**还剩多少**。
2. **回复**：最后一次被扣失衡后过了 `RegenDelay` 秒才开始，每秒回 `RegenPerSecond`。一直压着打，回复就永远开始不了。
3. **破架**那一瞬间，按顺序：
   1. 取消格挡和还手（就算他已经在还手起手，也直接打断）。
   2. 停掉他的 AI，让他原地停住。
   3. 播 `BreakMontage`（人类 = 往后一晃的受击动画 `A_UnarmedFightingAnimationsV1_Hit_2_Montage`），和下一步的声音同一帧。**打破架的那一下不播普通受击动画，直接换成它**，两个不会抢。同时往他背后滑 `BreakPushDistance`，先快后慢；按他自己的时间走，所以顿帧那一下不动，和动画一起开始。
   4. 播 `BreakCue` 那一套声音+特效（第 7 节，人类 = 玻璃碎声 + 碎玻璃特效）。
   5. 发出 `OnPostureBroken` 事件，以后做处决就接这里。
4. **破架期间**：不扣失衡、不格挡。Sa 打他照样掉血、照样有受击动画。条先空着闪几下，然后**从 0 匀速涨回去**（失衡值本身也跟着涨，不只是画面），涨的这段就是输出窗口。
5. **时间到**：条正好涨满，AI 恢复，发出 `OnPostureRecovered`。**死了就不恢复。**
6. **`Break` 的三种值**：`None` = 不吃失衡，也不格挡（蛋）；`FreeHits` = 停住白挨打；`Execution` = 留给以后的处决，**现在和 `FreeHits` 一样**。

## 3. 格挡与还手（人类敌人）

### 一次完整的过程

```
正常挨打 ──第 2 下起按几率，最晚第 GuardAfterHits 下（一串）──▶ 举手
   ▲                                          │ 挡住时条 ≥ PushOffAbove：推开 Sa，马上还手
   │                                          │ 否则：举手姿势出现后过 GuardSeconds
   │                                          ▼
   └──── 连招打完 ◀──── 还手连招（每招：起手霸体 → 出拳 → 拳脚打完接下一招）
                     任何阶段失衡打空 ──▶ 破架（取消一切）
```

| 阶段 | 正面打他 | 背后打他 | 他的 AI |
|---|---|---|---|
| **正常** | 掉血 + 受击动画（按方向）+ 失衡 | 同左 | 正常 |
| **举手** | **不受击**；血按 Sa 武器的 `GuardDamageScale` 掉（空手 = 不掉）；失衡 × 格挡倍数；收尾技 × 收尾技倍数；每下重播格挡动画；**命中特效换成 `GuardCue` 的特效**（见下）。条还够多的话，挡住就推开 Sa、马上还手 | **不挡**：照常掉血、受击、失衡、正常命中特效。举手不放下，计时继续 | 暂停，原地举手、转向打他的人 |
| **连招里每一招的起手（霸体）** | 掉血 + 失衡（还算反击加成），**但不受击、不打断**。他一边转向 Sa 一边往前跟 | 同左 | 暂停，播这一招 |
| **连招里出拳之后** | 有 `bAttackArmor` 的行（人类）：**照样霸体**，一直到连招结束。没有的行：正常受击，**直接打断连招**，回到「正常」 | 同左 | 连招打完才恢复 |

### 细节

- **一串**：Sa 两次打中他的间隔不超过 `GuardHitGap`，就算同一串。超过了从头数。
- **什么时候举手**：一串的第一下一定打中。第二下起，每一下掷一次骰子：第二下的几率是 `GuardChance`，之后每多一下加 `GuardChanceStep`；到第 `GuardAfterHits` 下一定举手。所以短连招比较安全，一直按着不放基本会被挡。
- **让他举手的那一下照常打中**，之后的才被挡。
- **被挡住的每一下**，他身上闪一下 `GuardBlock` 行的 `Overlay`（防御全息），连着挡就一直亮着。
- **举手的计时，从举手姿势真正出现才开始。** 第 N 下的受击动画要先播完，姿势才出来。所以玩家一定能看到他举手，才会被还手。
- **起手霸体到什么时候**：到这一招动画里第一个 `ANS_HitCollision`（AI kit 的出拳判定）开始。所以**换动画，霸体长短自动跟着变**。现在有多长看 Balance 第 7 节。

### 推开与还手连招

- **推不推**：挡住那一下的时候，他的失衡条还剩 `PushOffAbove` 以上（比例），并且这次举手已经挡了 `PushOffAfterBlocks` 下，就推。推完**马上**开始还手，不再等 `GuardSeconds`。条低于这个比例就只是硬挡，继续压能破架。**不推的时候**（条低，或你停手了），还是举手 `GuardSeconds` 后还手。
- **推的是什么**：Sa 当前的招式被打断，往后滑 `PushOffDistance`，`PushOffStun` 秒内不能出招（不掉血、不无敌，这期间被真打中照样受击）。同时在敌人身上播 `PushOffCue`。Sa 那边是 `VTGPlayerPresentation` 组件的 `PlayShove`。
- **连招**：还手那一招（`CounterMontage`）之后，再从 `FollowUps` 里随机接 `FollowUpsMin`～`FollowUpsMax` 招，不会连着两次同一招。上一招最后一个 `ANS_HitCollision` 结束后过 `FollowUpGap` 就切下一招，收招动作被跳过，所以连得紧。`FollowUps` 留空 = 只还一招。
- **跟步**：每一招起手期间，他一直转向 Sa，并以 `ComboStepSpeed` 往前滑，滑到两人身体之间只剩 `ComboReach` 为止。所以 Sa 被推开后，他会追上来出拳。出拳那一刻起不再转向——**那时候闪就闪得开**。
- **连招也会弹屏幕外预警**（每一招一次），也**不经过攻击并发控制器**。
- `FollowUps` 是**这种敌人自己的招式表**（`Human` = 酒吧打手那三招，`HumanBat` = Brosky 的两棍），由 `-run=VTGEnemyAggro -Apply` 种进去。敌人蓝图里加了新招，要不要也加进连招，自己在表里加。

### 被打断后马上再动

- AI kit 原本的出招任务：出一招 → 等**整招动画的长度** + `Melee Next Attack Delay` → 再出下一招。起手被打断的话，他会在受击之后傻站着把这段等完。
- 现在：他的一招在结束前被别的动画打断（受击），**受击一放手**就让他的 AI 从头开始，马上能再出手。只认真正的攻击（带 `ANS_HitCollision` 的动画），挡和连招自己的切换不算。代码在 `UVTGPostureComponent::RestartBrain`，没有要调的数。

### 受击上限

- 在 `PoiseWindow` 秒内被 Sa 打出 `PoiseAfterReactions` 次硬直，他就**不再受击**（照常掉血、掉失衡），同时播 `PoiseCue`。
- 这期间他的**下一招从起手开始就是霸体**，一直到那一招结束，然后恢复正常受击。等了 `PoiseSeconds` 还没出招也恢复。
- **不算的**：打空失衡那一下、让他举手的那一下、举手和连招期间挨的打（那时候格挡就是他的回应）。
- **打空失衡照样破架**，受击上限挡不住破架；破架、举手都会结束它。
- 这是给「一下一下慢慢戳」准备的：每下间隔超过 `GuardHitGap` 的话一串永远数不起来，他就永远不举手，没有这个上限就能一直戳死。
- **挡住的那一下照样「打中了」，只是特效被克扣**：Sa 招式上 `VTG Hit Effect` 那条的正常命中特效不播，改在**同一个位置、同一个朝向**播 `GuardCue` 那一行（人类 = `GuardBlock` = `Sa_HitOnBlock`）。敌人自己的受击（顿帧、受击动画、AI kit 的 Spawn System）本来就整段跳过。命中灯和镜头推进不变。
  - 不管 Sa 的蓝图是先扣血还是先播特效，结果都一样：特效那边会问 `BlocksHitFrom`，扣血已经发生就读结果，还没发生就按同样的规则预判。
- **还手时会弹屏幕外预警**（和其他敌人出招一样）。
- **还手不经过攻击并发控制器**，不占、也不等许可。

### 出招霸体（`bAttackArmor`）

- 他自己出招（AI kit 的普通攻击）时：**第一个 `ANS_HitCollision` 开始之前**（起手）照常能打断；**之后一直到这一招的动画结束**都是霸体。
- 霸体期间挨打：照常掉血、掉失衡（还算反击加成），**不受击、不顿帧、不打断**，也不算进「一串」，不会因此举手。
- **打空失衡的那一下照样破架**，霸体挡不住破架。
- 每一招第一次扛住时播一次 `AttackArmorCue`（人类 = `AttackArmor` 行，现在是空的）。
- 想要某一招没有霸体：现在是整行开关，没有按招分。

### 为什么这样定（2026-12 讨论的结论）

- **背后不挡**：奖励走位。
- **是「挨打不打断」不是「无视攻击」**：无视等于白打，最挫败。霸体期间失衡照掉，敢硬压的人有机会在他出拳前破架。
- **收尾技是倍数，不是直接破防**：空手一串的最后一下就是收尾技，又正好是格挡出现的那一下附近。直接破防的话，格挡每次刚出现就被拆，等于没有。
- **举手是「几率越来越高」，不是纯随机**：纯随机玩家学不到东西，只觉得被莫名其妙打断。第一下必中奖励先手；几率往上涨，教的是「别一直按」。
- **出招霸体从第一拳开始，不从起手开始**：起手能打断 = 抢先手有回报；出手后扛住 = 逼你闪避，完美闪避更值钱。从第一帧就霸体的话，有些攻击就躲不掉也打不断了。破架能穿霸体，所以失衡就是对付霸体的办法。
- **举手不能只是干等**：以前举手后要等满时间才还手，玩家这段时间一直打，挡一下还多扣失衡，于是「被打 → 举手 → 破架 → 死」，举手反而是陷阱。现在条多就推开反打。
- **推不推看条**：满状态的敌人推开你，被磨残的才被你破。玩家看得懂：先磨条，再压。

### 以前的连死循环（2026-12 查的）

用户反馈：只要一直打，敌人就会被无脑连到死。原因有三个，三个都改了：

1. 举手期间不还手、AI 暂停，挡住还多扣失衡 → 改成条多就推开马上还手。
2. 出招起手被打断后，AI 还要等完整招的时长 → 改成受击结束就重新开始。
3. 还手只有一招，打完又回到挨打 → 改成连招，人类的连招全程霸体。
另外加了受击上限，防一下一下戳。

### 调还手手感

| 想要的感觉 | 拧什么 |
|---|---|
| 这种敌人还手早 / 晚（你停手时） | `GuardSeconds` |
| 更容易 / 更难被推开（越低越常推） | `PushOffAbove`、`PushOffAfterBlocks` |
| 被推开后更狼狈 / 更快能闪 | `PushOffStun`、`PushOffDistance` |
| 连招更长 / 更短 / 更紧 | `FollowUpsMin`、`FollowUpsMax`、`FollowUpGap` |
| 连招追得更凶 / 更好拉开 | `ComboStepSpeed`、`ComboReach` |
| 更难 / 更容易被一下一下戳死 | `PoiseAfterReactions`、`PoiseWindow` |
| 更容易 / 更难进入格挡 | `GuardAfterHits`、`GuardHitGap` |
| 硬压更容易在还手前破架 | `GuardPostureMultiplier`、`GuardFinisherPostureMultiplier` 调高 |
| 还手起手更长（更好闪） | 换 `CounterMontage`，或在动画里把 `ANS_HitCollision` 往后挪 |
| 某把武器能打穿格挡 | 那棵连招树的 `GuardDamageScale` |

## 4. 受击方向

- 敌人按 **Sa 在他的哪一边**选受击动画：前、后、左、右各占 90°。
- 四个动画填在 `DT_EnemyTypes` 那一行的 `HitFront` / `HitBack` / `HitLeft` / `HitRight`。人类用 `/Game/AnimationAsset/HitReact/` 那四个。**某个方向留空，就用敌人蓝图自己的 `Uni Hit Montage to Play`。**
- 「左」= Sa 在他的左手边。**如果在游戏里看到左右反了，把 `HitLeft` 和 `HitRight` 两格对调就行。**
- 受击时的其它反馈（顿帧、闪白、击退、`Hitted`）还是 AI kit 自己蓝图里的，没动。

## 5. 敌人类型表 `DT_EnemyTypes`

| 行 | 是什么 | 格挡 | 破架反馈 | 谁在用 |
|---|---|---|---|---|
| `Human` | 人类敌人（空手）。**`BP_Enm_BarFighter` 是蓝本** | 会，会还手 | 默认（`DefaultGlassBreak`） | `BP_Enm_BarFighter`、`BP_Enm_StreetGoon1Misto`、`BP_Enm_StreetGoon2Nara` |
| `HumanBat` | 拿棍子的人类：和 `Human` 一样，只是还手是一棍（`PrimaryAttack_C_Slow_Montage`），所以还手霸体很短、来得快 | 会，会还手 | 默认（`DefaultGlassBreak`） | `BP_Enm_SteetGoon3_Brosky` |
| `Egg` | 蛋：条短，破架白挨打，不显示条 | 不会 | 默认（`DefaultGlassBreak`） | `BP_SeaMonster_Egg` |
| `SewerBoss` | 下水道 Boss（眼巢）：条很长、招式打不断。破架是压过它霸体的办法。条画在屏幕底部 Boss 血条下面 | 不会 | 默认（`DefaultGlassBreak`） | `BP_Boss_SeaMonster_L3Sewer` |

谁挂了哪一行，Balance 第 7 节会自动列出来。

## 6. 调参手感（失衡）

| 想要的感觉 | 拧什么 |
|---|---|
| 破得更快 / 更慢 | 先拧敌人的 `MaxPosture`（只影响这种敌人）；要所有敌人一起变才拧 Sa 的 `Posture` |
| 必须一直压，一停就白打 | `RegenDelay` 调短、`RegenPerSecond` 调高 |
| 鼓励看准敌人出招再打 | `CounterPostureMultiplier` 调高 |
| 鼓励完美闪避后反打 | `PerfectDodgePostureMultiplier` 调高，或放宽 `PerfectDodgeFollowUpSeconds` |
| 破了以后的奖励时间 | `BreakSeconds` |

**调完看 Balance 第 7 节「先破架还是先打死」**：破架比打死还慢，这只敌人就等于没有失衡。

## 7. 状态反馈表 `DT_CombatStateCues`

**一行 = 一种状态的声音+特效。** 敌人和 Sa 的状态都在这张表里。

| 行 | 什么时候播 | 播在哪 | 现在 |
|---|---|---|---|
| `DefaultGlassBreak` | 破架那一瞬间。**`BreakCue` 空着的行都播它**（以前叫 `PostureBreak`） | 敌人 | 玻璃碎声 `SFX_Combat_GlassBreakStance` + `NS_GlassBurst_StanceBreak` |
| `ArmorBreak_Rock` | 外甲碎掉那一瞬间（渊蛭的 `ArmorBreakCue`） | 敌人 | `SFX_RockBreak` + `NS_RockBurst_ArmorBreak` |
| `GuardBlock` | 每一下被挡住 | **命中点**（代替正常命中特效，`Socket`/`Offset`/`bFollow` 不起作用）；全息盖在敌人全身 | 特效 `Sa_HitOnBlock` + 全息 `MI_Defense_Hologram`，没有声音 |
| `AttackArmor` | 他出招的霸体第一次扛住一下（每招一次） | 敌人 | **空的**，等音效/特效 |
| `CounterArmor` | 开始还手起手（霸体开始） | 敌人 | **空的**，等音效/特效 |
| `PushOff` | 挡住时把 Sa 推开 | 敌人 | **空的**，等音效/特效（同一下的 `GuardBlock` 照播） |
| `Poise` | 受击到上限、不再受击的那一刻 | 敌人 | **空的**，等音效/特效 |
| `PerfectDodgeFlash` | 完美闪避那一瞬间 | Sa 的头（`head_x` 往上一点） | `NS_Rainbow_PerfectDodge` |
| `PerfectDodgeTrail` | 完美闪避那一瞬间开始 | Sa 背上（`spine_03_x` 往后一点），跟着走，`Seconds` 秒后停 | `NS_Trail_PerfectDodge` |
| `AttackLungeTrail` | Sa 出招往前突进时 | 同上 | **空的**（故意：见下） |

Sa 的三行由她的 `VTGPlayerPresentation` 组件播（`PerfectDodgeFlash` / `PerfectDodgeTrail` / `LungeTrail` 三个格子指向它们），详见 [PerfectDodge.zh-CN.md](../PerfectDodge.zh-CN.md)。

**`AttackLungeTrail` 为什么是空的**：它原来借用 `NS_Trail_PerfectDodge`。每次出招都会突进，于是每一刀都留下闪避的那道拖影，
玩家唯一需要一眼认出的记号就不再有意义了。招式本身已经画了自己的拖尾（montage 上的 `5 Trail` 条，挂在出手的那只手上）。
行留着是为了随时能加回来——**填一个它自己的特效**，不要再指回闪避那个。`-run=VTGCombatStage3 -Apply` 只会清掉
`NS_Trail_PerfectDodge` 这一个资产，你另外选的任何特效它都不碰。

| 字段 | 意思 |
|---|---|
| `Sound` / `Volume` / `Pitch` | 播的声音、音量、音高。声音留空 = 不出声 |
| `Effect` / `EffectScale` | Niagara 特效、大小。留空 = 没特效。**`EffectScale` 只放大跟着组件缩放的部分**：世界空间的粒子（比如破架的碎玻璃）大小写在特效资产里，要改资产 |
| `Seconds` | 几秒后停止发射（拖尾这类会一直循环的特效要填）。已经发出去的会按自己的寿命淡掉。0 = 让特效自己结束。勾了 `bFollow` 的特效跑在角色自己的时间上（角色的 CustomTimeDilation），秒数也按它算 |
| `FlickerInterval` | 每隔几秒把特效再播一次，直到 `Seconds` 用完——一闪就没的特效变成「闪一会儿」。0 = 只播一次。要和 `Seconds` 一起填 |
| `Socket` | 播在哪根骨头/插槽上。留空或找不到 = 角色中心 |
| `Offset` | 再挪多少厘米，按角色朝向（X 向前，Z 向上） |
| `bFollow` | 勾上 = 跟着角色走 |
| `Overlay` / `OverlaySeconds` | 盖在角色全身（身上每个骨骼网格）的材质，盖多少秒（真实时间）。没到时间又播一次 = 从这次起重新算。结束后放回原来的 overlay。留空 = 不盖 |

- **换声音/特效**：改那一行，所有用它的地方一起换。
- **某种敌人要不一样的**：加一行，再把 `DT_EnemyTypes` 那一行的 `BreakCue` / `GuardCue` / `ArmorCue` 指过去。
- **加一种新状态**：加一行，在触发的地方调 `Play State Cue`（`UVTGStateCues::PlayStateCue`）。

## 8. 界面

- 细条是 `WBP_EnemyHealthBar` 里的 `ProgressBar_Posture`，贴在血条下面，3 像素高。
- **只在没满的时候出现**。
- **破架时演一整段**：条清空，空着的条像恐怖片里坏掉的灯一样闪几下 → 破架剩下的时间从 0 匀速涨回满（涨满的那一刻就是他恢复的那一刻）→ 满了再那样闪几下 → 停一下 → 淡出。闪的每一下（亮多久、灭多久）是 `VTGPosture.cpp` 里的 `Flicker` 表；停和淡出的时长是 `BarHoldSeconds` / `BarFadeSeconds`（C++，改要编译）。
- **颜色、粗细在 WBP 里直接改**。
- 头顶血条控件高 40 像素（`VTGEnemyIdentityComponent` 保证不小于 40），细条在 36～39 像素。**要加粗或下移，记得同时加大这个最小高度**，不然会被裁掉。
- Boss 的大血条（`VTGBossHealthBar`）还没有这根条。

## 9. 和「打断」不是一回事

| | 打断（[EnemyInterrupt.zh-CN.md](EnemyInterrupt.zh-CN.md)） | 失衡 |
|---|---|---|
| 怎么触发 | **单下**，在招式的可打断窗口里，而且是格子允许的那种（任何一下 / 只有收尾技） | **一直压着打** |
| 结果 | 停掉敌人正在出的那一招 | 敌人整个人停住一段时间 |
| 谁决定吃不吃 | `DT_EnemyTypes` 那一行的 Interrupt 格子 + montage 上的 `VTG Interruptible` | `DT_EnemyTypes` 那一行的 Posture 列 |

**工具箱自带的架势条（`Posture` / `MaxPosture` / `StunDuration`）已经退役。** Sa 回答 `GetStaggerInfo` 时给的 `PostureDamage` 永远是 0。**不要改成非 0**，不然一个敌人身上会有两根失衡条。

## 10. 初始值是怎么定的

对标参考片 `Combat Ref1.mp4`（逐帧结论在记忆 `combat-reference-ref1`）：

- 片子里敌人只有血条，没有失衡条，所以我们的条要比血条低调。
- 大一号的敌人被连续压约 2 秒后被挑飞，挑飞到翻正约 2 秒。

设计目标：

- **人类**：空手一直压约 2 秒破架，破了停 2 秒；破架要明显早于打死。
- **人类的格挡**：一串之后举手。条还多就推开你接连招，条不多就硬挡到被你破。**先磨条再压；压的时机不对就要闪他的连招。**
- **下水道 Boss**：一场里大约能破两次。

## 11. 在 CombatLab1 里测

- `CombatLab1` 里摆了一只 `BarFighter_Human`（人类蓝本），失衡和格挡都优先拿他测。
- 日志：
  - 每扣一次失衡：`[VTGCombat] posture: ...`。挡住的那一下后面带 `blocked`，收尾技挡住带 `blocked finisher`。
  - 格挡阶段变化：`[VTGCombat] guard: 敌人 -> guard / armor / counter / none`。
  - 每一下被挡住：`[VTGCombat] state cue: GuardBlock on ...`。
  - 破架：`[VTGCombat] posture break: ...` 和 `[VTGCombat] state cue: DefaultGlassBreak on ...`。
  - 推开：`[VTGCombat] guard: 敌人 shoves Sa off (bar 现在 / 满)`，Sa 那边 `[VTGCombat] shoved off a guard`。
  - 连招每一招：`[VTGCombat] combo: 敌人 plays 动画名 (还剩几招)`。
  - 被打断后重新出手：`[VTGCombat] attack cut: 敌人 acts again`。
  - 受击上限：`[VTGCombat] poise: 敌人 stops flinching` / `poise: 敌人 over`。
- 改完表格不用重开编辑器，停掉 PIE 再开就行。

## 12. 加一个敌人 / 一种敌人

- **加一个敌人**：在他的蓝图上加 `Posture` 组件（`VTGPostureComponent`），`EnemyType` 选一行。
  - 失衡两种 AI 都适用。
  - **格挡、还手、受击方向只对 AI Behavior System 的敌人（`BP_AI_Base` 的子类）有效**：靠 `BP_AI_Base` 伤害事件开头的 `Resolve Incoming Hit` 节点。
  - 不挂组件的 `BP_AI_Base` 敌人行为完全不变。
- **加一种敌人**：在 `DT_EnemyTypes` 里加一行。`BreakCue` 空着就是玻璃碎（`DefaultGlassBreak`），要别的才选；被打溅什么选 Hit Effect；要格挡就填 Guard 那几列；`CounterMontage` 要用**这个敌人自己骨骼**的攻击动画。
- **它靠名字读 AI 的变量**（反击、死亡、出拳判定、默认受击动画）。这些名字写在 `UVTGPostureComponent::Kit*` 里，`-run=VTGPosture -Test` 第 01、11 条会检查。AI 改名的话，测试先挂。

## 13. 工具

| 命令 | 做什么 |
|---|---|
| `-run=VTGPosture` | 只读：两张表每一行、每把武器的 `GuardDamageScale`、候选还手动画的长度和出拳时间、`BP_AI_Base` 有没有接好、CombatLab1 里摆了什么 |
| `-run=VTGPosture -Apply` | 补齐缺的：两张表、种子值、BarFighter 的组件、细条、`BP_AI_Base` 的 `Resolve Incoming Hit` 节点、CombatLab1。**已经存在的不改**，调过的数不会被盖回去。备份在 `Scripts/Posture/Backup/` |
| `-run=VTGPosture -Test` | 条的规则、破架反馈只播一次、格挡/背后/霸体/还手、方向、`BP_AI_Base` 的接线、AI 的名字；第 23–27 条：推开、连招接招和跟步、条低只硬挡、受击上限、被打断后重新出手。退出码 = 失败数 |
| `-run=VTGEnemyMoves` | 检查人类的破架动画、往后滑、碎玻璃大小已接上。`-Apply` 建了它们：滑动距离只种一次（之后你填 0 也不会被改回去），碎玻璃 `NS_GlassBurst_StanceBreak` 放大到原来的 1.5 倍（资产里记着放大过多少，重跑不会再乘） |
| `-run=VTGEnemyAggro` | 检查顿帧节点、出招间隔、全息、`Human` 行的霸体已接上。`-Inspect` 打印行为树、顿帧、三个人类敌人的 AI 参数、感知范围、两张表。`-Apply` 只改「还是原来那个值」的地方（调过的不碰）：普通顿帧减半、出招间隔缩短、`GuardBlock` 加全息、加空的 `AttackArmor` 行、`Human` 行打开霸体和举手几率（只种一次）、三个街头混混挂上 `Posture`（拿棍子的 Brosky 用 `HumanBat` 行）、加空的 `PushOff` / `Poise` 行、`Human` 和 `HumanBat` 种推开/连招/受击上限（只种一次，连招 = 各自敌人的招式表）。测试还检查连招每一招都有出拳判定、AI kit 还有 `ResetState`。备份在 `Scripts/EnemyAggro/Backup/` |
| `-run=VTGCombo -Test` 第 15 条 | Sa 打出去的失衡就是攻击类型里填的数 |
| `-run=VTGBalance` | 第 7 节：每种敌人几秒破架、先破还是先死、格挡与还手的数、霸体多长 |

## 14. 代码在哪

| 文件 | 管什么 |
|---|---|
| `Source/Vertigo/Public/Combat/VTGPosture.h` | 敌人类型那一行的全部字段、`VTGPostureComponent`（失衡、格挡、还手、受击方向） |
| `Source/Vertigo/Public/Combat/VTGStateCue.h` | 状态反馈那一行的字段、`PlayStateCue`、`PlayStateCueAt`（播在指定点，挡住时用） |
| `Source/Vertigo/Public/Combat/VTGComboTree.h` | 攻击类型的 `Posture`、`GuardDamageScale`、重复衰减 |
| `Source/Vertigo/Public/Combat/VTGAttackDirector.h` | 项目设置里的三个加成 |
| `Source/VertigoEditor/Private/VTGPostureCommandlet.cpp` | 上面那三条命令，包括往 `BP_AI_Base` 里接节点 |

## 15. 还没做

- 所有现役敌人都挂了组件。没有头顶血条的 Boss，失衡条画在 `WBP_BossHealthBar` 里（同名 `ProgressBar_Posture`，组件两边都找）。
- `HumanBat` 是 `Human` 复制出来的一行：以后改 `Human` 的数，要不要同步给拿棍子的，得自己决定。
- **没有持续举手的循环动画**：举手动画（`AM_HitBlock`）只在举手和每次挡住时播一遍，播完会回到站姿，但其实还在格挡。
- `GuardBlock` 没有声音；`CounterArmor`、`AttackArmor`、`PushOff`、`Poise` 的声音和特效都是空的。
- **敌人没有推人的动画**：推开时他还是格挡姿势，下一帧直接进还手。连招的跟步是平移，没有走路动画。
- 连招期间他不受攻击并发控制器管，多个敌人同时推开你的话会一起打。
- 以上只在命令行测试里验证过（推、接招、跟步、上限、重启 AI），**还没在 PIE 里实际打过**。
- 出招霸体是整行开关，不能按招分。
- 处决（`Execution`）现在等于白打。
- 破架剩下的时间（往后晃完之后）他站着不动。
- Boss 的大血条上还没有这根细条。
- Boss AI Toolkit 的敌人不会格挡，也没有受击方向。
