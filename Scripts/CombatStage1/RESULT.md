# Combat feel, stage 1 — 2026-11-29

Tools: `-run=VTGCombatStage1 [-Inspect|-Apply|-Tests]` (no flag = timings + wiring asserts + tests).
Pre-change assets in `Backup/`. Write-up in `Docs/CombatStage1.zh-CN.md`, plan in `Docs/CombatFeelPlan.zh-CN.md`.

| What | Before | After |
|---|---|---|
| Dodge F / B / L / R played length | 1.111 / 1.061 / 0.788 / 0.788s | 0.794 / 0.758 / 0.563 / 0.563s |
| Dodge commitment (can act again) | the whole montage | 0.36s |
| Dodge input gate | `IsDodging?` (a flag an interrupted montage clears from under its successor) | `IsDodgeCommitted` timestamp |
| Attack motion | none, `MOVE_None` on the spot | lunge at CurrentTarget, ≤260cm, stops 160cm short |
| Perfect dodge window | 0.15s | 0.10s, retuned for the shorter i-frames |
| Reference dash, for scale | 7-8 frames / 0.25s | — |

Blueprint edits: dodge gate condition, one `StartAttackLunge` node before the attack montage.
Montage edits: RateScale x1.4, one `Cancel Window` notify state per dodge montage.

Editor build 0 errors, `BP_Player_Sa` compile 0 errors / 0 warnings, 10/10 live tests pass,
`-run=VTGPerfectDodge` regression still passes.

Not playtested: the 0.36s cancel point, the 260/160 lunge distances and how the dodge animation
reads at rate 1.4 all need a pass in `CombatLab1`.
