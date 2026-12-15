#include "Combat/VTGSpawnEmerge.h"

#include "AIController.h"
#include "BrainComponent.h"
#include "Combat/VTGCombatStatics.h"
#include "Components/CapsuleComponent.h"
#include "Components/DecalComponent.h"
#include "Components/MeshComponent.h"
#include "Engine/World.h"
#include "UObject/StructOnScope.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

const FName UVTGSpawnEmergeComponent::NoEmergeTag(TEXT("VTGNoEmerge"));

namespace VTGSpawnEmerge
{
const FName PauseReason(TEXT("VTGSpawnEmerge"));

/** Last time each sound class played, per world: a wave born together makes one sound. */
TMap<FName, TPair<TWeakObjectPtr<UWorld>, double>> LastSound;

/** Boss AI Toolkit E_CombatTrigger: 2 "Take Damage" is the one a sleeper (it cannot be damaged) never meets. */
const uint8 TriggerAfterSpawn = 0, TriggerOnSight = 1, TriggerTakeDamage = 2;

FByteProperty* TriggerField(const UActorComponent* C)
{
    return C ? FindFProperty<FByteProperty>(C->GetClass(), TEXT("CombatTrigger")) : nullptr;
}

/** The toolkit behaviour's own way into the fight (the sewer level script uses it too). */
void StartCombat(UActorComponent* C)
{
    if (UFunction* F = C ? C->FindFunction(TEXT("SetCombatState")) : nullptr)
    {
        FStructOnScope Args(F);
        if (auto* P = FindFProperty<FBoolProperty>(F, TEXT("InCombat")))
            P->SetPropertyValue_InContainer(Args.GetStructMemory(), true);
        C->ProcessEvent(F, Args.GetStructMemory());
    }
}

float EaseOut(float A) { return 1.f - FMath::Square(1.f - A); }
float EaseInOut(float A) { return A * A * (3.f - 2.f * A); }

/** How far the visible meshes under Part reach above the ground, along the normal. */
float Reach(const USceneComponent* Part, const FVector& Ground, const FVector& Normal)
{
    float Best = 0.f;
    TArray<USceneComponent*> All;
    Part->GetChildrenComponents(true, All);
    All.Add(const_cast<USceneComponent*>(Part));
    for (const USceneComponent* C : All)
        if (const auto* Mesh = Cast<UMeshComponent>(C); Mesh && Mesh->IsVisible())
            Best = FMath::Max(Best, float(FVector::DotProduct(Mesh->Bounds.Origin - Ground, Normal)) + float(Mesh->Bounds.BoxExtent.Z));
    return Best;
}
} // namespace VTGSpawnEmerge

UVTGSpawnEmergeComponent::UVTGSpawnEmergeComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
}

bool UVTGSpawnEmergeComponent::IsPlacedInLevel(const AActor* Actor)
{
    return Actor && (Actor->HasAnyFlags(RF_WasLoaded) || Actor->IsNetStartupActor());
}

UVTGSpawnEmergeComponent* UVTGSpawnEmergeComponent::FindOrAdd(AActor* Actor)
{
    if (!Actor)
        return nullptr;
    if (auto* Found = Actor->FindComponentByClass<UVTGSpawnEmergeComponent>())
        return Found;
    auto* Made = NewObject<UVTGSpawnEmergeComponent>(Actor, TEXT("SpawnEmerge"), RF_Transient);
    Actor->AddInstanceComponent(Made);
    Made->RegisterComponent();
    return Made;
}

void UVTGSpawnEmergeComponent::Sleep()
{
    AActor* Owner = GetOwner();
    if (!Owner || bAsleep)
        return;
    bAsleep = true;
    bWasHidden = Owner->IsHidden();
    bHadCollision = Owner->GetActorEnableCollision();
    bWasDamageable = Owner->CanBeDamaged();
    Owner->SetActorHiddenInGame(true);
    Owner->SetActorEnableCollision(false);
    Owner->SetCanBeDamaged(false);
    HeldTriggers.Reset();
    for (UActorComponent* C : Owner->GetComponents())
        if (FByteProperty* Trigger = VTGSpawnEmerge::TriggerField(C))
        {
            HeldTriggers.Add({C, Trigger->GetPropertyValue_InContainer(C)});
            Trigger->SetPropertyValue_InContainer(C, VTGSpawnEmerge::TriggerTakeDamage);
        }
    // Ticks can only be stopped once registered (BeginPlay re-enables those that start enabled), so before
    // BeginPlay that part is finished in BeginPlay.
    if (Owner->HasActorBegunPlay())
        KeepOutOfFight();
    else
        HoldAI();
    SetComponentTickEnabled(true);
    UE_LOG(LogTemp, Display, TEXT("[VTGSpawnEmerge] %s sleeps"), *Owner->GetActorNameOrLabel());
}

