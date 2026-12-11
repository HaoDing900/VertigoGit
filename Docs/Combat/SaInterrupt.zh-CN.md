# Sa 被打断：哪些打击会停下她的攻击

**这份文档回答「敌人打到 Sa 的时候，她的攻击会不会被打断、为什么、在哪调」。**
代码在 `UVTGPlayerPresentationComponent`（受击）和 `UVTGInterruptibleNotify`（montage 上的窗口），
资产由 `-run=VTGInterrupt -Apply` 生成。数值（推多远、硬直多久、无敌多久）只看
`Registry.generated.md` 第 4 节「受击表」，这里不抄。

---

## 0. 30 秒版

- 每一下打到 Sa 的攻击都是**三档之一**：**轻击**、**普通击**、**重击**。档由**伤害类型**决定，不看伤害多少。
- **轻击**：掉血、相机轻轻一顿。**永远不打断**她。毒气、酸液、站在危险区里都是这档。
- **普通击**：掉血、被推开、硬直、短暂无敌，**打断她正在出的招**——但只在 montage 允许的时候（见第 2 节）。
- **重击**：**任何时候都打断**。她先转过来面对打她的东西，播大受击 `AM_Sa_HitReact_Heavy`，被推得更远，
  硬直更长，而且**这段时间连走都不能走**。
- **被打断以后**：那一招停掉，之前按下还没出的那一下也被丢掉；硬直结束前不能攻击、不能闪避。

**以前为什么能一直抡锤子**：渊蛭和人类敌人打出来的都是工具箱默认的伤害类型，而它在受击表里是**轻击**——
所以它们从来没打断过她。现在两者都是**普通击**。

---

## 1. 谁打出哪一档

| 来源 | 伤害类型 | 档 |
|---|---|---|
| 渊蛭的两招（抽击、范围攻击） | `BP_DamageType_Strike` | 普通击 |
| 人类敌人（AI kit 的出拳/出腿） | `BP_DamageType_Strike` | 普通击 |
| 水母蛋冲撞 | `DT_EggImpact` | 普通击 |
| 下水道 Boss 的酸液 | `BP_DamageType_Strike` | 普通击 |
| 毒气（含下水道 Boss 的毒气）、其它用工具箱默认伤害类型的东西 | `BP_DamageType_Default` / `BP_DamageType_Poison` | 轻击 |
| 下水道 Boss 的头槌 | `BP_DamageType_HeavyStrike` | 重击 |

两个新伤害类型在 `/Game/Blueprints/Combat/DamageTypes/`。完整、实时的对照表在 Registry 第 4 节。

**想让某个攻击变成普通击/重击**：把它的伤害类型换成 `BP_DamageType_Strike` / `BP_DamageType_HeavyStrike`。
工具箱的技能在相位表那一行的 `Damage → DamageType`；人类敌人是 `BP_CollisionComponent` 里
`Apply Point Damage` 的 `DamageTypeClass`。

**别直接把工具箱默认类型改成普通击。** 它被毒气、酸液、各种持续伤害共用，那样站在烟里也会一直被打断。

> 新的伤害类型必须是**蓝图**、而且继承 `BP_DamageType_Default`。纯 C++ 的伤害类型打在 Sa 身上是 0 血，还不报错
> （她的扣血图 Cast 失败会赋值 0）。然后到 `BP_Player_Sa` → `VTGPlayerPresentation` → Hit Table → `HitWeights` 里登记它是哪一档。

---

## 2. 什么时候能被打断：montage 上的 `VTG Interruptible`

每个攻击 montage 上有一条叫 **`7 Interruptible`** 的轨道，上面是 `VTG Interruptible` 窗口：

- **在窗口里**被普通击打到 → 被打断。
- **在窗口外**被普通击打到 → **硬吃**：照样掉血、出血、相机顿一下，但**不停招、不被推、不硬直、也不给无敌**
  （她没有无助，所以也不保护她）。
- **一个窗口都没有的 montage = 随时能被打断**。闪避、受击这些没放窗口的 montage 就是这样，和以前一样。
- **重击不看窗口**，轻击也不看（它本来就不打断）。

### 预设的窗口

工具给两棵连招树里每个 montage 都放了两段：

```
|---- 起手（可打断） ----|==== 出招（硬吃）====|---- 收招（可打断） ----|
0                    Hit VFX 条开始        Hit VFX 条结束             结尾
```

「出招」就是 montage 上 `6 Hit VFX` 那条的范围。意思是：**起手被打就停**（所以不能顶着打一直抡），
**已经砸下去的那一下会砸完**，**砸完收招的时候被打又会停**。拳头、踢腿、锤子都是这个规则；
拳头的出招只有零点几秒，所以实际上几乎总是能被打断。

现在每个 montage 的窗口位置跑 `-run=VTGInterrupt` 就能打印出来。

### 怎么改

在 montage 编辑器里直接拖 `7 Interruptible` 轨道上的条。可以拉长、缩短、删掉、再加。

