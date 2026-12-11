#include "Combat/VTGSmallLeech.h"

#include "Animation/AnimSequenceBase.h"
#include "Combat/VTGCombatStatics.h"
#include "Combat/VTGStateCue.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Misc/Crc.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/BodySetup.h"
#include "TimerManager.h"

AVTGSmallLeech::AVTGSmallLeech()
{
    // Nothing per frame: idle loops by itself, everything else is a timer.
    PrimaryActorTick.bCanEverTick = false;

    Body = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Body"));
    SetRootComponent(Body);
    Body->InitCapsuleSize(35.f, 105.f);
    // Pawn: the object type her melee query sweeps for. Without it she can neither hit it nor fight near it.
    Body->SetCollisionObjectType(ECC_Pawn);
    Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Body->SetCollisionResponseToAllChannels(ECR_Block);
    Body->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
    Body->SetGenerateOverlapEvents(false);
    // Spawned at runtime next to a creature that never moves: rebuilding the navmesh for it is waste.
    Body->SetCanEverAffectNavigation(false);

    Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Mesh"));
    Mesh->SetupAttachment(Body);
    Mesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
    // No collision = no physics bodies while alive. They are made at the moment it goes limp.
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetGenerateOverlapEvents(false);
    Mesh->SetCanEverAffectNavigation(false);
    Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
    Mesh->bEnableUpdateRateOptimizations = true;
    Mesh->SetCastShadow(false);

    Base = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Base"));
    Base->SetupAttachment(Body);
    Base->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Base->SetGenerateOverlapEvents(false);
    Base->SetCanEverAffectNavigation(false);
    Base->SetCastShadow(false);

    Tags.Add(UVTGCombatStatics::NoLockOnTag);
    SetCanBeDamaged(true);
}

void AVTGSmallLeech::ShapeFor(const USkeletalMesh* For, float& OutRadius, float& OutHalfHeight, float& OutMeshZ)
{
    OutRadius = 35.f;
    OutHalfHeight = 105.f;
    OutMeshZ = -105.f;
    if (!For)
        return;
    const FBoxSphereBounds Bounds = For->GetBounds();
    // The thinner of the two sideways extents, trimmed: the tentacles stick out, the stalk is what gets hit.
    OutRadius = FMath::Max(10.f, FMath::Min(Bounds.BoxExtent.X, Bounds.BoxExtent.Y) * .6f);
    OutHalfHeight = FMath::Max(OutRadius, Bounds.BoxExtent.Z);
    // Capsule centred on the mesh's bounds: the mesh moves down by where its centre sits above its origin.
    OutMeshZ = -Bounds.Origin.Z;
}

void AVTGSmallLeech::FitCapsule()
{
    if (!Body || !Mesh)
        return;
    float Radius, HalfHeight, MeshZ;
    ShapeFor(Mesh->GetSkeletalMeshAsset(), Radius, HalfHeight, MeshZ);
    Body->SetCapsuleSize(Radius, HalfHeight);
    Mesh->SetRelativeLocation(FVector(0.f, 0.f, MeshZ));
    if (Base)
    {
        // Its own turn about the vertical, seeded by the actor's name so it does not change between runs.
        const float Yaw = FRandomStream(static_cast<int32>(FCrc::StrCrc32(*GetFName().ToString()))).FRandRange(0.f, 360.f);
        Base->SetRelativeLocationAndRotation(FVector(0.f, 0.f, MeshZ + BaseOffsetZ), FRotator(0.f, Yaw, 0.f));
    }
}

void AVTGSmallLeech::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    FitCapsule();
}

void AVTGSmallLeech::BeginPlay()
{
    Super::BeginPlay();
    FitCapsule();
    // Placed by hand rather than by a colony: still idles, from a random point.
    if (IdleAnim && Mesh && !Mesh->IsPlaying())
        StartIdle(FMath::FRand(), 1.f + FMath::FRandRange(-IdleRateJitter, IdleRateJitter));
}

void AVTGSmallLeech::EndPlay(const EEndPlayReason::Type Reason)
{
    if (const UWorld* World = GetWorld())
        World->GetTimerManager().ClearAllTimersForObject(this);
    Super::EndPlay(Reason);
}

void AVTGSmallLeech::StartIdle(float StartFraction, float PlayRate)
{
    IdleRate = FMath::Max(.1f, PlayRate);
    if (!Mesh || !IdleAnim || bDying)
        return;
    Mesh->PlayAnimation(IdleAnim, true);
    Mesh->SetPlayRate(IdleRate);
    Mesh->SetPosition(FMath::Frac(StartFraction) * IdleAnim->GetPlayLength(), false);
}

void AVTGSmallLeech::BackToIdle()
{
    // From a fresh random point, so two leeches hit by the same swing do not fall back into step.
    StartIdle(FMath::FRand(), IdleRate);
}

