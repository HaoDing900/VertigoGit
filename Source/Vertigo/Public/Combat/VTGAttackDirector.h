#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Subsystems/WorldSubsystem.h"
#include "VTGAttackDirector.generated.h"

/**
 * Why an enemy was not allowed to attack. Logged and returned, because "the AI just stands there"
 * is otherwise impossible to tell apart from "the AI is broken".
 */
UENUM(BlueprintType)
enum class EVTGAttackRefusal : uint8
{
	/** It may attack. */
	Allowed,
	/** Someone else is already swinging. */
	SomeoneElseAttacking,
	/** Not long enough since the last attack started. */
	TooSoon,
	/** It is not on screen, and a melee attack the player cannot see is not a fair one. */
	OffScreen,
	/** The player is still reeling from the last hit. */
	PlayerStunned,
	/** It already holds permission. */
	AlreadyHolding
};

/**
 * How many enemies may come at the player at once, and how often; and the rules posture follows
 * for every enemy alike.
 *
 * Project Settings -> Game -> Vertigo Combat. Global rather than per-enemy because the thing being
 * tuned is the shape of a fight, not the behaviour of one creature: three enemies that each decide
 * individually to be reasonable still produce a pile-on.
 */
UCLASS(config = Game, defaultconfig, meta = (DisplayName = "Vertigo Combat"))
class VERTIGO_API UVTGCombatSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** How many enemies may have an attack in the air at the same moment. */
	UPROPERTY(config, EditAnywhere, Category = "Attack Concurrency", meta = (ClampMin = "1"))
	int32 MaxConcurrentAttackers = 1;

	/**
	 * Floor on the gap between two different enemies starting an attack.
	 *
	 * Separate from the concurrency count: with one attacker at a time, a fast enemy could still
	 * hand off to the next the instant it finishes, and the player would never get a turn.
	 */
	UPROPERTY(config, EditAnywhere, Category = "Attack Concurrency", meta = (ClampMin = "0"))
	float MinSecondsBetweenAttacks = 0.65f;

	/** A melee attack that starts where the player cannot see it is not a fair one. */
	UPROPERTY(config, EditAnywhere, Category = "Attack Concurrency")
	bool bRequireAttackerOnScreen = true;

	/** How far outside the viewport still counts as on screen, as a fraction of its size. */
	UPROPERTY(config, EditAnywhere, Category = "Attack Concurrency", meta = (ClampMin = "0", ClampMax = "0.5"))
	float OnScreenMargin = 0.05f;

	/** No new permission while the player is in hit stun: she cannot answer, so nothing may ask. */
	UPROPERTY(config, EditAnywhere, Category = "Attack Concurrency")
	bool bHoldWhilePlayerStunned = true;

	/**
	 * Off by default, on purpose. Protecting the player while she is mid-combo would mean her own
	 * offence buys her safety, which removes the decision of whether to keep swinging.
	 */
	UPROPERTY(config, EditAnywhere, Category = "Attack Concurrency")
	bool bHoldWhilePlayerAttacking = false;

	/** Permission is dropped after this long whatever happens, so a death mid-swing cannot wedge it. */
	UPROPERTY(config, EditAnywhere, Category = "Attack Concurrency", meta = (ClampMin = "0.5"))
	float PermissionTimeout = 6.f;

	/**
	 * Posture: hitting an enemy that is mid-attack (its own swing or ability) multiplies the posture
	 * that hit takes. Pressure that answers the enemy's turn is worth more than pressure that waits
	 * for it. Rules: Docs/Combat/Posture.md.
	 */
	UPROPERTY(config, EditAnywhere, Category = "Posture", meta = (ClampMin = "0"))
	float CounterPostureMultiplier = 1.5f;

	/** Posture: the first hit after a perfect dodge multiplies its posture by this. */
	UPROPERTY(config, EditAnywhere, Category = "Posture", meta = (ClampMin = "0"))
	float PerfectDodgePostureMultiplier = 2.f;

	/** Posture: how long after a perfect dodge that first hit still counts as its follow-up. */
	UPROPERTY(config, EditAnywhere, Category = "Posture", meta = (ClampMin = "0", ForceUnits = "s"))
	float PerfectDodgeFollowUpSeconds = 1.5f;
};

