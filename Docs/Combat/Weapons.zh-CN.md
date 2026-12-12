# 武器系统：加一把武器该动哪里

**这份文档回答「我想给 Sa 加一把近战武器 / 改一把已有的，该动哪里」。**
现在的数值（伤害、失衡、范围、窗口时间、连招清单）看 [Registry.generated.md](Registry.generated.md) 的「连招树」一节，那是从资产实时生成的。
连招树本身怎么配、三层（按键 / 逻辑动作 / 实际动画）怎么分，看 [Combo.zh-CN.md](Combo.zh-CN.md)。
**武器怎么从手上烧掉、怎么烧回来、非战斗时挂在背上哪里**（踢的时候、按 E 的时候、打完架的时候）看 [WeaponDissolve.zh-CN.md](WeaponDissolve.zh-CN.md)。
这里不写数字。

---

## 0. 30 秒版

```
拾取 ──► EquipMeleeWeapon(类型) ──► CurrentMeleeWeapon 变了
                                     │
                                     ├─► 组件看见变化，把这把武器记进 OwnedMeleeMask（= 她拥有它）
                                     ├─► GetActiveTree() 换成 WeaponTrees[类型]
                                     └─► ActionHUD 左下角转轮多出一行

E ──► 轮换到下一把「拥有」的武器（绕回拳头）
进新关卡 ──► ResetLoadout()：只剩拳头
读档 ──► 两个变量按存档恢复，不重置
```

一把武器 = **一个 `E_MeleeType` 枚举项** + **一棵连招树** + **`WeaponTrees` 里一行** + **蓝图 `WeaponDataMap` 里一行（mesh）**。别的都不用碰。

---

## 1. 「拥有」和「拿着」是两件事

这是整套武器逻辑唯一的结构性决定，值得先看懂，后面所有行为都从它推出来：

| 事实 | 存在哪 | 谁写 |
|---|---|---|
| **现在手上拿着什么** | 蓝图变量 `CurrentMeleeWeapon`（`E_MeleeType`） | 蓝图的 `EquipMeleeWeapon` 事件 |
| **这一关捡到过什么** | 蓝图变量 `OwnedMeleeMask`（int，一位一个枚举值） | `UVTGCombatComponent`，看见装备变化就记 |

**为什么必须分开**：过场动画的剧情锁（`UVTGStoryCombatLock`）会把 `CurrentMeleeWeapon` 设回拳头，而且**不负责放回去**（它的规矩是「永不复活、永不重新装备、永不强制进战斗」）。所以「手上是拳头」不能用来判断「她没有锤子」——否则过一段过场动画锤子就永久消失了。

由此推出的几条行为，都不用额外接线：

- **捡起 = 装备**。`BP_Hammer` 的拾取图只要调 `EquipMeleeWeapon`，组件下一帧就看见，自动记进 `OwnedMeleeMask`。没有第二条获得武器的路径，也没有「捡了但不装备」这种状态。
- **过场结束**，剧情锁只在「她拥有那把武器」且「现在手上是空的」时才把它还回去（存在 `UVTGCombatPresentation::StoryLockPreviousWeapon`）。
- **E 的可见性**：转轮和 E 键都看 `GetOwnedWeapons()`，不看手上拿着什么。

C++ 这一侧的入口都在 `UVTGCombatComponent`（`Combat|Weapon` 分类，蓝图可调）：

| 函数 | 做什么 |
|---|---|
| `RequestWeaponCycle()` | E 键：轮换到下一把拥有的武器，绕回拳头 |
| `GetEquippedWeapon()` | 手上的 `E_MeleeType` 值（0 = 拳头） |
| `GetOwnedWeapons()` | 拥有的全部值，从小到大，永远含 0 |
| `IsWeaponOwned(值)` | 拥有判断 |
| `GrantWeapon(值)` | 只记「拥有」，不装备。装备已经会记，所以拾取不需要调它 |
| `ResetLoadout()` | 只剩拳头，什么都不拥有 |

---

## 2. 武器属于关卡：没收是默认行为

Sa **每关都是空手进场**。锤子是「路上遇到后捡起来」的武器，关卡结束默认没收。

