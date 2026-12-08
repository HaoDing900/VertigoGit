#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGCombatTuneCommandlet.generated.h"

/**
 * Two numbers that live in assets rather than in code: Sa's melee reach, and where the enemies'
 * ground telegraph actually comes from.
 *
 * -Inspect   read-only: every Find Melee Targets call and its radius, and the Boss AI Toolkit
 *            telegraph material chain with its parameters.
 * -Apply     write: the melee radius.
 * (no flag)  inspect.
 */
UCLASS()
class UVTGCombatTuneCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGCombatTuneCommandlet();
    virtual int32 Main(const FString& Params) override;
};
