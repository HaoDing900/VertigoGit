#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGCombatStage3Commandlet.generated.h"

/**
 * Combat feel, stage 3: the attack-lunge trail and the hit light. (The pose-copy afterimages it
 * once built were removed: too expensive. The lunge now plays a Niagara trail row instead.)
 *
 * -Apply     write, idempotent: add the DT_CombatStateCues row AttackLungeTrail if missing and point the
 *            player component's empty LungeTrail at it. The row carries no effect: it used to borrow
 *            the perfect dodge's trail, so every swing looked like a dodge payout. -Apply clears that
 *            one asset off the row if it finds it, and leaves any other choice alone.
 * -Tests     a lunge plays its cue, lays no pose copies and never the dodge's streak; the hit light;
 *            on a real spawned player.
 * (no flag)  verify what is on disk, then the tests.
 */
UCLASS()
class UVTGCombatStage3Commandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGCombatStage3Commandlet();
    virtual int32 Main(const FString& Params) override;
};
