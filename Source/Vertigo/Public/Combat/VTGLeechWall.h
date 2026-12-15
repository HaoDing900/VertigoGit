#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GameFramework/Actor.h"
#include "VTGLeechWall.generated.h"

class AVTGEncounter;
class AVTGSmallLeech;
class UBoxComponent;
class UDecalComponent;
class UMaterialInterface;
class UNiagaraSystem;
class USoundBase;

/**
 * A wall of small leeches that shuts the way back when a fight starts and goes up in smoke when it is won.
 * Docs/Combat/SmallLeech.zh-CN.md, section 7.
 *
 * Two boxes, two jobs:
 *  - Blocker: what actually stops her. One smooth box, so she never snags between leeches or slips through a
 *    gap, and changing how the leeches look can never open a hole in the wall.
 *  - Trigger: the arena. Once she is standing inside it, the wall comes up behind her.
 * The leeches are only the look of the Blocker: lined up along it, random size, facing and spacing.
 *
 * Cheap by design: the leeches are hidden (no animation, no collision) until the wall closes, the actor ticks
 * only while they are rising, and the trigger is a position check four times a second, not overlap events.
 * Nothing is saved: on load the wall is open, closes again if she is in the arena, and never closes at all
 * once its encounter is cleared.
 */
UCLASS(ClassGroup = (Vertigo), meta = (DisplayName = "VTG Leech Wall"))
class VERTIGO_API AVTGLeechWall : public AActor
{
    GENERATED_BODY()

  public:
    AVTGLeechWall();

    /** What stops her. Stretch it across the way out (its X is the wall's length). Off until the wall closes. */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Leech Wall")
    TObjectPtr<UBoxComponent> Blocker;

    /** The arena: she inside this -> the wall closes. Move/size it in the level. */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Leech Wall")
    TObjectPtr<UBoxComponent> Trigger;

    /** The fight this wall belongs to. Cleared -> the wall opens. Already cleared -> it never closes. */
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Leech Wall")
    TObjectPtr<AVTGEncounter> Encounter;

    /**
     * On: when Encounter is a seed (Start Hidden), the wall waits for its enemies to come out of the ground and
     * rises with them - her walking into Trigger early does not shut her in an empty arena. Off: it closes as soon
     * as she is in Trigger, hidden enemies or not. No effect on an Encounter without Start Hidden, or on Close().
     */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Leech Wall")
    bool bWaitForHiddenEnemies = true;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Leech Wall")
    TSubclassOf<AVTGSmallLeech> SmallLeechClass;

    /** Roughly how far apart along the wall, in cm. The count follows from the Blocker's length. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Leech Wall|Look", meta = (ClampMin = "20", ForceUnits = "cm"))
    float Spacing = 70.f;

    /** Size as a share of the big leech: random between these two. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Leech Wall|Look", meta = (ClampMin = "0.05", ClampMax = "2"))
    float MinScale = .45f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Leech Wall|Look", meta = (ClampMin = "0.05", ClampMax = "2"))
    float MaxScale = .75f;

    /** Any number: a different one rolls a different line-up. The same number keeps it. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Leech Wall|Look")
    int32 Seed = 0;

    /** How long each takes to come up out of the floor. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Leech Wall|Close", meta = (ClampMin = "0.05", ForceUnits = "s"))
    float RiseSeconds = .6f;
    /** Each starts rising a random 0..this late, so they do not pop up as one. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Leech Wall|Close", meta = (ClampMin = "0", ForceUnits = "s"))
    float RiseStagger = .35f;
    /**
     * A row of DT_SpawnSounds, played at the wall's centre when it closes: the same "once per" as enemies coming
     * out of the ground, so a wall rising with its hidden enemies makes one goo sound, not two. Empty = silent.
     */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Leech Wall|Close", meta = (RowType = "/Script/Vertigo.VTGSpawnSoundRow"))
    FDataTableRowHandle CloseSound;

