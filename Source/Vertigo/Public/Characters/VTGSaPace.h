#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "VTGSaPace.generated.h"

class APawn;

/**
 * How fast Sa walks and runs in this map, as a multiplier on the two speeds written in BP_Player_Sa.
 *
 * The number itself is authored on the map's BPLM ("Sa Speed Multiplier"). It is copied here at the
 * manager's BeginPlay because several BPLMs destroy themselves mid-level; this object lives exactly as
 * long as the map does, so the value survives that and can never leak into the next map.
 *
 * In combat a multiplier below 1 is ignored, so a cramped room never makes a fight sluggish.
 */
UCLASS()
class VERTIGO_API UVTGSaPaceSubsystem : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    /** "Base speed x this map's multiplier". Wired into the Set Max Walk Speed nodes in BP_Player_Sa. */
    UFUNCTION(BlueprintPure, Category = "Player|Sa Pace", meta = (WorldContext = "Sa", DisplayName = "Sa Speed In This Map"))
    static float SaSpeedInThisMap(const UObject* Sa, float BaseSpeed);

    void SetLevelMultiplier(float Multiplier, const UObject* Source);
    /** The multiplier that should be in force right now, combat rule included. */
    float CurrentMultiplier() const;
    /** The multiplier Pawn's MaxWalkSpeed really carries; 1 for anyone who is not the player. */
    float AppliedTo(const APawn* Pawn) const;

    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;

protected:
    virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
    float LevelMultiplier = 1.f;
    /** What is already baked into AppliedPawn's MaxWalkSpeed, so a change can be applied as a ratio. */
    float Applied = 1.f;
    TWeakObjectPtr<const APawn> AppliedPawn;
};
