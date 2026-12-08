#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGImpactLevelCommandlet.generated.h"

/**
 * Gives Sa's hits an impact level the Boss AI Toolkit understands, so a finisher can break an
 * enemy's ability.
 *
 * How the toolkit decides: when an enemy is hit it asks the damage causer GetStaggerInfo (the
 * BI_Ability interface) and gets a HitType back; an enemy that is mid-ability stops it only if that
 * HitType is in its InterruptedBy list. HitType changes nothing else - outside an ability every hit
 * already plays a hit react. Sa never answered the question, so every hit she landed was Light.
 *
 * What -Apply writes:
 *   BP_Player_Sa       implements BI_Ability; GetStaggerInfo returns Heavy when
 *                      UVTGCombatStatics::IsHeavyHit (the attack playing is a finisher), else Light.
 *                      Posture damage stays 0, as before - the posture meter is not in use.
 *   BP_SeaMonster_Egg  InterruptedBy = Heavy: a finisher breaks its Gas Burst.
 *   The sewer boss keeps InterruptedBy empty: its abilities are armoured, that is how it gets out
 *   from under pressure.
 *
 * -run=VTGImpactLevel           read-only: current state, and every Blueprint that talks to BI_Ability
 * -run=VTGImpactLevel -Apply    idempotent; backups in Scripts/ImpactLevel/Backup/
 */
UCLASS()
class UVTGImpactLevelCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGImpactLevelCommandlet();
    virtual int32 Main(const FString& Params) override;
};
