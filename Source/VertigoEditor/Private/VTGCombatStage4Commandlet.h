#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGCombatStage4Commandlet.generated.h"

/**
 * Combat feel, stage 4: the lock-on marker, and what hit-reaction tiers would actually take.
 *
 * -Tests     the lock-on gate and its screen maths, on a real spawned player.
 * -Audit     read-only: which hit reactions the enemies in play actually have.
 * (no flag)  both.
 */
UCLASS()
class UVTGCombatStage4Commandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGCombatStage4Commandlet();
    virtual int32 Main(const FString& Params) override;
};
