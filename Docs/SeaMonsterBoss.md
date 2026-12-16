# 下水道海怪 Boss（L_SewerUnderApartment）

当前补充：[战斗与 Sewer 调整](CombatSewerPolish.md)。酸液发动距离与最大飞行距离现为 36 米，弹丸视觉及碰撞尺寸 ×2；Boss 血条等待入场分支对白结束后显示。下方早期数值记录请以这份补充为准。

基于 BossAIToolkit 搭建。Toolkit 自带资产只改了两处（都在"中毒特效"一节）：`BP_Effect_Poison` 的粒子、`BPC_StatusEffects` 结束状态特效的方式。

## 资产（`Content/Characters/Monster/SeaMonsterBoss/`）

| 资产 | 作用 |
|---|---|
| `BP_Boss_SeaMonster` | 只是个重定向，指向真正的 Boss `BP_Boss_SeaMonster_L3Sewer`（父类 `BP_Boss_Base`，模型 `EggProducer`） |
| `BP_Boss_SeaMonster_CombatLab` | L3Sewer 的子蓝图，给 CombatLab1 用：看到就进战（见下文"进战"） |
| `BP_SeaMonster_Egg` | 海怪蛋（被召唤的小怪），父类 `BP_Boss_Base`，模型 `Sea_Monster_Egg1` |
| `DT_SeaMonster_Phases` | 两行阶段数据：`SeaMonster_P1`（Boss）、`SeaMonsterEgg_P1`（蛋）。**招式数值都在这里调** |
| `BT_BossAI_Stationary` | 原地不动的行为树：沿用 Toolkit 的 `Try Activate Ability` 服务和 InCombat 判断，只转身朝向目标，没有 MoveTo / 绕圈 / EQS |
| `BP_Ability_SpawnEggs` | `BP_Ability_Summon` 的子类，只重写 `On Execute`（见下文"为什么"） |
| `ABP_EggProducer` / `ABP_SeaMonsterEgg` | 最简动画蓝图：idle 循环 → DefaultSlot → 输出，Toolkit 的 Montage 才能播 |
| `Montages/AM_*` | 招式 Montage，带 Toolkit 的 `Notify_Damage` / `Notify_Execute` 窗口 |
| `FX/P_SeaMonster_ToxicGas` / `P_SeaMonster_EggGas` | StarterContent `P_Smoke` 的绿色一次性版本 |
| `FX/P_SeaMonster_PoisonMist` | 中毒时挂在角色身上的毒雾：`P_SeaMonster_ToxicGas` 的循环、世界空间、人体大小版本 |

## 招式