void UVTGSpawnEmergeComponent::KeepOutOfFight()
{
    AActor* Owner = GetOwner();
    if (Owner->IsActorTickEnabled())
    {
        bActorTicked = true;
        Owner->SetActorTickEnabled(false);
    }
    // Movement too: with collision off it would fall through the floor.
    for (UActorComponent* C : Owner->GetComponents())
        if (C != this && C->IsComponentTickEnabled())
        {
            StoppedTicks.Add(C);
            C->SetComponentTickEnabled(false);
        }
    HoldAI();
}

bool UVTGSpawnEmergeComponent::Wake(bool bShow)
{
    AActor* Owner = GetOwner();
    if (!Owner || !bAsleep)
        return false;
    bAsleep = false;
    Owner->SetActorHiddenInGame(bWasHidden);
    Owner->SetActorEnableCollision(bHadCollision);
    Owner->SetCanBeDamaged(bWasDamageable);
    if (bActorTicked)
        Owner->SetActorTickEnabled(true);
    for (const TWeakObjectPtr<UActorComponent>& C : StoppedTicks)
        if (C.IsValid())
            C->SetComponentTickEnabled(true);
    StoppedTicks.Reset();
    bActorTicked = false;
    // Hidden, it never got its moment to start: one that starts on spawn or on sight joins in once it is out.
    bJoinFight = false;
    for (const auto& [C, Was] : HeldTriggers)
        if (UActorComponent* Behaviour = C.Get())
        {
            VTGSpawnEmerge::TriggerField(Behaviour)->SetPropertyValue_InContainer(Behaviour, Was);
            bJoinFight |= Was == VTGSpawnEmerge::TriggerAfterSpawn || Was == VTGSpawnEmerge::TriggerOnSight;
        }
    SetComponentTickEnabled(false);
    UE_LOG(LogTemp, Display, TEXT("[VTGSpawnEmerge] %s wakes (%s)"), *Owner->GetActorNameOrLabel(), bShow ? TEXT("coming out") : TEXT("quietly"));
    if (!bShow || !Emerge())
    {
        ReleaseAI();
        JoinFight();
    }
    return true;
}

void UVTGSpawnEmergeComponent::JoinFight()
{
    if (bJoinFight)
        for (const auto& [C, Was] : HeldTriggers)
            VTGSpawnEmerge::StartCombat(C.Get());
    bJoinFight = false;
    HeldTriggers.Reset();
}

void UVTGSpawnEmergeComponent::BeginPlay()
{
    Super::BeginPlay();
    const AActor* Owner = GetOwner();
    if (bAsleep)
        return KeepOutOfFight();
    if (!Owner || IsPlacedInLevel(Owner) || Owner->ActorHasTag(NoEmergeTag))
        return;
    Emerge();
}

bool UVTGSpawnEmergeComponent::FindGround(float MaxGap)
{
    AActor* Owner = GetOwner();
    const auto* Character = Cast<ACharacter>(Owner);
    const FVector Center = Owner->GetActorLocation();
    const float Half = Character ? Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 0.f;
    const float Bottom = Center.Z - Half;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(VTGSpawnEmerge), false, Owner);
    FHitResult Hit;
    if (!GetWorld()->LineTraceSingleByChannel(Hit, Center, FVector(Center.X, Center.Y, Bottom - MaxGap - 10.f), ECC_Visibility, Query))
        return false;
    if (Bottom - Hit.ImpactPoint.Z > MaxGap)
        return false;
    Ground = Hit.ImpactPoint;
    Normal = Hit.ImpactNormal.GetSafeNormal();
    return true;
}

