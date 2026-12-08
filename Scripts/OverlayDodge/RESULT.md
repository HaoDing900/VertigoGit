# MM_OverlayDodge — 边缘强亮，内部半透明 — 2026-12-03

资产：`/Game/Cyberpunk_Gigapack/Materials/Master/MM_OverlayDodge`
（Unlit / Translucent / Surface，完美闪避时盖在 Sa 身上的 overlay，见 [[perfect-dodge-reward]]）

工具：`Scripts/OverlayDodge/inspect.py`（只读，导出 `inspect.json`）、`apply.py`（备份+改+存）。
跑法（编辑器可以不开，但见文末）：

```
"G:/Epic/UE_5.3/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "<project>/Vertigo.uproject" ^
  -run=pythonscript -script="<project>/Scripts/OverlayDodge/apply.py" ^
  -EnablePlugins=PythonScriptPlugin -unattended -nosplash -nopause -stdout
```

改之前的资产在 `Backup/`。`apply.py` 可重复跑：接线只接一次，数值每次都重写。

## 问题

Emissive = `Lerp(Center_Glow, Edge_Glow, Fresnel)`，但 `Edge_Glow` 比 `Center_Glow` 还暗，
而且整条链没有任何倍数，最亮只到 0.85 —— 边缘永远亮不起来、也到不了 bloom 阈值。
Opacity 那条还把 caustics 乘在了整个表面上，连边缘一起压暗。

## 改了什么

接线（两处）：

| 位置 | 之前 | 之后 |
|---|---|---|
| Emissive 的 Lerp A/B | 直接接 `Center_Glow` / `Edge_Glow` | 各自先乘一个新的强度标量 |
| Opacity 的 Multiply B | 直接接 caustics 的 `Blend_Lighten` | `Lerp(caustics, 1.0, Fresnel)` —— caustics 只压暗身体，边缘保持实心 |

数值：

| 参数 | 之前 | 之后 |
|---|---|---|
| `Edge_Glow` | 0.133, 0.428, 0.854（偏暗的蓝） | 0.55, 0.95, 1.0（近白青） |
| `Center_Glow` | 0.323, 0.753, 0.847 | 0.06, 0.38, 0.55（压深，让边缘跳出来） |
| `Edge Glow Intensity` | 不存在 | **6.0**（新增） |
| `Center Glow Intensity` | 不存在 | **1.5**（新增） |
| `Edge/Center Transition`（Fresnel 指数） | 5.0 | 3.5（边缘带更宽） |
| Fresnel BaseReflectFraction | 0.10 | 0.04（内部更干净） |
| `Opacity Center` | 0.20 | 0.18 |
| `Opacity Edge ` | 1.0 | 1.0（没动） |

另外补了 `bUsedWithMorphTargets`，否则带 morph target 的脸在 overlay 下会掉成默认材质。

## 调参入口

想更亮/更暗只动 `Edge Glow Intensity`（1 以下就不会 bloom 了）。
边缘带太宽太窄动 `Edge/Center Transition`（大=窄）。
内部透不透动 `Opacity Center`。身体上流动的那层水纹是 `Caustics Intensity` / `Speed` / `Caustics Scale`。

## 没做的

没进游戏看过。编辑器当时是开着的 —— 磁盘上已经是新版本，但开着的那个编辑器里是旧的内存副本，
**先关掉编辑器再重开**（别先 Save All，否则旧副本会把改动盖回去）。
资产在 git 里还是 untracked，没提交。
