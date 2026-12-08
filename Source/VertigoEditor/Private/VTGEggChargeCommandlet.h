#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGEggChargeCommandlet.generated.h"

/**
 * The Egg's spot-telegraph-charge attack.
 *
 * -Inspect   read-only: what the Egg, the toolkit's ability base and the phase table already carry.
 * -Apply     write: the attack's own assets and the wiring that is not code.
 * -Tests     the charge state machine, on a real spawned Egg.
 * (no flag)  tests.
 */
UCLASS()
class UVTGEggChargeCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGEggChargeCommandlet();
    virtual int32 Main(const FString& Params) override;
};