/**
 * Hands out permission to attack, one enemy at a time.
 *
 * Every enemy asks before it starts an attack and says so when it finishes. Nothing here moves an
 * AI or picks a target: an enemy that is refused keeps doing whatever its behaviour tree does when
 * it is not attacking - close in, circle, back off - which is the behaviour the refusal is meant to
 * produce. The director only decides who gets to swing.
 *
 * There is no tick. Expired and dead holders are swept on the next request, so a fight with nobody
 * asking costs nothing at all.
 */
UCLASS()
class VERTIGO_API UVTGAttackDirector : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override
	{
		return Type == EWorldType::Game || Type == EWorldType::PIE;
	}

	/** Allowed, or the reason it was not. Holding already counts as allowed. */
	EVTGAttackRefusal AskToAttack(AActor* Attacker);
	/** Give permission back. Safe to call for an actor that never held any. */
	void FinishedAttacking(AActor* Attacker);
	bool HoldsPermission(const AActor* Attacker) const;
	/** How many are swinging right now, after expiring anything stale. */
	int32 AttackersNow();
	/** Everyone with an attack in the air, for anything that has to point at them. */
	void GetAttackers(TArray<AActor*>& Out);
	/**
	 * Say that an attack is coming from this actor for about this long. Separate from a permission
	 * on purpose: a permission means "it is this one's turn", which is not the same as "it is
	 * swinging at you now", and the toolkit's abilities never take a turn at all. Call it when the
	 * telegraph goes up, not when the damage goes out.
	 */
	void Warn(AActor* Attacker, float Seconds);
	/**
	 * The same, but tied to a thing's life instead of a clock. The toolkit spawns one actor per
	 * ability and destroys it when the ability ends, so that actor's lifetime IS the attack -
	 * better than a duration that would be wrong for every ability but the one it was picked for.
	 */
	void WarnWhileAlive(AActor* Attacker, AActor* WhileAlive);
	/** Everyone whose warning has not run out, stale entries dropped. */
	void GetWarnings(TArray<AActor*>& Out);

private:
	friend struct FVTGAttackDirectorRegression;

	/** Split out so the rule can be tested without a viewport to project into. */
	bool IsOnScreen(const AActor* Attacker) const;
	bool IsPlayerBusy(EVTGAttackRefusal& OutWhy) const;
	void Sweep();

	struct FPermission
	{
		TWeakObjectPtr<AActor> Attacker;
		float GrantedAt = 0.f;
	};
	TArray<FPermission> Granted;
	struct FWarning
	{
		/** World time it runs out. Ignored while WhileAlive still points at something. */
		float Until = 0.f;
		TWeakObjectPtr<AActor> WhileAlive;
	};
	TMap<TWeakObjectPtr<AActor>, FWarning> Warnings;
	float LastGrantAt = -1000.f;
	/** Test seam: when set, stands in for the projection the commandlet has no viewport for. */
	TOptional<bool> ForcedOnScreen;
};

UCLASS()
class VERTIGO_API UVTGAttackDirectorStatics : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Ask before starting an attack. True means go; false means do something else this moment and
	 * ask again - it is not an error and should not be logged as one.
	 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Concurrency", meta = (DefaultToSelf = "Attacker"))
	static bool AskToAttack(AActor* Attacker);

	/** Say so when the attack ends, including when it is interrupted. */
	UFUNCTION(BlueprintCallable, Category = "Combat|Concurrency", meta = (DefaultToSelf = "Attacker"))
	static void FinishedAttacking(AActor* Attacker);

	UFUNCTION(BlueprintPure, Category = "Combat|Concurrency", meta = (DefaultToSelf = "Attacker"))
	static bool HoldsAttackPermission(const AActor* Attacker);

	/**
	 * Raise the player's off-screen marker for this attacker for the next few seconds, whether or
	 * not it holds a permission. Call it as the telegraph goes up.
	 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Concurrency", meta = (DefaultToSelf = "Attacker"))
	static void WarnIncomingAttack(AActor* Attacker, float Seconds = 1.5f);

	/**
	 * Raise it for as long as WhileAlive exists - pass the ability actor, which the toolkit
	 * destroys when the ability ends. No duration to guess and nothing to remember to turn off.
	 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Concurrency")
	static void WarnWhileAlive(AActor* Attacker, AActor* WhileAlive);

	/** The reason, for a behaviour tree that wants to pick a different thing to do per reason. */
	UFUNCTION(BlueprintCallable, Category = "Combat|Concurrency", meta = (DefaultToSelf = "Attacker"))
	static EVTGAttackRefusal AskToAttackWithReason(AActor* Attacker);
};
