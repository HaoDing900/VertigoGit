#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGSmallLeechCommandlet.generated.h"

/**
 * Small leeches around the big one (AVTGSmallLeech + UVTGLeechColonyComponent).
 *
 * -run=VTGSmallLeech           read-only: what exists, and the numbers on it.
 * -run=VTGSmallLeech -Apply    make what is missing, leave what exists alone (values tuned in the editor stay):
 *                                NS_BulletHit_Cyan_Small (the cyan blood without its smoke and drips),
 *                                DT_HitEffects row Blood.Cyan.Small (that effect at half size),
 *                                LOD1 / LOD2 on the AbyssLeech mesh (50% / 25% triangles) if it has only LOD0,
 *                                BP_SmallLeech, and a LeechColony component on BP_Enm_AbyssLeech.
 * -run=VTGSmallLeech -Test     regression: layout, hittable-not-lockable, hit direction, hiding, dying.
 * Backups: Scripts/SmallLeech/Backup. Rules: Docs/Combat/SmallLeech.zh-CN.md.
 */
UCLASS()
class UVTGSmallLeechCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    virtual int32 Main(const FString& Params) override;
};
