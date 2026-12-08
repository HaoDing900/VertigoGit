# Combat feel, stage 3 — 2026-11-29

Tools: `-run=VTGCombatStage3 [-Apply|-Tests]`. Pre-change assets in `Backup/`.
Write-up in `Docs/CombatStage34.zh-CN.md`.

| What | Before | After |
|---|---|---|
| Afterimages | none | pool of 5 poseable-mesh ghosts, one every 0.04s for 0.22s, 0.18s life |
| Ghost fade | — | `Fade` scalar on the material, 1 to 0 |
| Ghost material | — | placeholder `/Game/VFX/Combat/M_VTG_Afterimage` (unlit translucent blue) |
| Hit light | none | pooled point light at the impact, intensity by hit weight, quadratic falloff over 0.35s |
| Weapon smear hook | none | `OnHitLanded(Target, Location, Weight)` delegate |

Triggers: attack lunge start and dodge i-frame start. No Blueprint graph edits.
Editor build 0 errors, 8/8 live tests pass.

# Combat feel, stage 4 — 2026-11-29

Tools: `-run=VTGCombatStage4 [-Audit]`. No asset writes at all.

| What | Before | After |
|---|---|---|
| Lock-on marker | none on screen | C++ Slate corner brackets + direction tick on `CurrentTarget` |
| Sizing | — | from the target's own on-screen height, DPI aware, clamped 16-400px |
| Hit reaction tiers | one reaction per direction | **not done** - the AI kit ships 4 direction variants and no strength variants |

The audit prints the evidence: `BP_Enm_BarFighter` / `BP_AI_Base` both resolve to
HitReact_Front/Back/Left/Right and nothing else. The per-hit weight that would select a tier already
exists (derived from hit stop in stage 2); it needs a second set of reaction animations.

9/9 live tests pass. The screen projection itself is not covered (no viewport in a commandlet) -
the reticle's placement needs a PIE check.
