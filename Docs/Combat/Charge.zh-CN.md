# 蓄力攻击（按住 LMB）

**这份文档回答「蓄力怎么工作、改哪里」。**
现在的数（每把武器的蓄力时间、`LeftCharged` 的伤害/失衡、连招清单里带 `C` 的那些行）看
[Registry.generated.md](Registry.generated.md) 第 5 节，从资产实时生成。这里不写数字。
连招本身（窗口、Next、Override）看 [Combo.zh-CN.md](Combo.zh-CN.md)。

---

## 0. 30 秒版

```
按下 LMB ──► 普通左拳（和以前一模一样，一点不慢）
继续按住 ──► Holding ── HoldThreshold ──► Charging ── + FullChargeTime ──► Ready（闪一下）
                                │
             那一拳能被接管时 ──► 蓄力 montage 开始播起手，播到 VTG Charge Hold 定住
松手     ──► Ready：从定住那一帧接着打出去（同一个 montage，不重播）
              没满：起手作废，什么都不出（那一下按键已经是普通攻击了）
```

- **按下永远是普通攻击。** 蓄力只看「按住了多久」，从来不拖延按下那一拳。
- **动画从普通攻击过渡到蓄力**：那一拳到它的 Attack 条（就是别的招能接管它的那一刻），蓄力 montage 以 0.2 秒混入。
- **定住的那一帧是 montage 上的 `VTG Charge Hold`**（轨道 `8 Charge Hold`）。拖它就是换蓄力姿势。
- **起手期间能踢、能闪**：起手段有自己的 Attack 条和 Dodge 条。
- **拳头和锤子是同一套代码。** 区别只有一个勾：`bChargeDuringRightAttack`。

---

## 1. 东西在哪

| 东西 | 在哪 | 什么时候碰它 |
|---|---|---|
| **每把武器的蓄力设置** | 连招树资产的 `Charge` 分组（`DA_ComboTree_Unarmed` / `DA_ComboTree_Hammer`） | 开关、两个时间、右键期间继续蓄还是清零、五个反馈 |
| **蓄力那一招** | 连招树 `Moves` 里 `Input = Charge` 的 move（两把武器都叫 `C01`） | 换动画、改它后面能接什么 |
| **拳头蓄力动画** | `/Game/Characters/Sa/Anm/Combat/ANM_Sa_Charged_Fist11_1_Root_Montage` | 拖条 |
| **锤子蓄力动画** | `/Game/Characters/Sa/Anm/Combat/ANM_Sa_Charged_Hammer_Attack_3Combo_1_RM_Montage` | 拖条 |
| **哪些招能接进蓄力** | 其它 move 的 `Next` 里有没有 `C01`；从待机出招靠 `Openers` 里有 `C01` | 禁掉某一招之后的蓄力 |
| **蓄力的伤害** | 连招树 `AttackTypes` 里的 `LeftCharged` / `HammerCharged`：只填 `BaseType` 和两个倍率 | 调倍率 |
| **反馈** | `DT_CombatStateCues` 的五行：`ChargeStart` `ChargeLoop` `ChargeReady` `ChargeRelease` `ChargeImpact` | 换音效/特效 |
| **命中特效** | 蓄力 montage 上的 `6 Hit VFX` 条（`NS_Hit_ChargedAttack`） | 换特效 |
| **看哪个按键** | `BP_Player_Sa` 的 `Combat` 组件 → `ChargeAction` = `IA_Fire` | 一般不碰 |
| 逻辑 | `VTGCombatComponent::TickCharge` | 一般不碰；排查时开 `bDebugLog`，看 `charge` 开头的行 |
| 工具 | `-run=VTGCombo -Apply` 只补缺的，不覆盖手改；`-ChargedInspect` 打印两个蓄力 montage 的全部条（加 `-Motion` 打印手的逐帧位置） | 跑 RunAll 自动调 |
| 回归测试 | `VTGComboTests.cpp` 第 23 组 | 改规则时顺手加一条 |

---

## 2. 规则（每条只写一次）

### 1. 计时是一个数

`ChargeSeconds` 是唯一的计时，阶段是拿它和两个时间比出来的：

| 阶段 | 条件 | 松手会怎样 |
|---|---|---|
| `None` | 没按住，或者按住但现在不许计时 | — |
| `Holding` | `< HoldThreshold` | 什么都不多出 |
| `Charging` | `< HoldThreshold + FullChargeTime` | 起手作废 |
| `Ready` | 其余 | 打出去 |

`FullChargeTime` 是**过了门槛之后**还要多久，不是从按下算起。总共要按住两者之和。
计时和起手动画是两件事：拳头按下那一刻就开始计时，起手要等那一拳到 Attack 条才开始播。

### 2. 起手和定住

