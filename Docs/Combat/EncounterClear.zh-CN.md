# 战斗区与「打完了」收尾演出

**这份文档回答：怎么让「最后一个敌人倒下」播一段慢动作收尾，以及哪些敌人算、哪些不算。**
代码：`Source/Vertigo/Public/Combat/VTGEncounter.h`（`AVTGEncounter` + `UVTGEncounterClearSubsystem`）。
数值：`Content/Characters/DT_EncounterClear`。

---

## 0. 30 秒版

1. 在关卡里放一个 **VTG Encounter**（Place Actors 里搜 "VTG Encounter"）。
2. 把橙色框拉到盖住这场仗的敌人，在 Details 里点 **Gather Enemies In Area**。
3. **Clear Effect** 选一行：`Heavy`（Boss / 关键战）、`Light`（普通战）、`None`（不放，默认）。
4. 完事。名单里最后一个敌人死的那一刻播收尾。

不换相机。没有检测范围。

---

## 1. 谁算「这场仗的敌人」

**只有名单（`Enemies`）里的。** 名单是你定的，不是距离定的。

| 情况 | 结果 |
|---|---|
| 练招木桩 | Gather 永远不收（它带 `VTGNoLockOn` tag）。手动塞进去也不会死，所以这场永远打不完——别塞 |
| 隔壁房间的敌人 | 不在这个框里就不收。那是另一个战斗区 |
| 分波次、后面几波先藏着 | 下一波单独放一个战斗区，勾 **Start Hidden**（见下面「种子」）。藏着的也算活的，所以它那一场要等它们出来、打完才算 |
| 运行时刷出来的敌人 | 蓝图调 `AddEnemy`；刷怪器还没刷完时 `Hold Open = true`，刷完设回 false |
| 范围技一下打死两个 | 算离 Sa 最近的那个是「最后一个」，演出对着它 |

「死了」用的是全项目统一的 `UVTGCombatStatics::IsAlive`：人类敌人看 `Dead?`，工具箱敌人看行为组件的 `Health`。

### 1.5 种子：敌人先藏着，到时候从地上钻出来

敌人照常摆在关卡里、照常 Gather，然后在这个战斗区的 **Encounter | Seed** 里：

| 字段 | 意思 |
|---|---|
| `Start Hidden` | 勾上 = 名单里的敌人开局藏起来 |
| `Wake After` | 选**另一个**战斗区：那一场打完，这些敌人就出来。空着 = 只有蓝图调 `Wake Enemies` 才出来 |
| `Wake Delay` | 那一场打完后等几秒再出来（默认 1.5，让收尾慢动作先播完） |

- **藏着的时候**：看不见、没有碰撞（Sa 不会撞到、锁定不到、打不到）、不动、不出声，也不会自己进战。
- **出来的时候**：挂了 `SpawnEmerge` 的（蛋、渊蛭）按自己那一行从水滩里钻出来；没挂的直接出现。钻完以后，本来「出生就进战」或「看到就进战」的敌人直接进战；`Take Damage` 的还是等被打。
- **用 trigger / 事件叫醒**：关卡蓝图里拿到这个战斗区，调 **Wake Enemies**。不管 `Wake After` 有没有填都能用。
- **读档**：`Wake After` 那一场读档前就打完了 → 这些敌人直接在场，不播钻出来。这一场自己也打完了 → 它们早被存档删掉，什么都不发生。不用存任何东西。
- 想试：编辑器版控制台 `VTG.Seed SeaMonster_Egg`（把关卡里的蛋全藏进一个临时种子），再 `VTG.Wake`。

只测过工具箱敌人（蛋）。人类敌人（AI Behavior System）藏起来能用，但它们没有 `CombatTrigger`，醒来后要自己看到 Sa 才进战。

## 2. 什么时候**不**播

- **读档进来时这场已经打完了**：敌人早就没了，战斗区一次都没见过它们活着 → 安静地算打完，不播。所以**不需要存任何东西**。
- **Sa 也死了**（同归于尽）。
- **正在播 Sequence 或正在对话**。播到一半开始了也会立刻停、时间立刻恢复——过场绝不会被慢放。
- **`Hold Open` 还开着的时候最后一个死了**，之后才关掉：算打完，不播（那一刻已经过去了）。
- 同一时间只播一个。

