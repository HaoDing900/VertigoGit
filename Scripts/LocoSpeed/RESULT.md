# VTGLocoSpeed

Sa 移速 ×1.2，腿跟上。完整说明见 `Docs/CombatPolish3.zh-CN.md`。

```
-run=VTGLocoSpeed -Inspect   只读：四档速度、ABP 播哪些 BlendSpace、每个 BlendSpace 的轴与采样
-run=VTGLocoSpeed -Apply     写：见下表
-run=VTGLocoSpeed            只读 + 脚步审计
```

| 资产 | 改动 |
|---|---|
| `BlendSpace_Sa_Loco` | 速度轴 0..497.6→0..597.1；采样点 Y ×1.2；RateScale ×1.2（待机除外） |
| `BlendSpace_Sa_Hammer` | 同上 |
| `ABP_Sa` | `BS_Sa_NoRunningLegacy` → `BlendSpace_Sa_LocoSlightSlow` |
| `BP_Player_Sa` | 事件图四个 Set MaxWalkSpeed 字面量 ×1.2；组件默认 250→300 |

备份在 `Scripts/LocoSpeed/Backup/`。
C++ 侧：`VTGPlayerAudioComponent::RestrictedRunSpeedThreshold` 300 → 360。

脚步审计：三个 BlendSpace 都是 11 个采样里 10 个带 `VTGFootstepNotify`，共 20 个
（没带的是待机）。脚步是 notify 不是定时器，动画快 1.2 倍脚步自动快 1.2 倍。

**已知**：`BlendSpace_Sa_LocoSlightSlow` 没加速（不在指定名单里），走到那个状态会滑脚。

## 2026-11-29 第二轮

- `ABP_Sa` 换回 `BS_Sa_NoRunningLegacy`（`BlendSpace_Sa_LocoSlightSlow` 和
  `BlendSpace_Sa_Loco` 采样级别完全相同，换进去等于拿掉了"不能跑"的上限）
- `BS_Sa_NoRunningLegacy` ×1.3（轴 479.2 → 622.9）
- 两档受限速度改为原值 ×1.3：273 → 354.9、340 → 442
- `RestrictedRunSpeedThreshold` 改成**直接写死 400**（原来是每次 Apply 都 ×1.2，
  跑了四次变成 622.1；现在 Apply 幂等，重跑 `changed=0`）
