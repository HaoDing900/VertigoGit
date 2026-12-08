#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/VTGAttackDirector.h"
#include "VTGEggCharge.generated.h"

class UNiagaraComponent;
class UNiagaraSystem;

/**
 * Where the Egg is in its one attack. Nothing else on the Egg has state of its own.
 */
UENUM(BlueprintType)
enum class EVTGEggChargeState : uint8
{
	/** Watching. Ticks slowly; costs a distance check and, only when that passes, one trace. */
	Idle,
	/** Spotted you: the warning is up and nothing is moving yet. The cheapest moment to leave. */
	Notice,
	/** Spinning up, venting gas, still turning to face you. Aim locks when this ends. */
	Windup,
	/** Committed. Travelling along the locked aim until it hits something or runs out. */
	Charge,
	/** Spent. Wide open, which is the whole point of the attack costing the Egg something. */
	Recover
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FVTGEggChargeStateSignature, EVTGEggChargeState, State, float, Seconds);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FVTGEggImpactSignature, FVector, Location, bool, bHitPlayer);

/**
 * The Egg's spot-warn-spin-ram attack, in one place.
 *
 * Why a component and not a Boss AI Toolkit ability: the toolkit's BP_Ability_Charge moves a boss
 * and traces a hitbox, but everything this attack is actually about - the warning over the head,
 * the spin, the gas it vents on the way in, the acid it bursts on contact, damage expressed as a
 * share of the player's health, and being interruptible on a sliding scale - would have to be
 * bolted onto it as a child Blueprint anyway. The Egg has no ability of its own besides Gas Burst,
 * so this does not displace anything, and it talks to the toolkit at exactly two points: it will
 * not start while the behaviour component is playing an ability, and it marks itself as playing
 * one while it runs, so the behaviour tree does not fire Gas Burst into the middle of a charge.
 *
 * All the art is a placeholder or a hook:
 *   - the warning is a UTextRenderComponent showing "!" - turn it off and drive your own from
 *     OnEggChargeState once the real art exists;
 *   - the gas and the acid burst are whichever Niagara systems the two knobs point at;
 *   - OnEggImpact fires once per charge with where it landed and whether the player was there.
 *
 * Damage is a share of the player's own max health, so retuning the player does not retune the Egg.
 * A dodge decides it the same way every other attack does: if the i-frame window is open the hit is
 * denied, and that is the moment the perfect-dodge reward is offered - once, on the impact only, so
 * standing in the gas cannot farm it.
 */
