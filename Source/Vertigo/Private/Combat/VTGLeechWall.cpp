#include "Combat/VTGLeechWall.h"

#include "Combat/VTGEncounter.h"
#include "Combat/VTGSmallLeech.h"
#include "Combat/VTGSpawnEmerge.h"
#include "Components/BoxComponent.h"
#include "Components/DecalComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Crc.h"
#include "NiagaraFunctionLibrary.h"
#include "TimerManager.h"

AVTGLeechWall::AVTGLeechWall()
{
    PrimaryActorTick.bCanEverTick = true;
    // On for the editor preview; BeginPlay turns it off, and only rising turns it back on in play.
    PrimaryActorTick.bStartWithTickEnabled = true;

    Blocker = CreateDefaultSubobject<UBoxComponent>(TEXT("Blocker"));
    SetRootComponent(Blocker);
    Blocker->InitBoxExtent(FVector(200.f, 40.f, 200.f));
    // WorldStatic, not Pawn: it blocks her like a wall and is never something her melee query takes for an enemy.
    Blocker->SetCollisionObjectType(ECC_WorldStatic);
    Blocker->SetCollisionResponseToAllChannels(ECR_Ignore);
    Blocker->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
    Blocker->SetCollisionEnabled(ECollisionEnabled::NoCollision); // open until the fight starts
    Blocker->SetGenerateOverlapEvents(false);
    Blocker->SetCanEverAffectNavigation(false);
    Blocker->ShapeColor = FColor(90, 200, 255);

    Trigger = CreateDefaultSubobject<UBoxComponent>(TEXT("Trigger"));
    Trigger->SetupAttachment(Blocker);
    Trigger->InitBoxExtent(FVector(400.f, 400.f, 200.f));
    Trigger->SetRelativeLocation(FVector(0.f, 500.f, 0.f));
    // Read by a position check, never by collision.
    Trigger->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Trigger->SetGenerateOverlapEvents(false);
    Trigger->SetCanEverAffectNavigation(false);
    Trigger->ShapeColor = FColor(255, 170, 60);
}

void AVTGLeechWall::ComputeLayout(TArray<FTransform>& Out) const
{
    Out.Reset();
    const UWorld* World = GetWorld();
    if (!World || !Blocker)
        return;
    // Box-local (unscaled) coordinates; the component transform carries the scale.
    const FVector Extent = Blocker->GetUnscaledBoxExtent();
    const FTransform Box = Blocker->GetComponentTransform();
    const FVector Scaled = Blocker->GetScaledBoxExtent();
    const int32 Count = FMath::Max(1, FMath::RoundToInt(2.f * Scaled.X / FMath::Max(Spacing, 20.f)));
    const float Step = 2.f * Extent.X / Count;
    // Seeded by the actor's name as text, like the colony: the same line-up in the editor, every play, every load.
    FRandomStream Stream(static_cast<int32>(FCrc::StrCrc32(*GetFName().ToString())) ^ (Seed * 7919));

    FCollisionQueryParams Query(SCENE_QUERY_STAT(VTGLeechWall), false, this);
    FCollisionObjectQueryParams Floor(ECC_WorldStatic);
    Floor.AddObjectTypesToQuery(ECC_WorldDynamic);
    for (int32 i = 0; i < Count; ++i)
    {
        // A slot each along the wall, nudged inside it, and anywhere across its depth.
        const float X = -Extent.X + Step * (i + Stream.FRandRange(.25f, .75f));
        const float Y = Stream.FRandRange(-Extent.Y, Extent.Y);
        const float Scale = Stream.FRandRange(FMath::Min(MinScale, MaxScale), FMath::Max(MinScale, MaxScale));
        const float Yaw = Stream.FRandRange(0.f, 360.f);
        const FVector Top = Box.TransformPosition(FVector(X, Y, Extent.Z));
        FHitResult Hit;
        if (!World->LineTraceSingleByObjectType(Hit, Top, Top - FVector(0, 0, 2.f * Scaled.Z + 200.f), Floor, Query))
            continue;
        Out.Add(FTransform(FRotator(0.f, Yaw, 0.f), Hit.Location, FVector(Scale)));
    }
}