    /**
     * One goo puddle under the thickest part of the wall while they come up (the big leech's emerge puddle).
     * One for the whole wall, not one each: decals are cheap one at a time, not six at a time. Empty = none.
     */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Leech Wall|Close")
    TObjectPtr<UMaterialInterface> PuddleDecal;
    /** Puddle radius when fully spread, in cm. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Leech Wall|Close", meta = (ClampMin = "10", ForceUnits = "cm"))
    float PuddleRadius = 170.f;
    /** Puddle size when it appears, as a share of PuddleRadius. It spreads to full while the leeches come up. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Leech Wall|Close", meta = (ClampMin = "0", ClampMax = "1"))
    float PuddleStartScale = .25f;
    /** Once they are all up, the puddle stays full this long, then shrinks away over PuddleShrinkSeconds. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Leech Wall|Close", meta = (ClampMin = "0", ForceUnits = "s"))
    float PuddleHoldSeconds = .25f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Leech Wall|Close", meta = (ClampMin = "0.01", ForceUnits = "s"))
    float PuddleShrinkSeconds = .35f;

    /** The puddle while it is on the floor (tests read it). */
    UDecalComponent* GetPuddle() const { return Puddle; }

    /** The puff each one vanishes in when the fight is won. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Leech Wall|Open")
    TObjectPtr<UNiagaraSystem> PoofEffect;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Leech Wall|Open", meta = (ClampMin = "0.1"))
    float PoofScale = 2.5f;
    /** Each vanishes a random 0..this after the fight is won. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Leech Wall|Open", meta = (ClampMin = "0", ForceUnits = "s"))
    float PoofStagger = .6f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Leech Wall|Open")
    TObjectPtr<USoundBase> OpenSound;

    /** Draw where the leeches will stand while this is selected in the level. */
    UPROPERTY(EditAnywhere, Category = "Leech Wall")
    bool bPreviewInEditor = true;

    /** Shut it now (normally: she walked into Trigger). Nothing if closed, opened, or its fight is already won. */
    UFUNCTION(BlueprintCallable, Category = "Leech Wall")
    void Close();

    /** Open it now (normally: its Encounter was cleared). The leeches go up in smoke. */
    UFUNCTION(BlueprintCallable, Category = "Leech Wall")
    void Open();

    UFUNCTION(BlueprintPure, Category = "Leech Wall")
    bool IsClosed() const { return bClosed && !bOpened; }

    UFUNCTION(BlueprintPure, Category = "Leech Wall")
    TArray<AVTGSmallLeech*> GetSmallLeeches() const;

    /** Where each stands: floor point, yaw and size, as transforms. The same in the editor preview and in play. */
    void ComputeLayout(TArray<FTransform>& Out) const;

    /** Spawn the (hidden) leeches. BeginPlay does it; tests call it by hand. */
    void Grow();
    /** One look at the player and the encounter. Runs four times a second. */
    void Poll();

    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Tick(float Delta) override;
#if WITH_EDITOR
    virtual bool ShouldTickIfViewportsOnly() const override;
#endif

  private:
    struct FRiser
    {
        TWeakObjectPtr<AVTGSmallLeech> Leech;
        FVector Up;
        FVector Floor;
        float Depth = 0.f;
        float Start = 0.f;
    };
    TArray<FRiser> Risers;
    float RiseClock = 0.f;
    UPROPERTY(Transient)
    TObjectPtr<UDecalComponent> Puddle;
    void LayPuddle();
    /** Grow / hold / shrink the puddle by RiseClock. False once it is gone (or there never was one). */
    bool TickPuddle();
    FTimerHandle PollTimer;
    bool bClosed = false;
    bool bOpened = false;

    UFUNCTION()
    void OnEncounterCleared(AActor* LastEnemy);
    void Poof(TWeakObjectPtr<AVTGSmallLeech> Leech);
};
