#include "Characters/VTGSaPace.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Save/VTGSaveCoordinator.h"

float UVTGSaPaceSubsystem::SaSpeedInThisMap(const UObject* Sa, float BaseSpeed)
{
    const auto* Pawn = Cast<APawn>(Sa);
    auto* Pace = Pawn && Pawn->GetWorld() ? Pawn->GetWorld()->GetSubsystem<UVTGSaPaceSubsystem>() : nullptr;
    if (!Pace)
        return BaseSpeed;
    // The caller writes the result to MaxWalkSpeed right away, so this is the multiplier it now carries.
    Pace->AppliedPawn = Pawn;
    Pace->Applied = Pace->CurrentMultiplier();
    return BaseSpeed * Pace->Applied;
}

void UVTGSaPaceSubsystem::SetLevelMultiplier(float Multiplier, const UObject* Source)
{
    LevelMultiplier = FMath::Clamp(Multiplier, .5f, 1.5f);
    UE_LOG(LogTemp, Display, TEXT("VTG SA PACE x%.3f from %s"), LevelMultiplier, *GetNameSafe(Source));
}

float UVTGSaPaceSubsystem::CurrentMultiplier() const
{
    if (LevelMultiplier < 1.f)
        if (const UGameInstance* GI = GetWorld()->GetGameInstance())
            if (const auto* Save = GI->GetSubsystem<UVTGSaveCoordinator>(); Save && Save->IsPlayerInCombat(GetWorld()))
                return 1.f;
    return LevelMultiplier;
}

float UVTGSaPaceSubsystem::AppliedTo(const APawn* Pawn) const
{
    return Pawn && AppliedPawn.Get() == Pawn ? Applied : 1.f;
}

void UVTGSaPaceSubsystem::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    // Covers what the sprint key does not: the speed she spawns with, and combat starting or ending.
    auto* Sa = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
    if (!Sa || !Sa->GetCharacterMovement())
        return;
    if (AppliedPawn.Get() != Sa)
    {
        AppliedPawn = Sa;
        Applied = 1.f;
    }
    const float Want = CurrentMultiplier();
    if (FMath::IsNearlyEqual(Want, Applied, .0001f))
        return;
    Sa->GetCharacterMovement()->MaxWalkSpeed *= Want / Applied;
    Applied = Want;
}

TStatId UVTGSaPaceSubsystem::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UVTGSaPaceSubsystem, STATGROUP_Tickables);
}

bool UVTGSaPaceSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}