void AVTGLeechWall::BeginPlay()
{
    Super::BeginPlay();
    SetActorTickEnabled(false);
    Grow();
    if (Encounter)
        Encounter->OnCleared.AddDynamic(this, &AVTGLeechWall::OnEncounterCleared);
    GetWorldTimerManager().SetTimer(PollTimer, this, &AVTGLeechWall::Poll, .25f, true);
}

void AVTGLeechWall::Grow()
{
    UWorld* World = GetWorld();
    if (!World || !SmallLeechClass || !Risers.IsEmpty())
        return;
    const AVTGSmallLeech* Default = SmallLeechClass->GetDefaultObject<AVTGSmallLeech>();
    float Radius, HalfHeight, MeshZ;
    AVTGSmallLeech::ShapeFor(Default && Default->Mesh ? Default->Mesh->GetSkeletalMeshAsset() : nullptr, Radius, HalfHeight, MeshZ);

    TArray<FTransform> Spots;
    ComputeLayout(Spots);
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Params.Owner = this;
    FRandomStream Idle(static_cast<int32>(FCrc::StrCrc32(*GetFName().ToString())) + 1 + Seed);
    for (const FTransform& Spot : Spots)
    {
        const float S = Spot.GetScale3D().X;
        const FVector Up = Spot.GetLocation() + FVector(0, 0, HalfHeight * S);
        // Born under the floor, hidden: nothing to draw, animate, hit or bump into until the wall closes.
        const FVector Down = Up - FVector(0, 0, 2.f * HalfHeight * S);
        AVTGSmallLeech* Leech = World->SpawnActor<AVTGSmallLeech>(SmallLeechClass, FTransform(Spot.GetRotation(), Down, Spot.GetScale3D()), Params);
        if (!Leech)
            continue;
        Leech->SetActorHiddenInGame(true);
        Leech->SetActorEnableCollision(false);
        Leech->SetCanBeDamaged(false);
        Leech->StartIdle(Idle.FRand(), 1.f + Idle.FRandRange(-Leech->IdleRateJitter, Leech->IdleRateJitter));
        FRiser& R = Risers.AddDefaulted_GetRef();
        R.Leech = Leech;
        R.Up = Up;
        R.Floor = Spot.GetLocation();
        R.Depth = 2.f * HalfHeight * S;
        R.Start = Idle.FRandRange(0.f, RiseStagger);
    }
}

void AVTGLeechWall::Poll()
{
    if (bOpened)
        return;
    if (Encounter && Encounter->IsCleared())
    {
        // Won already (or just now): open if it was closed, otherwise simply never close.
        if (bClosed)
            Open();
        else
            bOpened = true;
        return;
    }
    if (bClosed || !Trigger)
        return;
    // Its fight is a seed still waiting under the floor: the wall comes up with the enemies, not before.
    if (bWaitForHiddenEnemies && Encounter && !Encounter->IsAwake())
        return;
    const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
    if (!Player)
        return;
    const FVector Local = Trigger->GetComponentTransform().InverseTransformPosition(Player->GetActorLocation());
    const FVector E = Trigger->GetUnscaledBoxExtent();
    if (FMath::Abs(Local.X) <= E.X && FMath::Abs(Local.Y) <= E.Y && FMath::Abs(Local.Z) <= E.Z)
        Close();
}

void AVTGLeechWall::Close()
{
    if (bClosed || bOpened || (Encounter && Encounter->IsCleared()))
        return;
    bClosed = true;
    // The wall is solid at once; the leeches catch up. She cannot slip out during the show.
    if (Blocker)
        Blocker->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    for (FRiser& R : Risers)
        if (R.Leech.IsValid())
            R.Leech->SetActorHiddenInGame(false);
    UVTGSpawnEmergeComponent::PlaySoundClass(this, CloseSound, GetActorLocation());
    RiseClock = 0.f;
    LayPuddle();
    SetActorTickEnabled(true);
}