| 招式 | Toolkit 能力 | 触发距离 | 说明 |
|---|---|---|---|
| 顶人 Headbutt | `BP_Ability_Hitbox`（tag `head`） | **0–2.4m，只在 Sa 在它正前方（±45°）时出** | 挥击：打人的是头上两个球 `HeadHitbox`（`spine_006`，85cm）/ `NeckHitbox`（`spine_004`，75cm），只有头扫过的地方挨打。两个球都勾了 **Absolute Scale**——眼巢的骨头是 100 倍，以前没勾，球实际是 85 米/75 米，伤害窗口一开整个房间都挨打（2026-12-09 才发现，就是「不知道哪来的」的原因）。击退，对 Sa 是重击。动画 `EggProducer_attack_headbuttUpdate`（2026-12-09 用户重做的，旧的 `EggProducer_attack` 现在只有吐酸在用）：0.42–0.79s 头往**左后**蓄力，0.79–1.10s 从左后方甩过左边、正前、到右前方 53°，头离身体中心 130–160cm，正前方够到 ~215cm（`VTG.Reach Boss_SeaMonster head` 实测）。触发条件按这个定：Boss 不转身，正前方是它每次都打得到的地方；站在它右边和背后打不到，也不会出这招。伤害窗口 **0.79–1.10s**。`AM_EggProducer_Headbutt`（24fps）上的表现，按时间：头顶红色预警 0–0.79s（到甩出为止）；0.12s 起酸性光环 `NS_AuraFX_Acid`（播到甩完 1.10s，挂在身体中间的骨头 `spine_003` 上并跟着它动——notify 的 `Socket Name` + `bFollowSocket`；`spine_003` 也是它自己受击特效用的骨头）；0.71s（甩出前 2 帧）头上的酸液飞溅 `NS_AcidSplash_Med1`。声音：吼 0.35、挥 0.79、砸 0.84。可被打断：0–0.79、1.22s 以后。在 montage 编辑器里能直接看到两个球（见 [CombatLevelNote](CombatLevelNote.md) 的 hitbox 叠加层） |
| 释放毒气 Toxic Gas | `BP_Ability_Area` + `BP_DamageType_Poison` | 0–9m | 以 Boss 为中心半径 **4.84m**（相位表 `Modifier.X` = 484，2026-12-08 从 645 缩到 75%），地面有预警圈，中毒持续 5 秒。**只改这一个数**：烟雾大小（`VTGAttackEffectNotify` 按 半径÷223 缩放）和烟雾持续伤害范围都读它。`-run=VTGEyedNest` 查看/`-Apply` 写 |
| 召唤海怪蛋 Spawn Eggs | `BP_Ability_SpawnEggs` | 0–11m | 一次 3 颗，冷却 18 秒（用户 2026-12-08 调的），生成在 Sa 周围的地面上。起手时 **Boss 正下方的地面**下**黏雨**（`AM_EggProducer_SpawnEggs` 0.05s 的 `VTGAttackEffect` notify：`NS_GooRain`、`bOnGround`（Boss 是悬空的，从它的位置往下找地面）、`ActiveSeconds` 1.05 = 蛋出来后再下 0.4 秒；这个特效本身会循环，是 notify 到时间就停止生成，不用改资产）。蛋从地上的水滩里钻出来，见 [Combat/SpawnEmerge.zh-CN.md](Combat/SpawnEmerge.zh-CN.md) |
| 吐酸 AcidSpit | `BP_Ability_Projectile` | 4.5–36m | 对 Sa 是普通击。**头顶红色预警**：`AM_EggProducer_AcidSpit` 上的 `VTG Attack Warning` 窗口 0–0.85s（起手到酸液出口），拖两头就能改。Boss 的 `EnemyFeedback` 勾了 `bWarnOnlyWhereMarked`：**只有标了这个窗口的招才预警**：吐酸和顶人有，毒气、下蛋现在不预警，想要就给那个 montage 也拖一个窗口 |
| 蛋：毒气爆发 Gas Burst | `BP_Ability_Area` + Poison | 0–2.8m | 蛋只在玩家靠近时喷毒，60 血 |

- 原地不动：行为树没有移动任务，移动速度全 0；胶囊体在导航网格上挖空（NavArea_Null），蛋不会生成在 Boss 身下。
- 召唤蛋 / 毒气共用的 `EggProducer_added_animation_choking` 的 root 骨骼会平移约 37，放完再弹回；Root Motion 没开，所以胶囊不动、模型在地上“滑”。已在这个动画上勾 **Force Root Lock**（只有这两个 montage 引用它）。以后给 Boss 换动画，先看 root 骨骼有没有位移，有就同样勾上。
- 进战：L3Sewer 开局**打不动**，`CombatTrigger` = `Take Damage`，由关卡脚本（入场对白那里的 `StartBossEncounter`）开战。所以把它摆进别的地图，它永远不会打。
- **CombatLab 版** `BP_Boss_SeaMonster_CombatLab`：L3Sewer 的**子蓝图**，只改三处——看到玩家就进战（`On Sight`，视野 30m、70°）、开局能打、死了不写下水道通关记录（`bEndsSewerCombatOnDeath` 关掉）。招式、失衡、毒气半径全跟着 L3Sewer 走，改 L3Sewer 就是两个一起改。`CombatLab1` 里摆的是它。`-run=VTGEyedNest -Lab` 查看，`-Lab -Apply` 重建并把 CombatLab1 里的旧 Boss 换掉。
- Boss 死亡时（`OnBossDeath`）场上所有蛋一起死。
- 血量 1000、攻击力 10（伤害 = 攻击力 × 表里的 DamageMultiplier）。

## 关卡摆放

