#pragma once

#include "Combat/VTGDamageable.h"
#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GameFramework/Actor.h"
#include "VTGSmallLeech.generated.h"

class UAnimSequenceBase;
class UCapsuleComponent;
class USkeletalMesh;
class USkeletalMeshComponent;
class UStaticMeshComponent;

/**
 * A small leech growing beside a big one: scenery that reacts. It never attacks, has no health and no bar,
 * cannot be locked on to, and dies only when the big leech it belongs to dies (UVTGLeechColonyComponent
 * spawns it and tells it to die). Docs/Combat/SmallLeech.zh-CN.md.
 *
 * Built to be cheap first - five or six of these stand next to every big leech that has a colony:
 *  - No Character, no movement component, no AI, no actor tick. Timers do the little there is to do.
 *  - No Anim Blueprint: the mesh plays single animations (idle / hit / death) directly.
 *  - The pose is not even evaluated while it is off screen, and far away it updates less often.
 *  - The mesh has no collision and so no physics bodies while it is alive; the capsule is the whole of
 *    what can be hit. Bodies are made only at the moment it goes ragdoll, and put to sleep once it settles.
 *  - No shadow by default (bCastShadow on the mesh turns it back on).
 *
 * Hittable the same way the training dummy is: IVTGDamageable, a Pawn-typed capsule, no Health property
 * (so IsAlive stays true), and the VTGNoLockOn tag so her swings and camera never turn to it.
 */
UCLASS(ClassGroup = (Vertigo), meta = (DisplayName = "VTG Small Leech"))
class VERTIGO_API AVTGSmallLeech : public AActor, public IVTGDamageable
{
    GENERATED_BODY()

  public:
    AVTGSmallLeech();

    /** What her swings land on. Sized from the mesh automatically; the actor's scale scales it with the mesh. */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Small Leech")
    TObjectPtr<UCapsuleComponent> Body;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Small Leech")
    TObjectPtr<USkeletalMeshComponent> Mesh;

    /**
     * The goo it grows out of (BaseGooSmall_AbyssLeech). Turned to a random angle about the vertical for each
     * leech. No collision, no shadow. Stays on the floor when the body goes limp.
     */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Small Leech")
    TObjectPtr<UStaticMeshComponent> Base;

    /** How far below the body mesh's origin the base sits, in cm at full size (the big leech's is 2.6 below). */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Small Leech", meta = (ForceUnits = "cm"))
    float BaseOffsetZ = -2.6f;

    /** Loops forever, each one starting at a random point in it so a colony never moves in step. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Small Leech|Animation")
    TObjectPtr<UAnimSequenceBase> IdleAnim;

    /** Each leech plays its idle this much faster or slower, at random (0.1 = 0.9x to 1.1x). */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Small Leech|Animation", meta = (ClampMin = "0", ClampMax = "0.5"))
    float IdleRateJitter = .1f;

    /** Hit from in front of it / behind it / its left / its right. Any left empty falls back to HitFront. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Small Leech|Animation")
    TObjectPtr<UAnimSequenceBase> HitFront;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Small Leech|Animation")
    TObjectPtr<UAnimSequenceBase> HitBack;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Small Leech|Animation")
    TObjectPtr<UAnimSequenceBase> HitLeft;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Small Leech|Animation")
    TObjectPtr<UAnimSequenceBase> HitRight;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Small Leech|Death")
    TObjectPtr<UAnimSequenceBase> DeathAnim;

    /** Seconds into DeathAnim when it goes limp. The big leech's death montage does it at 1.8. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Small Leech|Death", meta = (ClampMin = "0", ForceUnits = "s"))
    float RagdollAt = 1.8f;

    /** Only this bone and the ones under it go limp; the base stays rooted. Empty = the whole mesh. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Small Leech|Death")
    FName RagdollFromBone = TEXT("Body");

    /** After going limp, physics stops (bodies sleep) after this long. Nothing moves after that. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Small Leech|Death", meta = (ClampMin = "0.5", ForceUnits = "s"))
    float SettleSeconds = 4.f;

    /** A row of DT_HitEffects, played where the blow landed. Blood.Cyan.Small = the cheap, small cyan blood. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Small Leech|Hit", meta = (RowType = "/Script/Vertigo.VTGHitEffectRow"))
    FDataTableRowHandle HitEffect;

    /** Start the idle (called by the colony right after spawning it). */
    UFUNCTION(BlueprintCallable, Category = "Small Leech")
    void StartIdle(float StartFraction, float PlayRate);

    /** Play the death after Delay seconds, then go limp. Does nothing the second time. */
    UFUNCTION(BlueprintCallable, Category = "Small Leech")
    void Die(float Delay = 0.f);

    UFUNCTION(BlueprintPure, Category = "Small Leech")
    bool IsDying() const { return bDying; }

    /** The hit effect row at a point. Called by the impact path (UVTGHitEffectNotify) with the exact spot. */
    void PlayHitEffectAt(const FVector& At, const FRotator& Facing);

    /** The capsule a mesh wants at scale 1: radius, half height, and how far down the mesh sits in it. */
    static void ShapeFor(const USkeletalMesh* For, float& OutRadius, float& OutHalfHeight, float& OutMeshZ);

    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual float TakeDamage(float Damage, const FDamageEvent& Event, AController* InstigatedBy, AActor* Causer) override;

  private:
    void FitCapsule();
    void BackToIdle();
    void PlayDeath();
    void GoLimp();
    void Settle();

    float IdleRate = 1.f;
    bool bDying = false;
    FTimerHandle AnimTimer;
    FTimerHandle DeathTimer;
};