float AVTGSmallLeech::TakeDamage(float Damage, const FDamageEvent& Event, AController* InstigatedBy, AActor* Causer)
{
    const float Dealt = Super::TakeDamage(Damage, Event, InstigatedBy, Causer);
    if (bDying || !Mesh)
        return Dealt;
    // Its own big leech's attacks (the ShrinkShoot ring is centred on it) do not make its colony flinch.
    const AActor* Big = GetOwner();
    if (Big && (Causer == Big || (InstigatedBy && InstigatedBy->GetPawn() == Big)))
        return Dealt;

    // Which side the blow came from, in its own frame. From the actors, not the damage event, so every
    // kind of hit picks the same way (the dummy does the same).
    const AActor* From = Causer ? Causer : (InstigatedBy ? InstigatedBy->GetPawn() : nullptr);
    UAnimSequenceBase* Anim = HitFront;
    if (From)
    {
        const FVector Local = GetActorTransform().InverseTransformVectorNoScale(From->GetActorLocation() - GetActorLocation());
        if (FMath::Abs(Local.X) >= FMath::Abs(Local.Y))
            Anim = Local.X >= 0.f ? HitFront : HitBack;
        else
            Anim = Local.Y >= 0.f ? HitRight : HitLeft;
    }
    if (!Anim)
        Anim = HitFront;
    if (!Anim)
        return Dealt;

    // Every blow restarts the reaction: a combo reads as a combo on it.
    Mesh->PlayAnimation(Anim, false);
    Mesh->SetPlayRate(1.f);
    if (UWorld* World = GetWorld())
        World->GetTimerManager().SetTimer(AnimTimer, this, &AVTGSmallLeech::BackToIdle, FMath::Max(.05f, Anim->GetPlayLength()), false);
    return Dealt;
}

void AVTGSmallLeech::PlayHitEffectAt(const FVector& At, const FRotator& Facing)
{
    if (!bDying && !HitEffect.RowName.IsNone())
        UVTGStateCues::PlayStateCueAt(this, HitEffect, At, Facing);
}

void AVTGSmallLeech::Die(float Delay)
{
    if (bDying)
        return;
    bDying = true;
    // Out of the fight at once: not hittable, not something that keeps her in combat, nothing to walk into.
    SetCanBeDamaged(false);
    if (Body)
        Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    UWorld* World = GetWorld();
    if (!World)
        return;
    World->GetTimerManager().ClearTimer(AnimTimer);
    if (Delay > 0.f)
        World->GetTimerManager().SetTimer(DeathTimer, this, &AVTGSmallLeech::PlayDeath, Delay, false);
    else
        PlayDeath();
}

void AVTGSmallLeech::PlayDeath()
{
    if (!Mesh)
        return;
    // Dying is always seen through, even off screen, so the corpse lies right when she turns around.
    Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPose;
    float LimpIn = 0.f;
    if (DeathAnim)
    {
        Mesh->PlayAnimation(DeathAnim, false);
        Mesh->SetPlayRate(1.f);
        LimpIn = FMath::Min(RagdollAt, DeathAnim->GetPlayLength());
    }
    if (LimpIn > 0.f)
        GetWorldTimerManager().SetTimer(DeathTimer, this, &AVTGSmallLeech::GoLimp, LimpIn, false);
    else
        GoLimp();
}

void AVTGSmallLeech::GoLimp()
{
    if (!Mesh)
        return;
    if (!Mesh->GetPhysicsAsset())
    {
        // No physics asset: it simply stops on the last frame of its death.
        Mesh->bPauseAnims = true;
        return;
    }
    // Bodies are made here (the mesh had no collision until now), then put exactly where the animation
    // left each bone - the same hand-off the big leech's ragdoll notify does.
    Mesh->SetCollisionProfileName(TEXT("Ragdoll"));
    Mesh->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
    for (FBodyInstance* Instance : Mesh->Bodies)
    {
        if (!Instance || !Instance->BodySetup.IsValid())
            continue;
        const int32 Index = Mesh->GetBoneIndex(Instance->BodySetup.Get()->BoneName);
        if (Index == INDEX_NONE)
            continue;
        const FTransform Bone = Mesh->GetBoneTransform(Index);
        Instance->UpdateBodyScale(Bone.GetScale3D(), true);
        Instance->SetBodyTransform(Bone, ETeleportType::TeleportPhysics);
    }
    if (RagdollFromBone.IsNone() || Mesh->GetBoneIndex(RagdollFromBone) == INDEX_NONE)
        Mesh->SetSimulatePhysics(true);
    else
    {
        Mesh->SetAllBodiesBelowSimulatePhysics(RagdollFromBone, true, true);
        Mesh->SetAllBodiesBelowPhysicsBlendWeight(RagdollFromBone, 1.f, false, true);
    }
    Mesh->bPauseAnims = true;
    GetWorldTimerManager().SetTimer(DeathTimer, this, &AVTGSmallLeech::Settle, SettleSeconds, false);
}

void AVTGSmallLeech::Settle()
{
    if (!Mesh)
        return;
    // Asleep bodies cost next to nothing and hold the pose they fell into.
    Mesh->PutAllRigidBodiesToSleep();
    Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
}
