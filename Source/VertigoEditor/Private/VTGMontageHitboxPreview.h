#pragma once

/**
 * Boss AI Toolkit hitboxes in the montage editor's preview, the same as the in-game overlay (UVTGHitboxDebug):
 * red, dim outside the damage windows (Notify_Damage) and bright inside them, following the bones as you scrub.
 * Shown or hidden with the same switch (Vertigo -> Combat Hitboxes / VTG.ShowHitboxes, enemy-attack kind).
 *
 * Which shapes: the montage is found in a phase table's ability (Visuals.AnimMontage), that ability's
 * ComponentTag names the boss components it hits with, and the Blueprints using that table own those
 * components - the same lookup BP_BossAbility_Base does at run time. A montage no table uses shows nothing.
 */
namespace VTGMontageHitboxPreview
{
/** One line: the damage windows and the hitboxes this montage would show (for commandlets and the log). */
FString Describe(const class UAnimMontage* Montage);
void Startup();
void Shutdown();
}
