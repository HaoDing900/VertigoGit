# Combat feel, stage 2 — 2026-11-29

Tools: `-run=VTGCombatStage2 [-Apply|-Tests]` (no flag = verify + tests).
Pre-change assets in `Backup/`. Write-up in `Docs/CombatStage2.zh-CN.md`.

| What | Before | After |
|---|---|---|
| Camera shake on a landed hit | one fixed scale | scaled by the hit's own hit stop (0.05-0.20s → x1-x2) |
| FOV | never moved | 4° in and back out over 0.12s, per hit |
| Dash / lunge | no camera response | motion blur held at 1.0 for 0.2s, override restored |
| Perfect dodge | heal, slow motion, sound hook | plus an emissive overlay on every skeletal mesh for 0.25s |
| Overlay material | — | placeholder `/Game/VFX/Combat/M_VTG_PerfectDodgeOverlay` (unlit additive cyan Fresnel rim) |

No Blueprint graph edits: the camera rides on `PlayMeleeHitFeedback`, which the attack graph already calls.
Both camera effects capture the value they find and put it back, so the existing camera system is untouched.

Editor build 0 errors, `BP_Player_Sa` compile 0 errors / 0 warnings, 8/8 live tests pass,
stage 1 and perfect dodge regressions still pass.

Not playtested. Not done from the stage 2 plan: the Idle/Combo/Dash arm-length tiers, which belong
to the Blueprint's own `Action Cam_Target Arm Length` / `ToggleCombatMode` path.
