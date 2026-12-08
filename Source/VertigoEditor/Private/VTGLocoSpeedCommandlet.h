#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGLocoSpeedCommandlet.generated.h"

/**
 * Sa moves 1.2x faster, and her legs keep up.
 *
 * -Inspect   read-only: where her speeds come from, which blend spaces ABP_Sa plays, and what is
 *            inside them (axis range, every sample's position and rate).
 * -Apply     write: the legacy blend space swap, the 1.2x on the two locomotion blend spaces, and
 *            the 1.2x on her movement speeds.
 * -Tests     the arithmetic and the resulting assets.
 * (no flag)  tests.
 */
UCLASS()
class UVTGLocoSpeedCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGLocoSpeedCommandlet();
    virtual int32 Main(const FString& Params) override;
};
