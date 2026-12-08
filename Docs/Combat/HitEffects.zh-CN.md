# 敌人被打、破架、破甲时的样子

**这份文档回答「Sa 打中敌人时溅出什么、破架/破甲时播什么、在哪调、怎么加新的一类」。**
敌人自己发出的声音（招式、发现、待机、死亡）在 [CombatAudio.zh-CN.md](CombatAudio.zh-CN.md)。

现在每种敌人用哪一类、每一类填的是哪个特效，**只看 [Balance.generated.md](Balance.generated.md) 第 7 节
「被打、破架、破甲时的样子」**，这里不抄。

---

## 0. 30 秒版

| 想改 | 去哪 |
|---|---|
| 某种敌人被打出什么（血、石头……） | `DT_EnemyTypes` 那一行的 **Hit Effect** 分组 |
| 某一类长什么样（换特效、加声音、调大小） | `/Game/Characters/DT_HitEffects` 那一行 |
| 收尾技溅得更大 | 填同名的 `.Large` 那一行（比如 `Blood.Cyan.Large`） |
| 破架的玻璃碎 | `DT_CombatStateCues` 的 `DefaultGlassBreak`（所有没自己选的敌人都用它） |
| 某种敌人破架不要玻璃 | 那一行的 `BreakCue` 选别的行 |
| 渊蛭的壳碎 | `DT_CombatStateCues` 的 `ArmorBreak_Rock` |
| Sa 自己的打击火花（拳头、锤头那一下） | 她招式 montage 上的 `VTG Hit Effect` 条，不在这里 |

---

## 1. 一下打中，屏幕上有两样东西

| 是什么 | 谁决定 | 在哪调 |
|---|---|---|
| **Sa 的火花**（`Sa_Hit1` / `Sa_Hit2`；满蓄力那一下是 `NS_Hit_ChargedAttack`） | 她这一招 | 她 montage 上的 `VTG Hit Effect` 条。锤子的条 `Socket` 填的是 `Head`，所以火花从锤头出 |
| **敌人的材质反应**（血、碎石） | **被打的那种敌人** | `DT_EnemyTypes` 的 Hit Effect → `DT_HitEffects` 的一行 |

两样播在**同一个点**：敌人身上离拳头 / 锤头最近的那一点。被举手挡住的那一下两样都不播，换成 `GuardCue`。

---

## 2. 分类：`DT_HitEffects` 的行名就是分类

行名用点分层，从大到小：

```
Blood            血
  .Cyan          青色的血（蛋、渊蛭）
    .Mid         普通一下
    .Large       收尾技
  .Red           红色的血
    .Mid / .Large
Impact           打在硬东西上
  .Rock          石头（渊蛭的壳）
  .Wave          （空着，等你填）
Other            （空着，等你填）
```

- **加一类 = 加一行**，名字照这个格式起（比如 `Impact.Metal`、`Blood.Green.Mid`）。不用改代码，也不用在别处登记。
- **大小规则只有一条**：收尾技（连招接不下去的最后一下）会去找把 `.Mid` 换成 `.Large` 的那一行；
  那一行**不存在或者是空的**就还是播 `.Mid`。所以 `Blood.Cyan.Large` 现在是空的 = 收尾技也播普通的血。
  不叫 `.Mid` 的行（比如 `Impact.Rock`）没有大小之分。
- 每一行的格子和 `DT_CombatStateCues` 一样（同一个结构）：`Effect`、`EffectScale`、`Sound`、`Volume`、
  `Seconds`（几秒后停止发射，0 = 让它自己结束）、`Overlay`（盖在敌人全身的材质）。
  `Socket` / `Offset` / `bFollow` 在这里**不起作用**——位置永远是命中点。
- 想让某一类带打击声，直接填那一行的 `Sound`。

---

## 3. 每种敌人选哪一类：`DT_EnemyTypes` 的 Hit Effect 分组

| 列 | 什么时候用 |
|---|---|
| **Hit Effect** | 平时 |
| **Hit Effect While Armored** | 外甲还在的时候（只有 `MaxArmor > 0` 的行能填）。**碎甲的那一下也算打在甲上**，所以那一下是碎石不是血。空着 = 用 Hit Effect |

**两列都空着** = 不走这张表，还是这个敌人 `Combat Feedback` 组件上的 `HitEffect`（这张表出现以前的做法，
播在敌人身上固定的位置，血一掉就播）。**填了任何一列**，`Combat Feedback` 上的那个就不再播，免得一下出两份血。

只有挂了 `Posture` 组件的敌人读这一行（现在：渊蛭、水母蛋、人类）。

---

## 4. 破架和破甲

| 什么 | 在哪 | 空着的意思 |
|---|---|---|
| **破架**（失衡条打空） | 那一行的 `BreakCue` | **= `DefaultGlassBreak`**（玻璃碎声 + 玻璃碎特效）。大部分敌人都用这个，所以不用每行去选 |
| **破甲**（外甲打空，只有渊蛭） | 那一行的 `ArmorBreakCue` | 没声没特效 |

- 想让某种敌人破架不要声音也不要特效：在 `DT_CombatStateCues` 加一行什么都不填的，`BreakCue` 选它。
- `DefaultGlassBreak` 以前叫 `PostureBreak`，2026-12-07 改名；之前指着它的行（`Human` / `HumanBat` / `SewerBoss`）现在是空着的，也就是用默认。
- 渊蛭破甲后进入硬直的那声叫（`pain_02`）在 `AM_AbyssLeech_YieldNRecover` 上，**破甲和破架都会叫**——两种破用的是同一段 montage，这是你选的。

---

## 5. 工具和测试

| 命令 | 做什么 |
|---|---|
| `-run=VTGEnemyCues` | 只读：每一类、每种敌人选的类、破架/破甲用的行，以及渊蛭/水母蛋 montage 上的声音和特效 notify |
| `-run=VTGEnemyCues -Apply` | 改名 `PostureBreak` → `DefaultGlassBreak`、加 `ArmorBreak_Rock`、建 `DT_HitEffects`（只补缺的行）、给敌人音效加距离衰减、给待机声；**只写一次**：两种敌人的 Hit Effect 格子、渊蛭的 `ArmorBreakCue`、montage 上的 notify（`Scripts/EnemyCues/Written.txt` 是记号，之后都归你） |
| `-run=VTGEnemyCues -Test` | 甲上是石头、碎甲那一下也是石头、没甲是血、收尾技只在 `.Large` 有内容时才换、没有行名指着不存在的行、每个声音 notify 都在 |
| `-run=VTGBalance` | 重新生成第 7 节的表 |

代码：`UVTGPostureComponent::HitEffectFor` / `PlayHitEffect`（选哪一行、播），`UVTGHitEffectNotify::PlayFor`（命中点），
`UVTGStateCues::DefaultBreakCue`（空着的破架）。
