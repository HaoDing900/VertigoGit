#pragma once

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "CoreMinimal.h"
#include "VTGHitEffectNotify.generated.h"

class UAnimMontage;
class UNiagaraSystem;

/**
 * "A hit that lands while this bar is open plays System where it landed."
 *
 * The bar plays nothing by itself - a swing that misses shows no impact. The hit is reported by the
 * attack graph (UVTGCombatStatics::PlayMeleeHitFeedback, which only runs for targets actually hit);
 * that asks the attacker's montage which bar is open at its current position, the same way the
 * action windows are read (CombatLevelNote rule 15). Drag the bar to change which part of the move
 * counts; change System to swap the effect.
 */
UCLASS(meta = (DisplayName = "VTG Hit Effect"))
class VERTIGO_API UVTGHitEffectNotify : public UAnimNotifyState
{
    GENERATED_BODY()

  public:
    UVTGHitEffectNotify();

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hit Effect")
    TObjectPtr<UNiagaraSystem> System;
    /** The striking joint. The effect plays on the target's surface nearest to it; empty: the target's chest. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hit Effect")
    FName Socket;
    /** Nudge from that point, in cm in the attacker's frame (X ahead of her, Z up). */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hit Effect")
    FVector Offset = FVector::ZeroVector;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hit Effect", meta = (ClampMin = "0.01"))
    float Scale = 1.f;

    virtual FString GetNotifyName_Implementation() const override;
#if WITH_EDITOR
    virtual bool CanBePlaced(UAnimSequenceBase* Animation) const override;
#endif

    /** The bar open on Montage at Position (montage seconds), or null. */
    static const UVTGHitEffectNotify* FindOpen(const UAnimMontage* Montage, float Position);
    /** The bar open on Attacker's current montage right now, or null. */
    static const UVTGHitEffectNotify* OpenOn(const AActor* Attacker);
    /**
     * Play the effect of whatever bar is open on Attacker's current montage, at each target. False if none is open.
     * A target whose guard stops this hit is skipped: its posture bar plays the enemy type's GuardCue at the same
     * point instead (UVTGPostureComponent::BlocksHitFrom), so a blocked blow visibly lands for less.
     */
    static bool PlayFor(AActor* Attacker, const TArray<AActor*>& Targets);
    /** Fired for every impact effect played: which bar, on whom, where. For sound hookups and tests. */
    DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnPlayed, const UVTGHitEffectNotify* /*Bar*/, AActor* /*Target*/, FVector /*At*/);
    static FOnPlayed OnPlayed;
    /** Where a hit on Target from Attacker's Socket shows: Target's collision nearest the joint, then Offset. */
    static FVector ImpactPoint(const AActor* Attacker, const AActor* Target, FName Socket, const FVector& Offset);
    /**
     * Where Socket is on Attacker right now: her skeleton first, then any visible mesh she carries -
     * so a weapon strikes from a socket on the weapon's own mesh ("Head" on a hammer), and each
     * hammer carries its own head position instead of the skeleton guessing one for all of them.
     * False when no mesh has that socket.
     */
    static bool StrikePoint(const AActor* Attacker, FName Socket, FVector& Out);
};