UCLASS(ClassGroup = (VTG), meta = (BlueprintSpawnableComponent), Blueprintable)
class VERTIGO_API UVTGEggChargeComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UVTGEggChargeComponent();

	// ---- when it goes off -------------------------------------------------------------------

	/** Inside this, the Egg notices you. Beyond it, it ticks and does nothing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Range") float NoticeRadius = 1100.f;
	/** Closer than this and ramming is pointless; it waits instead of shoving you around. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Range") float MinimumRadius = 180.f;
	/** How far above or below the Egg still counts as the same floor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Range") float HeightTolerance = 300.f;
	/** From the end of one attack to the earliest start of the next. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Range") float Cooldown = 3.f;
	/** The Egg can be left asleep until the toolkit says the fight started. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Range") bool bRequireInCombat = false;
	/** Must it see you? One line trace, and only once the distance check already passed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Range") bool bRequireLineOfSight = true;
	/** How often Idle looks around. Nothing here needs a per-frame answer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Range") float WatchInterval = .15f;

	// ---- the shape of the attack ------------------------------------------------------------

	/**
	 * Warning only: nothing has moved yet. In the reference clip the telegraph that commits an
	 * enemy to a direction runs 9 frames at 30fps - 0.30s - which is what the two wind-up knobs
	 * below are scaled against, with the extra length spent on the part that is still dodgeable.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Timing") float NoticeSeconds = .35f;
	/** Spinning and venting, still tracking you. The aim freezes at the end of it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Timing") float WindupSeconds = .45f;
	/** The longest a charge can last before it gives up and recovers. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Timing") float ChargeSeconds = .55f;
	/** How far it covers in that time, if nothing stops it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Timing") float ChargeDistance = 750.f;
	/** Wide open for this long afterwards. The reason the attack is worth baiting. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Timing") float RecoverSeconds = 1.2f;
	/**
	 * How long after a charge lands before the toolkit may start its next ability. Without it the
	 * Gas Burst follows the ram with no seam at all, because the behaviour component is told the
	 * Egg is free on the same frame the charge ends.
	 *
	 * Held by keeping the behaviour busy, which also means no hit-react animation during the gap -
	 * so keep it shorter than RecoverSeconds, or the recovery stops reading as a recovery.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Timing") float PostAttackGap = 1.f;
	/** Degrees a second while winding up, and while charging. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Timing") float WindupSpinRate = 420.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Timing") float ChargeSpinRate = 1440.f;
	/** How fast it turns to face you while winding up. Low numbers make the charge dodgeable early. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Timing") float TrackingRate = 220.f;

	// ---- what it costs you ------------------------------------------------------------------

	/**
	 * Impact and the acid it bursts, together, as a share of the player's max health.
	 *
	 * Halved from .20: the ram is the one attack that both shoves her and opens the mercy window, so
	 * at a fifth of her health it decided a fight on its own. The toolkit's AOE is deliberately not
	 * scaled with it - that is tuned in the ability, not here.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Damage") float ImpactHealthPercent = .10f;
	/**
	 * The cloud left behind, as a share of max health, paid at most GasDamageTimes.
	 *
	 * Halved from .10 alongside the impact, so staying in the smoke after eating the ram still costs
	 * the same fraction of the ram as it always did.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Damage") float GasHealthPercent = .05f;
	/**
	 * How close the Egg has to get for the charge to count as having run into you and stop.
	 *
	 * Separate from ImpactRadius on purpose: the acid the impact throws out is meant to be wider
	 * than the Egg, but if the same number also ended the charge the Egg would brake metres short
	 * and "ram" you from across the room.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Damage") float ContactRadius = 77.f;
	/**
	 * The acid burst around the impact point. In the reference clip the damage circle is about twice
	 * the attacker's own body across and is drawn on the ground before it fires, so it reads as a
	 * place to leave rather than a hug - this is well past the Egg's 80cm body for that reason.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Damage") float ImpactRadius = 450.f;
	/** The cloud: how big, how long it lasts, how often it checks, and how many times it can bite. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Damage") float GasRadius = 727.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Damage") float GasSeconds = 2.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Damage") float GasTickInterval = .7f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Damage") int32 GasDamageTimes = 1;
	/** Falls back to 100 if the player has no MaxHealth_Normal to read. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Damage") FName PlayerMaxHealthProperty = TEXT("MaxHealth_Normal");
	/**
	 * The ram and the cloud it leaves are different kinds of damage, and Sa reads the difference:
	 * the ram is an impact and moves her, the cloud is a place and does not.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Damage") TSubclassOf<class UDamageType> ImpactDamageType;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Damage") TSubclassOf<class UDamageType> GasDamageType;


	// ---- being stopped ----------------------------------------------------------------------

	/** While warning or winding up, this much damage in one hit calls the whole thing off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Interrupt") float WindupInterruptDamage = 1.f;
	/**
	 * Once it is travelling it is committed, and only a real hit stops it. Set this above anything
	 * the player can do to make the charge unstoppable; set it to WindupInterruptDamage to make a
	 * jab enough. In the reference clip chip damage does not stop a charging enemy.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Interrupt") float ChargeInterruptDamage = 25.f;
	/** An interrupted attack waits this long instead of the full cooldown. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Interrupt") float InterruptCooldown = 1.5f;
	/** Knocked off the ground - launched - always ends a charge, whatever the damage was. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Interrupt") bool bLaunchEndsCharge = true;

	// ---- the placeholder art ----------------------------------------------------------------

	/** Vented from the Egg through windup and charge, then left behind at the impact. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Effects") TObjectPtr<UNiagaraSystem> GasSystem;
	/** One shot, at the contact point. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Effects") TObjectPtr<UNiagaraSystem> AcidBurst;
	/**
	 * How much to blow the two systems up by, so the picture covers the radius it damages.
	 *
	 * A hitbox the effect does not fill is a hitbox the player cannot read, which is the one thing
	 * the reference is strict about. Retune these whenever the radii change or the art is replaced -
	 * bDrawDebugHitbox is there to compare them against each other in PIE.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Effects") float AcidBurstScale = 3.8f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Effects") float GasScale = 3.8f;

	// ---- where things appear ----------------------------------------------------------------
	// Every offset is in centimetres in the Egg's own frame: X ahead of it, Y to its right, Z up.

	/**
	 * Where the ram lands, relative to where the Egg stopped (or the point it ran into). Moves the
	 * damage with it: the acid's ImpactRadius, the cloud's GasRadius and both pictures.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Placement") FVector ImpactOffset = FVector::ZeroVector;
	/** Put the landing point on the floor under it, so the acid and the cloud sit on the ground instead of at the Egg's middle. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Placement") bool bImpactOnGround = true;
	/** The acid picture, from the landing point. Picture only - line it up with the hitbox overlay. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Placement") FVector AcidOffset = FVector::ZeroVector;
	/** The left-behind cloud's picture, from the landing point. Picture only, like AcidOffset. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Placement") FVector GasPoolOffset = FVector::ZeroVector;
	/** The gas it vents while winding up and charging, from its centre. Follows it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Placement") FVector VentGasOffset = FVector::ZeroVector;
	/** Where a landing at From actually lands: ImpactOffset applied, then dropped to the floor. */
	UFUNCTION(BlueprintPure, Category = "Egg Charge") FVector ResolveImpactPoint(const FVector& From) const;
	/**
	 * How often the Egg takes the charge when it could, instead of leaving the turn to Gas Burst.
	 *
	 * The two attacks are separate moves on separate clocks, so "more likely" is this roll plus the
	 * shorter cooldown: 3s here against Gas Burst's 6s in DT_SeaMonster_Phases. A failed roll waits
	 * RerollSeconds, which is the window Gas Burst gets to take the slot.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Range", meta = (ClampMin = "0", ClampMax = "1"))
	float ChargeChance = .75f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Range") float RerollSeconds = 1.f;
	/**
	 * Ask the attack director before charging, and hand the turn back when it ends.
	 *
	 * Off lets the Egg ignore how many other enemies are already swinging, which is only ever right
	 * for a lone boss or for testing one creature on its own.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Range") bool bObeyAttackDirector = true;
	/**
	 * While it is waiting for a turn, drift to a distance instead of standing there.
	 *
	 * The toolkit's behaviour tree is what actually moves the Egg, and it does not know the attack
	 * director refused anything - so with one attacker at a time, a crowd of Eggs would simply
	 * stand still. This steers the tree instead of fighting it: the behaviour component's own
	 * DesiredRange is set to the band that suits what the Egg is currently allowed to do, and the
	 * tree closes, circles or backs off on its own.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Waiting") bool bSteerWhileWaiting = true;
	/** Where it wants to stand when it is free to charge: inside its reach, with room to accelerate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Waiting") float ChargeRange = 450.f;
	/** Where it hangs back to when the turn belongs to someone else. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Waiting") float WaitRange = 750.f;
	/** Why it was last refused a turn, for debugging a fight that has gone quiet. */
	UPROPERTY(BlueprintReadOnly, Category = "Egg Charge|Waiting") EVTGAttackRefusal LastRefusal = EVTGAttackRefusal::Allowed;

	/**
	 * Over its head while it is about to charge, in place of the placeholder "!".
	 *
	 * A one-shot impact system is shorter than the warning it has to cover, so it is re-fired every
	 * WarningPulseSeconds for as long as the warning is up - which reads as an alarm rather than a
	 * single pop, and means the effect's own length does not have to match the wind-up.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Effects") TObjectPtr<UNiagaraSystem> WarningEffect;
	/**
	 * Above the top of its capsule. Kept short on purpose: the Egg is a 45cm shell, and the 90 this
	 * started at put the warning a metre and a third over its centre - far enough above the creature
	 * that it read as unrelated scenery rather than as that thing being about to move.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Effects") float WarningHeight = 35.f;
	/** 0 fires it once and lets it play out. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Effects") float WarningPulseSeconds = .22f;
	/**
	 * A generic impact system is built for a bullet hole, not for a telegraph seen across a room.
	 * At 1 it is a few centimetres on a creature that is already small; this makes it read.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Effects") float WarningScale = 4.f;
	/** Off leaves the attack alone and drops the warning, for driving your own from OnEggChargeState. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Egg Charge|Effects") bool bShowWarning = true;

	// ---- hooks ------------------------------------------------------------------------------

	/** Every state change, with how long that state will last. Sound and VFX hang off this. */
	UPROPERTY(BlueprintAssignable, Category = "Egg Charge") FVTGEggChargeStateSignature OnEggChargeState;
	/** Once per charge, wherever it ended, and whether the player was caught by it. */
	UPROPERTY(BlueprintAssignable, Category = "Egg Charge") FVTGEggImpactSignature OnEggImpact;

	UPROPERTY(BlueprintReadOnly, Category = "Egg Charge") EVTGEggChargeState State = EVTGEggChargeState::Idle;

	/** Start the attack now if the Egg is able to, ignoring the cooldown. For the Combat Lab. */
	UFUNCTION(BlueprintCallable, Category = "Egg Charge") bool TryStartCharge();
	/** Stop whatever it is doing, as a hit of this size would. 0 always stops it. */
	UFUNCTION(BlueprintCallable, Category = "Egg Charge") void InterruptCharge(float Damage = 0.f);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* Function) override;