`L_SewerUnderApartment` 隧道下方的深坑其实被一堵整面墙（`SM_Cube80`，X≈-3750）分成两间。玩家从东侧的竖井（≈ -2450, 2600）掉下来，所以 Boss 放在**东侧房间**靠西墙的位置，面朝竖井，相距约 10m。
新增 `NavMeshBounds_SeaMonsterLair`，只覆盖东侧房间（原有 NavMesh 只到 Z -438，召唤蛋需要导航网格）。

关卡里原来的两个人类敌人（`BP_Enm_BarFighter`，走道上和下层隧道里各一个）已换成 `BP_SeaMonster_Egg`，位置和朝向不变，贴地放置；换之前确认过关卡蓝图、其他 Actor 和 Sequence 都没有引用它们。注意：Boss 死亡时会清掉场上**所有**海怪蛋，包括这两个。

## 检查点

关卡里放了两个 `VTG Checkpoint`（检查点系统见 `Docs/SaveSystem.md` §4）：

| Id | Order | 位置 | 复活点 |
|---|---|---|---|
| `SewerStart` | 0 | PlayerStart 上，开局即存 | PlayerStart |
| `SewerLairDrop` | 10 | 下层管道里，蛋之后、竖井之前（X≈-2450） | X≈-2350，面朝竖井（竖井在 X -2100~-1800） |

Boss 战死亡 → Retry → 回到竖井口，Boss 和蛋全部重置。复活点故意离身后的蛋 >7m：太近的话主角的软锁定会把她转过去面朝蛋。
这关没有 BPLM / 开场演出，所以不需要按 `Get Resume Checkpoint` 跳过什么。

## 主角攻击打不到 Boss 的原因与修改

`BP_Player_Sa` 的拳头（`DealPunchDmg`）原来：
1. `Sphere Overlap Actors` 的 Class Filter 写死 `BP_AI_Base` —— 只有 AI Behavior System 的敌人会被找到；
2. 用 `Apply Damage`（普通 `DamageType`）—— 只触发 AnyDamage。Toolkit 的 Boss 只处理 Point/Radial Damage，并且要求伤害类型实现 `BI_DamageType`。

修改（不针对 Boss 特判）：
- 新增 C++ `UVTGCombatStatics::FindMeleeTargets`（`Source/Vertigo/.../Combat/VTGCombatStatics.*`）：范围内**会对伤害做出反应**的 Pawn（实现 VTGDamageable，或蓝图里处理了 Point/Any/Radial Damage），永远不返回调用者自己。两套 AI 都满足，无人机这类不处理伤害的 Pawn 不会被选中。
- `DealPunchDmg` 和软锁定 `FindNearestEnemy` 都换成 `FindMeleeTargets`；`FindNearestEnemy` 去掉了 Cast To BP_AI_Base，`CurrentTarget` 改为 Actor 类型（只用于 IsValid / GetActorLocation）。
- 伤害节点换成 `Apply Point Damage` + `BP_DamageType_Default`，和枪走同一条通道。`BP_AI_Base` 用 `UsePointDamage?` 二选一处理 Point/Any，不会重复扣血。

死亡的敌人不再算目标：`CanReceiveDamage` 先过 `UVTGCombatStatics::IsAlive`（有 `UVTGCombatComponent` 看它的 IsAlive；AI Behavior System 敌人看 `Dead?`；Toolkit 的 Boss / 蛋看 `BPC_Boss_Behavior.Health > 0` —— Toolkit 自带的 `IsAlive?` 接口函数是空的，永远返回 false，不能用）。所以尸体不会被软锁定、不会挨打，周围没活着的敌人就退出战斗模式。`BP_Player_Sa` 的 Tick 转向条件也从 `Is Valid(CurrentTarget)` 换成了 `Is Alive(CurrentTarget)`，`CheckEnemyTimer` 从 0.5 秒改成 0.1 秒：实测打死最后一个敌人后 0.1 秒内解锁并退出战斗。

## 为什么要 `BP_Ability_SpawnEggs`

Toolkit 的 `BP_Ability_Summon` 用 `GetRandomLocationInNavigableRadius`：在 2D 半径内取**任意**导航网格点（实测把蛋刷到了 16m 高的上层走道），查询失败时直接刷在 Boss 身上。子类改用 `GetRandomReachablePointInRadius`（从 Boss 前方 3m 出发、与地面连通的点），失败就跳过。

