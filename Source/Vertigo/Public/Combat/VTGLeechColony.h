#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "VTGLeechColony.generated.h"

class AVTGSmallLeech;

/** Where one small leech goes: on the floor, with its own yaw and size. */
USTRUCT(BlueprintType)
struct VERTIGO_API FVTGColonySpot
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "Leech Colony")
    FVector Location = FVector::ZeroVector;
    UPROPERTY(BlueprintReadOnly, Category = "Leech Colony")
    float Yaw = 0.f;
    UPROPERTY(BlueprintReadOnly, Category = "Leech Colony")
    float Scale = 1.f;
};

/**
 * Small leeches growing around this (big) leech. Put it on the big leech's Blueprint; every instance then
 * grows its own colony at the start of play - a different number, layout, size and facing for each, and the
 * same one every time that instance loads (the layout is seeded by the actor's name plus Seed).
 *
 * When the big leech dies they all die with it, a little staggered. They are spawned at runtime, so the save
 * system never sees them: a big leech that is already dead on load simply grows no colony.
 *
 * Select the big leech in the level to see the layout: the two rings are MinDistance and MaxDistance, each
 * capsule is where a small leech will stand. Change Seed to roll a different layout.
 * Docs/Combat/SmallLeech.zh-CN.md.
 */
UCLASS(ClassGroup = (Vertigo), meta = (BlueprintSpawnableComponent, DisplayName = "VTG Leech Colony"))
class VERTIGO_API UVTGLeechColonyComponent : public UActorComponent
{
    GENERATED_BODY()

  public:
    UVTGLeechColonyComponent();

    /** What grows. BP_SmallLeech. Empty = no colony. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Leech Colony")
    TSubclassOf<AVTGSmallLeech> SmallLeechClass;

    /** How many: a random number between these two (both included). Fewer if there is no room. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Leech Colony|Count", meta = (ClampMin = "0", ClampMax = "16"))
    int32 MinCount = 3;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Leech Colony|Count", meta = (ClampMin = "0", ClampMax = "16"))
    int32 MaxCount = 6;

    /** Closest a small leech stands to the big one's centre, in cm. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Leech Colony|Placement", meta = (ClampMin = "0", ForceUnits = "cm"))
    float MinDistance = 110.f;
    /** Farthest, in cm. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Leech Colony|Placement", meta = (ClampMin = "0", ForceUnits = "cm"))
    float MaxDistance = 220.f;

    /** No two small leeches closer together than this, in cm (centre to centre). */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Leech Colony|Placement", meta = (ClampMin = "0", ForceUnits = "cm"))
    float MinSpacing = 60.f;

    /**
     * How much of the circle around the big leech they may use, in degrees. 360 = all the way round; 180 = only
     * one half (to keep them off a wall side, say). Centred on ArcDirection.
     */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Leech Colony|Placement", meta = (ClampMin = "10", ClampMax = "360"))
    float ArcDegrees = 360.f;
    /** Middle of that arc, in degrees from the big leech's front (0 = in front, 90 = its right, 180 = behind). */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Leech Colony|Placement", meta = (ClampMin = "-180", ClampMax = "180"))
    float ArcDirection = 0.f;

    /** Size of each, as a share of the big leech: random between these two. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Leech Colony|Look", meta = (ClampMin = "0.05", ClampMax = "2"))
    float MinScale = .4f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Leech Colony|Look", meta = (ClampMin = "0.05", ClampMax = "2"))
    float MaxScale = .6f;

    /** Any number. Change it to get a different layout for this one big leech; the same number gives the same layout. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Leech Colony")
    int32 Seed = 0;

    /** When the big leech dies, each small one waits a random 0..this before dying, so they do not drop as one. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Leech Colony|Death", meta = (ClampMin = "0", ForceUnits = "s"))
    float DeathStagger = .5f;

    /** Draw the layout in the level editor while the big leech is selected. */
    UPROPERTY(EditAnywhere, Category = "Leech Colony")
    bool bPreviewInEditor = true;

    /** Where they stand (or will stand). The same answer in the editor preview and in play. */
    UFUNCTION(BlueprintCallable, Category = "Leech Colony")
    TArray<FVTGColonySpot> ComputeLayout() const;

    UFUNCTION(BlueprintPure, Category = "Leech Colony")
    TArray<AVTGSmallLeech*> GetSmallLeeches() const;

    /** Kill the whole colony now (normally it notices the big leech's death on its own). */
    UFUNCTION(BlueprintCallable, Category = "Leech Colony")
    void KillColony();

    /** Grow it now. BeginPlay does this; a test world without BeginPlay calls it by hand. */
    void Grow();

    /** One look at the big leech: dead -> kill the colony; hidden -> hide them. Runs on a 0.25s timer. */
    void Poll();

    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void TickComponent(float Delta, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

  private:
    TArray<TWeakObjectPtr<AVTGSmallLeech>> Spawned;
    FTimerHandle PollTimer;
    bool bKilled = false;
    bool bHiddenWithOwner = false;
};