bool UVTGSpawnEmergeComponent::Emerge()
{
    using namespace VTGSpawnEmerge;
    AActor* Owner = GetOwner();
    const auto* Found = Style.GetRow<FVTGSpawnEmergeRow>(TEXT("VTGSpawnEmerge"));
    USceneComponent* Root = Owner ? Owner->GetRootComponent() : nullptr;
    // Spawned in the air (dropping in from above): nothing to come out of.
    if (!Found || !Root || IsEmerging() || !FindGround(60.f))
    {
        Stage = EStage::Done;
        return false;
    }
    Row = *Found;

    BasePart = nullptr;
    if (!Row.BaseComponent.IsNone() && Row.BaseSeconds > 0.f)
        for (UActorComponent* C : Owner->GetComponents())
            if (auto* Scene = Cast<USceneComponent>(C); Scene && Scene->GetFName() == Row.BaseComponent)
                BasePart = Scene;

    Risers.Reset();
    Depth = 0.f;
    for (USceneComponent* Child : Root->GetAttachChildren())
        if (Child && Child != BasePart.Get() && Child != Puddle)
        {
            Risers.Add({Child, Child->GetRelativeLocation()});
            Depth = FMath::Max(Depth, Reach(Child, Ground, Normal));
        }
    Depth = (Depth > 0.f ? Depth : 100.f) + Row.SinkMargin;
    for (const FRiser& R : Risers)
        Sink(R.Part.Get(), R.Relative, Depth);

    if (USceneComponent* Base = BasePart.Get())
    {
        BaseRelative = Base->GetRelativeLocation();
        BaseScale = Base->GetRelativeScale3D();
        BaseDepth = Reach(Base, Ground, Normal) + Row.SinkMargin;
        Sink(Base, BaseRelative, BaseDepth);
        Base->SetRelativeScale3D(BaseScale * Row.BaseStartScale);
    }

    if (Row.Decal)
    {
        if (!Puddle)
        {
            Puddle = NewObject<UDecalComponent>(Owner, NAME_None, RF_Transient);
            Puddle->SetUsingAbsoluteLocation(true);
            Puddle->SetUsingAbsoluteRotation(true);
            Puddle->SetUsingAbsoluteScale(true);
            Puddle->RegisterComponent();
        }
        Puddle->SetDecalMaterial(Row.Decal);
        Puddle->DecalSize = FVector(40.f, Row.DecalRadius, Row.DecalRadius);
        Puddle->SetFadeScreenSize(0.f);
        // A decal projects along its own X: point it into the surface.
        Puddle->SetWorldLocationAndRotation(Ground, (-Normal).Rotation());
        SetPuddle(Row.DecalStartScale);
    }

    Stage = BasePart.IsValid() ? EStage::Base : EStage::Rise;
    StageTime = 0.f;
    HoldAI();
    PlaySound();
    SetComponentTickEnabled(true);
    return true;
}

void UVTGSpawnEmergeComponent::Sink(USceneComponent* Part, const FVector& Relative, float Down) const
{
    if (!Part)
        return;
    const FVector World = -Normal * Down;
    const USceneComponent* Parent = Part->GetAttachParent();
    Part->SetRelativeLocation(Relative + (Parent ? Parent->GetComponentTransform().InverseTransformVector(World) : World));
}

void UVTGSpawnEmergeComponent::SetPuddle(float Scale)
{
    if (Puddle)
    {
        Puddle->SetWorldScale3D(FVector(1.f, FMath::Max(Scale, .001f), FMath::Max(Scale, .001f)));
        Puddle->SetVisibility(Scale > .001f);
    }
}

void UVTGSpawnEmergeComponent::HoldAI()
{
    AActor* Owner = GetOwner();
    if (!bAddedNoLockOn && !Owner->ActorHasTag(UVTGCombatStatics::NoLockOnTag))
    {
        Owner->Tags.Add(UVTGCombatStatics::NoLockOnTag);
        bAddedNoLockOn = true;
    }
    // Repeated each frame: the toolkit starts its behaviour tree from Blueprint BeginPlay, after this one.
    if (const auto* Pawn = Cast<APawn>(Owner))
        if (auto* AI = Cast<AAIController>(Pawn->GetController()))
            if (UBrainComponent* Brain = AI->GetBrainComponent(); Brain && !Brain->IsPaused())
            {
                Brain->PauseLogic(VTGSpawnEmerge::PauseReason.ToString());
                AI->StopMovement();
                bPausedBrain = true;
            }
}

void UVTGSpawnEmergeComponent::ReleaseAI()
{
    AActor* Owner = GetOwner();
    if (bAddedNoLockOn && Owner)
        Owner->Tags.Remove(UVTGCombatStatics::NoLockOnTag);
    bAddedNoLockOn = false;
    if (bPausedBrain)
        if (const auto* Pawn = Cast<APawn>(Owner))
            if (auto* AI = Cast<AAIController>(Pawn->GetController()))
                if (UBrainComponent* Brain = AI->GetBrainComponent())
                    Brain->ResumeLogic(VTGSpawnEmerge::PauseReason.ToString());
    bPausedBrain = false;
}

