# Perfect dodge — 2026-11-29

Tools: `-run=VTGPerfectDodge [-Inspect|-Apply|-Tests]` (no flag = inspect + wiring asserts + tests).
Pre-change asset in `Backup/`. Full write-up in `Docs/PerfectDodge.zh-CN.md`.

| What | Before | After |
|---|---|---|
| Reward trigger | any hit inside the ~0.44s i-frame window | only a hit within 0.15s of the window opening |
| Heal | none | 5% of MaxHealth_Normal, through the Blueprint's own UpdateHealthByItem |
| Payouts per dodge | unlimited (gas ticks, multi-hit swings) | one |
| Slow motion | baked SlowMo_Curve timeline | 0.4x for 0.2s real, both component knobs |
| Tuning | curve asset + montage notifies | VTGPlayerPresentation class defaults (5 knobs) |
| Feedback hooks | the sound node in PerfectDodge_SlowMo | same node (now only on a real payout) + OnPerfectDodge delegate + hearts HealFlash |
| Normal dodge feel | - | unchanged: i-frame windows, montages and both damage gates untouched |

Blueprint edit: one branch at the head of `PerfectDodge_SlowMo`, timeline taken off the exec chain.
Editor build 0 errors, `BP_Player_Sa` compile 0 errors / 0 warnings, 14/14 live tests pass.

Not playtested: the 0.15s window and the 0.2s slow motion still need a pass in `CombatLab1`.
