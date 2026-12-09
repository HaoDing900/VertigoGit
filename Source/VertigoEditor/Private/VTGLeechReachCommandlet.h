#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGLeechReachCommandlet.generated.h"

/**
 * Read-only: how far an enemy's mesh actually reaches, frame by frame, through one montage - the number
 * an Area ability's radius (Modifier.X) should be. Skins the mesh on the CPU from the imported model,
 * so it measures the visible surface, not just bones.
 *
 * -run=VTGLeechReach [-Actor=/Game/...BP] [-Montage=/Game/...AM] [-Step=0.05]
 * Defaults: BP_Enm_AbyssLeech + AM_AbyssLeech_ShrinkShoot.
 *
 * -ApplyRadius=230 [-Table=/Game/...DT] [-Ability="Shrink Shoot"]: writes that number into the ability's
 * Modifier.X (damage radius = telegraph circle) and Targeting.MaxDistance. Backup in Scripts/LeechReach/Backup.
 */
UCLASS()
class UVTGLeechReachCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGLeechReachCommandlet();
    virtual int32 Main(const FString& Params) override;
};