void AVTGLeechWall::LayPuddle()
{
    if (!PuddleDecal || Risers.IsEmpty())
        return;
    // The thickest part of the wall: the leech with the most others within a puddle's radius, and the
    // middle of that bunch.
    int32 Best = 0, BestCount = -1;
    for (int32 i = 0; i < Risers.Num(); ++i)
    {
        int32 Count = 0;
        for (const FRiser& Other : Risers)
            Count += FVector::DistSquared2D(Risers[i].Floor, Other.Floor) <= FMath::Square(PuddleRadius);
        if (Count > BestCount)
            Best = i, BestCount = Count;
    }
    FVector Sum = FVector::ZeroVector;
    int32 N = 0;
    for (const FRiser& Other : Risers)
        if (FVector::DistSquared2D(Risers[Best].Floor, Other.Floor) <= FMath::Square(PuddleRadius))
            Sum += Other.Floor, ++N;
    const FVector Center = Sum / FMath::Max(N, 1);

    Puddle = NewObject<UDecalComponent>(this, NAME_None, RF_Transient);
    Puddle->SetUsingAbsoluteLocation(true);
    Puddle->SetUsingAbsoluteRotation(true);
    Puddle->SetUsingAbsoluteScale(true);
    Puddle->RegisterComponent();
    Puddle->SetDecalMaterial(PuddleDecal);
    Puddle->DecalSize = FVector(40.f, PuddleRadius, PuddleRadius);
    Puddle->SetFadeScreenSize(0.f);
    // A decal projects along its own X: point it straight down into the floor.
    Puddle->SetWorldLocationAndRotation(Center, FRotator(-90.f, 0.f, 0.f));
    TickPuddle();
}

bool AVTGLeechWall::TickPuddle()
{
    if (!Puddle)
        return false;
    const float Grow = FMath::Max(RiseStagger + RiseSeconds, .05f);
    float Scale;
    if (RiseClock < Grow)
    {
        const float T = RiseClock / Grow;
        Scale = FMath::Lerp(PuddleStartScale, 1.f, 1.f - FMath::Square(1.f - T));
    }
    else if (RiseClock < Grow + PuddleHoldSeconds)
        Scale = 1.f;
    else
    {
        const float A = FMath::Clamp((RiseClock - Grow - PuddleHoldSeconds) / PuddleShrinkSeconds, 0.f, 1.f);
        if (A >= 1.f)
        {
            Puddle->DestroyComponent();
            Puddle = nullptr;
            return false;
        }
        Scale = 1.f - A * A;
    }
    Puddle->SetWorldScale3D(FVector(1.f, FMath::Max(Scale, .001f), FMath::Max(Scale, .001f)));
    return true;
}

