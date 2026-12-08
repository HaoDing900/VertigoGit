#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGCombatStage1Commandlet.generated.h"

/**
 * Combat feel, stage 1: dodge recovery, attack cancels and attack motion (Docs/CombatFeelPlan.zh-CN.md).
 *
 * -Inspect   read-only: the dodge and attack graphs pin by pin, plus the dodge montages' rates and notifies.
 * -Apply     write: dodge rate and cancel windows, the attack lunge call, the dodge re-entry gate.
 * -Tests     the resulting timings and the lunge, in a temporary game world.
 * (no flag)  inspect + wiring asserts + tests, from whatever is on disk.
 */
UCLASS()
class UVTGCombatStage1Commandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGCombatStage1Commandlet();
    virtual int32 Main(const FString& Params) override;
};
