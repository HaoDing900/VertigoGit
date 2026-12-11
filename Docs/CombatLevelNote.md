# 战斗关卡工作笔记 CombatLevelNote

**改战斗之前先看这里。**

## 这套文档怎么组织的（先读这 30 行）

战斗是这个项目唯一会**横向生长**的部分：再一个敌人、那个敌人再一招、
再一种受击档案、再一个模组再一套连招。所以文档被**刻意拆成两层**，
因为那两层里的信息寿命完全不同：

| | 放哪 | 谁写 | 多久变一次 |
|---|---|---|---|
| **规则 / 为什么 / 怎么扩展** | **这个文件** | 人写散文 | 很少 |
| **行：每个敌人、每招、每个数** | [Combat/Registry.generated.md](Combat/Registry.generated.md) | **机器生成** | 天天变 |
| **游戏里实际生效的数 + TTK / TTD + 打断由什么决定** | [Combat/Balance.generated.md](Combat/Balance.generated.md) | **机器生成** | 天天变 |

**手写的表格活不过一周。** 有人在编辑器里调了一个数，旧数的唯一副本就是
那份没人更新的文档。所以**这个文件里一行数据都没有** —— 数字一律去生成表看。

**数值住在蓝图里，打开蓝图看到的就是游戏里跑的。** 两张生成表读的都是蓝图（子蓝图改过的继承组件，按子蓝图自己的读）。
**不要在地图里的实例上改战斗数值**：改了就是蓝图写一个、游戏跑另一个。Balance 表第 6 节专门查这个，应该永远是「没有」。
问「现在打起来是什么样、TTK 多少」看 Balance 表；问「这个旋钮管什么、谁定的」看 Registry。

### 要改数值

在编辑器里改资产 → 重跑生成 → 提交。**没有要同步的文档，所以没有会忘的事。**

```powershell
& "G:\Epic\UE_5.3\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "G:\Epic\Unreal projects\VertigoGit\Vertigo.uproject" -run=VTGCombatRegistry -unattended -nopause -nosplash -NullRHI
```

```powershell
& "G:\Epic\UE_5.3\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "G:\Epic\Unreal projects\VertigoGit\Vertigo.uproject" -run=VTGBalance -unattended -nopause -nosplash -NullRHI
```

Balance 表要加载战斗地图，**新的战斗地图要加进 `VTGInstanceOverrides.h` 的 `Maps()`**，否则那张图里的敌人不会出现、也不会被检查。

### 要追溯「这个数什么时候变的、为什么」

```powershell
git log -p Docs/Combat/Registry.generated.md
```

**每一次调参都是这一个文件上的一个 diff。** 变更日志是 git 免费给的，
不靠谁记得去写 `CombatPolish9`。想知道**为什么**，就看那个 commit 的 message
和它一起改的代码。

### 生成表靠约定发现东西，不靠名单

所以**新加的敌人/招式会自己出现**，不用谁去登记：

| 收录什么 | 靠什么找到 |
|---|---|
| 敌人 | Blueprint 名字以 `BP_Enm` / `BP_Boss` / `BP_SeaMonster` / `BP_Enemy` 开头，且父类是 Pawn/Character，且不在 `/Game/AI/BossAIToolkit` 或 `/Game/Resource`（那些是工具箱样例） |
| 敌人的旋钮 | 它身上任何类名以 `VTG` 开头的组件 |
| 伤害类型 | 继承 `UDamageType` 的蓝图或 C++ 类 |
| 玩家招式与窗口 | 攻击模组文件夹里的 montage，连 notify 一起读 |
| 玩家旋钮 | 对组件做反射，按 Category 分组 |

**东西没出现在生成表里 = 它违反了上面某条约定**，这本身就是个可诊断的信号。
约定本身也印在生成表开头。

### 写文档的公约

**原则：一切可记录；重复的修改被最新版本覆盖；结构简洁、精准、可追溯。**
落到具体做法上是五条：

1. **数值只有一个来源**，就是生成表。文档写**为什么**和**形状**，不抄值。
   抄过的后果有先例：`EggCharge.zh-CN.md` 里同一个半径曾经出现三个不同的值，三个都是过期的。
2. **改就覆盖，不要追加。** 不要 `## 追加：...（日期）` ——
   那会让同一个事实在一个文件里存在好几个版本。**日期交给 git。**
3. **不写「X 项全过」。** 断言条数每次改动都会增长，写下来的那一刻就开始过期。
   写「跑一次看 `failures=0`」。
