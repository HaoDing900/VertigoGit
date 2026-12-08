#pragma once

#include "Combat/VTGDamageable.h"
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "VTGTrainingDummy.generated.h"

class UCapsuleComponent;
class UStaticMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FVTGDummyHit, float, Damage, int32, HitCount);

/**
 * Something to practise combos on: she can hit it, it never hits back, it never dies, and it is
 * never the thing she locks on to.
 *
 * It is NOT a stripped-down enemy, and that is the point. Three facts about combat make it what it
 * is, and each one is why a part of it looks the way it does:
 *
 *  1. SHE CANNOT ATTACK OUT OF COMBAT. The attack gate reads InCombat, and InCombat comes from the
 *     0.1-second enemy check finding something hittable nearby. So a dummy that is merely scenery
 *     cannot be hit at all: there is nothing to practise with until the game agrees a fight is on.
 *     This dummy is therefore found by exactly the query enemies are found by - a damageable thing
 *     with a Pawn-typed collider - which is also what draws her weapon and raises her fists.
 *
 *  2. THAT SAME QUERY IS WHAT LOCK-ON USES. BP_Player_Sa's FindNearestEnemy runs
 *     UVTGCombatStatics::FindMeleeTargets, so "can be hit" and "can be locked on to" were one
 *     question. Splitting them is what the VTGNoLockOn tag is for, and this dummy carries it from
 *     birth: she enters combat near it, but her swings and her camera never turn to it. Anything
 *     else that wants to be hittable scenery only has to carry the same tag.
 *
 *  3. OWNING NO HEALTH IS WHAT MAKES IT IMMORTAL. UVTGCombatStatics::IsAlive looks for Health /
 *     MaxHealth and counts an actor with neither as alive. So this deliberately has no health at
 *     all - no bar, no death, no state to reset between practice runs - rather than a large number
 *     that would eventually run out and need topping up.
 *
 * The hit itself already feels like a hit without any help from here: hit stop, camera shake, the
 * punch sound and the impact VFX all come from the player's own swing. All this adds is a recoil, so
 * that a landed hit is visible on the thing that was hit, and a count, so a combo can be read back.
 */
UCLASS(ClassGroup = (Vertigo), meta = (DisplayName = "VTG Training Dummy"))
class VERTIGO_API AVTGTrainingDummy : public AActor, public IVTGDamageable
{
    GENERATED_BODY()

  public:
    AVTGTrainingDummy();

    /** What she walks into and what the melee query finds. Its object type is Pawn; that is the point. */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Training Dummy")
    TObjectPtr<UCapsuleComponent> Body;

    /** How it looks. Swap the mesh for a post, a sandbag, a mannequin - nothing here depends on it. */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Training Dummy")
    TObjectPtr<UStaticMeshComponent> Mesh;

    /**
     * How close she has to be for this to be a fight at all, in cm.
     *
     * The melee query that turns combat on sweeps 750cm, so 750 or more means "behaves exactly like
     * an enemy standing there". A smaller number is how a dummy goes in a corridor without the
     * corridor becoming a combat zone: past this distance it leaves that query, so it neither puts
     * her in combat nor can be hit - the same question asked from the other side. It keeps blocking
     * her either way; only what the query sees changes.
     */
    UPROPERTY(EditAnywhere, Category = "Training Dummy", meta = (ClampMin = "100", ForceUnits = "cm"))
    float WakeRadius = 750.f;

    /** How far it rocks back from a hit, in degrees at RecoilReferenceDamage. 0 turns the recoil off. */
    UPROPERTY(EditAnywhere, Category = "Training Dummy", meta = (ClampMin = "0", ClampMax = "80"))
    float RecoilDegrees = 14.f;

    /**
     * The damage that earns the full RecoilDegrees; less rocks it less, more does not rock it more.
     * A reference rather than a scale so that retuning an attack's damage does not quietly retune this.
     */
    UPROPERTY(EditAnywhere, Category = "Training Dummy", meta = (ClampMin = "1"))
    float RecoilReferenceDamage = 20.f;

    /** How long it takes to stand back up. The rock itself is instant - it is the hit landing. */
    UPROPERTY(EditAnywhere, Category = "Training Dummy", meta = (ClampMin = "0", ForceUnits = "s"))
    float RecoilRecoverSeconds = .35f;

    /** Count, damage and hits-per-combo on screen while practising. Off by default: this is a prop. */
    UPROPERTY(EditAnywhere, Category = "Training Dummy")
    bool bShowHitsOnScreen = false;

    /**
     * Nothing has landed for this long, so the next hit starts a new combo. Only the readout and
     * OnHit's count use it; the dummy itself has no state that a combo ending changes.
     */
    UPROPERTY(EditAnywhere, Category = "Training Dummy", meta = (ClampMin = "0", ForceUnits = "s"))
    float ComboGapSeconds = 1.5f;

    /** Every landed hit: the damage it did, and how many hits this combo is now at. */
    UPROPERTY(BlueprintAssignable, Category = "Training Dummy")
    FVTGDummyHit OnHit;

    /** Hits in the combo still running, or in the last one if nothing has landed for ComboGapSeconds. */
    UFUNCTION(BlueprintPure, Category = "Training Dummy")
    int32 GetComboHits() const { return ComboHits; }

    /** Damage dealt by that combo, totalled. */
    UFUNCTION(BlueprintPure, Category = "Training Dummy")
    float GetComboDamage() const { return ComboDamage; }

    /** Everything since the level opened. Never reset - nothing about the dummy needs resetting. */
    UFUNCTION(BlueprintPure, Category = "Training Dummy")
    int32 GetTotalHits() const { return TotalHits; }

    // InstigatedBy, not Instigator: that name is AActor's own member, and this module builds warnings-as-errors.
    virtual float TakeDamage(float Damage, const FDamageEvent& Event, AController* InstigatedBy,
                             AActor* Causer) override;
    virtual void Tick(float Delta) override;

  private:
    /** Put Lean on the mesh. Called the instant a hit lands, not a frame later from the tick. */
    void ApplyLean();

    /** Degrees it is currently leaning, and which way. Driven to zero over RecoilRecoverSeconds. */
    float Lean = 0.f;
    FVector LeanAxis = FVector::ForwardVector;

    /**
     * Where the mesh sits when nothing has hit it, so the recoil has somewhere to return to. Read
     * off the mesh the first time something lands rather than in the constructor, so whatever
     * rotation the level author left it at is what it stands back up to.
     */
    FQuat Upright = FQuat::Identity;
    bool bUprightKnown = false;

    /** Last frame's answer to WakeRadius, so the collision object type is only written on a change. */
    bool bAwake = true;

    int32 ComboHits = 0;
    float ComboDamage = 0.f;
    int32 TotalHits = 0;
    float LastHitTime = -1000.f;
};
