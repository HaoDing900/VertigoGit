#pragma once
#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "VTGSpawnEmerge.generated.h"

class UDecalComponent;
class UMaterialInterface;
class USceneComponent;
class USoundBase;

/**
 * One row of DT_SpawnSounds: the sound a kind of enemy makes when it is born (a "class" - SeaMonsterGoon for
 * eggs and leeches; a boss would get its own row). Several born close together make one sound, not a pile.
 */
USTRUCT(BlueprintType)
struct VERTIGO_API FVTGSpawnSoundRow : public FTableRowBase
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound")
    TObjectPtr<USoundBase> Sound;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound", meta = (ClampMin = "0"))
    float Volume = 1.f;

    /** Anyone of this class born within this many seconds of the last sound stays quiet: a wave of three = one sound. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound", meta = (ClampMin = "0", ForceUnits = "s"))
    float OncePer = .5f;
};

/**
 * One row of DT_SpawnEmerge: how an enemy comes out of the ground.
 *
 * A puddle (decal) appears where it is born and spreads while the enemy rises out of it along the surface
 * normal; once it is fully out (and only then allowed to act) the puddle shrinks and goes.
 * All times are seconds.
 */
USTRUCT(BlueprintType)
struct VERTIGO_API FVTGSpawnEmergeRow : public FTableRowBase
{
    GENERATED_BODY()

    /** The puddle. Empty: no puddle, it still rises. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puddle")
    TObjectPtr<UMaterialInterface> Decal;

    /** Puddle radius when fully spread, cm. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puddle", meta = (ClampMin = "1", ForceUnits = "cm"))
    float DecalRadius = 110.f;

    /** Puddle size the moment it appears, as a fraction of DecalRadius. It spreads to full while the enemy comes out. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puddle", meta = (ClampMin = "0", ClampMax = "1"))
    float DecalStartScale = .25f;

    /** Off: the puddle shrinks away after it is out. On: it stays as long as the enemy does. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puddle")
    bool bKeepDecal = false;

    /** After it is out, the puddle stays full this long before shrinking. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puddle", meta = (ClampMin = "0", ForceUnits = "s"))
    float HoldSeconds = .25f;

    /** Puddle shrinking to nothing. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puddle", meta = (ClampMin = "0.01", ForceUnits = "s"))
    float ShrinkSeconds = .35f;

    /**
     * Optional first stage: a component (by name, e.g. the leech's BaseGoo_AbyssLeech) that wells up and swells
     * first, before the body. Empty or not found: no first stage.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Base")
    FName BaseComponent;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Base", meta = (ClampMin = "0", ForceUnits = "s"))
    float BaseSeconds = 0.f;

    /** The base's size when it starts welling up, as a fraction of its real size. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Base", meta = (ClampMin = "0", ClampMax = "1"))
    float BaseStartScale = .2f;

    /** The body rising out of the surface until fully out. It cannot act before this ends. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rise", meta = (ClampMin = "0.01", ForceUnits = "s"))
    float RiseSeconds = .8f;

    /** Extra depth below the surface at the start, so not even the top pokes through, cm. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rise", meta = (ClampMin = "0", ForceUnits = "cm"))
    float SinkMargin = 10.f;

    /** Row of DT_SpawnSounds. Empty: silent. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound", meta = (RowType = "/Script/Vertigo.VTGSpawnSoundRow"))
    FDataTableRowHandle SoundClass;
};

/**
 * Plays an FVTGSpawnEmergeRow on the enemy it sits on, by itself, when that enemy is spawned during play on the
 * ground. Not for:
 * - enemies placed in the level (they were there all along) - call Emerge() to play it on one anyway;
 * - enemies spawned in the air (falling from above): no ground right under the feet = no puddle;
 * - an actor tagged VTGNoEmerge.
 *
 * While it plays the enemy's AI is paused and it cannot be locked on to; it is in place (capsule, collision)
 * from the first frame, only the visible parts start below the surface.
 */
UCLASS(ClassGroup = (Vertigo), meta = (BlueprintSpawnableComponent, DisplayName = "VTG Spawn Emerge"))
class VERTIGO_API UVTGSpawnEmergeComponent : public UActorComponent
{
    GENERATED_BODY()
  public:
    UVTGSpawnEmergeComponent();