4. **一条规则只写一遍。** 别处只给指针。规则的家在[不能破的规矩](#不能破的规矩)。
5. **可以写死的只有两种数**：外部参考片的量测（那是对一个不变的东西的观测），
   和资产的物理事实（胶囊半径这类）。**凡是能在编辑器里调的，一律给指针。**

### 生成表最该先看的一列：「谁定的」

每个旋钮都标了生效值是 **C++ 默认**还是**被蓝图覆盖**。
这一列是整件事的理由 —— **蓝图一旦覆盖过一个属性，就永久接管了它**，
从那以后 C++ 头文件里那个数是个没人读的数。手写表格永远看不出这个。

---

## 战斗关卡在哪

| 地图 | 用途 |
|---|---|
| `Content/ThirdPerson/Maps/CombatLab/CombatLab1` | **调参用的空房间**，手感实测都在这做 |
| `Content/ThirdPerson/Maps/L_SewerUnderApartment` | 下水道 Boss 战，真正出货的那场 |
| `Content/ThirdPerson/Maps/L_CombatTest` | 早期测试图 |

PIE 和 Standalone 不等价的地方：**Sequencer 预览绕过 AnimBP**（montage slot 的事
只有 PIE 播放/Standalone 才算数）；隧道/过场的 MoviePlayer 在 PIE 里不显示。

---

## 旋钮住在哪：四类位置

**最浪费时间的一件事是「改完要不要编译」，四类位置的答案完全不同。**

| 在哪 | 要编译吗 | 放什么 |
|---|---|---|
| **组件 Class Defaults** | **不用** | 绝大多数手感参数 |
| **项目设置 → Game → Attack Concurrency** | **不用** | 同时几个敌人能出手 |
| **DataTable** | **不用** | 战斗音乐、Boss 阶段表 |
| **C++ 头文件默认值** | 要，且要先关编辑器 | 只在蓝图没覆盖过时才生效 |

具体哪个数在哪一类、当前值是多少、是不是被蓝图覆盖了 —— **全在生成表里**。

| 组件 | 在谁身上 |
|---|---|
| `VTGPlayerPresentation` | `BP_Player_Sa` |
| `VTGFistWind` | `BP_Player_Sa` |
| `VTGEggCharge` | `BP_SeaMonster_Egg` |
| `VTGPosture`（失衡条、格挡、还手、受击方向） | 所有现役敌人（人类、蛋、渊蛭、下水道 Boss） |
| `VTGBossHealthBar` / `VTGEnemyAudio` / `VTGEnemyFeedback` / `VTGEnemyIdentity` | 各敌人 |

### DataTable

| 表 | 管什么 |
|---|---|
| `Content/SFX/BGM/DT_CombatMusic` | 战斗音乐音源/音量。循环靠 subsystem，不靠资产的 Looping |
| `Content/Characters/Monster/SeaMonsterBoss/DT_SeaMonster_Phases` | **敌人的每一招**：范围、伤害、冷却、持续、起手延迟 |
| `Content/Characters/DT_EnemyTypes` | **敌人的失衡与格挡**：一行一种敌人（条长、回复、破了怎样、几下举手、多久还手、四方向受击动画）。见 [Combat/Posture.md](Combat/Posture.md) |
| `Content/Characters/DT_CombatStateCues` | **战斗状态的声音+特效**：一行一种状态。敌人：`DefaultGlassBreak`（`BreakCue` 空着的敌人破架都播它）、`ArmorBreak_Rock`、`GuardBlock`（挡住时代替命中特效）、`CounterArmor`；Sa：`PerfectDodgeFlash`、`PerfectDodgeTrail`、`AttackLungeTrail`。见 [Combat/Posture.md](Combat/Posture.md) 第 7 节 |
| `Content/Characters/DT_HitEffects` | **敌人被打时溅出什么**：一行一类，行名就是分类（`Blood.Cyan.Mid`、`Impact.Rock`）；`DT_EnemyTypes` 的 Hit Effect 两列选用哪一类，收尾技自动换 `.Large`。见 [Combat/HitEffects.zh-CN.md](Combat/HitEffects.zh-CN.md) |
| `Content/Characters/DT_EncounterClear` | **最后一个敌人倒下时的收尾演出**：一行一档（`Light` / `Heavy`），慢动作、Zoom Blur、震屏、后处理。在关卡的 VTG Encounter 上选用哪一行。见 [Combat/EncounterClear.zh-CN.md](Combat/EncounterClear.zh-CN.md) |
| `Content/Characters/DT_SpawnEmerge` | **敌人怎么从地上钻出来**：一行一种出法（`EggGoo` / `LeechGoo`）：水滩贴图和大小、先冒的底座、钻出来多久、水滩留不留、用哪个出生音效类。见 [Combat/SpawnEmerge.zh-CN.md](Combat/SpawnEmerge.zh-CN.md) |
| `Content/Characters/DT_SpawnSounds` | **出生音效类**：一行一类（`SeaMonsterGoon`）。同类短时间内一起生，只响一次 |

**打击声音量**不在表里，在两个 Sound Class（`/Game/SFX/Combat/SCL_CombatHit_Light` / `_Heavy`）。打击声、踢的风声、完美闪避声、重击震屏各在哪调：[Combat/CombatAudio.zh-CN.md](Combat/CombatAudio.zh-CN.md)。

**敌人的招式住在相位表里，不在组件上。** 一个敌人用工具箱 ability 时，
它那一招的范围/伤害/冷却/持续**全是相位表里的字段**，组件上找不到。
生成表第 6 节把每张相位表的每一招都列了。三个要知道的：

- **伤害是乘数**，实际伤害 = 该 Boss `Boss Behavior` 组件上的 `AttackPower` × 这一招的
  `DamageMultiplier`。生成表第 6 节已经按每个敌人自己的 `AttackPower` 乘好了。
- **`Modifier` 是个 FVector，含义由 ability 类决定** —— 对 `BP_Ability_Area` 这种范围技，
  **X 就是半径**。改完开 hitbox 叠加层看红圈验证。
- **「持续」有两个**：`Duration` 是这一招（和它的 AOE）活多久，
  `Damage.Duration` + `Damage.PerTickMultiplier` 才是持续伤害。
  起手到生效的预警窗口是 `Visuals.EffectDelay`。

**陷阱**：`DT_EggImpact` **不是 DataTable**，是个蓝图**伤害类型**（`DT_` 前缀纯属误导）。

### 控制台变量 + 编辑器 Vertigo 菜单

| cvar | 管什么 |
|---|---|
| `VTG.CombatCamera` | 战斗里用哪个相机：1 = 拉远（默认）、0 = 越肩。战斗外永远是 StoryMode。见 [Combat/Camera.zh-CN.md](Combat/Camera.zh-CN.md) |
| `VTG.ShowHitboxes` / `.Kinds` | hitbox 叠加层开关与按种类过滤 |
| `VTG.PreviewCombatHUD` | 不进战斗预览战斗 HUD |
| `VTG.GoTo <类名片段> [距离]` | 把玩家放到那个敌人正前方（默认 7m）、面朝它；3 秒后在日志里打它的 `InCombat`。查「看到会不会进战」用（仅编辑器版） |
| `VTG.After <秒> <命令>` | 过几秒再跑一条命令。`-ExecCmds` 在关卡加载完之前就跑了，套一层这个就行（仅编辑器版） |
| `VTG.Summon <蓝图路径> [距离] [angle=度] [shots]` | 在镜头前方的地上生一个敌人（算「中途生出来」，会从水滩里钻），`shots` 连拍到 `Scripts/TrailPreview/emerge`（仅编辑器版） |
| `VTG.PlayMontage <类名片段> <montage 路径>` | 让那个敌人立刻播一段 montage，上面的 notify 照常触发（工具箱的招本身不跑）（仅编辑器版） |
| `VTG.Shot <名字>` | 截图到 `Scripts/TrailPreview/shots/<名字>.png`。引擎自带的 `shot` 在 `-game` 下不出文件（仅编辑器版） |
| `VTG.Seed <类名片段>` / `VTG.Wake` | 把关卡里这类敌人全藏进一个临时种子战斗区 / 叫醒所有还藏着的（仅编辑器版） |
| `VTG.Reach <类名片段> <组件 tag> [秒]` | 每帧记那个 tag 的 hitbox 离敌人多远、在它哪个方向（度，0 = 正前、负 = 左）、多高、追踪半径，最后报最远够到哪。定招式触发距离用（仅编辑器版） |

相机两档在 **Vertigo 菜单 → Combat Camera** 里是单选，存到
`Saved/Config/VertigoSaveTesting.ini`，下次启动恢复（这个文件只有编辑器读；打包游戏用默认值 1）。

**相机有自己的文档：[Combat/Camera.zh-CN.md](Combat/Camera.zh-CN.md)**（战斗拉远、平时 StoryMode、在哪调、为什么以前看着乱）。

**hitbox 叠加层**：色相 = 种类，亮度 = 是否生效。
绿 `PlayerAttack` / 红 `EnemyAttack` / 黄 `Hazard`（攻击结束后还留着的）/
青 `Contact`（身体）/ 洋红 `Invulnerable`（此刻完全不能被打）。

- 工具箱 `BP_Ability_Hitbox` 那类招（眼巢顶人）打人用的是**敌人身上**按 `ComponentTag` 找到的碰撞体，不是技能 actor 自己的，叠加层从技能的 `Hitboxes` 数组里画它们：起手暗红、伤害窗口里亮红。
- **montage 编辑器的预览里也画**，同一个开关：打开一个工具箱招的 montage，拖时间轴就能看到 hitbox 跟着骨头走，`Notify_Damage` 窗口里变亮。哪些碰撞体 = 相位表里播这个 montage 的那招的 `ComponentTag`，在用这张表的蓝图上找（`VTGMontageHitboxPreview`）。没有相位表用的 montage 不画。
- **菜单里没勾「敌人攻击」就什么都看不到**：选择存在 `Saved/Config/VertigoSaveTesting.ini` 的 `HitboxKinds`（位掩码，31 = 全开；2026-12-09 发现是 28 = 敌人和玩家攻击都关着）。
- 碰撞体挂在**骨头**上时要看骨头的缩放：眼巢的骨头是 100 倍，所以它头上的球要勾 **Absolute Scale**，不然 85cm 会变成 85 米（2026-12-09 顶人「哪来的都不知道」的真正原因）。

---

## 代码分工

全在 `Source/Vertigo/{Public,Private}/Combat/`。

| 文件 | 管什么 |
|---|---|
| `VTGCombatPresentation` | **玩家侧一切手感**：受击（含整屏受击闪：组件 `HUD` 分类的 `HitOverlay` 图 + `HitOverlayOpacity` 最亮时的不透明度，淡出写在 `UVTGPlayerHearts::NativePaint`；图留空 = 纯红）、闪避奖励（含拖尾/闪光/overlay）、攻击突进（含拖尾）、相机、屏幕外预警、取消窗口。预览：控制台 `VTG.PreviewHitFlash`、`VTG.PreviewPerfectDodge` |
| `VTGAttackDirector` | 攻击**并发**许可（谁能出手）+ 屏幕外预警**声明**登记。`UWorldSubsystem`，**无 tick** |
| `VTGAttackPermissionService` | 行为树里问许可的 `UBTService` |
| `VTGCombatStatics` | 蓝图能调的静态函数 —— 蓝图侧的唯一入口 |
| `VTGEggCharge` | 蛋的冲撞**整招**，**不走工具箱技能槽** |
| `VTGSmokeHazard` | 烟雾/毒气类场地危害 |
| `VTGFistWindComponent` | 拳风 + 脱战回血 |
| `VTGHitboxDebug` | 调试叠加层（游戏里） |
| `VTGMontageHitboxPreview`（VertigoEditor） | 同一个叠加层画进 montage 编辑器的预览 |
| `VTGSewerEncounterComponent` / `VTGSewerBossPresentation` | 下水道这一场的编排 |
| `VTGStoryCombatLock` | 剧情锁战斗 |
| `VTGSpawnEmerge` | 中途生出来的敌人从水滩里钻出来，还有种子的藏起来 / 叫醒（`UVTGSpawnEmergeComponent`），以及两张表的行结构 |
| `VTGCombatComponent` | **近战控制**：输入入口、一格缓冲、四种窗口的判定、连招树走向、交还移动。组件名 `Combat`，在 `BP_Player_Sa` 上 |
| `VTGComboTree` | 连招配置（唯一来源）：招式和默认走向、Override、攻击类型、重复递减；`Resolve` 是唯一的解析器 |
| `VTGActionWindowNotify` | montage 上的窗口条：Buffer / Attack / Dodge / Move |
| `VTGHitEffectNotify` | montage 上的命中特效条：**打中**时在命中点播它的特效 |
| `VTGCombatTypes` | `EVTGActionWindow` / `EVTGAttackInput` / `EVTGCombatAction` / `EVTGActionResult` / `EVTGActionEnd` |
| `VTGDamageable` | 标记接口：「近战可以打到这个 C++ 类」，没有函数 |
| `VTGDamageTypes` | 受击三档 `EVTGHitWeight` + 一档的形状 `FVTGHitWeightRow`；`UVTGImpactDamageType` —— 「撞到你了」 |

---

## 不能破的规矩

> **踩到新的「改了会静默坏掉」的坑，就往这节加一条。** 这是这份文档最该维护的部分。

### 1. 玩家掉血必须用工具箱家族的伤害类型

Sa 的 `Event Point Damage` 把伤害类型 Cast 到工具箱的 `BI_DamageType` 接口，
**Cast 失败的那条分支赋值字面量 0**。纯 C++ 的 `UDamageType` 打在她身上是 **0 血**，
一声不响。

新伤害类型必须是**蓝图**且**继承** `BP_DamageType_Default`。

**范围攻击走的是另一条入口。** 工具箱的 `BP_Ability_Area`（渊蛭 Shrink Shoot、蛋的 Gas Burst、Boss 的毒气）
用 `Apply Radial Damage`，进的是 Sa 的 `Event RadialDamage`，不是 `Event Point Damage`。
这两条路各自有 `Process Damage` → `Set Health`；**改其中一条，另一条要一起看**。
以前范围那条的 `NewDamage` 没接线，扣的是点伤害那条上一次的数（多数时候是 0），所有 AOE 都打不疼。
`-run=VTGRadialDamage` 检查它还接着（不接着返回 1），`-Apply` 会重新接好。

### 2. 被打的手感看伤害类型，不看伤害量 —— 受击表

主角被打分三档：**重击**（巨大的东西砸中，如下水道 Boss 的头槌）、**普通击**（一拳、蛋的冲撞、下水道 Boss 的酸液）、**轻击**（毒雾）。
每档一行：击退、硬直、受击无敌、镜头 FOV 冲击 / 拉近 / 震屏、**眩晕画面秒数 `Daze`**（只有重击有：去色+亮处发红暗处发青+光晕+暗角+失焦+镜头拉近晃动，样子在 Combat|Hit Reaction|Daze 的 `DazeLook`，控制台 `VTG.PreviewHeavyHit` 预览）。轻击硬直为 0 = 不播受击、不打断连招。
伤害量只管扣血。

**哪一招算哪档**由它的伤害类型查表：`HitWeights` 里的条目覆盖该类型和它的子类；
没登记的，继承 `UVTGImpactDamageType` 算普通击，其余算轻击。
冷却内同档或更轻的受击被忽略，更重的一定生效。

**调数值 / 给新攻击归档**：`BP_Player_Sa` → `VTGPlayerPresentation` 组件 → **Combat | Hit Table**。
当前数值和每个伤害类型落在哪档：生成表第 4 节。

### 3. 回血不能超过 `MaxHealth_Normal`

HUD 血条、`ShowLowHealth?`、检查点、**存档**全都把 Health 当「占上限的比例」读。
超上限会画出框外的血条，而且**会存进存档**。

两种写法挑一种：走蓝图自己的 `UpdateHealthByItem(int)`（首选，clamp 只有一份实现），
或写的时候显式 `FMath::Min(Max, ...)`。**禁止裸写 `Health + Amount`。**
规则正文在 `HealForPerfectDodge` 上方。

`UVTGPlayerPresentationComponent` 现在每帧还会兜一次底（`ClampHealthToMax`），
因为药效会把上限降下来、而读档的最后一步是裸写 `Health`，顺序不归谁管
（[Combat/DrugState.zh-CN.md](Combat/DrugState.zh-CN.md)）。**那是安全网，不是许可证**——
照样别裸写。

### 4. 同一个 montage slot group 只允许一个 montage

Sequencer 和 `NE_PlayMontage_Start` 会互踢。受击、闪避、攻击都在 `DefaultSlot`。

### 5. Sequence 不勾 Restore State 会永久留下 mesh transform

**蓝图是对的但 mesh 歪了 = 就是它。**

### 6. 无敌窗口有两套机制，故意不同

| | 机制 | 为什么 |
|---|---|---|
| **受击无敌** | 清 `bCanBeDamaged` | 覆盖所有伤害路径，零蓝图改动。顺带免疫 CC |
| **闪避无敌** | **不**动 `bCanBeDamaged` | 完美闪避**需要**伤害事件真的触发才能发奖励 |

把闪避也改成清 `bCanBeDamaged`，完美闪避会**静默失效**。

代价：躲掉的一击**照样会走到每一个伤害事件**。挂在 `OnTakeAnyDamage` 上的东西都要自己问
`bDodgeInvincible`——`HandleOwnerDamaged` 现在问了（蹭漏电电弧，然后不播受击）。

### 7. `Do Once` 不进存档

只有显式蓝图变量会存。混用会让读档后状态半开半关。

### 8. 关卡初始化别放 `OnStageBegin`

检查点读档时那段整个不跑。用 `Hard Initiate` 事件。

### 9. 被打断的 montage 回调会迟到

被打断的 montage 继续跑，回调落在**下一段动作中间**。所以门禁都不读回调：
窗口查时间轴（规矩 15），再闪避锁记「上一次闪避开始的时刻」（见 [Combo 规则 5](Combat/Combo.zh-CN.md#4-规则每条只写一次)）。

### 10. 蓝图覆盖过的属性，改 C++ 默认值没用

没有报错，没有警告，就是不生效。**生成表的「谁定的」列是唯一的权威答案。**

### 11. `-Apply` 命令必须写目标值，不能写乘法

「认出旧值就乘 1.2」这种写法**重复跑会复利**。踩过两次：
一个阈值跑了四次 Apply 变成了 622.1；挥击范围的轻击新值恰好等于重击旧值，
下一次 Apply 把两档一起乘成了同一个数。

**直接写目标值**，然后 Apply 就是幂等的 —— 重跑打印 `changed=0`、不动资产。
新写的 Apply 都要满足这条。

### 12. 场地危害的遮挡检测要用 `Visibility` 并排除 Pawn

用 `WorldStatic` / `WorldDynamic` 对象类型射线，会把**不阻挡视线的触发盒**也当成障碍，
结果**范围内的伤害被全部拦掉**（烟雾伤害曾经整个失效就是这个原因）。
`Visibility` 通道 + 排除 Pawn，真正的墙体仍然挡伤害。

### 13. `SpawnSystemAttached` 默认 `bPreCullCheck = true`

Niagara 的重要度剔除**有权在远处直接不播**。对预警特效来说这就等于「攻击无预告」。
预警一律显式传 `bPreCullCheck = false`。

### 14. Overlay 材质必须开 SkeletalMesh / MorphTargets usage

否则 `SetOverlayMaterial` 在骨骼网格上会**静默变成默认材质** —— 不报错，只是不对。

### 15. 窗口是查时间轴，不是攒回调

「窗口开没开」= **当前 active 的 montage 在当前播放位置上有没有那根条**。
`UVTGActionWindowNotify` 的 Begin/End 什么都不做。
两个 montage 交叉淡出时同时存在、被打断的 montage 的 `NotifyEnd` 迟到 ——
这些都改不了「现在播到哪」，所以没有可以被砸坏的状态。
**不要再给窗口加计数器或布尔。** 和[规矩 9](#9-被打断的-montage-回调会迟到)同一族。

### 16. 连招的所有时机都在 montage 上

缓冲多早开、下一招多早能接、闪避/移动多早能取消 —— 只看 montage 上的四根条。
代码里、蓝图里、连招树里**一个时间数都没有**。拖条 = 调手感，不用编译。

### 17. 攻击的伤害由组件转发

攻击 montage 现在由 `VTGCombatComponent` 播，蓝图 Play Montage 节点上那根
`OnNotifyBegin → DealPunchDmg` 线不再经过。组件监听 montage notify window
（工具箱的 `Notify_Damage`），**只对自己当前那一招的实例**调用 `DealPunchDmg`。
新招式要有伤害，montage 上就要有一个 `Notify_Damage`。

### 18. 敌人能不能被打断：表格的格子 + montage 的窗口

**有自己的文档：[Combat/EnemyInterrupt.zh-CN.md](Combat/EnemyInterrupt.zh-CN.md)**。一句话：`DT_EnemyTypes` 每行的
Interrupt 格子（有甲一格、没甲一格）说「任何一下 / 只有收尾技 / 打不断」，敌人招式 montage 上的
`VTG Interruptible` 条说「哪几秒能打断」，条外的出手段什么都打不断。现状看 Balance 表第 7 节。

- 「收尾技」= Sa 回答 `GetStaggerInfo` 时的 Heavy：`UVTGCombatStatics::IsHeavyHit`，连招树里同键接不下去的那一招。改哪些招算收尾技：改连招树的 `Next`。架势伤害回 0（工具箱架势条已退役，规矩 19）。
- 挂了 Posture 组件的工具箱敌人（渊蛭、蛋），蓝图里的 `InterruptedBy` 会被组件每帧覆盖 —— **改表，别改蓝图**。
- 下水道 Boss 挂了 Posture 组件，行 `SewerBoss` 格子是打不断：技能全程霸体，破架是唯一的办法。
- 回归：`-run=VTGInterrupt -Test`、`-run=VTGPosture -Test` 第 28 条、`-run=VTGCombo -Test` 第 21 条。
- 这套接线由 `-run=VTGImpactLevel -Apply` 写进资产（幂等）；不带 `-Apply` 只读，并列出所有和 `BI_Ability` 打交道的蓝图。

### 19. 失衡与格挡：每个数只有一份

一直压着打，敌人头顶的细条会掉；掉空就**破架**：停住一段时间白挨打。停手一会儿，条自己回满。
人类敌人连续挨打会**举手格挡**（第一下必中，之后几率越来越高；正面不掉血，失衡掉得更快，身上闪防御全息）。举手后你还在打：他的条还多就**把 Sa 推开、马上接还手连招**（每招起手霸体，人类整套霸体），条不多就只能硬挡、可以被破；你停手他也会自己还手。他自己出招时，第一拳出去后到这招结束也是霸体，起手被打断后受击一结束就重新出手；短时间被打出太多次硬直就不再受击、下一招全程霸体。破架能穿所有霸体。破架后条从 0 涨回满，涨的这段是输出窗口。
全部规则和「改 X 去哪」速查在 [Combat/Posture.md](Combat/Posture.md)，现在的数看 Balance 表第 7 节。

**有些敌人有第二根条：外甲。** 同一个 `Posture` 组件，蓝条画在米黄条前面，永不回复，空了外壳永久脱落，之后它就按同一行的无甲数值打。
壳在的时候只亮蓝条（一次只让人读一根条），每把武器打壳值多少由连招树的 `ArmorPostureScale` / `ArmorDamageScale` 决定 —— **这就是「锤子是破甲武器」的全部实现**。
规则和现在谁有壳：[Combat/AbyssLeech.zh-CN.md](Combat/AbyssLeech.zh-CN.md)，数看 Balance 表第 7 节的「外甲」两张表。

- **数字只住这几处**：Sa 每招打多少 = 连招树 `AttackTypes` 的 `Posture`；挡住时漏多少伤害 = 连招树的 `GuardDamageScale`（按武器）；情况加成 = 项目设置 → Vertigo Combat → Posture；敌人这边（条、破架、格挡、还手、四方向受击动画）= `DT_EnemyTypes` 一行一种。敌人蓝图上的组件**只选行名**。
- **同一种敌人要不同的还手早晚：加一行**，不要在关卡里改单个实例。
- **只有 Sa 正在出招时打中的才扣失衡、才会让人类举手**。毒雾、蛋冲撞、敌人互伤都不算。
- **背后不挡**；**收尾技打格挡是倍数，不直接破防**（空手收尾技正好在格挡出现那一下附近，直接破防等于没有格挡）。
- 格挡/还手/受击方向靠 `BP_AI_Base` 伤害事件开头的 **`Resolve Incoming Hit`** 节点：它决定这一下扣多少血、要不要播受击、播哪个方向的。**改 `BP_AI_Base` 的伤害事件时别绕过它。** 没挂组件的敌人经过它原样通过。
- **一个敌人只有一根条。** 工具箱自带的架势条已退役，Sa 回它 0。不要让 Sa 回非 0。
- 破架、举手、还手都按**真实秒数**计时：AI kit 的敌人每挨一下会把自己冻住一下（`BP_AI_Base` 的 `HitStop` 节点），用敌人自己的时间会被无限拉长。
- **声音+特效**在 `DT_CombatStateCues`（一行一种状态：`DefaultGlassBreak`（空着的 `BreakCue` = 它）、`ArmorBreak_Rock`、`GuardBlock`、`CounterArmor`，以及 Sa 的 `PerfectDodgeFlash`、`PerfectDodgeTrail`、`AttackLungeTrail`）。新状态也往这张表加行，不要散落在组件或蓝图上。挡住的那一下，命中特效换成 `GuardBlock`（`UVTGHitEffectNotify` 问 `BlocksHitFrom`）。
- `BP_Enm_BarFighter` 是人类敌人的蓝本，在 CombatLab1 里摆了一个（`BarFighter_Human`）专门测这个。
- 人类敌人的「压迫感」（顿帧、出招间隔、霸体、举手几率、全息、推开、还手连招、受击上限）由 `-run=VTGEnemyAggro` 检查和种值，见 Posture.md 第 0 节和第 3 节。
- 回归是 `-run=VTGPosture -Test` 和 `-run=VTGCombo -Test` 第 15 条；`-run=VTGPosture -Apply` 补齐缺的资产（含 `BP_AI_Base` 的节点），调过的数不会被盖回去。

### 20. notify 时机和完美闪避窗口，以编辑器里调的为准

用户在 montage 上拖好的 notify、在 `VTGPlayerPresentation` 上调的 `PerfectDodgeWindow`，就是最终值。

- **工具只补缺**：notify 没有才加，有了就不动它的位置；`-Apply` 不写这些值。
- **测试只读不钉**：从 montage 上读时间、从组件上读窗口，再验证规则（比如「晚了不给奖励」按窗口算）。不能写死某个时间或窗口值，否则用户一调测试就误报。
- 下水道早期的几个 `-Apply`（`VTGSewerBossSync`、`VTGSewerAttackBalance`、`VTGSewerGasLifetime`）会把 notify 摆回固定时间，**不要再跑**。

---

## 扩展结构的接口

### 加一个敌人

1. Blueprint 命名跟上 `BP_Enm` / `BP_Boss` 约定，放在 `/Game/Characters` 下
   （这样它会自己出现在生成表里）。
2. 战斗行为有两条路：**工具箱 ability**（走 `DT_*_Phases` 表）或**自己的 VTG 组件**
   （像蛋的 `VTGEggChargeComponent`）。前者快，后者能精确控制时序。
3. 要参与攻击并发，在行为树里挂 `VTGAttackPermissionService`，
   并**显式打开 `bClaimTurnWhenAllowed`**（默认 false，所以挂了也不占许可 ——
   这就是「屏幕外预警以前对工具箱敌人从来不亮」的原因）。
4. 它打人的伤害类型按[规矩 1](#1-玩家掉血必须用工具箱家族的伤害类型)建。
5. 要吃失衡（人类还会格挡、还手）：加 `Posture` 组件，`EnemyType` 选 `DT_EnemyTypes` 的一行（[规矩 19](#19-失衡与格挡一根条每个数只有一份)）。
6. 血量：AI Behavior System 的敌人（`BP_AI_Base` 子类）**只改 `CurrentHealth` 的默认值**。头顶血条的满格是 `MaxHealth`，开局时自动等于 `CurrentHealth`，不用填。
   `-run=VTGAIKitHealth` 能查每个敌人的血量和关卡里有没有实例覆盖它。
7. 头顶血条：没被打、也没被锁定一段时间就淡出；被打或被锁定立刻出现。旋钮在 `EnemyIdentity` 组件：
   `Hide After Idle Seconds`（0 = 永不隐藏）、`Hide Fade Seconds`。它只改控件的透明度，
   所以蓝图里的 `ShowHealthBar`、死后隐藏这些照常工作。「锁定」= 锁定框框住的那个敌人；把锁定框关了，锁定就不会让血条出现。
8. 游戏中途生出来时要从地上的一滩水里钻出来：加 `SpawnEmerge` 组件，`Style` 选 `DT_SpawnEmerge` 的一行。关卡里摆好的不会钻。见 [Combat/SpawnEmerge.zh-CN.md](Combat/SpawnEmerge.zh-CN.md)。

### 给人类敌人加一招

- 招式列表在敌人蓝图的 `AIBehaviorsComponent` → `Melee Attack Animation` → `Montage` 数组，AI 从里面挑。
  `BP_Enm_BarFighter` 和两个街头混混**各有一份**，要加就三个都加。
- 一招 = 一个 montage，上面两种 notify：`ANS_AI_RotateToTarget`（起手前转向目标）和
  `ANS_HitCollision`（出拳判定，`Collision Part` 选哪只手/脚）。判定窗口从那只手/脚开始加速放到伸到最远。
- 第一个 `ANS_HitCollision` 的开始也是还手霸体的结束（规矩 19），所以别把它放在第 0 帧。
- `-run=VTGEnemyMoves -Inspect` 打印每招的 notify，以及新动画每一帧手脚的速度和位置，用来找出拳那一刻。
  `-Apply` 建了第三招 `A_UnarmedFightingAnimationsV1_7_IP_Montage`（右拳、左拳、右脚）和破架动画；无参数跑检查。

### 加一个「屏幕外攻击预警」

按**能不能提前知道时长**选：

```cpp
// 知道时长
UVTGAttackDirectorStatics::WarnIncomingAttack(Attacker, Seconds);
// 不知道时长，但有个 actor 的寿命正好等于这一招
UVTGAttackDirectorStatics::WarnWhileAlive(Attacker, WhileAlive);
```

工具箱走第二种：挂在 `BP_BossAbility_Base` 的 BeginPlay（`Set BossRef` 之后），
因为**每次施放 spawn 一个技能 actor、结束就销毁**，所以 actor 寿命 == 这一招，
26 个子类自动覆盖。标记另有 `OffScreenWarningLinger` 余辉，因为许可是在命中那一帧
释放的，不加余辉标记会正好在最需要的时候消失。

### 加一个并发参与者

```cpp
UVTGAttackDirectorStatics::AskToAttack(Self);      // 返回 false 就别出手
UVTGAttackDirectorStatics::FinishedAttacking(Self);
```

**被拒绝的 AI 不会停下** —— 它继续走行为树里「没在攻击时」的那套（逼近、绕后、后退），
那正是拒绝想要的效果。

### 连招

**连招有自己的文档：[Combat/Combo.zh-CN.md](Combat/Combo.zh-CN.md)**。
里面有 30 秒版、东西在哪、按任务的菜谱、延展地图、规则、症状排查和改完必做。
四种窗口、再闪避锁、拖尾和命中特效的条、连招配置资产，都在那里，这里不重复。

### 蓄力（按住 LMB）

**蓄力有自己的文档：[Combat/Charge.zh-CN.md](Combat/Charge.zh-CN.md)**。
一条规矩值得在这里记：**按下永远是普通攻击，蓄力只看按住多久**。继续按住，等那一拳能被接管时，
蓄力招（连招树里 `Input = Charge` 的 move，串里写 `C`）开始播起手，播到 montage 上的 `VTG Charge Hold`
就定住；蓄满松手从定住那一帧接着打出去，没满松手起手作废。拳头和锤子同一套代码，只差
`bChargeDuringRightAttack` 一个勾。蓄力招是终段，所以按重击结算，没有新档位。

### 武器

**武器有自己的文档：[Combat/Weapons.zh-CN.md](Combat/Weapons.zh-CN.md)**。
加一把新武器的清单、「拥有」和「拿着」为什么是两个变量、E 轮换什么时候能换、
每关没收是怎么实现的、每关不同 mesh 的 `Head` socket 约定、左下角转轮，都在那里。

一条规矩在这里也值得记一笔：**一招「能打到什么」分三处，每个数只有一个来源**——
威力（伤害/顿帧/失衡/范围）在连招树的 `AttackTypes`，时机在 montage 的 notify 条上，
命中中心是 montage 上 `6 Hit VFX` 条的 `Socket`。范围写 0 = 这招没调过，沿用蓝图原半径。

**武器烧掉 / 烧回来（踢的时候、按 E 的时候、打完架的时候）有自己的文档：
[Combat/WeaponDissolve.zh-CN.md](Combat/WeaponDissolve.zh-CN.md)**。
这里也记一笔它最容易被破坏的两条：**溶解只改材质参数，永远不碰可见性**（否则武器的命中中心
会悄悄掉回目标胸口），以及**烧是例外、瞬间是常态**——只有踢、按 E、进出战斗这三件会烧，
过场、读档、进新关、拾取全部一帧完成，死亡一点都不碰，所以以后新加的改武器路径默认是安全的。

还有一个查问题时容易绕远的点：**非战斗时武器不在手上，而是挂在背上**（`spine_03_x`），
而她根本没有被解除武装——`CurrentMeleeWeapon` 没变。所以「她手里是空的」不等于「她没有锤子」。
**姿势也跟着手走**：`ABP_Sa` 的战斗架势挂在 `WeaponInHand` 上，不再挂在「拥有锤子」上，
所以剧情里捡到锤子不会再让她空举着一个看不见的锤子。只有过场和剧情锁是整个收掉、背上也不挂。
挂背的位置（组件的 `BackTransform`）还没用眼睛调过。

**「能被打」和「会被锁定」已经不是同一个问题了**，这是加练招木桩时拆开的，
文档在 [Combat/TrainingDummy.zh-CN.md](Combat/TrainingDummy.zh-CN.md)。
以前 `FindNearestEnemy` 用 `FindMeleeTargets` 的返回值同时当「锁定谁」和「有没有在打架」两用，
现在中间多了 `UVTGCombatStatics::FilterLockOnTargets`：返回值是**可以锁定的**，
另一个输出 `bAnythingNearby` 是**附近有没有东西**，接到战斗开关上。
想做「能打但不该被锁定」的东西（木桩、能砸的箱子），给 actor 加 tag **`VTGNoLockOn`** 就行，
不需要类也不需要组件。注意「`InCombat` 为真但没有锁定目标」不是新状态——下水道整关都是它。

---

## 还不存在的结构

> 这节回答「我想要的那个东西现在有没有」。**要做新结构，先在这里确认缺口。**

| 想要 | 现状 | 缺什么 |
|---|---|---|
| 不同敌人 | ✅ 生成表第 3 节 | — |
| 被打的手感按招区分（推多远、受击动画、相机、无敌） | ✅ 受击表三档，按伤害类型归档（规矩 2，生成表第 4 节） | 档内不再细分；要第四档就加一行 |
| 空手 / 锤子模组 | ✅ 一把武器 = 一个 `E_MeleeType` + 一棵连招树 + `WeaponTrees` 一行（[Combat/Weapons.zh-CN.md](Combat/Weapons.zh-CN.md)） | 每关不同的锤子 mesh 还没在各图 BPLM 里设 |
| 武器出现 / 消失的表现 | ✅ 踢、按 E、打完架会烧掉再烧回来，别的一律瞬间；非战斗时挂在背上、姿势同时放松（[Combat/WeaponDissolve.zh-CN.md](Combat/WeaponDissolve.zh-CN.md)） | 挂背的位置按草图算过、没进游戏看；拾取还是瞬间出现；没有飞溅碎屑（那要一发 Niagara）；敌人武器没接 |
| 练招用的靶子 | ✅ `BP_TrainingDummy`：走近就能打、永远不被锁定、打不死（[Combat/TrainingDummy.zh-CN.md](Combat/TrainingDummy.zh-CN.md)） | 外观还是引擎的圆柱；没有专门的被打音效/特效（打击感全来自她那一下） |
| 各模组的连招 | ✅ 连招树资产，按武器选（生成表第 5 节） | — |
| 连招之间的**预输入** | ✅ 一格缓冲，Buffer 窗口决定何时能记 | — |
| 打断敌人的技能 | ✅ `DT_EnemyTypes` 的 Interrupt 格子 + 招式上的 `VTG Interruptible` 窗口（规矩 18） | — |
| 失衡（一直压着打让敌人停住） | ✅ `VTGPosture` 组件 + `DT_EnemyTypes`（规矩 19） | 只有 BarFighter 挂了；处决、破架动画、Boss 大血条上的条都没有 |
| 人类敌人格挡、还手、四方向受击 | ✅ 同一个组件 + `DT_EnemyTypes` 的 Guard / Hit Reaction 列（规矩 19） | 只对 `BP_AI_Base` 敌人；没有持续举手的循环动画；格挡/还手的音效特效是空行 |
| 连招**优先级** | ✅ `Next` 的顺序即优先级 | — |
| 每招的伤害/顿帧 | ⚠️ 仍在蓝图 `DealPunchDmg`（按 `ComboIndex` = 层数） | 等需要按招区分时，加进连招树那一行 |
| 吃没吃药影响战斗（RAW / LEASHED） | ✅ RAW 锈掉两颗心、锁住那部分血上限（[Combat/DrugState.zh-CN.md](Combat/DrugState.zh-CN.md)） | — |
| 打得好攒出来的资源 | ✅ AuxPump：命中和完美闪避充能，满了漏电；RAW 下一次命中、LEASHED 下一次完美闪避放电（范围扣架势）；漏电中躲掉的一击蹭出手的人（[Combat/AuxPump.zh-CN.md](Combat/AuxPump.zh-CN.md)） | 没进游戏试玩；敌人被电到的特效（`AuxPumpShocked` 行）空着 |

### Sa 的攻击什么时候会被打断

**有自己的文档：[Combat/SaInterrupt.zh-CN.md](Combat/SaInterrupt.zh-CN.md)**。一句话：普通击在 montage 的
`VTG Interruptible` 窗口里打断她，窗口外硬吃；重击随时打断并播大受击；轻击从不打断。
渊蛭和人类敌人打的是普通击（`BP_DamageType_Strike`）。

### ~~缺口 A~~：已由受击表补上

挂点按这里原来的设想选了伤害类型，但没有给每个伤害类型挂一份档案：伤害类型只登记档位，数值按档写三行。
为什么：[Combat/Decisions.zh-CN.md](Combat/Decisions.zh-CN.md#八受击表)。

### ~~缺口 B / C~~：已由连招 v2 补上

招式、连招、预输入见 [Combat/Combo.zh-CN.md](Combat/Combo.zh-CN.md)。为什么这样做、合并和删掉了什么：
[Combat/Decisions.zh-CN.md](Combat/Decisions.zh-CN.md#七连招-v2)。

---

## 工具与回归

commandlet 是这个项目的标准手段：只读检查、带备份的资产改写、手搭 `UWorld` 跑回归。

**改了战斗 C++ 就跑这七套**（都打印 `failures=0`）：

| `-run=` | 覆盖 |
|---|---|
| `VTGEggCharge` | 蛋的整招 + **受击表三档** + 受击无敌 + 预警登记 |
| `VTGPerfectDodge` | 闪避奖励、慢动作、回血 clamp |
| `VTGCombatStage1` | 受击反馈、相机、屏幕外预警投影 |
| `VTGCombo` | **连招回归 01–18**：01–10 是基础十项（各种连段、取消、狂按、停手、中断、打空/命中），11 是特效，12–18 是长连段、终段、特例、攻击类型、重复递减、闪避清零、缓冲过期。说明见 [Combo 第 6 节](Combat/Combo.zh-CN.md#6-改完必做) |
| `VTGCombatStage2` / `3` / `4` | 其余手感分期 |

**改了资产或加了敌人/招式，重跑两张生成表**：`-run=VTGCombatRegistry` 和 `-run=VTGBalance`。

其他战斗工具：`VTGTrainingDummy`（练招木桩 + 锁定/战斗开关的拆分）、`VTGEncounter`（战斗区 + 打完收尾，见 [Combat/EncounterClear.zh-CN.md](Combat/EncounterClear.zh-CN.md)）、`VTGCombatAudio`（打击声/风声/闪避声，自带检查）、`VTGEnemyAggro`（人类敌人的顿帧/出招间隔/霸体/全息）、`VTGAbyssLeech`（渊蛭：外甲条、montage 判定窗口、武器打甲倍数，见 [Combat/AbyssLeech.zh-CN.md](Combat/AbyssLeech.zh-CN.md)）、`VTGSmallLeech`（大渊蛭身边的小渊蛭：摆放、便宜血、LOD，见 [Combat/SmallLeech.zh-CN.md](Combat/SmallLeech.zh-CN.md)）、`VTGEyedNest`（下水道 Boss 眼巢：毒气半径，一个数带动伤害圈、预警圈、烟雾大小和持续伤害范围；`-Lab` 管 CombatLab 版眼巢 `BP_Boss_SeaMonster_CombatLab`，看到就进战；`-Apply` 还会补酸液的预警窗口、下蛋前的黏雨）、`VTGSpawnEmerge`（建两张出生表、给蛋和渊蛭挂钻出来的组件，只补缺的）、`VTGCombatTune`、`VTGCombatLab`、`VTGHitReact`、`VTGFistWind`、
`VTGGoonDamage`、`VTGAbilityWarn`、`VTGSewerCombat`、
`VTGCombatPolish`、`VTGCombatSewerPolish`。多数支持 `-Inspect`（只读）/
`-Apply`（写），写之前备份到 `Scripts/<Pass>/Backup/`。

### 手搭世界跑测试的两个坑

1. **第一次 Tick 不触发刚设的定时器** —— 要 `++GFrameCounter` + `Tick(0)`。
2. **世界时钟不会自己走** —— `World->TimeSeconds += DeltaTime` 要手动推，
   否则所有按 `GetTimeSeconds()` 算的东西（冷却、无敌窗口）在整招期间是冻住的。

### 编译

```powershell
& "G:\Epic\UE_5.3\Engine\Build\BatchFiles\Build.bat" VertigoEditor Win64 Development -Project="G:\Epic\Unreal projects\VertigoGit\Vertigo.uproject" -WaitMutex
```

- **编辑器开着就编不了**（Live Coding），要先关编辑器。
- 改完 C++ **必须重编 + 把 `Binaries/Win64` 的 DLL 一起提交**，pre-commit hook 会拦。
- 没改过的文件突然报 C2666 = unity blob 把两个匿名 namespace 并到一起了，不是你的错。

---

## 美术/音效占位

蛋的旋转动画、硬直动画、冲撞地面预警（工具箱有 `TelegraphBeam` +
`T_Telegraph_Cone_*` 没接）、五处音效。
预警贴花是 `MI_Telegraph_Circle`（**改实例不改母材质**）。

**已接受的副作用**：`BP_Ability_SpawnEggs` 不打人但也会亮屏幕外预警，
因为它也是个 ability。标记只在敌人跑到屏幕外时才画，影响很小。

---

## 想知道「为什么是这样」的时候

**三层分工**：生成表给**现在是什么**，`git log` 给**什么时候变的**，下面这些给**为什么**。

| 主题 | 文档 |
|---|---|
| **参考片量到了什么** | [Combat/ReferenceClips.zh-CN.md](Combat/ReferenceClips.zh-CN.md) |
| **为什么是这个结构 / 哪些路没走** | [Combat/Decisions.zh-CN.md](Combat/Decisions.zh-CN.md) |
| 完美闪避 | [PerfectDodge.zh-CN.md](PerfectDodge.zh-CN.md) |
| 蛋的冲撞 | [EggCharge.zh-CN.md](EggCharge.zh-CN.md) |
| 下水道这一场 | [CombatSewerPolish.md](CombatSewerPolish.md)、[SeaMonsterBoss.md](SeaMonsterBoss.md) |
| 整体手感路线图 | [CombatFeelPlan.zh-CN.md](CombatFeelPlan.zh-CN.md) |
| 架构/重构计划 | [CombatSystemPlan.md](CombatSystemPlan.md) |
| 战斗音乐、提示页 | [CombatMusicAndInfoPage.zh-CN.md](CombatMusicAndInfoPage.zh-CN.md) |
| 检查点/存档交互 | [CombatCheckpointGuide.zh-CN.md](CombatCheckpointGuide.zh-CN.md) |

`ReferenceClips` 是**唯一可以写死数字**的地方 —— 它记的是对视频的观测，观测对象不会变。
`Decisions` 一个数值都不写。

> 原来按日期写的 `CombatPolish3~8` / `CombatStage1/2/34` 十份工作日志**已经合并进上面那两份**。
> 那些日志里绝大部分是「这个数从 A 改成了 B」，而那件事现在由生成表加 git 记录。