- **什么时候开始播**：阶段到了 `Charging`，而且当前这一招能被接管（它的 Attack 条开了，或者什么都没在播），
  而且缓冲槽里没有别的按键在等（明确按的键优先）。
- **定住**：montage 播到 `VTG Charge Hold` 那一帧停住，不往后走。它是 branching point，所以就停在那一帧，
  不会晚一帧，标记之后的东西（拖尾、挥动声、伤害）一个都不会提前触发。
- **松手 Ready**：同一个 montage 从定住那一帧继续，这时才做突进、才响 `ChargeRelease`。
  如果 Ready 时还没播到定住点（锤子的起手比蓄满还长），直接一口气打完，不停。
- **松手没满**：montage 用它自己的 BlendOut 停掉，这一串结束。
- **起手期间被踢 / 闪避接管**：靠起手段的 Attack 条和 Dodge 条（从 0 到定住点后 0.01 秒）。
  定住点改了，这两根条要跟着拖。
- **蓄满前没机会播起手**（比如一直在踢）：松手时整招从头播，走缓冲，等 Attack 条，和普通按键一样。

### 3. 什么时候计时、什么时候清零

| 情况 | 拳头（`bChargeDuringRightAttack` 开） | 锤子（关） |
|---|---|---|
| 待机、走路 | 计时 | 计时 |
| 自己的左键攻击，还没到它的 Attack 条 | 计时 | **暂停**（不清零、不计时） |
| 自己的左键攻击，Attack 条已开 | 计时 | 计时 |
| 蓄力起手 / 定住 | 计时 | 计时 |
| 右键攻击在播（包括从起手踢出去） | 计时，踢完起手再来 | **清零** |
| 闪避、受击硬直、死亡、离开战斗、剧情锁、`Interrupt()` | 清零 | 清零 |
| 换武器（树变了） | 清零 | 清零 |

**清零不是暂停。** 被清零后如果还按着，等能计时了再从 0 开始——进度永远不会跨过一次闪避、一次受击，
或者锤子的一次踢。

### 4. 蓄力那一招是连招树里的一个普通 move

`Input = Charge`，在连招串里写成 `C`（`LC`、`LCRC`）。所以连招系统的一切都直接适用：

- **能从哪接进来**：别的 move 的 `Next` 里放不放 `C01`。删掉 = 那一招之后不会进起手，满蓄力松手会被丢掉。
- **后面能接什么**：`C01` 自己的 `Next`（现在是 `R01`：起手里踢出去也走这条）。
- **特例**：`Overrides` 的 `Inputs` 可以写 `C`，比如 `RRC` 换一个动画、或者 `bBlock` 禁掉。
- **窗口**：蓄力 montage 上的条，和任何招一样拖。

`C01` 没有接自己按键（Charge）的 Next，所以它**是终段**：`IsHeavyHit` 为真，敌人那边打断、
格挡失衡倍率、重拳音效、震屏全部按重击走。没有新的打击档位——这是定下来的。

### 5. 蓄力 montage 上有什么

和同武器的重击一样，外加两样：

| 轨道 | 是什么 | 从哪来 |
|---|---|---|
| `8 Charge Hold` | 定住的那一帧 | 新的，按动画里起手和出手之间最慢的一帧摆的 |
| `1 Buffer` ~ `4 Move` | 打完之后的四根条 | 按重击「离伤害结束多远」抄的 |
| `2 Attack` / `3 Dodge`（起手段） | 起手能被踢、被闪避接管 | 新的，0 到定住点后 0.01 秒 |
| `1`（`Notify_Damage_C`） | 伤害 | 抄重击的，摆在手最快的那段 |
| `5 Trail` | 拖尾，挂在 `hand_r` | 抄重击的；开始时间不早于定住点 + 0.03 秒 |
| `VTG Sound` | 挥动声 | 抄重击的（拳头 L03 有两个；锤子 H03 没有，所以蓄力锤也没有） |
| `6 Hit VFX` | 打中的特效 `NS_Hit_ChargedAttack`，代替平时的 `Sa_Hit2` | 新的 |
| `7 Interruptible` | 起手（含定住）和收招可被普通击打断，出手那一下不行 | 按重击的规矩 |

**规矩：起手段（定住点之前）不要放拖尾、声音、伤害**——定住的时候它们会一直挂着。

拳头的 montage 也加进了 `FistWind` 组件的 `PunchMontages`，所以和别的拳一样有指虎风。

### 6. 锤子动画的根运动

原动画 `ANM_Sa_Charged_Hammer_Attack_3Combo_1_Root1` 让她往前走 2.26 米，但位移在 `root_x` 上，根骨头没动。
直接用的话 montage 结束时会瞬间弹回原地。所以工具做了一份拷贝 `..._RM`：把 `root_x` 的水平位移挪到根骨头上，
开了 Root Motion，胶囊体跟着她走。**原动画没动过。** 动画重新导入时，删掉 `_RM` 和它的 montage 再跑 `-Apply`。

