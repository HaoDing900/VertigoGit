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
