# 连招系统：怎么用、怎么改、怎么往下长

**这份文档回答「我想做 X，该动哪里」。**
现在的数值和连招清单看 [Registry.generated.md](Registry.generated.md) 第 5 节，那是从资产实时生成的。
「为什么是这样」看 [Decisions.zh-CN.md](Decisions.zh-CN.md) 第七、九、十节。这里不写数字，也不讲来由。
**换武器那一侧**（加一把武器、E 轮换、每关没收、命中中心挂在武器上）看 [Weapons.zh-CN.md](Weapons.zh-CN.md)。
**按住 LMB 蓄力**（连招串里的 `C`、`C01`、派生攻击类型）看 [Charge.zh-CN.md](Charge.zh-CN.md)。

---

## 0. 30 秒版

```
按键 ──► 解析器（连招配置资产）──► 播放 montage ──► montage 上的条决定「什么时候」
          特例 Override > 默认 Next > 不接
```

- **接什么**，改资产 `DA_ComboTree_Unarmed`。
- **什么时候能接**，拖 montage 上的条。
- **打多疼**，改资产里的攻击类型表 `AttackTypes`。
- **现在是什么样**，看生成表第 5 节。
- **改完**，关掉编辑器，双击 `Scripts/Combo/RunAll.bat`。

三层互不干扰：**按键序列**、**逻辑动作**（决定后面能接什么）、**实际播放的动画**（决定伤害、拖尾、特效和条）。
换动画不会改变后面怎么接；改后面怎么接也不会换掉动画。

---

## 1. 东西在哪

| 东西 | 在哪 | 什么时候碰它 |
|---|---|---|
| **连招配置**（唯一来源） | `Content/Characters/Sa/Anm/Combat/DA_ComboTree_Unarmed`；锤子用 `Content/Characters/Sa/Anm/Sa_Hammer/DA_ComboTree_Hammer` | 改连招、伤害、特例、递减，**几乎所有事** |
| 招式动画 | 每个 move 的 `Montage` 指向的资产（L 在 `FistFight/`，R 在 `Kick/KickCombo/`） | 调时机、换特效 |
| montage 上的条 | 轨道 `1 Buffer` `2 Attack` `3 Dodge` `4 Move` `5 Trail` `6 Hit VFX`，外加工具箱的 `Notify_Damage` | 调手感 |
| 解析器 | `Source/Vertigo/.../VTGComboTree` 的 `Resolve` | 一般不碰 |
| 输入、缓冲、窗口判定 | `VTGCombatComponent`（`BP_Player_Sa` 上名为 `Combat` 的组件） | 一般不碰；排查时打开 `bDebugLog` |
| 蓝图接口 | `BP_Player_Sa`：`IA_Fire` → `RequestCombatAction`；组件按名字调用 `DodgeSystem` / `DealPunchDmg` / `FindNearestEnemy` / `ResetCombo`；`DealPunchDmg` 读 `GetAttackDamage` / `GetAttackHitStop` / `GetAttackCenter` | **别改这几个函数的名字** |
| 连招清单 | 生成表第 5 节；任意长度：`-run=VTGCombo -Resolve=LLLRRLLL` | 查「这串按键会出什么」 |
| 工具 | `VTGComboCommandlet`：`-Inspect` 只读，`-Apply` 补缺的条和数据，`-Test` 回归 | 跑 RunAll 时自动调用 |
| 回归测试 | `VTGComboTests.cpp`，编号 01–23（23 = 蓄力） | 加新规则时顺手加一条 |

**montage 上每根条管什么**（条的位置就是手感，不用编译）：

| 轨道 | 条 | 开着的时候 |
|---|---|---|
| `1 Buffer` | 预输入 | 按下的键先记住，等它需要的那根条一开就执行 |
| `2 Attack` | 攻击接管 | 下一招可以开始。**接哪一招**由连招配置决定，这根条只管**什么时候** |
| `3 Dodge` | 闪避接管 | 闪避可以打断这一招。在闪避 montage 上，它的开头同时是再闪避锁（规则 5） |
| `4 Move` | 恢复移动 | 一推摇杆就收招，交还移动 |
| `5 Trail` | 拖尾 | 挂在出招的手或脚上。每次出招都有，打没打中都一样 |
| `6 Hit VFX` | 命中特效 | 命中那一刻条开着，才在目标身上离出招关节最近的点播特效 |
| （工具箱） | `Notify_Damage` | 伤害判定的时机，组件在这一刻调用 `DealPunchDmg` |

---

## 2. 菜谱