void UVTGSpawnEmergeComponent::PlaySound()
{
    PlaySoundClass(this, Row.SoundClass, Ground);
}

bool UVTGSpawnEmergeComponent::PlaySoundClass(const UObject* WorldContext, const FDataTableRowHandle& SoundClass, const FVector& At)
{
    const auto* Sound = SoundClass.DataTable ? SoundClass.GetRow<FVTGSpawnSoundRow>(TEXT("VTGSpawnEmerge")) : nullptr;
    UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
    if (!Sound || !Sound->Sound || !World)
        return false;
    const double Now = World->GetTimeSeconds();
    auto& Last = VTGSpawnEmerge::LastSound.FindOrAdd(SoundClass.RowName);
    if (Last.Key.Get() == World && Now - Last.Value < Sound->OncePer)
        return false;
    Last = {World, Now};
    UGameplayStatics::PlaySoundAtLocation(World, Sound->Sound, At, Sound->Volume);
    return true;
}

void UVTGSpawnEmergeComponent::Finish()
{
    for (const FRiser& R : Risers)
        if (USceneComponent* Part = R.Part.Get())
            Part->SetRelativeLocation(R.Relative);
    if (USceneComponent* Base = BasePart.Get())
    {
        Base->SetRelativeLocation(BaseRelative);
        Base->SetRelativeScale3D(BaseScale);
    }
}

void UVTGSpawnEmergeComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    using namespace VTGSpawnEmerge;
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    if (bAsleep)
        return HoldAI(); // the controller and its behaviour tree may start after Sleep
    StageTime += DeltaTime;
    const float Growing = Row.BaseSeconds * BasePart.IsValid() + Row.RiseSeconds;
    switch (Stage)
    {
    case EStage::Base:
    {
        const float A = FMath::Clamp(StageTime / Row.BaseSeconds, 0.f, 1.f);
        if (USceneComponent* Base = BasePart.Get())
        {
            Sink(Base, BaseRelative, BaseDepth * (1.f - EaseOut(A)));
            Base->SetRelativeScale3D(BaseScale * FMath::Lerp(Row.BaseStartScale, 1.f, EaseOut(A)));
        }
        SetPuddle(FMath::Lerp(Row.DecalStartScale, 1.f, EaseOut(StageTime / Growing)));
        HoldAI();
        if (A >= 1.f)
        {
            Stage = EStage::Rise;
            StageTime = 0.f;
        }
        break;
    }
    case EStage::Rise:
    {
        const float A = FMath::Clamp(StageTime / Row.RiseSeconds, 0.f, 1.f);
        for (const FRiser& R : Risers)
            Sink(R.Part.Get(), R.Relative, Depth * (1.f - EaseInOut(A)));
        const float Before = Row.BaseSeconds * BasePart.IsValid();
        SetPuddle(FMath::Lerp(Row.DecalStartScale, 1.f, EaseOut(FMath::Clamp((Before + StageTime) / Growing, 0.f, 1.f))));
        HoldAI();
        if (A >= 1.f)
        {
            Finish();
            ReleaseAI();
            JoinFight();
            SetPuddle(1.f);
            Stage = Row.bKeepDecal || !Puddle ? EStage::Done : EStage::Hold;
            StageTime = 0.f;
        }
        break;
    }
    case EStage::Hold:
        if (StageTime >= Row.HoldSeconds)
        {
            Stage = EStage::Shrink;
            StageTime = 0.f;
        }
        break;
    case EStage::Shrink:
    {
        const float A = FMath::Clamp(StageTime / Row.ShrinkSeconds, 0.f, 1.f);
        SetPuddle(1.f - A * A);
        if (A >= 1.f)
        {
            if (Puddle)
                Puddle->DestroyComponent();
            Puddle = nullptr;
            Stage = EStage::Done;
        }
        break;
    }
    default:
        break;
    }
    if (Stage == EStage::Done)
        SetComponentTickEnabled(false);
}

void UVTGSpawnEmergeComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    if (IsEmerging())
    {
        Finish();
        ReleaseAI();
    }
    if (Puddle)
        Puddle->DestroyComponent();
    Puddle = nullptr;
    Super::EndPlay(Reason);
}