这件事只实现在一个地方：`AVTGLevelManagerBase::FireLevelReady()` 在跑 Hard Initiate 之前，**如果不是读档进来的**，就对玩家调一次 `ResetMeleeLoadout`。

- **全新进图**（换关、重开、New Game）→ 清空，空手。
- **读档进图** → 一个字都不动。`CurrentMeleeWeapon` 和 `OwnedMeleeMask` 都带 `SaveGame` 标记，跟别的存档变量一样恢复，所以「捡了锤子后存档」读回来锤子还在手上。

这是故意不放在每张图的 BPLM 里的：放在 BPLM 就意味着 14 个蓝图都要记得接一下，漏一个那张图就会带着上一关的锤子进场。参考 [CombatLevelNote](../CombatLevelNote.md) 的「关卡初始化别放 `OnStageBegin`」。

**某一关要让她带着锤子开场**怎么办：那一关的 BPLM 在 Hard Initiate 里调一次 `EquipMeleeWeapon`。重置发生在 Hard Initiate **之前**，所以这样写不会被清掉。

**「拥有并装备着」和「手上看得见」是两件事。** 没在打架的时候武器会从手上烧掉、在背上烧出来（挂 `spine_03_x`），但 `CurrentMeleeWeapon` 一点没变——下次遇敌同一把会回到手上，不用重捡也不用按 E。所以查武器状态要看变量，别看她手里有没有东西。她的**姿势**也只看「武器在不在手上」，不看「有没有武器」。见 [WeaponDissolve.zh-CN.md](WeaponDissolve.zh-CN.md) 第 5 节。

---

## 3. E 键：什么时候能换

E 绑在 `IA_SwitchWeapon` 上（组件的 `SwitchWeaponAction`，和右键一样由 C++ 直接绑）。

能换的条件，和「能不能出拳」完全同一道门（`AcceptsInput`）：

- 不在战斗里（`InCombat` 为假）**不能换**——不打架就不掏武器。
- 过场动画锁输入时不能换。和 input 一起锁，过场里本来就不该有输入。
- 死了、被隐藏、不能攻击时不能换。
- **拥有的武器少于两把**时，E 什么都不做：没有 montage、没有声音，正在打的连段也不受影响。

**正在出招时按 E**：不会立刻换，而是等这一招的 `Attack` 条开——也就是「另一个攻击本来也能接管」的那一刻——再换，然后像推摇杆一样把动作交还给移动。所以换武器**永远不会砍断一次命中**，也**永远不会跳过一个攻击本来跳不过的后摇**。

**轮到换的那一刻，还要再等一下**：先广播 `OnWeaponWillChange`，等 `WeaponSwitchDelay` 过去，才真的装备——这段时间旧武器正在烧掉。手上空的时候这个等待是 0。详见 [WeaponDissolve.zh-CN.md](WeaponDissolve.zh-CN.md) 第 4 节，那里也写了这段时间里能做什么（能闪避、不能攻击、缓冲里的拳留着）。

**E 不占输入缓冲槽**。缓冲只有一格、后来的覆盖先来的；如果 E 和攻击共用那一格，`L → E` 会把排在后面的那拳吃掉（反过来也一样）。所以切换请求单独存一个 `bSwitchPending`，而且 Tick 里**先处理它，再看缓冲**——`L, E, L` 的意思是「换武器，**并且**保留这一拳」，换完播的是新武器的起手招，不是旧武器的下一招。这也是为什么不需要任何输入优先级系统。

---

## 4. 加一把新武器：清单

按顺序做，每一步都只动一处：

1. **`E_MeleeType` 加一项**。`WeaponTrees` 是按枚举项的**显示名**索引的（`"SmolHammer"` → 锤子树），所以显示名就是那把武器的键。
2. **蓝图 `WeaponDataMap` 加一行**：那把武器的 static mesh。装备时蓝图自己拿这一行去换手上的 mesh；C++ 不管 mesh。
3. **给那个 mesh 加 `Head` socket**（见下一节）。
4. **做一棵连招树**，命名 `DA_ComboTree_<武器>`，放在那套动画旁边。怎么配看 [Combo.zh-CN.md](Combo.zh-CN.md)。
5. **`WeaponTrees` 加一行**：显示名 → 那棵树。
6. **拾取物**调 `EquipMeleeWeapon`。拥有、转轮、E 轮换全部自动跟上。