每条最后一步都是「怎么确认改好了」。改资产不用编译，但要跑一次 RunAll 才会刷新清单。

### 改默认接法
1. 打开 `DA_ComboTree_Unarmed` → `Moves` → 那一招 → `Next`。
2. 写上按某个键时接哪一招的 Id。**同一个键只认第一条**；删掉某个键 = 这个键接不上，这一招播完后摇。
3. 确认：生成表第 5 节的清单里，「可接」那一列变了。

### 只换某一段的动画（例：LRL 第三下播 L2 的动画）
1. `Overrides` 加一行：`Inputs` 填 `LRL`，`Montage` 选 L2 的 montage，其他留空。
2. 确认：清单里 `LRL` 那一行的「实际动画」带 `*`，「逻辑动作」不变。其他行不受影响。

### 让某一下改算另一招
1. 在同一行 Override 里填 `Move`。
2. **借了终段（L3 / R2）动画的，`Move` 也要填一个终段**，不然这一下能像轻招一样被取消。校验会用 💡 提醒你。
3. 确认：清单里这一行之后的「可接」变了。

### 禁止某个连段
1. `Overrides` 加一行，填上 `Inputs`，勾 `bBlock`。
2. 确认：清单里这一行和以它开头的所有行都消失了。

### 加一个派生招（新动画）
1. 做好 montage，按下面「新动画第一次接进来」把条补齐。
2. `Overrides` 加一行：`Inputs`、`Montage`（新动画）、`AttackType`（新动画不属于任何 move 时**必填**）。需要的话再填 `Move`。
3. 确认：清单里出现 `*`；生成表没有 ⚠️。

### 调伤害和顿帧
1. `AttackTypes` 表里改那一行；或者新建一行，再把某个 move 的 `AttackType` 指向它。
2. **伤害跟着动画走**：哪个 move 拥有这个 montage，就用那个 move 的类型，被特例借去用也一样。
3. 确认：生成表第 5 节的攻击类型表。

### 调接招时机
1. 打开那一招的 montage，拖 `1`–`4` 轨道上条的两端，保存。
2. 不用改资产，也不用编译。确认：跑 RunAll，测试 01–13 全部通过。

### 换拖尾 / 命中特效
- 拖尾：`5 Trail` 轨道的条，拖两端改时机，`Socket Name` 换关节，`Template` 换特效。
- 命中特效：`6 Hit VFX` 轨道的条，`System` 换特效，`Offset` / `Scale` 调位置和大小，`Socket` 换出招关节（判定中心也以它为准）。
- 确认：在 montage 编辑器里预览就能看到拖尾；命中特效要打中目标才出现。

### 新动画第一次接进来
一个能用的攻击 montage 需要这些：
- `Notify_Damage`：伤害时机。
- 四根 `VTG Action Window`：Buffer、Attack、Dodge、Move。
- `5 Trail`：引擎自带的 `Timed Niagara Effect`。
- `6 Hit VFX`：`VTG Hit Effect`。

最省事的做法：在 `VTGComboCommandlet.cpp` 的 `UnarmedMoves()` 里加一行规格，跑 RunAll，`-Apply` 会自动补齐所有条，出招关节也会自动算。
手工做也可以：从现有的同类 montage 照着摆。**`-Apply` 只补缺的条，不会动你拖过的。**

### 加一种武器
1. 新建一个连招配置资产（复制 `DA_ComboTree_Hammer` 最快）。
2. `BP_Player_Sa` → `Combat` 组件 → `WeaponTrees` 加一行，键是 `E_MeleeType` 的显示名。
3. 确认：拿着这把武器时按键，出的是新资产里的招。

---

## 3. 想加新东西？

| 将来想要 | 动哪层 | 难度 |
|---|---|---|
| 新的派生招、换动画、禁止连段 | 只改数据 | 🟢 自己改 |
| 新的攻击类型（比如「左键中击」） | 只改数据 | 🟢 |
| 新武器 | 新建资产 + 组件里加一行 | 🟢 |
| 调整重复递减（圈数、倍率、开关） | 只改数据 | 🟢 |
| 第三个攻击键（特殊攻击） | 代码：`EVTGAttackInput` 加一项、组件绑定输入、`Inputs` 支持第三个字母、清单生成器 | 🟡 让 Claude 改 |
| 带闪避的连招（闪避后接派生招） | 代码：闪避现在会**清空**连段记录；要让闪避也记进序列（比如记成 `D`） | 🟡 |
| 重复惩罚改成掉招 | 代码：圈数已经算好了（`GetCurrentLap`），改「罚什么」就行 | 🟡 |
| 每一招单独的判定半径 | 蓝图：`FindMeleeTargets` 的半径现在只按武器区分 | 🟡 |
| 蓄力、按住、长按 | 新机制，不属于连招系统 | 🔴 先讨论 |

