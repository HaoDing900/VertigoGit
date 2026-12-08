# VTGCombatTune

Sa 的近战扫描半径，以及敌人地面预警贴花的出处。
完整说明见 `Docs/CombatPolish4.zh-CN.md`。

```
-run=VTGCombatTune           只读：每一处 FindMeleeTargets 的半径 + 预警材质链的全部参数
-run=VTGCombatTune -Apply    写：挥击范围 ×1.5
```

| 位置 | 旧 | 新 |
|---|---:|---:|
| EventGraph 的 Select Float A（重） | 300 | 450 |
| EventGraph 的 Select Float B（轻） | 200 | 300 |
| FindNearestEnemy 的搜索半径 | 500 | **没动**（那是锁定范围不是打击范围） |

备份在 `Scripts/CombatTune/Backup/`。

预警红圈 = `Content/AI/BossAIToolkit/Assets/Decals/Materials/MI_Telegraph_Circle`
（母材质 `M_Telegraph`，贴图 `T_Telegraph_Cricle`）。改实例，别改母材质——四种预警共用它。
