#include "Combat/VTGTrainingDummy.h"

#include "Combat/VTGCombatStatics.h"
#include "Components/CapsuleComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"

AVTGTrainingDummy::AVTGTrainingDummy()
{
    PrimaryActorTick.bCanEverTick = true;

    Body = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Body"));
    SetRootComponent(Body);
    Body->InitCapsuleSize(38.f, 90.f);
    // Pawn, because that is the object type UVTGCombatStatics::FindMeleeTargets sweeps for - the one
    // query that decides both what her swings can hit and whether a fight is on at all.
    Body->SetCollisionObjectType(ECC_Pawn);
    Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Body->SetCollisionResponseToAllChannels(ECR_Block);
    // The camera must not be pushed off her by a prop she is standing next to.
    Body->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
    Body->SetCanEverAffectNavigation(true);

    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
    Mesh->SetupAttachment(Body);
    // The mesh takes no part in collision at all: the capsule is the whole of what can be hit, so
    // swapping the look can never change what her swings land on.
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    // A plain post out of the box, centred in the capsule like the engine's own shapes are. A mesh
    // whose origin sits at its feet instead wants the mesh moved down to the capsule's bottom.
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Post(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    if (Post.Succeeded())
    {
        Mesh->SetStaticMesh(Post.Object);
        Mesh->SetRelativeScale3D(FVector(.7f, .7f, 1.8f));
    }

    // Hittable, but never the thing she turns to. See the class comment: hittable and lockable were
    // one question before this tag existed.
    Tags.Add(UVTGCombatStatics::NoLockOnTag);
    SetCanBeDamaged(true);
}

float AVTGTrainingDummy::TakeDamage(float Damage, const FDamageEvent& Event, AController* InstigatedBy, AActor* Causer)
{
    const float Dealt = Super::TakeDamage(Damage, Event, InstigatedBy, Causer);
    // Nothing here reads Dealt: a dummy with no health has no damage modifiers to apply, and a hit
    // that lands must read as a hit even if something upstream scaled it to nothing.
    const UWorld* World = GetWorld();
    const float Now = World ? World->GetTimeSeconds() : 0.f;

    if (Now - LastHitTime > ComboGapSeconds)
    {
        ComboHits = 0;
        ComboDamage = 0.f;
    }
    LastHitTime = Now;
    ++ComboHits;
    ++TotalHits;
    ComboDamage += Damage;

    // Rock away from whoever hit it. Taken from the two actors' positions rather than from the
    // damage event, so a radial hit, a point hit and a plain ApplyDamage all rock it the same way.
    if (RecoilDegrees > 0.f && Mesh)
    {
        if (!bUprightKnown)
        {
            Upright = Mesh->GetRelativeRotation().Quaternion();
            bUprightKnown = true;
        }
        const AActor* From = Causer ? Causer : (InstigatedBy ? InstigatedBy->GetPawn() : nullptr);
        const FVector Away = From ? (GetActorLocation() - From->GetActorLocation()).GetSafeNormal2D() : FVector::ZeroVector;
        if (!Away.IsNearlyZero())
        {
            // Lean about the horizontal axis across the blow, so it tips backwards, not sideways.
            LeanAxis = FVector::CrossProduct(FVector::UpVector, Away).GetSafeNormal();
            const float Share = FMath::Clamp(Damage / FMath::Max(RecoilReferenceDamage, 1.f), 0.f, 1.f);
            // Never less than the one it is already in: a weak hit during a big one's recovery must
            // not stand it back up.
            Lean = FMath::Max(Lean, RecoilDegrees * Share);
            // On this frame, not the next one. A hit that starts moving the thing it hit a frame
            // later is a frame of the impact given away for nothing.
            ApplyLean();
        }
    }

    OnHit.Broadcast(Damage, ComboHits);
    if (bShowHitsOnScreen && GEngine)
    {
        GEngine->AddOnScreenDebugMessage(
            reinterpret_cast<uint64>(this), FMath::Max(ComboGapSeconds, 1.f), FColor::Orange,
            FString::Printf(TEXT("%s: %d hit%s  %.0f damage   (%d total)"), *GetActorNameOrLabel(), ComboHits,
                            ComboHits == 1 ? TEXT("") : TEXT("s"), ComboDamage, TotalHits));
    }
    return Dealt;
}

void AVTGTrainingDummy::Tick(float Delta)
{
    Super::Tick(Delta);
    // Far enough away, and it stops being part of the melee query - so it is not an enemy for the
    // 0.1-second combat check to find. The object type is what that query sweeps for, so moving it
    // off Pawn is enough; the capsule goes on blocking her, which is what a post in a room does.
    const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
    const bool bWantAwake =
        !Player || FVector::DistSquared(GetActorLocation(), Player->GetActorLocation()) <= FMath::Square(WakeRadius);
    if (bWantAwake != bAwake && Body)
    {
        bAwake = bWantAwake;
        Body->SetCollisionObjectType(bAwake ? ECC_Pawn : ECC_WorldStatic);
    }

    if (!Mesh || Lean <= 0.f)
    {
        return;
    }
    // Standing back up at a constant rate, so a full-strength hit takes RecoilRecoverSeconds and a
    // light one takes proportionally less - one knob rather than a time that depends on the damage.
    Lean = RecoilRecoverSeconds > 0.f ? FMath::Max(0.f, Lean - RecoilDegrees * Delta / RecoilRecoverSeconds) : 0.f;
    ApplyLean();
}

void AVTGTrainingDummy::ApplyLean()
{
    if (Mesh)
    {
        Mesh->SetRelativeRotation(FQuat(LeanAxis, FMath::DegreesToRadians(Lean)) * Upright);
    }
}
