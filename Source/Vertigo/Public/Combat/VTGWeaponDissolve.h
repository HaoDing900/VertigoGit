#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "VTGWeaponDissolve.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMeshComponent;
class UStaticMesh;
class UVTGCombatComponent;

/**
 * The weapon in her hand burning away and coming back: when she kicks (the kick is the bare-handed
 * animation, so the hammer has no business being in it) and when the switch button changes weapons.
 *
 * Three decisions hold the whole thing up:
 *
 *  1. VISIBILITY IS NEVER TOUCHED. Only the material's dissolve amount moves. UVTGHitEffectNotify::
 *     StrikePoint finds a weapon's strike socket by walking the VISIBLE meshes she carries, so hiding
 *     the hammer for a moment would quietly move the hammer's hits back to the target's chest - and
 *     the hammer can legitimately still be fading in when the next swing starts (a kick may be taken
 *     over before it ends). Fade, and the socket keeps answering throughout.
 *
 *  2. THE MATERIAL IS NEVER SWAPPED. Each slot of the weapon mesh is wrapped once, in a dynamic
 *     instance of DissolveMaterial carrying the slot's own texture parameters, and that instance
 *     stays for good: Dissolve = 0 IS the ordinary, solid weapon. So there is no "what was the real
 *     material" bookkeeping, no frame where the wrong material renders, and nothing to undo.
 *
 *  3. ANIMATED IS THE EXCEPTION, NOT THE RULE. The burn plays for a kick, for a press of the switch
 *     button, and for the quiet that follows a fight - and every other way the weapon can change
 *     snaps in a single frame: the story lock holstering for a cutscene, a load, a new level, a
 *     pickup. That way the cutscene and save paths need no special case here, and a cause invented
 *     later gets the safe behaviour by default instead of burning the hammer away on camera.
 *
 *  4. OUT OF A FIGHT IT HANGS ON HER BACK, NOT NOWHERE. An invisible weapon reads as a lost weapon,
 *     and the player models owning a hammer as "I picked one up", not as "there is someone to hit".
 *     So peace moves it to BackBone instead of deleting it from the frame, and the burn is the move:
 *     off the hand, onto the back. The one exception is the game taking her over - a cutscene or the
 *     story lock - where it goes away entirely, because that is what those shots were framed on.
 *
 * Which weapon moves count as bare-handed is not a list: a move is bare-handed when the montage
 * playing also belongs to the unarmed tree. The hammer's R moves ARE the fist tree's kick montages,
 * the same assets in both trees, so "this animation was authored for empty hands" is exactly the
 * question being asked, and a future weapon that borrows another bare-handed animation needs nothing.
 */
UCLASS(ClassGroup = (Vertigo), meta = (BlueprintSpawnableComponent))
class VERTIGO_API UVTGWeaponDissolveComponent : public UActorComponent
{
    GENERATED_BODY()

  public:
    UVTGWeaponDissolveComponent();

    /**
     * The masked material the weapon is rendered through. Its surface parameters carry the weapon's
     * own name (BaseColor, Metallic, Nrm, Roughness), so the slot's real material instance can be
     * copied into it wholesale and the weapon keeps its look. At Dissolve = 0 it is solid and has no
     * glow at all, which is why it can simply stay on the mesh.
     */
    UPROPERTY(EditAnywhere, Category = "Weapon Dissolve")
    TObjectPtr<UMaterialInterface> DissolveMaterial;

    /** The scalar parameter the burn is driven through: 0 = solid weapon, 1 = gone. */
    UPROPERTY(EditAnywhere, Category = "Weapon Dissolve")
    FName DissolveParameter = TEXT("Dissolve");

    /** The mesh component the weapon is put into by the Blueprint's own equip event. */
    UPROPERTY(EditAnywhere, Category = "Weapon Dissolve")
    FName WeaponMeshComponent = TEXT("MeleeWeapon");

    /** Burning away. Also what the switch button waits out before the new weapon is equipped. */
    UPROPERTY(EditAnywhere, Category = "Weapon Dissolve", meta = (ClampMin = "0", ForceUnits = "s"))
    float HideSeconds = .14f;

    /** Coming back. Longer than HideSeconds on purpose: she loses it in a flash and gathers it back. */
    UPROPERTY(EditAnywhere, Category = "Weapon Dissolve", meta = (ClampMin = "0", ForceUnits = "s"))
    float ShowSeconds = .22f;

    /** Log every change of target and why. Filter the output log with "VTGDissolve". */
    UPROPERTY(EditAnywhere, Category = "Weapon Dissolve")
    bool bDebugLog = false;

    /** 0 = the weapon is solid, 1 = gone. What is on the material right now, not where it is heading. */
    UFUNCTION(BlueprintPure, Category = "Weapon Dissolve")
    float GetDissolve() const { return Dissolve; }

    /** Where it is heading. Equal to GetDissolve() once it has settled. */
    UFUNCTION(BlueprintPure, Category = "Weapon Dissolve")
    float GetDissolveTarget() const { return Target; }