void AVTGLeechWall::Tick(float Delta)
{
    Super::Tick(Delta);
    UWorld* World = GetWorld();
#if WITH_EDITOR
    if (World && !World->IsGameWorld())
    {
        if (!bPreviewInEditor || !IsSelectedInEditor() || !SmallLeechClass)
            return;
        const AVTGSmallLeech* Default = SmallLeechClass->GetDefaultObject<AVTGSmallLeech>();
        float Radius, HalfHeight, MeshZ;
        AVTGSmallLeech::ShapeFor(Default && Default->Mesh ? Default->Mesh->GetSkeletalMeshAsset() : nullptr, Radius, HalfHeight, MeshZ);
        TArray<FTransform> Spots;
        ComputeLayout(Spots);
        for (const FTransform& Spot : Spots)
        {
            const float S = Spot.GetScale3D().X;
            DrawDebugCapsule(World, Spot.GetLocation() + FVector(0, 0, HalfHeight * S), HalfHeight * S, Radius * S, FQuat::Identity, FColor(60, 255, 160), false, -1.f, 0, 1.f);
            DrawDebugLine(World, Spot.GetLocation() + FVector(0, 0, 5), Spot.GetLocation() + FVector(0, 0, 5) + Spot.GetRotation().GetForwardVector() * Radius * S * 2.f, FColor(60, 255, 160), false, -1.f, 0, 2.f);
        }
        return;
    }
#endif
    RiseClock += Delta;
    bool bAnyRising = false;
    for (FRiser& R : Risers)
    {
        AVTGSmallLeech* Leech = R.Leech.Get();
        if (!Leech || R.Depth <= 0.f)
            continue;
        const float T = FMath::Clamp((RiseClock - R.Start) / FMath::Max(RiseSeconds, .05f), 0.f, 1.f);
        // Fast out of the floor, settling at the top.
        const float Ease = 1.f - FMath::Square(1.f - T);
        Leech->SetActorLocation(R.Up - FVector(0, 0, R.Depth * (1.f - Ease)));
        if (T >= 1.f)
        {
            R.Depth = 0.f;
            if (!bOpened)
            {
                Leech->SetActorEnableCollision(true);
                Leech->SetCanBeDamaged(true);
            }
        }
        else
            bAnyRising = true;
    }
    const bool bPuddle = TickPuddle();
    if (!bAnyRising && !bPuddle)
        SetActorTickEnabled(false);
}

#if WITH_EDITOR
bool AVTGLeechWall::ShouldTickIfViewportsOnly() const
{
    return bPreviewInEditor;
}
#endif

void AVTGLeechWall::OnEncounterCleared(AActor* LastEnemy)
{
    Open();
}

void AVTGLeechWall::Open()
{
    if (bOpened)
        return;
    const bool bWasClosed = bClosed;
    bOpened = true;
    if (Blocker)
        Blocker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    GetWorldTimerManager().ClearTimer(PollTimer);
    if (bWasClosed && OpenSound)
        UGameplayStatics::PlaySoundAtLocation(this, OpenSound, GetActorLocation());
    for (FRiser& R : Risers)
    {
        AVTGSmallLeech* Leech = R.Leech.Get();
        if (!Leech)
            continue;
        // Out of the fight straight away; the puff comes a moment later.
        Leech->SetCanBeDamaged(false);
        Leech->SetActorEnableCollision(false);
        if (!bWasClosed)
        {
            Leech->Destroy(); // never came up: nothing to see go
            continue;
        }
        FTimerHandle Handle;
        const TWeakObjectPtr<AVTGSmallLeech> Weak = Leech;
        GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateUObject(this, &AVTGLeechWall::Poof, Weak), FMath::FRandRange(.01f, FMath::Max(PoofStagger, .01f)), false);
    }
    Risers.Reset();
    if (Puddle)
        Puddle->DestroyComponent();
    Puddle = nullptr;
    SetActorTickEnabled(false);
}

void AVTGLeechWall::Poof(TWeakObjectPtr<AVTGSmallLeech> Leech)
{
    if (!Leech.IsValid())
        return;
    if (PoofEffect)
        UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, PoofEffect, Leech->GetActorLocation(), FRotator::ZeroRotator,
                                                       FVector(PoofScale * Leech->GetActorScale3D().X / .6f));
    Leech->Destroy();
}

TArray<AVTGSmallLeech*> AVTGLeechWall::GetSmallLeeches() const
{
    TArray<AVTGSmallLeech*> Out;
    for (const FRiser& R : Risers)
        if (R.Leech.IsValid())
            Out.Add(R.Leech.Get());
    return Out;
}

void AVTGLeechWall::EndPlay(const EEndPlayReason::Type Reason)
{
    GetWorldTimerManager().ClearAllTimersForObject(this);
    for (const FRiser& R : Risers)
        if (R.Leech.IsValid())
            R.Leech->Destroy();
    Risers.Reset();
    Super::EndPlay(Reason);
}
