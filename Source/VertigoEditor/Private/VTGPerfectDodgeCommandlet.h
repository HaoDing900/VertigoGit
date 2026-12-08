#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGPerfectDodgeCommandlet.generated.h"

/**
 * Perfect dodge: gate the existing PerfectDodge_SlowMo payout on the reward sub-window.
 *
 * -Inspect   read-only: the PerfectDodge_SlowMo chain, the heal event's signature and the
 *            perfect-dodge knobs as they are saved on the player's presentation component.
 * -Apply     write: insert TryPerfectDodge + a branch at the head of PerfectDodge_SlowMo and take
 *            the baked SlowMo_Curve timeline off the exec chain, since C++ now owns the slow motion.
 * -ApplyLook write, idempotent: the look of a payout. Adds DT_CombatStateCues rows PerfectDodgeFlash
 *            (rainbow flash at Sa's head) and PerfectDodgeTrail (Niagara trail, stops after Seconds) only
 *            when missing, points the component's empty handles at them, swaps the placeholder overlay
 *            for MI_Dodge_Hologram, and turns on its base material's skeletal-mesh usage if it is off.
 * (no flag)  verify from disk: assert the wiring above, with nothing loaded from this run's edits.
 */
UCLASS()
class UVTGPerfectDodgeCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGPerfectDodgeCommandlet();
    virtual int32 Main(const FString& Params) override;
};
