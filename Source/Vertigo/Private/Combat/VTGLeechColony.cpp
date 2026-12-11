#include "Combat/VTGLeechColony.h"

#include "Combat/VTGCombatStatics.h"
#include "Combat/VTGSmallLeech.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "Misc/Crc.h"
#include "TimerManager.h"

namespace VTGColony
{
/** How far above and below the big leech's feet to look for floor, in cm. */
constexpr float FloorUp = 150.f;
constexpr float FloorDown = 300.f;
/** Tries per small leech before giving up on it (no room there). */
constexpr int32 Tries = 10;

/** The capsule a small leech of this class has at scale 1. */
void ShapeOf(TSubclassOf<AVTGSmallLeech> Class, float& Radius, float& HalfHeight)
{
    float MeshZ;
    const AVTGSmallLeech* Default = Class ? Class->GetDefaultObject<AVTGSmallLeech>() : nullptr;
    AVTGSmallLeech::ShapeFor(Default && Default->Mesh ? Default->Mesh->GetSkeletalMeshAsset() : nullptr, Radius, HalfHeight, MeshZ);
}
} // namespace VTGColony

UVTGLeechColonyComponent::UVTGLeechColonyComponent()
{
    // Ticks only in the editor, to draw the layout preview. In play it is a 0.25s timer.
#if WITH_EDITOR
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = true;
    bTickInEditor = true;
#else
    PrimaryComponentTick.bCanEverTick = false;
#endif
}

TArray<FVTGColonySpot> UVTGLeechColonyComponent::ComputeLayout() const
{
    TArray<FVTGColonySpot> Spots;
    const AActor* Owner = GetOwner();
    const UWorld* World = GetWorld();
    if (!Owner || !World)
        return Spots;

    // Seeded by the actor's name as text (an FName's hash changes between runs; its text does not), so the
    // editor preview, every play and every reload agree.
    FRandomStream Stream(static_cast<int32>(FCrc::StrCrc32(*Owner->GetFName().ToString())) ^ (Seed * 7919));
    const int32 Lo = FMath::Min(MinCount, MaxCount), Hi = FMath::Max(MinCount, MaxCount);
    const int32 Count = Stream.RandRange(Lo, Hi);
    if (Count <= 0)
        return Spots;

    float Radius, HalfHeight;
    VTGColony::ShapeOf(SmallLeechClass, Radius, HalfHeight);
    const FVector Center = Owner->GetActorLocation();
    const float Facing = Owner->GetActorRotation().Yaw;
    const float Near = FMath::Min(MinDistance, MaxDistance), Far = FMath::Max(MinDistance, MaxDistance);
    const float Arc = FMath::Clamp(ArcDegrees, 10.f, 360.f);
    // Feet of the big leech: its capsule bottom if it has one, else its origin.
    float FeetZ = Center.Z;
    if (const auto* Root = Cast<UPrimitiveComponent>(Owner->GetRootComponent()))
        FeetZ = Center.Z - Root->Bounds.BoxExtent.Z;

    FCollisionQueryParams Query(SCENE_QUERY_STAT(VTGLeechColony), false, Owner);
    FCollisionObjectQueryParams Floor(ECC_WorldStatic);
    Floor.AddObjectTypesToQuery(ECC_WorldDynamic);

    for (int32 i = 0; i < Count; ++i)
    {
        // Each one owns a slice of the arc, so they spread round instead of bunching on one side.
        const float Slice = Arc / Count;
        for (int32 Try = 0; Try < VTGColony::Tries; ++Try)
        {
            const float Angle = ArcDirection - Arc * .5f + Slice * (i + Stream.FRandRange(.15f, .85f)) + (Try ? Stream.FRandRange(-Slice, Slice) : 0.f);
            const float Distance = Stream.FRandRange(Near, Far);
            const float Scale = Stream.FRandRange(FMath::Min(MinScale, MaxScale), FMath::Max(MinScale, MaxScale));
            const float Yaw = Stream.FRandRange(0.f, 360.f);
            const FVector Dir = FRotator(0.f, Facing + Angle, 0.f).Vector();
            const FVector Flat(Center.X + Dir.X * Distance, Center.Y + Dir.Y * Distance, FeetZ);

            FHitResult Hit;
            if (!World->LineTraceSingleByObjectType(Hit, Flat + FVector(0, 0, VTGColony::FloorUp), Flat - FVector(0, 0, VTGColony::FloorDown), Floor, Query))
                continue; // no floor here (a drop, or outside the level)

            bool bCrowded = false;
            for (const FVTGColonySpot& Other : Spots)
                bCrowded |= FVector::DistSquared2D(Other.Location, Hit.Location) < FMath::Square(MinSpacing);
            if (bCrowded)
                continue;

            // Not inside a wall: a sphere the width of its stalk, just above the floor, must touch nothing static.
            const float R = Radius * Scale;
            if (World->OverlapAnyTestByObjectType(Hit.Location + FVector(0, 0, R + 5.f), FQuat::Identity, Floor, FCollisionShape::MakeSphere(R), Query))
                continue;

            FVTGColonySpot& Spot = Spots.AddDefaulted_GetRef();
            Spot.Location = Hit.Location;
            Spot.Yaw = Yaw;
            Spot.Scale = Scale;
            break;
        }
    }
    return Spots;
}

