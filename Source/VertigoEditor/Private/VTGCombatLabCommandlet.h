#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGCombatLabCommandlet.generated.h"

/**
 * The Combat Lab starts in combat, wired in the level's own Blueprint.
 *
 * -Inspect   read-only: what the level Blueprint already has on BeginPlay.
 * -Apply     write: Event BeginPlay -> Get Player Character -> Ensure Combat Mode.
 * (no flag)  inspect.
 */
UCLASS()
class UVTGCombatLabCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGCombatLabCommandlet();
    virtual int32 Main(const FString& Params) override;
};