🔴 的那一类，先想清楚它和「一次按键 = 往前走一步」这个模型冲不冲突，再决定做在哪里。

---

## 4. 规则（每条只写一次）

1. **判定顺序**：和当前序列完全一样的特例 → 默认 `Next` → 不接管。特例**从连段开头**匹配，同一序列只能有一条启用（冲突会报错）。
2. **什么时候能接**：没在做动作就直接开始；需要的那根条开着就立刻接管；Buffer 条开着就先记住（只记一个，新的覆盖旧的）；都不满足就丢掉。
3. **终段**：没有自己键的 `Next` 的那一招就是终段。用自己的键按它会**直接丢掉**，不进缓冲，也挤不掉已经缓冲的另一个键。
4. **连段什么时候清零**：回到待机、移动取消、闪避、受击、死亡、剧情锁。
5. **再闪避锁**：闪避开始后，直到**这个闪避自己的** Dodge 条开头，都不接受下一次闪避；被取消掉也不会提前解锁。只锁闪避，不锁攻击。
6. **圈**：这一套里一直在重复的那段按法，至少两下。同一个圈转满 `FreeLaps` 圈之后，伤害和顿帧开始递减。同一个键连按不算圈。
7. **伤害跟动画，走向跟逻辑**：伤害、顿帧、判定中心、拖尾、命中特效都来自实际播放的 montage；后面能接什么，来自逻辑动作。
8. **闪避从中间开始播**：每个闪避一开始就跳到 `VTGCombat` 组件（`BP_Player_Sa` 上）的 `Dodge Start Time`（montage 时间轴上的秒数），前面那几帧不播。**资产不改**：notify 都在原位，被跳过的那段里的一次性 notify（衣服声）跳的时候照样补播；跨过起点的条（无敌帧等）照常开始。再闪避锁从起点算。填 0 = 从头播。

为什么这样定：[Decisions 第十节](Decisions.zh-CN.md#十连招-v3override攻击类型重复递减)。窗口为什么读时间轴、不读回调：[CombatLevelNote 规矩 15](../CombatLevelNote.md#15-窗口是查时间轴不是攒回调)。

---

## 5. 症状 → 原因

| 症状 | 按顺序查 |
|---|---|
| 按了没反应 | ① 这一下是不是终段的同键（规则 3） ② 那一刻 `2 Attack` 条开了吗 ③ 有特例 `bBlock` 吗 ④ 清单里有这一行吗 ⑤ 组件打开 `bDebugLog`，Output Log 里搜 `VTGCombo` |
| 出了别的招 | 清单里这一行带 `*` 吗（被特例改了）；`Next` 的顺序（同一个键只认第一条） |
| 出招太晚 / 太早 | 拖 `1 Buffer` 和 `2 Attack`。不在资产里 |
| 伤害不对 | 实际播的是哪个 montage → 哪个 move 拥有它 → 那个 move 的 `AttackType` → 有没有递减（清单的「重复」列） |
| 拖尾没出 / 出错地方 | `5 Trail` 条在不在、`Socket Name` 对不对 |
| 命中特效没出 | 真的打中了吗；命中那一刻 `6 Hit VFX` 条开着吗 |
| 打完卡在攻击状态 | 不该发生，测试 09 和 10 专门盯着。真遇到了，打开 `bDebugLog` 复现，把日志交给 Claude |
| 生成表里有 ⚠️ | 配置错了（名字写错、特例冲突），按提示改 |
| 生成表里有 💡 | 能用但可能不是你想要的（比如轻招穿了终段的动画） |

---

## 6. 改完必做

1. **关掉编辑器**（开着会编译失败，资产也存不进去）。
2. 双击 `Scripts/Combo/RunAll.bat`，等它结束（几分钟）。
3. 打开 `Saved/VTGCombo/RunAll.log`，看这三行：
   - `COMBO TEST failures=0`
   - `EGG TEST failures=0`
   - `STAGE1 TEST failures=0`

   `egg exit=1` 是已知的噪音：测试环境没有玩家，镜头那段会报 CreateWidget 错误，不影响结果。
4. 看生成表第 5 节：清单对不对，有没有 ⚠️。
5. 改了规格想**按规格重建**连招资产，用 `RunAll_ResetTrees.bat`。**会覆盖你在资产里手改的内容。**