**第 2 步还有一个隐含要求**：那个 mesh 的材质最好和锤子一样从 `M_000ObjectMaterial` 派生（参数名 `BaseColor` / `Nrm` / `Metallic` / `Roughness`）。溶解是按**参数名**把武器自己的贴图搬进溶解材质的，名字对不上的话它烧起来会变成一块灰白默认表面——功能正常，只是不像它自己。见 [WeaponDissolve.zh-CN.md](WeaponDissolve.zh-CN.md) 第 6 节。

生成表靠类型发现连招树，不靠名单，所以第 4 步做完它自己就出现在 [Registry.generated.md](Registry.generated.md) 里了。

### 每关的锤子 mesh 不同

每一关的锤子长得不一样（mesh 不同），由那张图的 BPLM 单独设置。因此**命中位置不能写在骨骼上**：

`UVTGHitEffectNotify::StrikePoint()` 找一个 socket 的顺序是**先角色骨架，再她身上任何一个可见的 mesh 组件**。于是：

- 锤子的命中中心写 `Head`，运行时解析到**当前这把锤子自己的 mesh** 上的 `Head` socket。换 mesh 不用改任何数，只要新 mesh 也有 `Head`。
- 收起来的武器 mesh 是隐藏的，所以它的 socket 永远不会被误用。
- `-run=VTGCombo -Apply` 会给 `WeaponDataMap` 里每个 static mesh 自动补一个 `Head`：沿最长轴采样顶点，取更粗的那一端。**已经有 `Head` 的 mesh 永不覆盖**，所以手动摆过的位置是最终值。

---

## 5. 一招「能打到什么」分三处

每个数只有一个来源。生成表每张移动表上方也重复了这段，改数的时候不用翻这里：

| 要改什么 | 改哪里 | 粒度 |
|---|---|---|
| **威力**：伤害、顿帧、失衡、**范围 cm** | 连招树的 `AttackTypes` 表 | 每种攻击类型 |
| **时机**：Buffer / Attack / Dodge / Move 窗口 | montage 上的 notify 条 | 每个 montage |
| **命中中心**：从哪个关节量 | montage 上 `6 Hit VFX` 条的 `Socket` | 每个 montage |

- **范围**写 0 = 这招还没调过范围，沿用蓝图 `FindMeleeTargets` 原本的半径。一招从没调过，它的打击距离就和以前一模一样。范围走的是 `UVTGCombatStatics::GetAttackRadius(攻击者, 兜底值)`，已经接进 `FindMeleeTargets` 的 Radius 引脚，旧的来源挪到了 `Fallback`。
- **范围不随连段递减**。重复递减打的是伤害，不是距离——「打远一点」不是奖励，所以重复同一个圈不会让她的手变短。
- 命中中心留空 = 目标胸口（旧行为）。锤子三招全部是 `Head`，踢是 `foot_r` / `foot_l`。
- 拖尾（`5 Trail`）和命中特效（`6 Hit VFX`）的 socket 是**分开的**：拖尾跟手（`hand_l` / `hand_r`），命中算在锤头。

---

## 6. 转轮（左下角）

在 `UVTGActionHUD` 里用 C++ 搭的，不是单独的 WBP：

- 位置：屏幕左下角，`FAnchors(0, 1)`，整块 560×230（1080p 下）。
- 从后往前：水银弯月底图 `CombatUI_WeaponRotation`（200×200）→ 手上那把的武器图（150×150，在弯月里）→ 字。
- 手上那把：大字（SemiBold 28，暖白），前面一个带框的 ◆；带着的其他武器在下面小一号（20，微微发青的灰），按枚举顺序。字都有柔和的投影。
- **显示名和武器图在 `WBP_Action` 的 Class Defaults → Weapon Dial → 武器外观 Weapons**。键是 `E_MeleeType` 的显示名（`Fist`、`SmolHammer`），和战斗组件 `WeaponTrees` 用同一个键——**所以不要改枚举的显示名**（锤子连招会找不到），想换显示的字就改这里的 Name。默认：SmolHammer 显示成 Hammer。新武器 = 这里加一行。底图在同一组的 武器盘底图 Wheel。
- 所有位置、字号、颜色在 `VTGActionHUD.cpp` 的 `VTGWeaponDial` 命名空间。
- 测试：控制台 `VTG.GiveWeapon 1` 直接给锤子（不装备）。
- 换武器的按键**不在转轮上**，在右下角按键列的 Switch 一行（见下）。转轮上原来那行 `"{按键}  switch"` 已经折叠掉了，免得两处都写。
- **拥有不到两把时整块折叠**，不占地方。
- 建在 ActionHUD 内部是故意的：剧情锁折叠 HUD 时转轮跟着一起消失，不需要额外一条规则。