private:
	friend struct FVTGEggChargeRegression;

	UFUNCTION() void HandleDamage(AActor* Damaged, float Damage, const UDamageType* Type, class AController* By, AActor* Causer);

	void Enter(EVTGEggChargeState Next, float Seconds);
	void Watch();
	void Spin(float DeltaTime, float Rate);
	void FaceTarget(float DeltaTime);
	void Travel(float DeltaTime);
	void Land(const FVector& From, bool bCaughtPlayer);
	void PulseGas(float DeltaTime);
	void ShowWarning(bool bVisible);
	/** Re-fire the warning system while the warning is up, so a short one still covers the wind-up. */
	void PulseWarning(float DeltaTime);
	/** Put the mesh back the way it was found: a spin that is not undone is permanent. */
	void RestMesh();
	void SetGas(bool bOn);
	bool CanStart() const;
	APawn* Player() const;
	/** The toolkit behaviour component, if the Egg has one. Nothing here requires it. */
	UActorComponent* Behaviour() const;
	void TellBehaviourBusy(bool bBusy);
	/** Point the toolkit'"'"'s own movement at the band this Egg should be standing in. */
	void Steer(bool bWaiting);
	float HealthShare(float Percent) const;
	void Hurt(AActor* Victim, float Amount, const FVector& From, bool bOfferPerfectDodge,
	          TSubclassOf<class UDamageType> Type);

	UPROPERTY() TObjectPtr<UNiagaraComponent> Warning;
	float NextWarningPulseIn = 0.f;
	UPROPERTY() TObjectPtr<UNiagaraComponent> Gas;
	UPROPERTY() TObjectPtr<UNiagaraComponent> GasPool;
	/** Resolved once: the toolkit component is found by name, which is not a per-tick price. */
	mutable TWeakObjectPtr<UActorComponent> Brain;
	mutable bool bBrainResolved = false;
	TWeakObjectPtr<AActor> Target;

	float StateAge = 0.f;
	float StateLength = 0.f;
	/** True while the behaviour is still being held busy through the gap after a charge. */
	bool bHoldingTurn = false;
	float ReadyAt = 0.f;
	float Travelled = 0.f;
	FVector Aim = FVector::ForwardVector;
	FVector PoolAt = FVector::ZeroVector;
	float PoolAge = -1.f;
	float NextPulseAt = 0.f;
	FRotator MeshRest = FRotator::ZeroRotator;
	bool bMeshRestKnown = false;
	int32 PulsesPaid = 0;
};
