# 完美闪避（Perfect Dodge）

闪避成功就免伤（这部分一直都有），**在无敌窗口刚开的一小段子窗口内被打到**才算完美闪避，给回血 + 短慢动作。

## 一句话结构

```
敌人伤害事件 → Branch(IsDodgeInvincible)     ← 既有：决定这一下打不打中
   true → PerfectDodge_SlowMo 事件
            → TryPerfectDodge(self)          ← 新增：决定给不给奖励
                true  → 回血 + 慢动作 + OnPerfectDodge 广播 → 继续走 SFX/VFX 节点
                false → 什么都不做（普通闪避）
   false → Process Damage（照常受伤）
```

免伤和奖励是两个窗口，故意分开：

- **免伤窗口**：四段闪避 montage 上 `UVTGDodgeInvincibleNotify` 的起止时间（F 0.083–0.520 / B 0.128–0.558 / L·R 0.083–0.502，约 0.44s）。**没有改动**，普通闪避手感原样。
- **奖励窗口**：免伤窗口开启后的 `PerfectDodgeWindow` 秒。敌人打击落得越晚，说明你闪得越早 → 只免伤不给奖励；贴着打击帧闪才给。

奖励基于真实伤害事件（`Event PointDamage` / `Event RadialDamage`），不看距离，所以在安全区乱闪刷不到血。

## 参数都在一个地方

`BP_Player_Sa` → 组件 `VTGPlayerPresentation` → Class Defaults → **Combat | Perfect Dodge**：

**当前值去 [Combat/Registry.generated.md](Combat/Registry.generated.md) 第 1 节看**
（`Combat|Perfect Dodge` 那一组），这里不抄。五个旋钮各自的含义：

| 参数 | 含义 |
|---|---|
| `PerfectDodgeWindow` | 奖励子窗口，从**免疫**窗口开启算起 |
| `PerfectDodgeHealPercent` | 回 `MaxHealth_Normal` 的百分比 |
| `PerfectDodgeSlowMoScale` | 全局时间膨胀 |
| `PerfectDodgeSlowMoDuration` | **现实时间**；定时器内部按 `Duration × Scale` 的世界时间算 |
| `bPerfectDodgeKeepsPlayerSpeed` | 开 = 世界变慢、玩家照常（`CustomTimeDilation = 1/Scale`）；关 = 玩家一起慢 |

改这五个值**不用编译、不用改资产**。
**免疫**窗口要改长短是另一件事 —— 得去动 montage 上的 notify state。

## 看起来什么样

完美闪避成功那一瞬间，`TryPerfectDodge` 同时做三件事（普通闪避一样都没有）：

| 是什么 | 在哪改 | 现在 |
|---|---|---|
| 全身罩一层材质，`PerfectDodgeOverlaySeconds` 秒后摘掉 | 组件的 `PerfectDodgeOverlay` | `MI_Dodge_Hologram`（全息） |
| 头顶闪一下（「开悟了」） | 组件的 `PerfectDodgeFlash` → `DT_CombatStateCues` 那一行 | `PerfectDodgeFlash` = `NS_Rainbow_PerfectDodge`，在 `head_x` 往上 10cm |
| 身后拖一道尾巴 | 组件的 `PerfectDodgeTrail` → `DT_CombatStateCues` 那一行 | `PerfectDodgeTrail` = `NS_Trail_PerfectDodge`，从背上长出来（`spine_03_x` 往后一点），跟着走，`Seconds` 秒后停止发射 |

