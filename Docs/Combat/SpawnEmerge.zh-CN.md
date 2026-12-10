# 敌人从水滩里钻出来

**这份文档回答：游戏中途生出来的敌人（召唤的蛋、以后刷出来的渊蛭）怎么从地上冒出来，以及在哪调。**
代码：`Source/Vertigo/Public/Combat/VTGSpawnEmerge.h`（`UVTGSpawnEmergeComponent`）。
数值：`Content/Characters/DT_SpawnEmerge`（怎么钻）、`Content/Characters/DT_SpawnSounds`（出生音效类）。

---

## 0. 30 秒版

- 敌人蓝图上挂 **SpawnEmerge** 组件，`Style` 选 `DT_SpawnEmerge` 的一行。现在挂了的：`BP_SeaMonster_Egg`（`EggGoo`）、`BP_Enm_AbyssLeech`（`LeechGoo`，带壳的那只继承它）。
- 它**自己会动**，不用接蓝图：敌人在游戏中途被生出来、而且脚下就是地面，就播。
- **不播的情况**：
  - 一开始就摆在关卡里的。
  - 从天上往下掉的：生出来时脚下 60cm 内没有地面就跳过。
  - 带 `VTGNoEmerge` tag 的。
- 想让摆在关卡里的敌人先藏着、到时候再钻出来：用战斗区的「种子」（`Start Hidden`），见 [EncounterClear.zh-CN.md](EncounterClear.zh-CN.md) 1.5 节。组件上对应的是 **Sleep** / **Wake**，蓝图也能直接调。

## 1. 过程

1. 出生那一刻，地上出现一滩水（贴花），按地面法线贴在地上，一开始只有 `DecalStartScale` 那么大。
2. 有 `BaseComponent` 的（渊蛭的 `BaseGoo_AbyssLeech`）：底座先从地下冒上来、从小胀大，用 `BaseSeconds` 秒。
3. 身体沿法线从地下钻出来，用 `RiseSeconds` 秒。水滩同时一直扩大，身体全出来的那一刻扩到满。
4. 身体全出来以后 AI 才开始动，能锁定、能出招。
5. 水滩满着停 `HoldSeconds` 秒，再用 `ShrinkSeconds` 秒缩没，然后删掉。勾了 `bKeepDecal` 的一直留着，敌人没了它才没。

钻的时候：
- 碰撞体从第一帧起就在最终位置，只有看得见的部分从地下开始。
- 它打得到，但锁定不到。
- 行为树是暂停的。

## 2. 表

### `DT_SpawnEmerge`（一行一种出法）

| 列 | 意思 |
|---|---|
| `Decal` | 水滩材质。空 = 没水滩，照样钻 |
| `DecalRadius` | 水滩扩满时的半径，cm |
| `DecalStartScale` | 刚出现时是满的几成 |
| `bKeepDecal` | 勾上 = 水滩不消失 |
| `HoldSeconds` / `ShrinkSeconds` | 出来后水滩停多久 / 多久缩没 |
| `BaseComponent` / `BaseSeconds` / `BaseStartScale` | 先冒出来的底座（组件名）、用几秒、一开始多大。空 = 没这一步 |
| `RiseSeconds` | 身体钻出来用几秒。这段时间里它不会动 |
| `SinkMargin` | 一开始埋得比身高再深多少，免得头顶露出来 |
| `SoundClass` | 用 `DT_SpawnSounds` 的哪一类 |

现在两行：

| 行 | 水滩 | 半径 | 底座 | 钻出来 |
|---|---|---|---|---|
| `EggGoo` | `MI_Decal_SpawnGool` | 110 | — | 0.8s |
| `LeechGoo` | `MI_Decal_SpawnGool2` | 170 | `BaseGoo_AbyssLeech` 0.5s | 1.2s |

两行的水滩都会消失（渊蛭要不要留着还没定，勾 `bKeepDecal` 就留）。

### `DT_SpawnSounds`（一行一个出生音效类）

一个「类」= 一个咖位。小怪一类，Boss 将来另开一行。

| 列 | 意思 |
|---|---|
| `Sound` | 出生时在水滩那里响一次 |
| `Volume` | 音量 |
| `OncePer` | 同一类在这么多秒内又有一只出生，就不再响。一次生三颗蛋只响一声 |

现在只有 `SeaMonsterGoon`：`Goo_Edited_Cue`，0.5 秒内只响一次。蛋和渊蛭都用它。

## 3. 改完必做

```
-run=VTGSpawnEmerge            只读：两张表的内容、谁挂了组件
-run=VTGSpawnEmerge -Apply     只补缺的：表、行、组件。已经有的不动，你在编辑器里调的值不会被冲掉
```

在游戏里看效果（编辑器版）：控制台 `VTG.Summon /Game/Characters/Monster/SeaMonsterBoss/BP_SeaMonster_Egg 450 angle=25 shots`。会在镜头前方生一颗蛋，连拍到 `Scripts/TrailPreview/emerge/`。`angle=` 是往右偏几度，免得被 Sa 挡住。

**第一次在一台机器上播某个水滩或特效，会先编译 shader，游戏会卡一阵（可能半分钟以上），不是死机。** 编译完存进 DDC，第二次就不卡了。