### 7. 伤害只有一份

`LeftCharged` 这一行只写 `BaseType = LeftHeavy`、`Damage x Base`、`Posture x Base`。
伤害、顿帧、失衡、范围四个数在资产加载、保存、编辑时自动从基准行抄过来再乘，**手填的会被覆盖**。
改 `LeftHeavy`，`LeftCharged` 跟着变。

**没有单独的破甲倍率**：外甲吃的是失衡（× 武器的 `ArmorPostureScale`），失衡 ×2 外甲就 ×2。
这是定下来的，见 [Posture.md](Posture.md) 和 [AbyssLeech.zh-CN.md](AbyssLeech.zh-CN.md)。

### 8. 反馈跟着阶段走

| 行 | 什么时候 | 现在是 |
|---|---|---|
| `ChargeStart` | 进入 `Charging` | 空 |
| `ChargeLoop` | 进入 `Charging` 开始，**蓄满或者蓄力结束**就停 | `NS_Charging` + `Charging_Cue` |
| `ChargeReady` | 进入 `Ready`（参考片里那一闪） | `NS_ChargeComplete` + `ChargeComplete` |
| `ChargeRelease` | 松手真的打出去 | 空（挥动声在 montage 上） |
| `ChargeImpact` | 打中每个敌人时，在命中点，叠在命中特效上 | 空（命中特效在 montage 的 `6 Hit VFX` 条） |

五个都是每把武器单独选的（连招树的 `Charge` 分组里），现在两把武器指向同一组行。
特效挂在 `spine_03_x` 上跟着走；位置不对改那一行的 `Socket` / `Offset`。

---

## 3. 菜谱

### 调蓄力时间
连招树 → `Charge` → `HoldThreshold` / `FullChargeTime`。不用编译。确认：生成表第 5 节那一行「蓄力」。

### 换蓄力姿势（定在哪一帧）
打开蓄力 montage，拖 `8 Charge Hold` 那个点。起手段的 `2 Attack` / `3 Dodge` 两根短条的结尾跟着拖到它后面一点。

### 调满蓄力多疼
连招树 → `AttackTypes` → `LeftCharged`（或 `HammerCharged`）→ 两个倍率。确认：生成表的攻击类型表「来源」列。

### 换蓄力动画
1. 做一个新 montage，放好 `VTG Charge Hold`、四根条、`Notify_Damage_C`、起手段的 Attack/Dodge 条。
2. 连招树 → `Moves` → `C01` → `Montage` 指过去。
3. 跑 RunAll，第 23 组全过。

### 某一招之后不许接蓄力
把 `C01` 从那一招的 `Next` 里删掉；或者加一个 `bBlock` 的 Override（只禁某一串）。`-Apply` 不会把它加回来。

### 给新武器开蓄力
1. 那把武器的连招树：`AttackTypes` 加一行，`BaseType` 指向它的左键重击，倍率 1 / 2。
2. 做蓄力 montage（见上面「换蓄力动画」）。
3. `Moves` 加 `C01`：`Input = Charge`，`AttackType` 指向第 1 步那行，`Next` 填 `R01`。
4. 其它 move 的 `Next` 加 `C01`，`Openers` 加 `C01`。
5. `Charge` 分组：开 `bEnabled`，选右键期间继续蓄还是清零，填两个时间和五个反馈。
6. 跑 RunAll。校验会提醒「开了蓄力但没有 Charge 的 opener」和「有 Charge 招但没开蓄力」。

---

## 4. 症状排查

| 症状 | 先查 |
|---|---|
| 按住完全不蓄 | `Combat` 组件的 `ChargeAction` 是不是 `IA_Fire`；那把武器的树 `Charge.bEnabled`；开 `bDebugLog` 看有没有 `charge` 行 |
| 按住了但不进起手 | 当前那一招 `Next` 里有没有 `C01`；`C01` 的 montage 有没有 `VTG Charge Hold`（没有就不进起手，只能松手整招播） |
| 起手不定住，一口气打完 | Ready 来得比定住点早是正常的（锤子）；否则查 `VTG Charge Hold` 在不在、是不是挂在 `C01` 用的那个 montage 上 |
| 定住时拖尾/声音挂着不走 | 那个 notify 放在了定住点之前，挪到后面 |
| 起手里闪不出来 | 起手段的 `3 Dodge` 短条要盖住定住点（结尾比它晚一点） |
| 锤子打完弹回原地 | `C01` 用的是不是 `_RM` 那份；`_RM` 动画的 Enable Root Motion 有没有勾 |
| 循环音效停不下来 | `ChargeLoop` 那行的音效得是能被停的（组件会淡出它）；确认没在别处另放一份 |
| 伤害不对 | 生成表攻击类型表的「来源」列；`BaseType` 拼写 |
