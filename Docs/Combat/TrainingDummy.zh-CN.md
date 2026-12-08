# 练招木桩：能打、不会被锁定、打不死

**这份文档回答「怎么在场景里放一个能练招的东西」，以及为什么这件事需要改一次战斗系统。**
资产是 `/Game/ThirdPerson/Blueprints/BP_TrainingDummy`，逻辑全在 C++ 的 `AVTGTrainingDummy`。

---

## 0. 30 秒版

把 `BP_TrainingDummy` 拖进关卡就行，别的什么都不用接。

- **走近它 = 进战斗**。她会掏出武器 / 举起拳头，攻击键开始生效。
- **它永远不会被锁定**。按攻击不会把她拽过去对着木桩劈，她朝哪打就打哪。
- **它打不死**，也没有血条，没有任何需要重置的状态。
- 被打到会**往后晃一下**再站回来，所以你看得见这一下有没有打中。
- 打击感本身（顿帧、相机抖、打击音、命中特效）全部来自她自己那一下，木桩这边一点没加。

---

## 1. 它为什么不是「简化版敌人」

这三件事是战斗系统既有的事实，木桩的样子完全由它们决定。看懂这三条就知道为什么不能随便摆个带血的 actor。

### 非战斗状态下她根本不能攻击

攻击门禁读 `InCombat`，而 `InCombat` 来自那个 0.1 秒一次的敌人检查有没有找到东西。
所以**一个纯布景的木桩是打不了的**——在游戏同意「正在打架」之前，没有任何招可以练。

因此木桩是**被敌人用的那个查询找到的**：一个能受伤、碰撞体 object type 是 `Pawn` 的东西。
这同时也是让她掏武器、举拳头的那个条件。

### 「能被打」和「会被锁定」以前是同一个问题

`BP_Player_Sa` 的 `FindNearestEnemy` 跑的是 `UVTGCombatStatics::FindMeleeTargets`，
拿它返回的最近一个当 `CurrentTarget`，同时拿「有没有找到」当战斗开关。
**一个列表，两个用途**，所以任何能被打的东西自动就是她会转过去劈的东西。

拆开它是这次唯一的系统改动，见第 2 节。

### 没有 Health 属性 = 永远活着

`UVTGCombatStatics::IsAlive` 去找 `Health` / `MaxHealth`，两个都没有的 actor 一律算活着。
所以木桩**故意一点血都没有**——不是给一个很大的数字（那个终究会打完、终究要想办法补回去），
而是根本没有这个概念。没血条、不会死、练完不用重置。

---

## 2. 改了什么：`FindNearestEnemy` 的拆分

`UVTGCombatStatics::FilterLockOnTargets(Targets, bAnythingNearby)` 一个节点回答两件事：

| 输出 | 是什么 | 接到哪 |
|---|---|---|
| `ReturnValue` | 这些里面**可以锁定**的 | 挑 `CurrentTarget` 的那个 For Each |
| `bAnythingNearby` | 刚才**有没有找到东西**（不管能不能锁） | 「没有有效目标」那个 Return 的 `FoundTarget` |

于是：

| 旁边有什么 | `CurrentTarget` | `InCombat` |
|---|---|---|
| 真敌人 | 那个敌人 | 真 |
| 真敌人 + 木桩 | 那个敌人（木桩永远排在外面） | 真 |
| 只有木桩 | 空 | **真** |
| 什么都没有 | 空 | 假 |

「`InCombat` 为真但没有锁定目标」不是新状态——下水道整关都是这个状态，一直在跑。

**怎么标记「不可锁定」：actor tag `VTGNoLockOn`**（常量是 `UVTGCombatStatics::NoLockOnTag`）。
不需要类、不需要组件，所以你以后自己做个能打的木箱，只要在细节面板里加这个 tag 就行。
木桩是在构造函数里自己加上的，不用记。

---

## 3. 旋钮

全部在木桩的细节面板上（`Training Dummy` 分组）。

| 想改什么 | 改哪里 |
|---|---|
| 长什么样 | `Mesh` 的 Static Mesh。默认是引擎的圆柱。**mesh 不参与碰撞**，所以换外观永远不会改变能被打到的范围 |
| 换的 mesh 原点在脚底 | 把 `Mesh` 组件往下挪到 Z = -90（胶囊底部）。默认那个圆柱原点在中心，所以默认不用挪 |
| **离多近才算在打架** | `WakeRadius`（cm）。默认 750 = 和站在那儿的敌人完全一样。调小（比如 300）就是「走到跟前才算」，**这是把木桩放在走廊里而不让走廊变成战斗区的办法** |
| 被打晃多少 | `RecoilDegrees`（0 = 不晃）、`RecoilReferenceDamage`（拿满这个角度需要多少伤害）、`RecoilRecoverSeconds`（站回来要多久） |
| 练招时想看连段数 | `bShowHitsOnScreen`（默认关，因为它毕竟是个场景道具）。另外 `OnHit` 事件、`GetComboHits` / `GetComboDamage` / `GetTotalHits` 都能在蓝图里读 |
| 多久没打中算一段结束 | `ComboGapSeconds` |

> `WakeRadius` 之外它是**连带不能被打的**——「能打」和「算在打架」是同一个查询，这正是它的定义。
> 它照样会挡住她，所以远处的木桩看着还是个实心柱子。

---

## 4. 放的时候注意

- **木桩周围会变成战斗区域。** 她会掏武器、相机会切到战斗档（臂长 200）。这不是 bug，是它工作所必需的。
  不想让某条路径变成这样，就把 `WakeRadius` 调小，或者把木桩放远一点。
- 它不会加入失衡系统、不会有敌人血条、不会被 AI 并发控制器管——它身上一个那些组件都没有。
- 它不会被销毁，所以**不进存档**，也不需要 save id。
- 想自己从头做一个能打的东西：实现 `IVTGDamageable`（或者在蓝图里处理 Any/Point/Radial Damage）、
  碰撞 object type 设成 `Pawn`、别有 `Health` 属性、加上 `VTGNoLockOn` tag。四条就是全部。

---

## 5. 改完怎么验

```
-run=VTGTrainingDummy          # 只看 + 跑全部断言
-run=VTGTrainingDummy -Apply   # 拆 FindNearestEnemy、建 BP_TrainingDummy（会备份 BP_Player_Sa，重复跑无事发生）
-run=VTGCombo -Test            # 确认锁定/转身那几条没被拆坏
```

断言守的是**结构**：木桩出生就带 tag、它算「能被打」但不算「能被锁定」、近战查询找得到它（这才是她能
在旁边出招的原因）、它被排除在锁定列表外但仍然报告「附近有东西」、**旁边站着真敌人时锁定的还是敌人**、
空列表仍然不算打架、一下打中当帧就晃、连段会累加而停手超过 `ComboGapSeconds` 会重开一段、晃完会完全站回来、
`WakeRadius` 之外它会退出近战查询而走近又回来、`RecoilDegrees = 0` 时照样计数只是不动。
角度、时间、距离一律不断言——那是你的。