另：召唤用 `Priority Enemy` 而不是 `Self Only` —— Toolkit 给 "Self" 打分是按缺失血量（75% 血以上为 0），`Self Only` 的召唤在满血时永远不会放。

## 验证

在真实关卡里用 `-game` 跑过一遍（玩家传送进房间、保持不死、记录 45 秒）：三个招式都放出、蛋喷毒、Boss 位移 0、`DealPunchDmg` 打 Boss 1000→990、Boss 死后蛋全部死亡。6 个改动/新增蓝图用 `CompileAllBlueprints` 编译 0 错误 0 警告。修改前的 `BP_Player_Sa` 和关卡备份在 `Saved/SeaMonsterBoss/`。

## HUD Boss 血条

屏幕底部居中、黑魂/如龙式：名字（Egg Mother）在上，细长血条在下。
- 被打时红条立刻掉，后面的浅黄"伤害残影"停 0.7 秒再追上来；一套连击的总伤害显示在右侧，停手 1.5 秒后消失。
- 进战淡入；Boss 死后空血条停 2.5 秒再淡出；脱战（Toolkit 重置 Boss）直接淡出。

| 部分 | 位置 |
|---|---|
| 逻辑（C++） | `Source/Vertigo/.../UI/VTGBossHealthBar.*`：残影、伤害数字、淡入淡出；时长参数可在 WBP 的 Class Defaults 里改 |
| 外观 | `Content/Widget/BossHealthBar/WBP_BossHealthBar`：按控件名绑定（`BossNameText` / `HealthBar` / `DamageTrailBar` / `DamageText`），颜色字体随便改 |
| 挂载 | `UVTGBossHealthBarComponent`（Boss 上的 `BossHealthBar` 组件）：填 Display Name 和 Bar Class。从同一 Actor 上带 `Health` / `MaxHealth` / `InCombat` 属性的组件读数据（即 Toolkit 的 `BPC_Boss_Behavior`），所以**其它 Toolkit Boss 加上这个组件就有同款血条** |

Toolkit 自带的 `WB_BossHealth` 只在它的 Demo 玩家里创建，`BP_Player_Sa` 不会用到，所以不会出现两条血条。

### 血条材质：大型海怪 Boss 专用（海水青血 + 一点红血）

**所有大型海怪 Boss 的血条都用这个效果。** 现在用在目孵巢（模型 `EggProducer`）上。

![参考](Images/SeaMonsterBossBar_Ref1.png)
![游戏里 1440p 截图，上面是参考](Images/SeaMonsterBossBar_Result.png)

- 调参只改 `Content/Widget/BossHealthBar/MI_BossHealth_SeaMonster`，不要改母材质 `M_BossHealth_SeaMonster`（脚本生成，重跑会覆盖）。
- 给新的海怪 Boss 用：Boss 蓝图 → `BossHealthBar` 组件 → Caustics → `Caustic Overlay Material` 选这个 MI，`Caustic Overlay Opacity` 填 **1**（小于 1 会透出底下通用的血条）。

| 想改什么 | 参数 |
|---|---|
| 红色的范围 | `BloodAmount`（大 = 红的地方多）、`BloodSoftness`（边缘软硬） |
| 红色的亮度 | `BloodGain`、`BloodColor`；暗红底色是 `BloodDarkColor` |
| 海水颜色 | `DeepColor`（最暗处）、`WaterColor` + `HazeGain`（网边的青雾） |
| 青色网纹 | `WebGain`、`WebContrast`、`WebColor` |
| 白色亮点 | `SparkGain`、`SparkSharpness`（大 = 点更小更尖） |
| 网格大小 | `CellScale`（大 = 格子更小更密） |
| 流动速度 | `FlowSpeed`（0 = 静止） |
| 血条换了尺寸 | `Aspect` = 宽 ÷ 高，现在 1098 ÷ 12 = 91.5 |