不管播不播，**`On Cleared` 事件都会触发**（参数是最后一个敌人），关卡蓝图可以接开门、存档、对话。

## 3. 演出里有什么（`DT_EncounterClear` 一行）

所有时间都是**真实秒数**，和慢动作无关。

| 列 | 意思 |
|---|---|
| `TimeDilation` | 慢到多少。0.05 ≈ 定格，1 = 不慢。**所有人一起慢，Sa 也慢** |
| `HoldSeconds` / `EaseOutSeconds` | 定住多久 / 多久恢复到正常速度 |
| `ZoomBlur` + `ZoomBlurSize` | 径向模糊特效，以最后一个敌人在屏幕上的位置为中心。空 = 不放 |
| `ZoomBlurSeconds` | 模糊持续多久。0 = 跟慢动作一起结束 |
| `CameraShake` + `Scale` | 震屏。`bShakeOnRelease` 勾上 = 时间恢复那一刻才震（全速一抖）；不勾 = 击杀瞬间震（在慢动作里慢慢晃） |
| `Desaturate` / `Vignette` / `ChromaticAberration` | 慢动作期间的后处理，随恢复淡出 |
| `PostProcessMaterial` | 可选的后处理材质，同样淡入淡出 |
| `Sound` | 击杀瞬间播一次（2D） |
| `Banner` + `BannerSeconds` | 可选的「CLEAR」之类控件，时间恢复时加到屏幕上。现在两行都空着 |

想要第三档就加一行，战斗区下拉里会出现。

### Zoom Blur 为什么不是挂在敌人身上

`NS_Zoom_Blur_01_Always` 是一张朝向相机的大面片，模糊从面片中心往外放射。
直接放在敌人位置，狭小房间里墙、柱子、Sa 自己挡在镜头前时，被挡住的那块就不会模糊。
所以代码把它放在**相机→敌人那条线上、离相机 50 单位**的地方，再按距离缩小尺寸。
屏幕上的位置和大小跟放在敌人身上一样，但永远不会被挡住。特效的时钟被反向抵消掉慢动作，
所以它按真实时间播，不会被拉长 20 倍。

## 4. 和别的系统的关系

- **完美闪避的慢动作**：收尾开始时先把它取消，世界时间只有一个主人。
- **锤子烧掉**：打完架本来会立刻把锤子从手上烧掉。现在会等最后一下的动作和慢动作都结束才烧（在 `UVTGWeaponDissolveComponent` 里判断），否则慢放里会看到锤子先没了、挥锤动作才结束。
- **最后一击自己的顿帧**：顿帧计时器跑在世界时间上，慢动作期间它也被拉长——最后一击会「定」得更久，这是预期的。
- 没有战斗区、想手动播（比如剧情里的 Boss 死亡）：蓝图节点 **Play Encounter Clear**（给一行 + 一个世界坐标）。

## 5. 改完必做

```
-run=VTGEncounter              回归（打印 ENCOUNTER TESTS PASSED）
-run=VTGEncounter -CreateTable 只在表不存在时建表；表已存在就不动
-run=VTGEncounter -Place=<地图>  只读：列出地图里能算进战斗区的 pawn 和已有的战斗区
   加 -Write [-Row=Heavy] [-Only=<名字片段>]：在这些敌人周围放一个 VTG_Encounter 并存图（先备份到 Scripts/EncounterClear/Backup/）
```

`CombatLab1` 里已经放了一个：`VTG_Encounter`，只框了 5 个 `BP_SeaMonster_Egg`，档位 `Heavy`。渊蛭和 BarFighter 不在里面。

回归覆盖：两个都死才算、销毁同帧也算、读档后静默、HoldOpen、同帧多死取最近、空行、Sa 死了不播、Gather 过滤、不叠播、Stop 恢复时间；种子：藏着时碰不到/锁不到/不进战、上一场打完才出来并进战、上一场读档前就打完则直接在场、没填 Wake After 只认 Wake Enemies。
**回归只验逻辑，不验画面**——模糊的大小、震屏的手感要在游戏里看。