原来记锤子后摇的那个圆形进度条**已经删掉**（没有意义：后摇什么时候结束已经由 montage 的条决定，而且玩家不看它）。相关的 `VTGRecoveryHUD` commandlet 和 `HammerRecoveryBar` 文档一并删了。

### 6.1 右下角按键列

从下往上：Punch（LMB）、Kick（RMB）、Dodge（Space）、Switch（E）。

- Punch、Dodge 是 `WBP_Action` 里本来就有的控件；Kick、Switch 是 `UVTGActionHUD::EnsureKeyRows` 照 Punch 那一行的样子用 C++ 搭的，位置由 `PlaceKeyRow` 统一排（间距 54，往右下角靠）。
- 字比蓝图设的小两号（22→18，`LabelShrink`）；按键图标高 60（`KeyIconHeight`，贴图自带很多透明边，60 画出来的鼠标大约 36 高），靠左贴着字。数值都在 `VTGActionHUD.cpp` 的 `VTGKeyColumn`。
- Switch 跟转轮同一条规则：拥有不到两把就折叠，它在最上面，所以折叠了不留空。
- 按键和图标都从实际映射读（`RefreshHints`）。Kick 和 Switch 的 Input Action 留空时，用 Sa 身上战斗组件的 `RightAttackAction` / `SwitchWeaponAction`。
- 蓄力（按住 LMB）和冲刺（Shift）**故意不放**：蓄力和拳同一个键，常驻会让人以为是另一个按钮，交给教程讲；冲刺打架时用不上。

---

## 7. 锤子的几个现状

- **R（右键）沿用空手的踢**。锤子只是替换拳头，没有锤子专属的 R。两棵树都有 `RightLight` / `RightHeavy` 两行、各自一份——这是生成表里唯一会出现「同名攻击类型出现两次」的地方，**不是重复定义**，一棵树一份，可以分别调。
- **拿着锤子踢，踢的就是空手那一脚**，全身动画。暂时不做「只从 spine02 以下接管」的分层。**踢的时候锤子会烧掉**，整段踢期间都不在手上，重新挥锤或者这一串打完才烧回来——所以那一脚看上去就是干净的空手动作。见 [WeaponDissolve.zh-CN.md](WeaponDissolve.zh-CN.md)。
- **挥锤子的风声和特效全部拿掉了**。`UVTGFistWindComponent` 现在只管拳和脚，而且**只看 montage 在不在 `PunchMontages` 里，不看手上拿着什么**——否则「拿着锤子踢的那一脚」会悄悄少掉风声，同一个动作两种表现。锤子挥动产生的一切都跟着它自己 montage 上的条走。
- **闪避暂时跟随空手闪避**。
- 剧情锁停武器 montage 时，走的是 `DefaultTree` + `WeaponTrees` 里所有 move 的 montage，不再依赖蓝图那份 `ComboMontages` 列表。

---

## 8. 改完怎么验

```
-run=VTGCombo -Inspect        # 只看，什么都不改
-run=VTGCombo -Apply          # 补缺（幂等、只增不改已调过的值）
-run=VTGCombo -Test           # 全部断言，含武器切换 9 条
-run=VTGCombo -Resolve=LELL   # 查一串输入解析成什么
-run=VTGWeaponDissolve        # 烧掉/烧回来那一套的断言
-run=VTGCombatRegistry        # 重新生成 Registry.generated.md
-run=VTGBalance               # 重新生成 Balance.generated.md
```

`-Apply` 是**只增不改**的：已经有的 socket、已经调过的伤害和 notify 位置一律不动。所以改完数值再跑一遍是安全的。
