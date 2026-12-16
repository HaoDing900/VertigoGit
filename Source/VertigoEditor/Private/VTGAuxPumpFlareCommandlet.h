#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGAuxPumpFlareCommandlet.generated.h"

/**
 * Makes the big flash of the AuxPump leakage (emitter Flare of NS_Sa_ElectrictyCharged) differ every time:
 * random length, width and duration, and it turns while it is lit. Everything else in the system is left alone.
 *
 * -run=VTGAuxPumpFlare            writes the asset (safe to run again)
 * -run=VTGAuxPumpFlare -Inspect   only lists the emitter's modules and inputs
 *
 * The amounts are user parameters of the system (FlareScaleMin, FlareScaleMax, FlareSpin), tuned in the asset.
 * Running this again keeps whatever they have been set to.
 */
UCLASS()
class UVTGAuxPumpFlareCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGAuxPumpFlareCommandlet();
    virtual int32 Main(const FString& Params) override;
};
