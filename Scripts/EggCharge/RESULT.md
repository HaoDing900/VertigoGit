# VTGEggCharge

Egg 的「发现 → 预警 → 旋转冒气冲撞 → 爆酸液 → 硬直」攻击。
完整说明见 `Docs/EggCharge.zh-CN.md`。

## 命令

```
-run=VTGEggCharge -Inspect   只读：BP_SeaMonster_Egg / BP_BossAbility_Base / BP_Ability_Charge /
                             DT_SeaMonster_Phases（含 SeaMonsterEgg_P1 整行）/ BPC_Boss_Behavior
-run=VTGEggCharge -Apply     写：给 BP_SeaMonster_Egg 加 EggCharge 组件，然后跑测试
-run=VTGEggCharge            26 项实跑测试
```

## 本次写入

| 资产 | 改动 | 备份 |
|---|---|---|
| `BP_SeaMonster_Egg` | SCS 加一个 `EggCharge`（`UVTGEggChargeComponent`）节点 | `Scripts/EggCharge/Backup/` |

蓝图图表、原有组件、`DT_SeaMonster_Phases`（含 Gas Burst 技能）**都没有改动**。

## 结果

```
EGG apply: compile errors=0 warnings=0
EGG apply: added EggCharge to BP_SeaMonster_Egg
EGG TEST failures=0          (26 项)
```

同时跑过：`VTGPerfectDodge` / `VTGCombatStage1` / `VTGCombatStage2` /
`VTGCombatStage3` / `VTGCombatStage4`，全部 failures=0。

## 代码

- `Source/Vertigo/Public|Private/Combat/VTGEggCharge.{h,cpp}` —— 组件本体
- `Source/VertigoEditor/Private/VTGEggChargeCommandlet.{h,cpp}` —— inspect / apply
- `Source/VertigoEditor/Private/VTGEggChargeTests.inl` —— 24 项测试
- `Source/VertigoEditor/Private/VTGEggChargeRegression.h` —— friend 访问 + 伤害探针
