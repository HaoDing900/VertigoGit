#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGAbilityWarnCommandlet.generated.h"

/**
 * Toolkit abilities raise the player's off-screen marker.
 *
 * Every boss ability in the kit derives from BP_BossAbility_Base, so one call at the top of the
 * base class covers the Gas Burst, the AOE and everything added later - nothing per-ability opts in.
 *
 * -Inspect   read-only: the base class's graphs, variables and where the call would go.
 * -Apply     write: Warn Incoming Attack on the ability's own start, aimed at the boss that owns it.
 * -Test      the regression above, against a world built by hand.
 * (no flag)  inspect.
 */
UCLASS()
class UVTGAbilityWarnCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGAbilityWarnCommandlet();
    virtual int32 Main(const FString& Params) override;
};