    /** True while an animation is running or about to; false means every change lands in one frame. */
    UFUNCTION(BlueprintPure, Category = "Weapon Dissolve")
    bool IsAnimating() const { return bAnimate; }

    /**
     * Should the weapon be in her hand right now? This is the answer her POSE needs, so it is not
     * "is it drawn": it stays true through the frames a kick borrows her hands and through the burn
     * itself. ABP_Sa holds the hammer stance on exactly this, so the stance and the hand can never
     * disagree - an empty hammer stance was the bug this exists to make impossible.
     */
    UFUNCTION(BlueprintPure, Category = "Weapon Dissolve")
    bool IsWeaponInHand() const { return bInHand; }

    /** True while the weapon is hanging on her back rather than in her hand. */
    UFUNCTION(BlueprintPure, Category = "Weapon Dissolve")
    bool IsHolstered() const { return bHolstered; }

    /**
     * The bone the weapon hangs from out of a fight. A BONE, not a socket, on purpose: Sa's skeleton
     * has four sockets and not one of them is on her back, and a bone needs no asset to change.
     *
     * Leave it None to turn the back off: peace then simply burns the weapon away and she looks
     * empty-handed, which is what this did before the back existed.
     */
    UPROPERTY(EditAnywhere, Category = "Weapon Holster")
    FName BackBone = TEXT("spine_03_x");

    /**
     * Where on that bone. Slung diagonally across her back (the user's sketch, 2026-12-07): the head low
     * on her right by the hip, the handle running up past her left shoulder. Worked out from her
     * skeleton rather than guessed - `-run=VTGWeaponDissolve -Back` prints the bones, the hammer's size
     * and the transform for the sketch's points; change the points there and copy the result here.
     * Fine-tune by eye on BP_Player_Sa -> WeaponDissolve; every level uses the one hammer mesh.
     */
    UPROPERTY(EditAnywhere, Category = "Weapon Holster")
    FTransform BackTransform = FTransform(FRotator(3.07f, 29.86f, 91.52f), FVector(24.08f, -19.18f, -15.75f));

    virtual void TickComponent(float Delta, ELevelTick TickType, FActorComponentTickFunction* Function) override;

  private:
    friend struct FVTGWeaponDissolveRegression;

    /** The dynamic instance on each slot of the weapon mesh, in slot order. */
    UPROPERTY(Transient)
    TArray<TObjectPtr<UMaterialInstanceDynamic>> Slots;

    /** The mesh asset the Slots were built for; a new level's hammer is a different one. */
    UPROPERTY(Transient)
    TWeakObjectPtr<UObject> WrappedFor;

    UPROPERTY(Transient)
    TWeakObjectPtr<UMeshComponent> Weapon;

    float Dissolve = 1.f;
    float Target = 1.f;
    /** Is the move toward Target being animated, or does it land this frame? */
    bool bAnimate = false;
    /** The switch button was pressed and the equip has not happened yet: hold the old weapon away. */
    bool bHoldingForSwitch = false;
    /** The next arrival of a weapon is the player's own doing, so it is worth animating. */
    bool bSwitchAnimates = false;
    /** Carried between frames so the gap between two moves of one chain does not flicker the weapon. */
    bool bBareHanded = false;
    /** Last frame's answer from AwayForPeace, so only the moment it changes can start a burn. */
    bool bPeaceful = false;

    /** This frame's answer for the pose; see IsWeaponInHand. */
    bool bInHand = false;

    /** True while the weapon is attached to BackBone instead of her hand. */
    bool bHolstered = false;

    /**
     * Where the weapon was attached the first time this component saw it, kept so that going back to
     * her hand restores it exactly. Read rather than configured: whatever the Blueprint's own
     * hierarchy says is right by definition, and a later change to it needs nothing here.
     */
    FName HandSocket;
    FTransform HandTransform;
    bool bHandKnown = false;
    /** Listening to the switch button. Done from the tick, not BeginPlay - see EnsureBound. */
    bool bBound = false;

    /** Attach to the switch button's announcement, once, as soon as there is a combat component. */
    void EnsureBound();
    UVTGCombatComponent* Combat() const;
    UMeshComponent* WeaponMesh() const;
    /** Make sure every slot of the weapon mesh renders through a dissolve instance of its own. */
    void WrapWeaponMaterials();
    /** Is she playing an animation authored for empty hands right now? Keeps its answer between moves. */
    bool UpdateBareHanded();
    /**
     * Is there no fight on? Then she is not carrying a weapon, whatever she owns.
     *
     * Death is deliberately not part of this: dying clears InCombat too, and a hammer that pops out
     * of her hand as she falls is worse than one that falls with her. So a dead player keeps whatever
     * was in her hand, which is also what happened before any of this existed.
     */
    bool AwayForPeace() const;

    /** Attach the weapon to her back, or back to the hand it came from. Only called while unseen. */
    void Place(bool bOnBack);
    void Push();

    UFUNCTION()
    void HandleWeaponWillChange(uint8 Announced);
};