- **换特效、挪位置、改拖尾长短**：改 `DT_CombatStateCues` 那一行（字段说明在 [Posture.md 第 7 节](Combat/Posture.md#7-状态反馈表-dt_combatstatecues)）。拖尾长短 = 那一行的 `Seconds`。
- **拖尾粗细**：是特效资产自己的 User Parameter `Trail Width`（打开 `NS_Trail_PerfectDodge` → User Parameters 直接改，或 `-run=VTGPerfectDodge -TrailWidth=<值>`）。这个资产现在**只有完美闪避在用**。`-Inspect` 会打印这个资产的全部 User Parameters。
- **拖尾的形状**：要的是「从背上长出来、沿着身体走过的路留在身后」。这个特效原本是挥刀用的，有三处和这个相反，已经改掉（`-run=VTGPerfectDodge -ApplyTrail`）：
  - 每个点出生时往上飞（User Parameter `EndParticle_Position`）→ 清零，点留在原地，拖尾就是走过的路；
  - 条带是一面竖墙（Ribbon 渲染器 Facing = Custom Side Vector），镜头在身后时只看到一条边 → 改成面向镜头（Screen）；
  - Curl Noise 很强，条带像水一样扭 → 关掉；
  - 水滴、水花两个发射器（灰黑色碎块，最像漏水）→ 停用，只留拖尾本身。
  拖尾的材质也可以换：`-run=VTGPerfectDodge -TrailMaterial=<SoftTofu 里 SlashTrail 材质名>`（比如 `MI_SlashTrail_LightSaber`、`MI_SlashTrail_water`），或者在 Niagara 编辑器里改 Ribbon 渲染器的 Material。长度 = 她的速度 × User Parameter `Lifetime_SlashTrail`（`-TrailLifetime=`）。
- **慢动作里拖尾照样连续**：跟着角色走的特效（那一行勾了 `bFollow`）用角色自己的时间流速。完美闪避时世界变慢、Sa 不慢，拖尾跟 Sa。`Seconds` 也按角色的时间算。
  在 Niagara 编辑器里把这几处改回去，拖尾就又会往上流。
- **以前的「残影」（复制骨骼姿势）已经整段删掉**：太贵。完美闪避换成上面的拖尾。
- **这套拖尾是完美闪避独占的**。攻击突进那一行（组件的 `LungeTrail` → `AttackLungeTrail`）原来借用同一个资产，
  每次出招都会突进，于是每一刀都留下这道拖影 —— 等于把「看到这个就是踩中了」这个 tell 摊薄掉。那一行现在是空的；
  要给突进加拖尾，填**它自己**的特效，不要指回这个。
- Overlay 材质的母材质必须开 SkeletalMesh usage（[规矩 14](CombatLevelNote.md#14-overlay-材质必须开-skeletalmesh--morphtargets-usage)）。`MM_VTGHologramBase` 已经开了。
- Sa 的骨骼没有 pelvis，骨头名都带 `_x`（`spine_01_x`…`head_x`），填 `Socket` 时照这个写。

## 反馈接口

- **SFX**：`PerfectDodge_SlowMo` 里原来那个 `Spawn Sound at Location` 还在，现在只在真的触发奖励时才播。填 Sound 资源即可。
- **VFX / Post Process**：上面那三样是 C++ 播的；要再加，接在同一条链后面（Branch 的 true 分支），和音效一个入口。
- **委托**：`OnPerfectDodge(HealthRestored)`（BlueprintAssignable，在 `VTGPlayerPresentation` 上）。HUD、相机、后处理想自己挂就绑这个，不用动 `BP_Player_Sa`。
- **UI**：心形血条（`UVTGPlayerHearts`）新增 `HealFlash`，血量回升时心格亮一下 —— 和受击时的整屏闪（`HitOverlay` 图）对称。没有新控件。

全程不加 input lock，不强制反击动画，不打断当前动作。

## 去重

**一次闪避最多给一次奖励**（`bPerfectDodgePaid`，在免疫窗口开启时清零）。比「同一次攻击只算一次」更严，顺带挡住了多段命中和毒气（按 `GasTickInterval` 周期性结算）反复刷血。

## 改了什么

C++（`Source/Vertigo`）：

- `Combat/VTGCombatPresentation.h/.cpp` — `UVTGPlayerPresentationComponent` 上加五个参数、`OnPerfectDodge` 委托、`TryPerfectDodge()`、`SetDodgeInvincible()`（notify 现在调它，顺手记窗口开启时间并重置去重标记）；`UVTGPlayerHearts::HealFlash`。
- `Combat/VTGCombatStatics.h/.cpp` — `TryPerfectDodge(Actor)`，蓝图入口，和既有的 `IsDodgeInvincible` 一个用法。

回血**走蓝图自己的 `UpdateHealthByItem(int)`**（反射 `ProcessEvent`），所以 clamp 到上限、`ShowLowHealth?` 复位这些只有一份实现。找不到那个事件时退化成直接写 `Health` 并打一条 Warning —— 蓝图改名不会静默失效。

Blueprint（`/Game/ThirdPerson/Blueprints/BP_Player_Sa`，只改一处）：

- `PerfectDodge_SlowMo` 事件头部插入 `TryPerfectDodge` + Branch，原有链接到 Branch 的 true。
- `SlowMo_Curve` Timeline 从 exec 链上摘掉（节点留在图里，没删）。它把 scale 和时长烘在曲线里，现在这两个值是组件参数。

两条 `Branch(IsDodgeInvincible)` 的接线、闪避 montage、notify 时间、普通闪避手感：都没动。

## 已知的相互作用

- **顿帧**：慢动作那 0.2 秒里玩家打中人，`PlayMeleeHitFeedback` 的 hitstop 会接管 `CustomTimeDilation`。慢动作结束时只在数值还是自己设的那个时才复位（`SlowMoPlayerDilation` 比对），不会把 hitstop 踩掉；反过来 hitstop 结束会把玩家设回 1.0，此时若全局还慢着，玩家会跟着慢剩下的几帧。不想要就关掉 Keeps Player Speed。
- **时间膨胀是全局的**：AI、montage、Niagara、定时器都跟着慢 0.2 秒。
- **不会卡住**：组件 `EndPlay` 会强制把全局时间膨胀恢复 1.0（切图、读档、死亡）。
- **只守两个入口**：`Event PointDamage` 和 `Event RadialDamage`。只发 `AnyDamage` 的敌人既不吃免伤也不给奖励 —— Combat Lab 里加新敌人时留意。
- `UpdateHealthByItem` 里有既有的 `Print String` 节点（每次回血会在日志里打一行血量 / "Health Full"），不是本次加的。

## 工具与验证

```
-run=VTGPerfectDodge -Inspect   # 只读：事件链、回血事件签名、当前五个参数
-run=VTGPerfectDodge -Apply     # 写：接线 + 停用 timeline（改前资产备份到 Scripts/PerfectDodge/Backup/）
-run=VTGPerfectDodge -ApplyLook # 写：上面「看起来什么样」那三样。只补缺的，调过的不盖回去
-run=VTGPerfectDodge -TrailWidth=<值>    # 写：拖尾资产的 Trail Width（改前备份）
-run=VTGPerfectDodge -TrailLifetime=<值> # 写：拖尾资产的 Lifetime_SlashTrail（越大越长）
-run=VTGPerfectDodge -TrailMaterial=<名> # 写：拖尾 Ribbon 的材质
-run=VTGPerfectDodge -ApplyTrail     # 写：上面「拖尾的形状」三处 + 还在胶囊中心的拖尾行挪到背上。只改没被手调过的
-run=VTGPerfectDodge -DumpTrail      # 只读：拖尾资产的发射器、渲染器朝向、模块常量
```

**想看效果不用自己去按**：PIE 里按 ~ 打开控制台，输入 `VTG.PreviewPerfectDodge L`（L/R/B/F 四个方向；加 `side` 用固定的侧面机位），会直接播闪避 montage 并强制触发一次完美闪避。后面加 `shots` 会连拍到 `Scripts/TrailPreview/`。
命令行加 `-VTGDodgeShots` 启动游戏，会自动四个方向各来一次、拍完退出。只在编辑器构建里有。

```
-run=VTGPerfectDodge -Tests     # 临时游戏世界里跑真实 payout
-run=VTGPerfectDodge            # 以上的只读组合：Inspect + 接线断言 + Tests
```

**断言条数会随每次改动增长，所以这里不写数字** —— 跑一次看 `failures=0` 就行。

覆盖的东西：窗口外不给奖励、真实 notify 开窗、窗口内给奖励、回血数额跟着旋钮走、
时间膨胀与玩家补偿都对、同一次闪避第二次不给、慢动作自行结束、两个时间膨胀都复位、
notify 结束关窗、晚到的命中算普通闪避、**回血撞上限时不溢出**。
期望值是按 `MaxHealth_Normal × PerfectDodgeHealPercent` 推出来的，不写死，
所以调这个旋钮不会把回归变成假警报。

**没有进游戏试玩**：宽容度和慢动作的观感要在 `CombatLab1` 里实测再调。

---

## 回血是有意高于单招伤害的

一次完美闪避回的血，**比战斗里任何单独一招打掉的都多**
（对照 [EggCharge.zh-CN.md](EggCharge.zh-CN.md)：撞击和烟雾都比它低）。
这是刻意的，不是数值失衡没人管：

- 会读招的玩家在残血下可以**把血打回来**，不只是活下来；
- 不会读招的玩家被温和的单招伤害照顾着，两头都宽容；
- **刷血有上限**：`bPerfectDodgePaid` 让每次闪避只结算一次，而且毒气/烟雾
  **从不**提供完美闪避判定 —— 所以站在危害里刷不到血，一次闪避 montage 就是一次。

如果实测觉得太白给，`PerfectDodgeHealPercent` 是**唯一**要动的旋钮，
组件 Class Defaults 里改，不用编译。

**回血不能超过血上限**是项目级规矩，正文在
[CombatLevelNote.md 规矩 3](CombatLevelNote.md#3-回血不能超过-maxhealth_normal)，
实现上的注释在 `HealForPerfectDodge` 上方。这里不复述。
