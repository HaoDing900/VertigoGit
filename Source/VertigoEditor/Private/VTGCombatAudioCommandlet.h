#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGCombatAudioCommandlet.generated.h"

/**
 * Combat sounds: how loud a hit is, what a kick whooshes like, what a perfect dodge rings like.
 * Rules and where to tune: Docs/Combat/CombatAudio.zh-CN.md.
 *
 * -Inspect   read-only: the sound notifies on every combo montage, the hit-sound assets and their classes.
 * -Apply     write, only what is missing (never puts a tuned value back):
 *              the two Sound Classes (light / heavy hit), Sa's two hit cues, the enemies' hit sounds
 *              into the light class, DealPunchDmg asking GetPunchHitSound, the kick whooshes on the
 *              kick montages, and the perfect dodge's sound on its cue row.
 * (no flag)  tests.
 */
UCLASS()
class UVTGCombatAudioCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGCombatAudioCommandlet();
    virtual int32 Main(const FString& Params) override;
};
