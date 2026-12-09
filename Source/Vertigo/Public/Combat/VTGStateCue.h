#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "VTGStateCue.generated.h"

class USoundBase;
class UNiagaraSystem;
class UMaterialInterface;

/**
 * What a combat state looks and sounds like: one row of DT_CombatStateCues.
 * A row is a state ("PostureBreak", "PerfectDodgeFlash"); a new state is a new row, played with
 * PlayStateCue - no new fields anywhere else. Who plays which row is decided by whoever owns the
 * state: the posture bar reads its enemy type's BreakCue / GuardCue, Sa's presentation component
 * its PerfectDodge* handles. Rules: Docs/Combat/Posture.md.
 */
USTRUCT(BlueprintType)
struct VERTIGO_API FVTGStateCueRow : public FTableRowBase
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound")
    TSoftObjectPtr<USoundBase> Sound;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound", meta = (ClampMin = "0"))
    float Volume = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound", meta = (ClampMin = "0.1"))
    float Pitch = 1.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect")
    TSoftObjectPtr<UNiagaraSystem> Effect;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect", meta = (ClampMin = "0.01"))
    float EffectScale = 1.f;
    /** Stop emitting after this many seconds - for a trail or anything else that loops. 0: it ends on its own. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect", meta = (ClampMin = "0", ForceUnits = "s"))
    float Seconds = 0.f;
    /**
     * Play the effect again every this many seconds until Seconds runs out: a spark that flickers
     * instead of one flash. For effects that are over in an instant. 0: once. Needs Seconds.
     */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect", meta = (ClampMin = "0", ForceUnits = "s"))
    float FlickerInterval = 0.f;

    /** Bone or socket on the actor's skeletal mesh. Empty or not found: the actor's origin (middle of the capsule). */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Where")
    FName Socket;
    /** Nudge from that point in cm, in the actor's frame (X forward, Z up). */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Where")
    FVector Offset = FVector::ZeroVector;
    /** Move with the actor. Off: stays where the state began. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Where")
    bool bFollow = false;

    /** Laid over the actor's whole body (every skeletal mesh on it) for OverlaySeconds. Empty = none. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Overlay")
    TSoftObjectPtr<UMaterialInterface> Overlay;
    /** How long the overlay stays. Played again before it ends: it stays that long from the new play. Real seconds. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Overlay", meta = (ClampMin = "0.01", ForceUnits = "s"))
    float OverlaySeconds = .25f;
};

/**
 * What an enemy is made of where a blow lands: one row of DT_HitEffects. Same fields as a state cue
 * (sound, effect, overlay); its own type only so the pickers in DT_EnemyTypes list just this table.
 *
 * Row names are the class, most general first, joined by dots: "Blood.Cyan.Mid", "Impact.Rock".
 * A new kind is a new row - nothing to declare anywhere else. A finisher plays the ".Large" sibling of
 * a ".Mid" row when that row exists and has something in it, else the ".Mid" row itself.
 * Who uses which: the enemy type's HitEffect / HitEffectWhileArmored. Rules: Docs/Combat/HitEffects.zh-CN.md.
 */
USTRUCT(BlueprintType)
struct VERTIGO_API FVTGHitEffectRow : public FVTGStateCueRow
{
    GENERATED_BODY()
};

UCLASS()
class VERTIGO_API UVTGStateCues : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()

  public:
    /** Play a DT_CombatStateCues row on an actor. False when the handle is empty or names a missing row. */
    UFUNCTION(BlueprintCallable, Category = "Combat|State Cue", meta = (DefaultToSelf = "On"))
    static bool PlayStateCue(AActor* On, const FDataTableRowHandle& Cue);

    /** The same row at a given point (where a blow landed) instead of its Socket/Offset. Never follows. */
    static bool PlayStateCueAt(AActor* On, const FDataTableRowHandle& Cue, const FVector& At, const FRotator& Facing);

    /**
     * For a state that lasts (a charge building up): play the row and hand back its sound and effect,
     * so the owner can stop them with StopKept the moment the state ends, however it ends.
     */
    static bool PlayStateCueKept(AActor* On, const FDataTableRowHandle& Cue, TArray<TWeakObjectPtr<USceneComponent>>& Kept);
    /** Fade out the sounds over FadeSeconds and stop emitting the effects PlayStateCueKept handed back; empties Kept. */
    static void StopKept(TArray<TWeakObjectPtr<USceneComponent>>& Kept, float FadeSeconds = .1f);

    /**
     * The break every enemy type gets unless its row picks another: DT_CombatStateCues.DefaultGlassBreak.
     * An empty BreakCue in DT_EnemyTypes means this, not silence.
     */
    static FDataTableRowHandle DefaultBreakCue();
    /** Cue, or DefaultBreakCue() when Cue is empty. */
    static FDataTableRowHandle BreakCueOr(const FDataTableRowHandle& Cue);
    /** The row exists and would play something (a sound, an effect or an overlay). */
    static bool HasContent(const FDataTableRowHandle& Cue);

    /** Load a row's sound and effect now, so the first play does not hitch. Keep the returned objects alive. */
    static TArray<TObjectPtr<UObject>> Preload(const FDataTableRowHandle& Cue);

    /** Every cue played: on whom, which row, where. For tests and future hookups. */
    DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnPlayed, AActor* /*On*/, FName /*Row*/, FVector /*At*/);
    static FOnPlayed OnPlayed;

    /** The overlay a cue put on Mesh that is still showing; null when none (the mesh's own overlay is not counted). */
    static UMaterialInterface* GetCueOverlay(const class USkeletalMeshComponent* Mesh);
    /** Run the overlay clocks by Seconds. A ticker does this in play; tests call it directly. */
    static void AdvanceOverlays(float Seconds);
};