    /** Row of DT_SpawnEmerge. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawn", meta = (RowType = "/Script/Vertigo.VTGSpawnEmergeRow"))
    FDataTableRowHandle Style;

    /** Play it now, also on an enemy placed in the level. False if there is no ground under it or no row. */
    UFUNCTION(BlueprintCallable, Category = "Spawn")
    bool Emerge();

    /** Still coming out (AI paused). */
    UFUNCTION(BlueprintPure, Category = "Spawn")
    bool IsEmerging() const { return Stage == EStage::Base || Stage == EStage::Rise; }

    /**
     * Seed: wait hidden. Not seen, no collision (so Sa neither targets nor bumps it), not hittable, nothing on it
     * ticks (no idle sounds, no falling), AI held, and it will not start a fight. AVTGEncounter's Start Hidden
     * calls this; anything can.
     */
    UFUNCTION(BlueprintCallable, Category = "Spawn")
    void Sleep();

    /** Out of Sleep: everything back as it was, then come out of the ground (bShow) or just be there. */
    UFUNCTION(BlueprintCallable, Category = "Spawn")
    bool Wake(bool bShow = true);

    UFUNCTION(BlueprintPure, Category = "Spawn")
    bool IsAsleep() const { return bAsleep; }

    /** The actor's component, made (with no row: it just appears) when it has none. */
    static UVTGSpawnEmergeComponent* FindOrAdd(AActor* Actor);

    /**
     * Play a DT_SpawnSounds row at At, sharing its "once per" with every other user of that row: things coming out
     * of the ground together (enemies, a leech wall) make one sound. False if it stayed quiet or has no sound.
     */
    static bool PlaySoundClass(const UObject* WorldContext, const FDataTableRowHandle& SoundClass, const FVector& At);

    /** Loaded with the level rather than spawned while playing. */
    static bool IsPlacedInLevel(const AActor* Actor);

    static const FName NoEmergeTag;

    virtual void BeginPlay() override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

  private:
    enum class EStage : uint8 { Idle, Pending, Base, Rise, Hold, Shrink, Done };
    EStage Stage = EStage::Idle;
    float StageTime = 0.f;
    FVTGSpawnEmergeRow Row;
    FVector Ground = FVector::ZeroVector;
    FVector Normal = FVector::UpVector;
    float Depth = 0.f;
    float BaseDepth = 0.f;

    struct FRiser
    {
        TWeakObjectPtr<USceneComponent> Part;
        FVector Relative;
    };
    TArray<FRiser> Risers;
    TWeakObjectPtr<USceneComponent> BasePart;
    FVector BaseRelative = FVector::ZeroVector;
    FVector BaseScale = FVector::OneVector;

    UPROPERTY(Transient)
    TObjectPtr<UDecalComponent> Puddle;

    bool bPausedBrain = false;
    bool bAddedNoLockOn = false;

    bool bAsleep = false;
    bool bJoinFight = false;
    void JoinFight();
    bool bWasHidden = false;
    bool bHadCollision = true;
    bool bWasDamageable = true;
    bool bActorTicked = true;
    TArray<TWeakObjectPtr<UActorComponent>> StoppedTicks;
    /** Boss AI Toolkit behaviours set to "Take Damage" while asleep (it cannot be damaged), with what they had. */
    TArray<TPair<TWeakObjectPtr<UActorComponent>, uint8>> HeldTriggers;
    void KeepOutOfFight();

    bool FindGround(float MaxGap);
    void Sink(USceneComponent* Part, const FVector& Relative, float Down) const;
    void SetPuddle(float Scale);
    void HoldAI();
    void ReleaseAI();
    void PlaySound();
    void Finish();
};
