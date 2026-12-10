#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGEyedNestCommandlet.generated.h"

/**
 * The sewer boss (Eyed Nest / 眼巢, BP_Boss_SeaMonster_L3Sewer) - its tuning that lives in assets.
 *
 * -run=VTGEyedNest           read-only: Toxic Gas's radius, and the gas notify on AM_EggProducer_ToxicGas
 *                            (how its visual follows the radius).
 * -run=VTGEyedNest -Apply    Toxic Gas radius = GasRadius below (a target value, never a multiplication -
 *                            CombatLevelNote rule 11). Only written while it is still the previous value
 *                            the tool knows about, so a radius tuned by hand afterwards is left alone.
 *                            Also, each only when missing: a VTG Attack Warning on AM_EggProducer_AcidSpit (start ->
 *                            spit), goo rain (NS_GooRain on the floor under the boss, stopped after the eggs are out) on AM_EggProducer_SpawnEggs,
 *                            and the boss's WarningEffect with bWarnOnlyWhereMarked (only marked moves warn).
 *                            Headbutt (once): a warning from the start to the hit, NS_AuraFX_Acid on spine_003 3 frames into it until
 *                            the hit ends, and the acid splash on its head moved to 2 frames before the hit.
 *                            Headbutt animation (once, while the montage still plays EggProducer_attack): swaps in the user's
 *                            EggProducer_attack_headbuttUpdate and moves the hit to its full-circle whip, 0.79-1.10, with the
 *                            warning, splash, aura, swing/slam sounds and first interruptible window following it.
 *                            Headbutt reach: the boss's "head" hitboxes get absolute scale (the bones are 100x, so they
 *                            were 85 / 75 m), and the phase table only lets it fire with Sa in front within 240 cm.
 * -run=VTGEyedNest -Lab [-Apply]  BP_Boss_SeaMonster_CombatLab, a child of the sewer boss for CombatLab1: starts the
 *                            fight On Sight, hittable from the start, death does not end the sewer fight. -Apply makes /
 *                            updates it and swaps the sewer boss placed in CombatLab1 for it (map backed up first).
 *
 * One radius drives the whole gas: the toolkit's damage area and ground warning ring (the ability's Radius,
 * from the row's Modifier.X), the lingering cloud's damage radius (AVTGSmokeHazard reads the same Radius),
 * and the cloud's size (UVTGAttackEffectNotify scales by Radius / EffectReferenceRadius).
 */
UCLASS()
class UVTGEyedNestCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    virtual int32 Main(const FString& Params) override;
};