- 看效果：游戏里控制台输入 `VTG.PreviewCombatHUD`。
- 改 shader 本身：`Scripts/BossHealthSeaMonster/liquid.hlsl`，默认值在同目录 `apply.py`。关掉编辑器后跑 `run.sh`，会重建母材质并出对比图；实例里改过的参数会保留。
- 贴图是 `T_SeaMonsterCaustic`（512，设了 Never Stream）。原来的 2048 贴图走流送，离屏渲染时只拿到模糊的低清 mip。
- 旧的 `FX/M_BossHealth_CausticHUD` 已不用。重跑旧的 `VTGSewerBossSync` commandlet 会把它换回来，别跑。

## 蛋的头顶血条

和人类敌人同一个 `WBP_EnemyHealthBar`（屏幕空间，150×12）：满血时隐藏，第一次被打出现，跟着掉血，死后 0.6 秒隐藏。和人类敌人一样，一段时间没被打、没被锁定也会淡出（旋钮在 `EnemyIdentity` 组件，见 `CombatLevelNote.md`「加一个敌人」第 7 条）。

- 挂载：`BP_SeaMonster_Egg` 上的 `HealthBar` 组件 = C++ `UVTGEnemyHealthBarComponent`（`Source/Vertigo/.../UI/VTGEnemyHealthBarComponent.*`），Widget Class 填 `WBP_EnemyHealthBar`。
- 血量从同一 Actor 上带 `Health` / `MaxHealth` 的组件读（Toolkit 的 `BPC_Boss_Behavior`），变化时调用控件的 `UpdateHealthUI(CurrentHealth, MaxHealth)`，蛋蓝图里不用加节点。
- 开局自动放到模型包围盒上方 `Height Above Owner`（25）处；想手动摆位置就关掉 `Place Above Owner`。
- 其他 Toolkit 小怪要血条，加这个组件、填 Widget Class 即可。

## 音效与战斗音乐

### 2026-10-30 Boss / egg 音效变体更新

当前 11 个战斗 SoundCue 使用 `MonsterNCreatures/BST09_BEASTIARIUM_VENOMBRUTE/...DESIGNED_KIT` 的同类素材，各 3 个 source；下方早期 Foley 素材表仅为历史记录。
每次播放通过 Random（Without Replacement）选择素材，再通过 Modulator 在原有音高中心的 96%–104% 内随机微调。保持 Cue 的整体音高、音量、衰减和并发配置；原始 SoundWave 不修改。

| Cue 后缀 | 同包素材（编号） |
|---|---|
| EggMother_Roar | attack_long 03 / 01 / 02 |
| EggMother_Swing | attack_medium 03 / 01 / 02 |
| EggMother_Slam | attack_medium 04 / 02 / 05 |
| EggMother_Gas | breath_long 02 / 01 / 03 |
| EggMother_AcidSpit | attack_long 04 / 03 / 05 |
| EggMother_Hurt | hit 03 / 01 / 02 |
| EggMother_Death | death 01 / 02 / 04 |
| EggMother_EggDrop | other 01 / 02 / 03 |
| SeaEgg_Gas | attack_short 04 / 03 / 05 |
| SeaEgg_Hurt | hit 05 / 04 / 03 |
| SeaEgg_Death | death 03 / 04 / 05 |

更新命令：`-run=VTGCombatPolish -AudioVariations`；重新加载验证追加 `-VerifyOnly`。更新前备份保存在 `Scripts/SewerAudioVariations/Backup/`。旧的 CombatPolish / SewerFX 全量修复会覆盖音频，运行后需重新应用此命令。

### 早期配置记录

素材全部来自项目里已有的音效包（ProSoundCollectionBonusSounds / Foley），没有改动它们：每个声音在 `Audio/` 下做了一个自己的 SoundCue（音高范围、随机、3D 衰减），原始 wav 不动。

