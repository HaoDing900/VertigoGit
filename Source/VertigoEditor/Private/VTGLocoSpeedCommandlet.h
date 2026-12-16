#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGLocoSpeedCommandlet.generated.h"

/**
 * Sa's walk and run: the baseline speeds, the legs that match them, and the per-map multipliers.
 *
 * -Inspect      read-only: her speeds, which blend spaces ABP_Sa plays, and what is inside them.
 * -Apply        write: blend spaces, BP_Player_Sa, ABP_Sa and the BPLM multipliers. Safe to re-run.
 * -RenameUsers  write: Blueprints that still set the retired no-running flag pick up its new name.
 * -Test         the real player and anim Blueprint at x1, x0.85 and x1.18.
 */

UCLASS()
class UVTGLocoSpeedCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGLocoSpeedCommandlet();
    virtual int32 Main(const FString& Params) override;
};