void UVTGLeechColonyComponent::BeginPlay()
{
    Super::BeginPlay();
    SetComponentTickEnabled(false);
    Grow();
}

void UVTGLeechColonyComponent::Grow()
{
    UWorld* World = GetWorld();
    AActor* Owner = GetOwner();
    if (!World || !Owner || !SmallLeechClass || !Spawned.IsEmpty())
        return;
    // Already dead (a corpse loaded back, say): no colony at all.
    if (!UVTGCombatStatics::IsAlive(Owner))
        return;

    float Radius, HalfHeight;
    VTGColony::ShapeOf(SmallLeechClass, Radius, HalfHeight);
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Params.Owner = Owner;
    // Its own stream for the idle offsets, so they do not shift the layout's numbers.
    FRandomStream Idle(static_cast<int32>(FCrc::StrCrc32(*Owner->GetFName().ToString())) + 1 + Seed);
    for (const FVTGColonySpot& Spot : ComputeLayout())
    {
        // The capsule is centred on the actor, so stand it up by its scaled half height.
        const FVector At = Spot.Location + FVector(0, 0, HalfHeight * Spot.Scale);
        const FTransform Where(FRotator(0.f, Spot.Yaw, 0.f), At, FVector(Spot.Scale));
        if (AVTGSmallLeech* Leech = World->SpawnActor<AVTGSmallLeech>(SmallLeechClass, Where, Params))
        {
            const float Jitter = Leech->IdleRateJitter;
            Leech->StartIdle(Idle.FRand(), 1.f + Idle.FRandRange(-Jitter, Jitter));
            Spawned.Add(Leech);
        }
    }
    bHiddenWithOwner = false;
    Poll();
    World->GetTimerManager().SetTimer(PollTimer, this, &UVTGLeechColonyComponent::Poll, .25f, true);
}

void UVTGLeechColonyComponent::Poll()
{
    const AActor* Owner = GetOwner();
    if (bKilled || !Owner)
        return;
    if (!UVTGCombatStatics::IsAlive(Owner))
    {
        KillColony();
        return;
    }
    // A seed hidden by its encounter until it wakes: the colony sleeps and wakes with it.
    const bool bHide = Owner->IsHidden();
    if (bHide == bHiddenWithOwner)
        return;
    bHiddenWithOwner = bHide;
    for (const TWeakObjectPtr<AVTGSmallLeech>& Leech : Spawned)
        if (Leech.IsValid())
        {
            Leech->SetActorHiddenInGame(bHide);
            Leech->SetActorEnableCollision(!bHide);
        }
}

