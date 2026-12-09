# 战斗：做过的判断与没走的路

**这份文档回答「这件事为什么是现在这样」和「这条路为什么没走」。**

它是从 `CombatPolish3~8` / `CombatStage1/2/34` 十份按日期写的工作日志里合并出来的 ——
那些日志里 90% 的内容是「这个数从 A 改成了 B」，而那件事现在由
[Registry.generated.md](Registry.generated.md) 加 git 记录（见
[CombatLevelNote 写文档的公约](../CombatLevelNote.md#写文档的公约)）。
留下来的是**不可再生的部分**：当时发现了什么、为什么选了这条、以及**哪些路试过/查过之后放弃了**。

**数值一个都不写。** 想知道现在是多少，查注册表。

---

## 一、为什么是这个结构

### 再闪避锁：从「开始的时刻」量，长度画在 montage 上

`IsDodging?` 不能用：被打断的 montage 会在接替它的那段闪避中间发 `OnInterrupted` / `NotifyEnd`，
把状态从新闪避脚下清掉，连打就能让无敌帧首尾相接。所以锁只记一个时刻：
**闪避开始的时间 + 它的 Dodge 条开头（按播放速率换算）**。过期的回调改不了它。

为什么不是「当前 montage 上 Dodge 条开没开」：闪避被移动取消后人就空闲了，空闲时什么都不挡，
「闪避 → 推摇杆 → 闪避」照样能无限接。为什么不是一个全局秒数（原来的 `DodgeCommitSeconds`）：
每个闪避动画长短不一，而且数字该和动画放在一起拖。初版的 Dodge 条开在无敌帧结束处，正好允许首尾相接，
现在默认放在 montage 的 75%。锁只管闪避，所以「闪避 → 攻击 → …」的组合不受限。

### 攻击位移用带 sweep 的 `SetActorLocation`

`ExcuteCombo` 期间是 `MOVE_None`，CharacterMovement 不工作，
所以 root motion / 速度那两条路都是死的。但 sweep 照样会被墙和箱子挡住。
曲线是 ease-out（`1-(1-t)²`），头几帧吃掉大部分距离 —— 读起来是「冲」而不是「滑」。

位移目标取玩家自己的 `CurrentTarget`，也就是上一步 `FindNearestEnemy` 刚写进去、
`Set Actor Rotation` 刚转向的那个 —— **所以朝向和位移不可能打架**。

没有目标时**不位移**（对着空气冲两米多看起来像滑步）。

### 「这一下有多重」只有一个来源

`PlayMeleeHitFeedback` 本来就知道这一下的顿帧时长（按 ComboIndex 取），
现在用它当唯一的轻重来源：震屏强度和 FOV 推进都由它映射出来。
**攻击图不需要再多说一次「这一下是重击」。**

### 相机效果一律是「临时偏移」

开始时记下相机当时的值，结束时**原样还回去**，所以和既有相机系统
（`Action Cam_Target Arm Length`、过场相机、`ToggleCombatMode`）不冲突。
战斗相机的**距离接管在每帧最前面跑**，受击/冲刺的推近在它之后、在它给出的距离上再减 ——
**两者不会抢同一个值**。

### 拖尾用 Niagara，不复制骨骼（2026-12 改）

参考片的残影是角色骨骼姿势的复制，最初也照做了（一池 `UPoseableMeshComponent`）。
但每个分身都要把整个角色再蒙皮画一遍，是战斗里最贵的一项，**已经整段删掉**。
现在两处都改播 `DT_CombatStateCues` 里的一行 Niagara 拖尾：

- **完美闪避**：`PerfectDodgeTrail`（加上头顶的 `PerfectDodgeFlash` 和全息 overlay）。普通闪避什么都没有，
  所以**看到这套 ＝ 这一次踩中了完美闪避窗口**，它自己就是一个 tell。
- **攻击突进**：`AttackLungeTrail`，**现在是空的**。它一开始借用了闪避那个特效，结果每次出招都留下闪避的拖影 ——
  上面那个「看到这套＝踩中了完美闪避」的 tell 被摊薄成了常态。招式自己的拖尾在 montage 的 `5 Trail` 条上，不缺。
  **两行不要共用特效**：共用就等于把奖励的视觉语言让给了常态动作。行还在，要加回来就填一个它自己的特效。

拖尾会一直循环，所以靠那一行的 `Seconds` 停止发射。

### `EnsureCombatMode` 而不是 `ToggleCombatMode`

蓝图只暴露了 `ToggleCombatMode`，**那是个开关**：自动流程里调两次就又退出战斗了，
而且关卡不该知道有没有别人已经让她进过战斗。
`EnsureCombatMode` 先读 `InCombat`、为 false 才调，返回「这次是不是真的让她进了战斗」。
BeginPlay 调、触发器调、两个都调，结果都一样。

### 击退的单位是厘米，不是速度

`HitKnockbackSpeed`（cm/s）看不出实际推多远 —— 真实距离取决于地面摩擦和刹车参数。
现在是受击表每档的 `Knockback`，**单位厘米**：组件读 Sa 自己的 `GroundFriction` /
`BrakingFrictionFactor` / `BrakingDecelerationWalking`，**模拟这段滑行并二分求解**
要给引擎多少初速度。填 110 就大约滑 110cm。

### 硬直时长是旋钮，不是资产属性

受击 montage 按当档的 `Stun` **实时重定时**
（播放速率 = `PlayLength / (RateScale × Stun)`），
所以改硬直时长**不用重建资产**。

### 受击动画没有照搬参考片的 1.23s

参考那 1.23s 里有 0.33s 是那一招把玩家按住、0.37s 是爬起来，**是那个招式的设计**。
每次挨打锁一秒多是惩罚不是反馈。想要更重就调高那一档的 `Stun`。

### 受击无敌 0.6s 是**从结构推的，不是量的**

规则是一句话：**受击动画播完之前打不到她**，于是
「能动的第一帧 ＝ 能被打的第一帧」。

- 太短 → 她还在硬直里动不了就能被第二下接上，围攻＝必死；
- 太长 → 一次挨打换超过一秒的无敌，站桩吃伤害变成优解。

这条和参考片不矛盾：那边命中后 1.6 秒内确实没有第二次伤害（她身边有四只敌人）。
**参考片读不出无敌帧闪烁**，所以这个数字不是量出来的 —— 见
[ReferenceClips](ReferenceClips.zh-CN.md)。

### 两招的「概率」没有权重表

这套架构里没有技能权重表，两招各有自己的时钟，所以「概率」是两个杠杆：
**冷却**（冲撞 vs Gas Burst 在相位表里的冷却），和**掷骰**
（`ChargeChance` + `RerollSeconds` —— 掷输的那段时间就是留给 Gas Burst 抢位置的窗口）。
射程上本来也分开：Gas Burst 贴脸，冲撞中距。

---

## 二、查清楚之后放弃的路

### 慢走状态：`BlendSpace_Sa_LocoSlightSlow` 是假的

**它和 `BlendSpace_Sa_Loco` 采样级别完全一样** —— 同样的轴、同样的采样点位置、同样的 clip。
它不「slight slow」，**它就是 Loco 的一份拷贝**。
所以曾经把它换进 `ABP_Sa` 等于**把「不能跑」的上限拿掉了**，叙事慢走状态失去限速，
而换来的东西并不更慢。给它加速或减速都不解决问题 —— 那只是在调一个没有独立身份的资产。

**`BS_Sa_NoRunningLegacy` 才是那个状态。** 证据在数字里：
它的两个采样点是 **273.81（走）/ 342.26（跑）**，而受限两档速度原本就是 **273 / 340** ——
采样点是照着受限速度做的。而且它的轴只到 479.2，**跑不起来**，这就是 "no running"。

已换回 `BS_Sa_NoRunningLegacy`。`BlendSpace_Sa_LocoSlightSlow` 现在**没有被任何地方引用**，
原样留着没动。

### 受击分级（轻/重/浮空）：卡在动画资产

只读审计（`-run=VTGCombatStage4 -Audit`）的结果：

```
BP_Enm_BarFighter / BP_AI_Base  →  HitReact_Front / Back / Left / Right  共 4 个
```

四个是**方向**变体，**不是轻重变体** —— 整个 AI kit 每个方向只有一套受击动画。
海怪 Boss 那边同理，走 `DT_SeaMonster_Phases` 的 `HitReacts`，也是四个方向。

**代码侧已经准备好了**：每次命中的轻重已经由顿帧时长算成 `Weight`（0~1），
等有了第二套受击动画，按 `Weight` 选 montage 就行。

Sa 自己这边：`Content/Characters/Sa/Anm/GetHit/` 里的原始 clip 全都是 **1.167 秒** ——
那个长度是**倒地**，不是踉跄。所以另建了四个方向的 montage 并加速。
`Sa_Hit_FD_Inplace` 没用上，**留着当重击变体**。

### 相机三档距离（Idle / Combo / Dash 各自的 arm length + FOV）：没做

现有相机距离由蓝图的 `Action Cam_Target Arm Length` / `ToggleCombatMode` 管，
接进去要先理清那条线，**和「临时偏移」那套不是一回事**。
后来做的是 Vertigo 菜单里的战斗相机两档（接管 / 还回），那是另一件事。

### `AutoTrace` 做成 notify state：没做

参考图开头那个出手瞬间的自动转向窗口，我们是在 C++ 里出手时一次做掉的。
做成 notify state 会更可控（每一招自己的转向窗口长短不同），但还没做。

### 招式数据化：做了，但不是当初那个骨架的形状

骨架是「一个 asset = 一招」。实际做成了**一棵树一个 asset**（`UVTGComboTree`），见[第七节](#七连招-v2)。

### 按招的相机配方：选了「结构体参数」这条路

三条路都评估过：

1. **（选了这条）** 给 `PlayMeleeHitFeedback` 加一个可选的相机配方结构体参数，
   **默认值就是现在的行为**。零新系统、零运行时成本，以后搬进数据资产时是平移。
   而且顺便解决了「命中时怎么知道是哪一招」—— **身份就在调用点**。
2. 一张 DataTable 按招式名索引 —— 多一次查表，多一层「名字要对上」的维护。
3. 每招一个数据资产 —— 当时推后；后来连招树做了，但伤害/相机仍未搬进树里。

**性能不是考虑因素**：相机反馈每帧的工作量是一个 actor 上两三个 float 的插值，
招式从 1 种配方变成 10 种，**每帧工作量一模一样** —— 出手那一刻读一个结构体，
之后驱动的是同一段代码。唯一要注意的是**相机震动资产别叠着播**：
现在的代码是**缩放同一个 shake 而不是叠加**，这个行为要保持。

### 没有加顿帧

参考片在**任何**命中上都一致的做法是**短促的相机凹陷 + 闪光 + 碎片，没有长顿帧**，
而且 `hit ref.mp4` 的帧间差分证明了受击时既没有顿帧也没有慢动作。

---

## 三、Egg AI 的四个缺口（按严重程度）

现状是**两个互不知情的决策者**：行为树管移动和工具箱技能，C++ 组件管冲撞。

**(a) 被拒绝的敌人什么都不做 —— 最大的缺口。**
并发控制器让场面可读了，但它本身**只会让场面变安静**：没拿到许可的敌人站着。
一个等待中的敌人应该在**逼近/绕后/后退**。
（已部分解决：Egg 等待时会走位了 —— 做法是**不自己移动，去操纵工具箱已有的移动**，
因为 Egg 的移动归那棵行为树管，再加一个移动它的东西就是两个系统抢同一个 actor。）

**(b) 没有位置概念。** 冲撞只看距离在区间内、骰子点数够不够，不看是否同一条道。

**(c) 冲撞是「打出去就不管了」。** 锁定方向之后不能重新瞄准 ——
**这是故意的，为了可闪避**，但也意味着它不会处理玩家绕到侧面的情况。

**(d) 两招两个时钟**，所以「概率」只是近似，不是真正的权重调度。

> **一句话**：攻击控制器让打斗变得可读了，但它本身只会让场面变安静 ——
> 真正让它好看的是被拒绝之后那个敌人去做什么。

---

## 四、工具箱自带资产：改哪个不改哪个

AOE 的红圈预警**不是我们写的，是 Boss AI Toolkit 自带的贴花**：

```
BP_BossAbility_Base::TelegraphCircle()        ← 生成贴花组件
  └─ MI_Telegraph_Circle                      ← 要改的是这个
       └─ 母材质 M_Telegraph                   （Domain=DeferredDecal, Blend=Translucent）
```

全部在 `Content/AI/BossAIToolkit/Assets/Decals/`：

| 用途 | 资产 |
|---|---|
| **圆形（Egg、渊蛭、Boss 毒气的 AOE 都用它）** | `Materials/MI_Telegraph_Circle`（两张贴图都换成了 `T_Telegraph_CircleRing`） |
| 扇形 | `Materials/MI_Telegraph_Cone`（贴图 `T_Telegraph_Cone_60/90/180/270`） |
| 圆环 | `Materials/MI_Telegraph_Donut`（母材质 `M_Telegraph_Sub`，多一个 `InnerScale`） |
| 直线 | `Materials/MI_Telegraph_Line`（贴图 `T_Telegraph_Square`） |
| 母材质 | `Materials/M_Telegraph`、`M_Telegraph_Sub` |
| 贴图 | `Textures/T_Telegraph_CircleRing`（我们生成的：边上实心、往圆心淡到空）；原来的实心圆 `T_Telegraph_Cricle`（**资产名就是拼错的**）现在没人用 |

- **改颜色/透明度/闪烁** → 改 `MI_Telegraph_Circle`
- **改圈的形状** → 换它的 `BaseTexture` / `PulseTexture`
- **改圆环的粗细/中间多空** → 改 `Scripts/TelegraphRing/make_ring.py` 顶上的旋钮，关编辑器重跑（会覆盖贴图）。
  屏幕上的不透明度 = (Base + Pulse × 0.75) × Opacity 0.25，读的是贴图 **alpha**（没 alpha = 整块红方块），1.0 就是最实的
- **敌人在 AOE 放出前被打到失衡/破壳** → `UVTGPostureComponent::CancelKitAbilities` 调工具箱的
  `DestroyAbility`，红圈跟着技能一起消失。工具箱自己的打断走 `StopAbility`，本来就会清
- **不要改 `M_Telegraph` 母材质** —— 圆形、扇形、圆环、直线四种预警共用它

另外两个开关决定这圈**会不会出现**：行为组件上的 `ShowTelegraphs`，
和技能行的 `Visuals.ForceShowTelegraph`（在相位表的 Gas Burst 那一行）。

---

## 五、hitbox 叠加层的设计意图

**色相说「这是什么」，亮度说「现在生效没有」。**
暗 = 蓄力/预警，亮 = 这一瞬间在造成伤害。
比如 Egg 旋转蓄力时画暗红的酸液范围，撞上的那一刻画亮红。

**不用改任何蓝图就能覆盖敌人攻击**：工具箱 ability actor 是攻击期间才存在的 actor，
所以子系统每帧枚举它们就等于枚举「现在在空中的所有敌人攻击」。

**没接到的**：AI kit（非工具箱）敌人的近战判定在蓝图里，
要画得在它们图里加一个 `Draw Hitbox Sphere` 节点（已经是 BlueprintCallable）。

**Shipping 构建里整段编译掉**（`ENABLE_DRAW_DEBUG`），
散落在战斗代码里的调用是零成本。

---

## 六、性能账：只有两项真花钱

| | 成本 | 说明 |
|---|---|---|
| **拖尾**（完美闪避、攻击突进） | 一个 Niagara 系统，`Seconds` 后停 | 取决于特效资源本身。以前的骨骼复制残影是全场最贵的一项，已删掉 |
| **命中灯** | 一盏点光源，池化最多 4 盏 | 不投影 |
| Egg 待机侦测 | 每 `WatchInterval` 一次距离比较，过了才打**一条**射线 | 10 个 Egg ≈ 每秒 67 次距离比较。可忽略。冷却期间连这个都不跑 |
| 相机反馈 | 一个 actor 上两三个 float 的插值 | 可忽略 |
| 攻击并发控制器 | **无 tick**。过期和已死的持有者在下一次请求时顺手清掉 | 没人请求时成本为零 |
| Egg 的 Niagara | 一次攻击最多 2 个系统 | 取决于资源本身。多个 Egg 同时攻击会叠加 |

---

## 七、连招 v2

### 四种控制权，但 Buffer 和另外三个不是一类

Attack / Dodge / Move Cancel 回答「下一个动作**现在能不能开始**」；
Buffer 回答「这一下**现在能不能先记住**」。它自己不开始任何东西，
记住的那一下要等它需要的那个 Cancel 窗口开了才执行。
所以一招的时间轴是：Buffer 先开 → Attack / Dodge 在命中付完之后开 → Move 最晚。

### 缓冲一格，新的覆盖旧的

一格 = 每按一次最多让连招前进一步：**狂按不会跳招，停手最多再出一招**。
两格以上的队列会把「停手」变成「还要把队列放完」，正是 Stop Input 要防的东西。
记住的键**不因 Buffer 条结束而过期** —— Buffer 条决定「什么时候可以记」，
记住了就等到能执行或这一招被打断为止。过期只有一个来源：**强制中断清空缓冲**。

### 窗口查时间轴，不攒回调

计数器版本（规矩 15 的旧写法）已经是第二次修同一族 bug 了（第一次是闪避门禁，规矩 9）。
「当前 active montage 的当前位置在不在条里」没有历史，所以没有东西会过期或欠账。
代价：判断要能拿到 montage —— 所以只有 `UAnimInstance::GetActiveMontageInstance()` 那一个是准的，
淡出中的 montage 不算（它的窗口已经全关了）。

### 「忙」只认作者标过的动作

当前 montage 在连招树里、或者身上有任意窗口条，或者在受击硬直里 —— 才算忙。
收步、待机小动作这类 montage 不挡攻击，和旧行为一致（冲刺收步打断第一拳那次修的就是反方向）。

### 结束的判断：事件优先，看门狗兜底

正常结束和被打断都等 `OnMontageBlendingOut`（它知道是不是被打断）。
看门狗只处理「montage 实例**整个没了**还没通知」的情况，按打断处理。
淡出中**不算**没了 —— 否则正常结束会被看门狗抢先判成打断，把缓冲清掉。

### 蓝图只动入口，不拆旧逻辑

`Punch` 的门卫（能不能打、要不要放对白、是枪还是拳）原样保留，
只把它最后的两个动作（调 `ExcuteCombo`、设 `SaveAttack=true`）换成 `RequestCombatAction(AttackLeft)`；
`IA_Dodge` 到 `DodgeSystem` 的那一下换成 `RequestCombatAction(Dodge)`，组件再去调 `DodgeSystem`。
一条连招结束（不是接到下一招）时组件调蓝图的 `ResetCombo`，让旧路径升起的旗子照旧落下。
右键不经蓝图：组件自己绑 `IA_AttackRight`，门卫读的是同一组旗子。

### 树按层走，不按招名走

L/R 在同一棵树里：从第 n 层按 L 去第 n+1 层的 L，按 R 去 R。
所以 LLL、RRR、LLR、RLL… 都是同一张 6 格表，不是 8 条手写的连招。
终段（`Next` 为空）再按 = 从起手重来。

### 右键是两段，不是三段

右键连招是 `KickCombo` 里的两个动作：`R01` = `Combat_Sa_Kick_Combo02_1_Inplace`，`R02` = `Combat_Sa_Kick_Combo02_2_Inplace`
（montage 由 `-Apply` 在同一文件夹生成）。`R01` 的 Attack 窗口按指定从 **0.38s** 开，Buffer 不晚于它。
L 有三层、R 只有两层，所以 `R02` 是踢的终段：**任何一层按 R 都落到 `R02`**（L01/L02 + R → R02），
`R02` 之后再按从起手重来。想让 L02 + R 走别的招，改树资产里 `L02` 的 `Next`。

### 踢腿的命中时间是估的

命中帧取「脚尖离骨盆最远」那一帧，±几十毫秒放 `Notify_Damage`。**这是起点，不是量出来的**，拖。

### 合并与删除的名单

| 原来的 | 现在 | 为什么 |
|---|---|---|
| 蓝图 `SaveAttack` + `UVTGPlayerPresentationComponent::ConsumeBufferedAttack` | 合并进 `VTGCombatComponent` 的一格缓冲 | 旧缓冲没有窗口：出拳第一帧按下也被记住 |
| `ANS_ComboWindow`（montage 上的条） | 合并成 **Attack** 窗口条，**开窗时间不变** | 一招的权限只该有一套 |
| `EVTGCancel`（Skill / Combo / Dodge / Move / Attack） | `EVTGActionWindow`（Buffer / Attack / Dodge / Move） | Skill 从没被用过；Combo 与 Attack 是同一件事（接下一招 = 连招树决定接哪招）|
| `UVTGCancelWindowNotify.Channel` | `UVTGActionWindowNotify.Window` | 改名，`DefaultEngine.ini` 有重定向，旧资产自动迁移 |
| Presentation 里的窗口计数器 `CancelDepth` / `SetCancelWindow` / `bCancelWindowOpen` | 删 | 窗口查时间轴了 |
| `UVTGCombatStatics::CanCancelInto` | `IsActionWindowOpen` | 名字跟着概念走 |
| Presentation 的 `DodgeCommitSeconds` / `IsDodgeCommitted`（0.30s 时钟） | 再闪避锁，长度 = 闪避 montage 上 Dodge 条的开头 | 数字回到动画上；被移动取消也不提前解锁 |
| `UVTGCombatComponent::ApplyHitStop` | `UVTGCombatStatics::ApplyHitStop` | 组件重写了，静态工具归工具库；有函数重定向 |
| 旧 `UVTGCombatComponent`（血量/格挡/受击/trace/状态机） | 重写成近战控制组件，同名 | 一直没接上；那些职责已在蓝图和 Presentation 里 |
| `UVTGAttackDataAsset`（一招一个资产） | 删，换成 `UVTGComboTree` | 树才是设计时要一眼看完的东西 |
| `IVTGDamageable::ReceiveCombatHit` + `FVTGHitEvent` / `EVTGHitReact` / `EVTGCombatState` | 删，接口留作**无函数的标记** | 第二条伤害管线，从没有实现者；测试靶子仍靠标记被认作可打 |
| `VTGRepairMelee`、`VTGAttackFacing` 两个 commandlet | 删 | 它们测的是旧 `ExcuteCombo` 路径；朝向和中断清理由 `VTGCombo -Test` 覆盖 |
| `VTGCombatStage1` / `VTGCombatPolish` 里测旧计数器、旧缓冲的几条 | 删，留指针 | 同上 |

**蓝图里留着、待你试玩后手动删的**（已断开、带 `VTG combo v2` 注释）：
`ExcuteCombo` 及其后整串、`EndAttackSafely`、变量 `SaveAttack` / `IsInComboWindow` / `AnimPunchIndex` / `Anim_Punch`。
资产 `ANS_ComboWindow` 不再被任何 montage 引用。
**没有入树、也没删的动画**：`ANM_Sa_FightFist02_2b_Inplace1_Montage`、`Hammer_Attack_7Combos_1_To_2_Root_Montage`、
`Combat_Sa_Kick02/03/04_Inplace_Montage`（右键初版三段，已换下）、`Combat_Sa_Kick05_Inplace`、`Combat_Sa_Run_Attack_Root`、
`Combat_Sa_Kick_Combo02_2_ALL_Inplace` —— 留给连招树以后用。

---

## 八、受击表

### 三档，按伤害类型归档，伤害量不参与

原来只分两类，「撞到身上的」和「站在里面的」，力度再按伤害量缩放（伤害 18 以上给满额）。
问题是**调敌人的伤害会顺带改掉手感**，而且同一类攻击没法说「这一下镜头要晃得更狠」。
现在伤害量只管扣血，手感只看档位。档位由伤害类型决定，
因为[规矩 1](../CombatLevelNote.md#1-玩家掉血必须用工具箱家族的伤害类型)本来就要求每种伤害都有一个蓝图伤害类型，
相当于已经有了按招区分的挂点，敌人的调用一处都不用改。

为什么写成**三行**，而不是每个伤害类型各配一份完整档案：要调「普通击的感觉」只改一处，
新攻击归档只填一个下拉。要第四档就加一行。

### 起始数值从哪来

- **普通击** = 蛋的冲撞原来的实际效果：冲撞扣最大生命的 10%，按旧公式缩放到 190cm 击退的 0.56 倍左右。回归测试用 Sa 的真实最大生命验证这个等式。
- **重击** = 普通击的 1.6 倍，硬直和无敌一起放大，保证无敌仍覆盖硬直。
- **轻击** = 毒气原来的实际效果：不推、不播受击、没有无敌帧，只有很小的镜头反馈。

蛋的冲撞和冲撞时炸开的酸液是**同一次伤害**，所以一起算普通击。地上的酸液、毒气都走轻击。

### 冷却内更重的受击一定生效

原来 0.35s 冷却内的受击一律被吞掉：一次毒气 tick 后紧跟的冲撞会丢掉反应。现在只吞同档或更轻的。

### 受击动画没有分档

重击和普通击用的是同四个方向的受击 montage，只是重击的硬直更长、播得更慢。
`Sa_Hit_FD_Inplace`（倒地）留着，以后给重击用。

### 合并与删除的名单

| 原来的 | 现在 |
|---|---|
| `HitKnockbackDistance`、`HitHeavyDamage`（按伤害量缩放） | 每档的 `Knockback` |
| `HitStunSeconds` | 每档的 `Stun`；0 = 不播受击、不打断 |
| `HitInvincibleSeconds` / `HazardInvincibleSeconds` | 每档的 `Invincible` |
| `ImpactCameraKick` / `HazardCameraKick` / 按类型覆盖的 `CameraKicks` / 结构体 `FVTGCameraKick` | 每档的 `CameraPunch` / `CameraPull` / `Shake` |
| `ImpactDamageTypes` / `IsImpactDamage` / `bShoveOnlyOnImpact` / `bFlinchOnlyOnImpact` | `HitWeights` 表 + `ResolveHitWeight` |
| `HitArmPull` | 删（早已没有代码读它） |

---

## 九、出招拖尾与命中特效

**拖尾用引擎自带的 `Timed Niagara Effect`**：本来就是「条开着时挂在某个插槽上」，在 montage 编辑器里预览就能看到，不用另写一个类。
`bDestroyAtEnd` 关掉，条结束时拖尾自然淡出，不会突然消失。

**命中特效是条，不是在攻击蓝图里写死**：「打中」只有攻击图知道，它在打中时调用 `PlayMeleeHitFeedback`（打空不调）。
这个函数去问当前 montage「此刻开着哪根 Hit VFX 条」，读法和四种窗口一样，读的是时间轴位置，不读回调。
所以换特效、改时机都在动画里改，攻击蓝图一处不动。

**特效出在目标身上离出招关节最近的点**：参考片里，闪光出现在拳脚和身体接触的位置，而不是目标中心。

**右键只有两段**：按「第几下」分配特效，R02 是第 2 下，所以是 `Sa_Hit1`。想让它当收招用 `Sa_Hit2`，改那根条的 `System` 就行。

---

## 十、连招 v3：Override、攻击类型、重复递减

**没有新建配置系统**：默认走向本来就是树里每行的 `Next`，Override、攻击类型、递减参数都加在同一个资产里。
解析只有一个函数（`UVTGComboTree::Resolve`），组件、连招清单、测试都调用它，所以清单不会和游戏对不上。

**Override 从连段开头完整匹配**，不按后缀：`LRL` 只指从待机开始的这三下。
后缀匹配更强，但一条短序列会改到所有以它结尾的长连段，配置者很难预料。

**伤害跟着动画走，走向跟着逻辑走**：原来蓝图按 `ComboIndex`（第几下）取伤害、顿帧和判定中心，Override 一用就对不上。
现在 `DealPunchDmg` 的这三个输入改读 `GetAttackDamage` / `GetAttackHitStop` / `GetAttackCenter`。
旧的取值节点还留在图里，只是断开了。判定中心改成 montage 上 Hit VFX 条标的出招关节；原来踢腿也是以前臂为中心判定的。

**伤害记成类型**，不再每招填一个数：同一类攻击调一次就全部生效。代价是 L1 和 L2 共用「左键普攻」。
L2 原来按第 2 下的数值算，现在和 L1 一样，想要区分就给 L2 新建一个类型。

**终段的同键输入直接丢掉**，不进缓冲：一格缓冲「新的覆盖旧的」，不丢的话手滑会挤掉已经缓冲的正确按键。

**重复递减而不是掉招**：掉招看起来像按键没反应。圈的定义是「这一套里一直在重复的那段」，按最长的算；
同一个圈转满 3 圈之后，伤害和顿帧每圈 ×0.75，最低 ×0.4。圈至少由两下组成：同一个键连按属于这个键自己的连段，由终段收住，不算圈，否则把 `FreeLaps` 调小时，连 LLL 都会被罚。
炫技连段 LLLRRLLL 只转了 1.6 圈，不受影响。

**按秒过期的缓冲默认关闭**：Buffer 条已经在管「什么时候记住」，两条规则同时管一件事只在明确需要时才开。

**锤子也换了**：锤子连段的终段 H03 原来再按会从头接，现在和徒手一样，按了没反应。

| 原来的 | 现在 |
|---|---|
| 蓝图 `WeaponDataMap[武器].BaseDamge[ComboIndex]` | 树里的 `AttackTypes`（初值就是从这里读出来的） |
| 蓝图 `Select(ComboIndex)` → 0.07 / 0.08 / 0.10 秒顿帧 | `AttackTypes.HitStop` |
| 蓝图按 `ComboIndex` 选左 / 右前臂作判定中心 | `GetAttackCenter`：Hit VFX 条上的出招关节 |
| `Next` 为空 = 终段，再按从头接 | `Next` 里没有那个键 = 接不上，播完后摇 |


---

## 十一、AuxPump：充能、漏电、放电，和为什么「反伤打断」没做

### 奖励驱动，不是惩罚驱动

AuxPump 不加按键、不加攻击动画、不要求实时管理。玩家不知道公式也会自然充满。
因此没有做耐力、过热、自伤或随机故障里的任何一个。

### 充能只有两个来源，而且都是蹭现成的去重

命中走 `PlayMeleeHitFeedback`（Sa 所有近战命中的唯一汇合点，自带 Targets 列表，打空不会走到），
完美闪避走 `TryPerfectDodge` 的 payout 分支（`bPerfectDodgePaid` 已经保证一次闪避一次）。

两条都不是新建管道，所以「一刀扫三个人只算一次」「毒气周期伤害刷不到」这两条
是继承来的，不是另写一遍的。

去重的 key 用 `GetAttackInstanceId()` 而不是「调了几次」：
一个 montage 可以挂不止一个 `Notify_Damage`，每个都会走到 `DealPunchDmg`
（[规矩 17](../CombatLevelNote.md#17-攻击的伤害由组件转发)）。
现在的资产没有这种招，但没有任何东西拦着以后加。

### 蓄力算重击，但没有改 `IsHeavyHit`

`IsHeavyHit` 同时管敌人能不能被打断、打击音效挑哪个、收尾技落地的镜头震。
把蓄力塞进它，这三样会跟着静默改掉——尤其是蛋现在是「只有收尾技能打断」，
加了蓄力就变成蓄力也能打断。所以 AuxPump 自己判 `IsHeavyHit || IsChargeAttack`。

### 衰减按时间，不按次数；而且只在漏电时跑

按次数要多一个计数器，而那个计数器得在放电、战斗结束、死亡、切图、换药效**五个**地方清零，
漏一个就是状态脏掉。按时间只有一个 float，上面五个地方本来就要重置它。
而且组件已经在 tick 了，不新增任何东西。

**充能过程中从不衰减。** 边充边掉会让打得慢的玩家永远充不满——
那就从奖励变成了惩罚，而且正好惩罚到最需要这个奖励的人。

宽限（`LeakageGraceSeconds`）是满了之后才开始算的。没有宽限的话，
奖励可能在玩家来得及用之前就过期，读起来像系统在骗人而不像一个计时器。

### 不跨战斗、不进存档

存进去就要处理「读档时漏电半开」这种边角，而且玩家会在新战斗开头莫名其妙地满着。

放的位置是**结构上存不进去**的那个组件：存档协调器只读 progress 组件、
GameInstance 的变量和 `IVTGSaveable` 的 actor，`VTGPlayerPresentationComponent` 一个都不沾。
另外两个地方是陷阱，放上去会**自动**被存、而且没人会提醒：
`UVTGPlayerProgressComponent`（它的注释就是在邀请你加 `SaveGame` 字段）和 GameInstance 的蓝图变量
（`CaptureValueProperties` 是通杀式抓取）。这两条现在各有一条回归钉着。

### 教学接口是一个委托两个参数，不是三个委托

`OnElectricalLeakageReady(bLeashed, bFirstThisSession)`。
「第一次 RAW 漏电」和「第一次 LEASHED 漏电」是读这两个参数，不是再加两个委托——
多两个只会多两个要保持同步的东西。

`bFirstThisSession` 是每个组件实例一次（每关一次、每次读档一次），
因为充能不存档，没有「整个存档生涯第一次」可用。
真要一周目只提示一次，用 `PersistentInts`，那是教学系统的事。

### 充能条在第一版就有，不等特效

特效还没齐之前，玩家看不见充能在涨、在漏、要没了，奖励就会显得随机。
画在 `UVTGPlayerHearts::NativePaint` 里，和心条同一套，没有新控件也没动控件树。
而且它本身就是教学：一条打着打着会涨的条不需要一句话解释。

### 「普通闪避反伤打断」查清楚之后放弃了

想要的是：漏电期间普通闪避也能蹭敌人一下、顺便打断他。**打断这半做不到。**

反伤的触发时机就是敌人伤害事件打到闪避 i-frame 的那一帧，也就是**出手段的正中间**。
而 [规矩 18](../CombatLevelNote.md#18-敌人能不能被打断表格的格子--montage-的窗口) 写死：
窗口外（出手那一段）什么都打不断。看 Balance 表第 7 节的可打断窗口就能看出来，
所有敌人的出手段都在窗口之外。这套结构就是故意设计成「挥出去的那一下收不回来」的。

第二层挡板：闪避期间 `IsHeavyHit` 必然是 false（它要求 `Current.Action` 是攻击，那时是 Dodge），
所以蛋和渊蛭那种「只有收尾技能打断」的格子，就算改了窗口也照样打不断。

**改成走架势。** `ApplyPosture` 不受可打断窗口限制，架势归零 = 自我硬直 + 播 `BreakCue`，
看起来和打断几乎一样，但是现有系统，一张表一行都不用改。
而且比「每次闪避都打断」更好：单次打断会让闪避变成免费取消键，攒破架是有成本的。

已实现为「漏电电弧」：固定 `ArcPosture`、一次闪避一次、轻击类不蹭、投射物蹭扔的人。名字刻意不叫「反伤」——数值不跟对方伤害走，叫反伤会让人这么以为。

### 放电先花掉再结算

`TriggerElectricalDischarge` 第一件事是清零并 `EndLeakage(true)`，然后才找人、扣架势。
放电引发的连锁（最后一个敌人倒下 → 战斗结束 → `ResetAuxPump`；破架；死亡事件）全都看到一个已经空的泵，
不可能花第二次，也不会把一次成功的放电报成 Lost。再加 `bDischarging` 挡住放电期间的充能和重入。

### 放电扣架势，血默认 0

和电弧同一个理由：架势组件已经是敌人抗性规则的全部（不吃架势、已破架、外甲先扣），照她拳头的规则走，不另写。
血留了旋钮（`DischargeDamage` / `ArcDamage`），默认 0，放电定位是破架工具。

### 躲掉的一击不再播受击

规矩 6 让躲掉的一击照样走到 `OnTakeAnyDamage`。血由蓝图那条分支挡了，但 `HandleOwnerDamaged` 以前不看闪避，
受击动画、血花、推开会照播。挂电弧时发现的，顺手在同一处返回。
