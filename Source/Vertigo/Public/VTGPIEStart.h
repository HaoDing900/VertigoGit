#pragma once
#include "CoreMinimal.h"

#if WITH_EDITOR
class UWorld;

/**
 * What the editor toolbar asked the next Play to start at. Filled by the editor module right before
 * PIE begins; read by AVTGLevelManagerBase. Applies only to a PIE world of the same map that nobody
 * travelled into with an explicit stage - so after the first Open Level it is inert, exactly like the
 * BPLM's own TestStage. Compiled out of packaged builds.
 */
struct VERTIGO_API FVTGPIEStart
{
    bool bActive = false;
    FName Map;          // short map name, as GetCurrentLevelName(World, true) reports it
    FName Stage;        // None = whatever the level would use anyway
    FName SubStage;     // None = the stage's default flow
    bool bFromViewport = false;
    FTransform Viewport;

    static FVTGPIEStart& Get();
    /** True when this request is meant for World. */
    bool AppliesTo(const UWorld* World) const;
};
#endif
