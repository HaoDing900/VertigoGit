# VTGHitReact

Sa 的受击反馈。完整说明见 `Docs/CombatPolish3.zh-CN.md`。

```
-run=VTGHitReact -Inspect   只读：GetHit 里有哪些 clip、原有 montage 的构造
-run=VTGHitReact -Apply     写：建四个 montage + 接到 VTGPlayerPresentation
-run=VTGHitReact            只读
```

新建（`Content/Characters/Sa/Anm/GetHit/`）：

| Montage | 来源 | 长度 |
|---|---|---:|
| `AM_Sa_HitReact_F` | `Sa_Hit_F_Inplace` | 1.167s @2.0x = 0.583s |
| `AM_Sa_HitReact_B` | `Sa_Hit_B_Inplace` | 同上 |
| `AM_Sa_HitReact_L` | `Sa_GetHit_FL_Inplace1` | 同上 |
| `AM_Sa_HitReact_R` | `Sa_Hit_FR_Inplace` | 同上 |

DefaultSlot，混入 0.1s / 混出 0.25s。原有的 `Sa_GetHit_FL_Inplace1_Montage` 没有改动。

`BP_Player_Sa` 的 `VTGPlayerPresentation` 上接了血效
`NS_BulletHit_Cyan_Mist_SlightRed` 和这四个 montage，备份在 `Scripts/HitReact/Backup/`。

反馈本身绑在 `OnTakeAnyDamage` 上，**蓝图图表一个节点没改**。

## 2026-11-29 第二轮

击退旋钮从 `HitKnockbackSpeed`（cm/s）改成 **`HitKnockbackDistance`（厘米，默认 110）**：
组件读 Sa 自己的摩擦与刹车参数，模拟滑行并二分求解要给引擎多少初速度。
参考片里找不到玩家被打的片段（两段 clip 只有 6.71s 和 9.51s），
所以 110 是占位值，等实际测量数字。
