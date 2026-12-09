#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGRadialDamageCommandlet.generated.h"

/**
 * Area attacks (the toolkit's BP_Ability_Area: Abyss Leech Shrink Shoot, egg Gas Burst, boss Toxic Gas)
 * reach Sa through Apply Radial Damage, i.e. her Event RadialDamage. That path ran Process Damage but
 * dropped its NewDamage and fell into the point-damage path's Set Health, which subtracts the POINT
 * path's NewDamage - 0 if she had not been point-hit yet, otherwise whatever that last hit was.
 *
 * The fix gives the radial path its own Health - NewDamage -> Set Health, then the same Update Health UI.
 * The UI call now reads Health after it is set (it used to recompute Health - damage a second time).
 *
 * -run=VTGRadialDamage          read-only. Exit 1 when the radial path does not use its own damage.
 * -run=VTGRadialDamage -Apply   idempotent. Backup in Scripts/RadialDamage/Backup/.
 */
UCLASS()
class UVTGRadialDamageCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGRadialDamageCommandlet();
    virtual int32 Main(const FString& Params) override;
};