void UVTGLeechColonyComponent::KillColony()
{
    if (bKilled)
        return;
    bKilled = true;
    if (UWorld* World = GetWorld())
        World->GetTimerManager().ClearTimer(PollTimer);
    for (const TWeakObjectPtr<AVTGSmallLeech>& Leech : Spawned)
        if (Leech.IsValid())
        {
            Leech->SetActorHiddenInGame(false);
            Leech->Die(FMath::FRandRange(0.f, DeathStagger));
        }
}

TArray<AVTGSmallLeech*> UVTGLeechColonyComponent::GetSmallLeeches() const
{
    TArray<AVTGSmallLeech*> Out;
    for (const TWeakObjectPtr<AVTGSmallLeech>& Leech : Spawned)
        if (Leech.IsValid())
            Out.Add(Leech.Get());
    return Out;
}

void UVTGLeechColonyComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    if (UWorld* World = GetWorld())
        World->GetTimerManager().ClearTimer(PollTimer);
    if (Reason == EEndPlayReason::Destroyed)
    {
        // The big leech was removed while the game goes on: the colony dies with it and stays as corpses.
        KillColony();
    }
    else
    {
        // Level unloading / play ending: they go with the level.
        for (const TWeakObjectPtr<AVTGSmallLeech>& Leech : Spawned)
            if (Leech.IsValid())
                Leech->Destroy();
    }
    Spawned.Reset();
    Super::EndPlay(Reason);
}

void UVTGLeechColonyComponent::TickComponent(float Delta, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(Delta, TickType, ThisTickFunction);
#if WITH_EDITOR
    UWorld* World = GetWorld();
    const AActor* Owner = GetOwner();
    if (!bPreviewInEditor || !World || World->IsGameWorld() || !Owner)
        return;
    // The level: only while it is selected. The Blueprint editor's viewport: always.
    if (World->WorldType == EWorldType::Editor && !Owner->IsSelectedInEditor())
        return;

    const FVector Center = Owner->GetActorLocation();
    const float Facing = Owner->GetActorRotation().Yaw;
    const FColor Ring(90, 200, 255);
    float FeetZ = Center.Z;
    if (const auto* Root = Cast<UPrimitiveComponent>(Owner->GetRootComponent()))
        FeetZ = Center.Z - Root->Bounds.BoxExtent.Z;
    const FVector Feet(Center.X, Center.Y, FeetZ + 2.f);
    DrawDebugCircle(World, Feet, MinDistance, 48, Ring, false, -1.f, 0, 1.f, FVector::ForwardVector, FVector::RightVector, false);
    DrawDebugCircle(World, Feet, MaxDistance, 48, Ring, false, -1.f, 0, 1.f, FVector::ForwardVector, FVector::RightVector, false);
    if (ArcDegrees < 360.f)
        for (const float Edge : {ArcDirection - ArcDegrees * .5f, ArcDirection + ArcDegrees * .5f})
        {
            const FVector Dir = FRotator(0.f, Facing + Edge, 0.f).Vector();
            DrawDebugLine(World, Feet + Dir * MinDistance, Feet + Dir * MaxDistance, Ring, false, -1.f, 0, 2.f);
        }

    float Radius, HalfHeight;
    VTGColony::ShapeOf(SmallLeechClass, Radius, HalfHeight);
    for (const FVTGColonySpot& Spot : ComputeLayout())
    {
        const FVector At = Spot.Location + FVector(0, 0, HalfHeight * Spot.Scale);
        DrawDebugCapsule(World, At, HalfHeight * Spot.Scale, Radius * Spot.Scale, FQuat::Identity, FColor(60, 255, 160), false, -1.f, 0, 1.f);
        // Which way it faces.
        DrawDebugLine(World, Spot.Location + FVector(0, 0, 5), Spot.Location + FVector(0, 0, 5) + FRotator(0.f, Spot.Yaw, 0.f).Vector() * Radius * Spot.Scale * 2.f, FColor(60, 255, 160), false, -1.f, 0, 2.f);
    }
#endif
}
