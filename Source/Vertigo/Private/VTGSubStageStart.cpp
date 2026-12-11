#include "VTGSubStageStart.h"
#include "Components/ArrowComponent.h"
#include "Components/BillboardComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Texture2D.h"
#include "UObject/ConstructorHelpers.h"
#include "VTGGameInstanceBase.h"
#include "VTGPIEStart.h"
#include "VTGLevelStatics.h"

#if WITH_EDITOR
TFunction<TArray<FString>(const UWorld*)> AVTGSubStageStart::SubStageOptionsProvider;

FVTGPIEStart& FVTGPIEStart::Get()
{
    static FVTGPIEStart Instance;
    return Instance;
}

bool FVTGPIEStart::AppliesTo(const UWorld* World) const
{
    if (!bActive || !World || World->WorldType != EWorldType::PIE) return false;
    if (FName(*UGameplayStatics::GetCurrentLevelName(World, true)) != Map) return false;
    const auto* GI = World->GetGameInstance<UVTGGameInstanceBase>();
    return !GI || !GI->HasExplicitStage();   // travelled or loaded into: the toolbar no longer speaks
}
#endif

AVTGSubStageStart::AVTGSubStageStart()
{
    PrimaryActorTick.bCanEverTick = false;
    SetActorHiddenInGame(true);
    SetActorEnableCollision(false);
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
#if WITH_EDITORONLY_DATA
    // Sa's capsule, so it is obvious where her feet land. Same size as the engine's PlayerStart.
    Capsule = CreateEditorOnlyDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
    if (Capsule)
    {
        Capsule->InitCapsuleSize(34.f, 88.f);
        Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Capsule->SetHiddenInGame(true);
        Capsule->ShapeColor = FColor(255, 196, 40);
        Capsule->SetupAttachment(RootComponent);
    }
    Arrow = CreateEditorOnlyDefaultSubobject<UArrowComponent>(TEXT("Facing"));
    if (Arrow)
    {
        Arrow->ArrowColor = FColor(255, 196, 40);
        Arrow->ArrowSize = 1.2f;
        Arrow->SetHiddenInGame(true);
        Arrow->SetupAttachment(RootComponent);
    }
    Sprite = CreateEditorOnlyDefaultSubobject<UBillboardComponent>(TEXT("Sprite"));
    if (Sprite)
    {
        static ConstructorHelpers::FObjectFinderOptional<UTexture2D> Icon(TEXT("/Engine/EditorResources/S_Player"));
        if (Icon.Succeeded()) Sprite->Sprite = Icon.Get();
        Sprite->SetRelativeScale3D(FVector(.5f));
        Sprite->SetHiddenInGame(true);
        Sprite->SetupAttachment(RootComponent);
    }
#endif
}

TArray<FString> AVTGSubStageStart::GetSubStageOptions() const
{
#if WITH_EDITOR
    if (SubStageOptionsProvider) return SubStageOptionsProvider(GetWorld());
#endif
    return {};
}

AVTGSubStageStart* AVTGSubStageStart::Find(const UWorld* World, FName InSubStage)
{
    if (!World || InSubStage.IsNone()) return nullptr;
    for (const ULevel* Level : World->GetLevels())
        if (Level)
            for (AActor* Actor : Level->Actors)
                if (auto* Start = Cast<AVTGSubStageStart>(Actor); Start && Start->bEnabled && Start->SubStage == InSubStage)
                    return Start;
    return nullptr;
}

const FName AVTGSubStageStart::GoneInSubStagesProperty(TEXT("GoneInSubStages"));

int32 AVTGSubStageStart::RemoveActorsGoneIn(UWorld* World, FName InSubStage)
{
    if (!World || InSubStage.IsNone()) return 0;
    TArray<AActor*> Doomed;
    for (const ULevel* Level : World->GetLevels())
        if (Level)
            for (AActor* Actor : Level->Actors)
            {
                if (!IsValid(Actor)) continue;
                const auto* Array = FindFProperty<FArrayProperty>(Actor->GetClass(), GoneInSubStagesProperty);
                if (!Array || !Array->Inner->IsA<FNameProperty>()) continue;
                FScriptArrayHelper Names(Array, Array->ContainerPtrToValuePtr<void>(Actor));
                for (int32 i = 0; i < Names.Num(); ++i)
                    if (*reinterpret_cast<const FName*>(Names.GetRawPtr(i)) == InSubStage)
                    {
                        Doomed.Add(Actor);
                        break;
                    }
            }
    for (AActor* Actor : Doomed)
    {
        UE_LOG(LogTemp, Display, TEXT("VTG LEVEL sub-stage %s: %s is gone here (Gone In Sub-Stages) - removed, not saved"),
               *InSubStage.ToString(), *Actor->GetName());
        UVTGLevelStatics::DestroyActorNoSave(Actor);
    }
    return Doomed.Num();
}

bool AVTGSubStageStart::PlacePlayer(UWorld* World, const FTransform& Target)
{
    APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0);
    if (!Pawn) return false;
    const FRotator Facing(0.f, Target.Rotator().Yaw, 0.f);
    Pawn->SetActorLocationAndRotation(Target.GetLocation(), Facing, false, nullptr, ETeleportType::TeleportPhysics);
    if (auto* Character = Cast<ACharacter>(Pawn))
        if (auto* Movement = Character->GetCharacterMovement()) Movement->StopMovementImmediately();
    if (AController* Controller = Pawn->GetController()) Controller->SetControlRotation(Facing);
    UE_LOG(LogTemp, Display, TEXT("VTG LEVEL sub-stage start: player placed at %s facing %.0f"),
           *Target.GetLocation().ToCompactString(), Facing.Yaw);
    return true;
}
