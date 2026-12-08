#pragma once
#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "Components/ActorComponent.h"
#include "VTGSewerBossPresentation.generated.h"
class UNiagaraSystem;
class UNiagaraComponent;

/**
 * Keep a placed body exactly where it was put. Every PrePhysics tick it stops the movement component and
 * teleports the actor back to the transform it had at BeginPlay, so nothing - gravity, a shove, a push-back,
 * a step-in - can move it off its spot.
 *
 * Two users, and bAnchorRotation is what tells them apart:
 *   the hanging L3 boss, which is pinned outright and aims with its upper spine instead (bAnchorRotation on,
 *   and its ABP derives from UVTGAnchoredBossAnimInstance to read UpperBodyWorldRotation);
 *   a creature stuck to the ground, like the Abyss Leech, which must not change coordinates but still turns
 *   to face whoever it is attacking (bAnchorRotation off: position only, rotation left to the AI).
 */
UCLASS(ClassGroup=(Vertigo),meta=(BlueprintSpawnableComponent))
class VERTIGO_API UVTGAnchoredBossComponent : public UActorComponent
{
 GENERATED_BODY()
public:
 UVTGAnchoredBossComponent();
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Hanging Boss") bool bAnchorEnabled=true;
 /** Off: hold the position only and leave rotation alone, so the AI can still turn the body to its target. */
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Hanging Boss") bool bAnchorRotation=true;
 /**
  * A creature built from several meshes on one skeleton - a body, a shell, a frill - drives the extra
  * ones from the body's pose, so a montage animates all of them together instead of only the body.
  * Only meshes that share the body's skeleton and have no leader of their own are taken.
  */
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Hanging Boss") bool bFollowerMeshesUseLeaderPose=true;
 /**
  * A little difference between one placed instance and the next, so a row of them does not look stamped
  * out: these components (by name) get a random turn about Z. Seeded from the actor's name, so a given
  * instance looks the same every time the level loads and after a save is reloaded - renaming it in the
  * Outliner does not change it, deleting and re-placing it does.
  */
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Variation") TArray<FName> YawJitterComponents;
 /** These may also be left out entirely - shown with this chance, hidden (and their collision off) otherwise. */
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Variation") TArray<FName> OptionalComponents;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Variation",meta=(ClampMin="0",ClampMax="1")) float OptionalChance=.7f;
 /**
  * Runs at BeginPlay on its own. Call it from the Construction Script too to see each instance's variation
  * in the editor viewport - it is deterministic, so what you see there is what plays.
  */
 UFUNCTION(BlueprintCallable,Category="Variation") void ApplyVariation();
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Hanging Boss") float MaxYaw=80.f;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Hanging Boss") float MaxPitch=35.f;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Hanging Boss") float AimSpeed=5.f;
 UPROPERTY(BlueprintReadOnly,Transient,Category="Hanging Boss") FRotator UpperBodyWorldRotation;
 virtual void BeginPlay() override;
 virtual void TickComponent(float Dt,ELevelTick T,FActorComponentTickFunction* Fn) override;
private:
 void FollowBodyPose();
 FTransform Anchor;
};

UCLASS(Transient,Blueprintable)
class VERTIGO_API UVTGAnchoredBossAnimInstance : public UAnimInstance
{
 GENERATED_BODY()
public:
 UPROPERTY(BlueprintReadOnly,Transient,Category="Hanging Boss") FRotator UpperBodyWorldRotation;
 virtual void NativeUpdateAnimation(float Dt) override;
};

/** End an authored death animation by handing its evaluated, scaled pose to Chaos. */
UCLASS()
class VERTIGO_API UVTGEggRagdollNotify : public UAnimNotify
{
 GENERATED_BODY()
public:
 /**
  * Empty: the whole mesh goes limp (the egg). A bone: only it and everything under it does, and the rest
  * keeps the animated pose - a creature growing out of the floor flops from the body up and its base
  * stays where it is.
  */
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Ragdoll") FName FromBone;
 virtual void Notify(USkeletalMeshComponent* Mesh,UAnimSequenceBase* Animation,const FAnimNotifyEventReference& Ref) override;
};

/** Flight lifetime and facing are shared by collision and the attached local-space acid effect. */
UCLASS(ClassGroup=(Vertigo),meta=(BlueprintSpawnableComponent))
class VERTIGO_API UVTGAcidFlightComponent : public UActorComponent
{
 GENERATED_BODY()
public:
 UVTGAcidFlightComponent();
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Acid Flight",meta=(ClampMin="1")) float MaxTravelDistance=1800.f;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Acid Flight") TObjectPtr<UNiagaraSystem> ImpactEffect;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Acid Flight") float ImpactScale=1.5f;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Acid Flight") TObjectPtr<UNiagaraSystem> MuzzleEffect;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Acid Flight") float MuzzleScale=1.f;
 UPROPERTY(Transient) TObjectPtr<UNiagaraComponent> MuzzleInstance;
 virtual void BeginPlay() override;
 virtual void TickComponent(float Dt,ELevelTick T,FActorComponentTickFunction* Fn) override;
 virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
 FVector LastPosition;
 FVector LaunchPosition;
 float Travelled=0.f;
 bool bRangeExpired=false;
 bool bMuzzlePlayed=false,bImpactPlayed=false;
 TWeakObjectPtr<AActor> PlayerTarget;
 void EmitMuzzle();
 UFUNCTION() void PlayerDamaged(AActor* Actor,float Damage,const UDamageType* Type,AController* Controller,AActor* Causer);
};