- **只要 montage 上还有至少一个窗口，工具就不会再碰它**——你拖过的就是最终值。
- **想让某一招完全不能被打断（霸体）**：把它的窗口删到只剩一个极短的（比如 0.00–0.01），别全删——全删等于「随时能被打断」。
- **想让某一招随时能被打断**：全删掉，或者拉一条盖满整段。

---

## 3. 重击

- 她**先转身面对**打她的东西，然后播 `AM_Sa_HitReact_Heavy`（从 `Sa_Large_Hit_Inplace` 做的，在 DefaultSlot，所以一定会切掉她正在出的招）。
- 硬直时间是受击表 `HeavyHit` 那一行的 `Stun`。**动画会被拉伸/压缩到正好这么长**：原动画 2.6 秒，硬直设得比它短，动画就播得快一些。
  想让它按原速播，把 `Stun` 设成 2.6。
- 这一行的 `bLockMovement` 打勾 = 硬直期间**连移动输入也不认**。普通击不勾，所以被普通击打到还能挪脚，只是不能出招、不能闪避。
- 无敌时间（`Invincible`）比硬直多一点点，所以硬直里不会被一群敌人连着打。
- 在哪调：`BP_Player_Sa` → `VTGPlayerPresentation` → Combat|Hit Table → `HeavyHit`；动画在 Combat|Hit Reaction|Montages → `HitReactHeavy`。

- 重击还会放**眩晕画面**：画面一下去色、亮处发红暗处发青、灯有光晕、四周压暗、慢慢失焦带重影、镜头拉近一点并晃，`HeavyHit.Daze` 秒后（默认 1 秒，按参考片 `being hit heavy.mp4` 量的）一下恢复彩色。样子在 Combat|Hit Reaction|Daze → `DazeLook`（饱和度、高光色 HighlightTint、中间调色 MidtoneTint、暗部色 ShadowTint、暗部抬色 ShadowLift、光晕 Bloom、暗角、亮度、失焦、色散、动态模糊、拉近、晃动幅度/速度、淡入淡出）。实现是相机 modifier（`UVTGHitDazeModifier`），叠在相机最后，不用还原任何东西。控制台 `VTG.PreviewHeavyHit` 原地试一下（加 `shots` 存截图到 `Scripts/TrailPreview/daze`）。

**现在的重击：只有下水道 Boss 的头槌。** 想让别的招也是重击，把它的伤害类型换成 `BP_DamageType_HeavyStrike`。

---

## 4. 被打断时具体发生了什么（改代码前看）

按顺序：

1. 伤害进来，按伤害类型查出档（`ResolveHitWeight`，沿父类往上找登记）。
2. 普通击 + 当前 montage 有窗口 + 不在任何窗口里 → **硬吃**，到此为止。
3. 否则开无敌（这一档的 `Invincible`）。
4. 这一档有硬直（`Stun` > 0）的话：**停掉连招组件当前的动作，并丢掉缓存的按键**（`UVTGCombatComponent::Interrupt`）；
   `bLockMovement` 的话锁移动输入。
5. 推开、相机推近/震动、播受击动画（重击先转身、播大受击；其它按方向选前/后/左/右）。
6. 硬直期间连招组件把她当成「忙」：攻击和闪避都进不去，按键会排队，硬直一结束就出。

锁移动输入用的是控制器自己的计数器（过场也在用），所以**只拿一次、只还一次**；组件销毁时一定还。

---

## 5. 工具和测试

```
-run=VTGInterrupt            只读：受击表、人类敌人打出什么、每个攻击 montage 的出招范围和窗口
-run=VTGInterrupt -Apply     建两个伤害类型、登记、建大受击 montage、改人类敌人、给 montage 预设窗口（幂等，先备份）
-run=VTGInterrupt -Test      检查上面这些都对
-run=VTGAbyssLeech -Apply    渊蛭两招换成普通击（要先跑上面那个 -Apply）
```

备份在 `Scripts/Interrupt/Backup/`。

---

## 6. 还没在游戏里看过的

| 什么 | 要看什么 |
|---|---|
| **人类敌人现在会硬直 Sa** | 以前他们的拳头不推人也不硬直。现在每一下都推 + 硬直，人类那几场的节奏会变，可能需要回头调受击表 `NormalHit` 或敌人的出招频率 |
| **大受击的速度** | 2.6 秒的动画压进 1.5 秒，快了 1.7 倍。看着急就把 `HeavyHit.Stun` 往上调 |
| **大受击转身** | 转身是瞬间的（同一帧），没有过渡。看着跳就告诉我 |
| **下水道 Boss** | 毒气轻击、酸液普通击、头槌重击（`-run=VTGInterrupt -Apply` 写的，只改还在工具箱类型上的招）。相位表里头槌还有工具箱自己的击退力，可能和 `HeavyHit.Knockback` 叠加（没实测）：推得太远先调小那个 |
