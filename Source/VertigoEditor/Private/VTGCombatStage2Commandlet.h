#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGCombatStage2Commandlet.generated.h"

/**
 * Combat feel, stage 2: the combat camera, and the perfect dodge's emissive overlay.
 *
 * -Apply     write: build the placeholder overlay material and hang it on the player's component.
 * -Tests     camera punch, dash blur and the overlay, on a real spawned player.
 * (no flag)  verify what is on disk, then the tests.
 */
UCLASS()
class UVTGCombatStage2Commandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGCombatStage2Commandlet();
    virtual int32 Main(const FString& Params) override;
};