| Cue | 内容 | 用在 |
|---|---|---|
| `SC_EggMother_Roar` | 男声低吼 ×2 随机，音高 0.5–0.58，**同时最多 1 个**（降调后约 6 秒长，连续放招不会叠） | 顶人蓄力 0.35s、召唤 0.1s、毒气 0.1s |
| `SC_EggMother_Swing` / `SC_EggMother_Slam` | 挥动呼啸（降调）/ 低频冲击 | 顶人 0.79s / 0.84s（伤害窗口开始） |
| `SC_EggMother_Gas` | 中段漏气，音高 0.7–0.8（约 3 秒，和毒气喷发的时长一致） | 毒气 0.6s |
| `SC_EggMother_EggDrop` | 湿击，降调 | 召唤 0.7s（蛋出现） |
| `SC_EggMother_Hurt` | 低吼，音量 0.55，**同时最多 1 个**（连击不会叠成一片） | 受击 |
| `SC_EggMother_Death` | 低吼 + 低频冲击混合，音高 0.44 | 死亡 |
| `SC_SeaEgg_Hurt` / `SC_SeaEgg_Gas` / `SC_SeaEgg_Death` | 湿击升调 / 短漏气 / 骨裂 + 湿击 | 蛋受击 / 喷毒 0.8s / 死亡 |

- 招式、受击音效 = 对应 Montage 上的 **Play Sound** 通知（`Montages/AM_*`），想换声音或挪时间直接在 Montage 里改。主角打中时已经有自己的击打声，所以受击只加怪物的声音，不再叠击打声。
- Boss 用 `SA_Large`（整个巢穴都听得到），蛋用 `SA_General`（远处的蛋听不到）。
- **死亡音效和战斗音乐**：C++ 组件 `UVTGEnemyAudioComponent`（`Source/Vertigo/.../Audio/`），Boss 和蛋上的 `EnemyAudio` 组件。和血条一样从 `BPC_Boss_Behavior` 读 `Health` / `InCombat`，蓝图里不用加节点：
  - **战斗音乐（2026-11-22 改）**：Boss 的 `EnemyAudio` 现在填 `Music Track Id` = `SewerBoss`，`Combat Music` 留空，音源和音量都在 `/Game/SFX/BGM/DT_CombatMusic` 这张共用表里（当前 `881454__cat-fox_alex__drum-loop_deep-4_95bpm`，音量 0.6）。进战淡入（2 秒），循环；打死后再响 1.5 秒淡出（3 秒）；没打死就脱战（Toolkit 重置 Boss / Retry）直接淡出。
  - `Death Sound`：血量归零时在怪物位置播一次。
  - 换音乐 / 改音量：改 `DT_CombatMusic` 的 `SewerBoss` 行，别动组件。详见 [CombatMusicAndInfoPage.zh-CN.md](CombatMusicAndInfoPage.zh-CN.md)。**`Combat Music` 填了资产会盖掉 `Music Track Id`**，所以要留空。

## 中毒特效

中毒的身上特效是 Toolkit 的状态效果对象 `BP_Effect_Poison` 的 `ParticleEffect`，由 `BPC_StatusEffects.OnSpawnParticle` 挂到角色根组件上。
- `ParticleEffect`：`P_Poisoned`（绿色光斑）→ `P_SeaMonster_PoisonMist`（和海怪喷的毒气同一个材质/颜色）。毒雾在世界空间里生成，角色走动时会拖在身后。
- `BPC_StatusEffects.OnDestroyParticle`：`Destroy Component` → `Deactivate`。粒子是 Auto Destroy 生成的，停止发射后剩下的雾自然散掉（约 2 秒）再自动销毁，不会一帧消失；燃烧、流血的特效同样受益。
- 调毒雾浓度 / 范围：`P_SeaMonster_PoisonMist` 的 Spawn Rate（9）、Sphere 半径（38）、粒子大小（40–65）、寿命（1.6–2.2 秒）。

## 锤子把 Boss 锤飞的原因

`BP_Player_Sa` 的 `MeleeWeapon`（手上的锤子模型）原来是静态网格默认碰撞 BlockAllDynamic，会挡 Pawn。挥锤时锤子插进 Boss 胶囊体，Boss 的移动组件把自己"推出"重叠 —— 实测一套连招把 Boss 推开 470。伤害本来就由 `FindMeleeTargets` 球形查询决定，锤子模型不需要碰撞，已改成 NoCollision（实测伤害照常，Boss 位移 0；对蛋同样有效）。

## 可以继续做的

- 毒气目前复用 `choking` 动画（和召唤同一个），有专门的喷气动画可以直接换 `AM_EggProducer_ToxicGas` 的片段。
- 二阶段：在 `DT_SeaMonster_Phases` 加一行，再把 Boss 的 `Phases` 数组加上切换条件即可。
