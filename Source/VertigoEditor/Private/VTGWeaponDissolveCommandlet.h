#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGWeaponDissolveCommandlet.generated.h"

/**
 * The weapon burning out of her hand and back into it: the material it is rendered through, and the
 * component that drives it (UVTGWeaponDissolveComponent, which holds the rules).
 *
 * -Apply     write: rebuild /Game/VFX/M_Weapon_Dissolve1 as a masked material whose SURFACE parameters
 *            carry the weapons' own names (BaseColor, Metallic, Nrm, Roughness), so a weapon's real
 *            material instance can be copied into it wholesale; then put the dissolve component on
 *            the player and point it at that material; then hang ABP_Sa's hammer stance on whether
 *            the hammer is in her hand, so owning one stops being the same thing as holding one.
 *            Everything it rewrites is backed up first.
 * -Tests     the material's names really do line up with the hammer's material instance, a solid
 *            weapon has no glow, the kick rule's premise holds, and a spawned player wraps her
 *            hammer's slots and keeps its textures; then the whole of peace: out of a fight the
 *            hammer burns off her hand and back on solid at her back, her stance lets go with it,
 *            a cutscene takes it away entirely, death leaves it where it was.
 * (no flag)  report what is on disk, then the tests.
 */
UCLASS()
class UVTGWeaponDissolveCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGWeaponDissolveCommandlet();
    virtual int32 Main(const FString& Params) override;
};
