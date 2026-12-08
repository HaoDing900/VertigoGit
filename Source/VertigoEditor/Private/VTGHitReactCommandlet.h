#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGHitReactCommandlet.generated.h"

/**
 * Sa reacting to being hit: the montages, and the component knobs that drive the rest.
 *
 * -Inspect   read-only: which GetHit clips exist, how long they are, and what the one authored
 *            montage is made of, so the new ones can be built the same way.
 * -Apply     write: a montage per direction, and the player's reaction knobs.
 * (no flag)  tests.
 */
UCLASS()
class UVTGHitReactCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGHitReactCommandlet();
    virtual int32 Main(const FString& Params) override;
};
