#pragma once

#include "CoreMinimal.h"
#include "Combat/VTGCombatTypes.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "VTGCombatStatics.generated.h"

/**
 * Target queries shared by every melee attacker, whichever AI system the victim comes from.
 *
 * The player's punch used to find victims with Sphere Overlap Actors filtered to BP_AI_Base, so only
 * AI Behavior System enemies could be hit; Boss AI Toolkit bosses (BP_Boss_Base) and their summons
 * were invisible to it. The two systems share no base class below ACharacter, and ACharacter also
 * covers friendlies like the rolling drone. What they DO share is that they react to damage - so
 * that is the filter.
 */
UCLASS()
class VERTIGO_API UVTGCombatStatics : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Opt-in death presentation. A null animation leaves the existing death path untouched. */
	UFUNCTION(BlueprintCallable, Category = "Combat")
	static bool TryAnimationOnlyDeath(AActor* Actor, class UAnimSequence* Animation);
	/** Clear independent corpse timers, then remove this encounter's actors on one timer. */
	UFUNCTION(BlueprintCallable, Category="Combat", meta=(WorldContext="WorldContextObject"))
	static void RemoveActorsTogether(const UObject* WorldContextObject,const TArray<AActor*>& Actors,float DelaySeconds=5.f);
	/**
	 * Pawns inside the sphere that can take a hit: they implement VTGDamageable, or their Blueprint
	 * handles Point / Any / Radial Damage. Pawns that ignore damage (drones, ambient NPCs) are left out,
	 * so neither the hit VFX nor the soft-lock fires on them. The calling actor is never returned.
	 */
	UFUNCTION(BlueprintCallable, Category = "Combat", meta = (WorldContext = "WorldContextObject", AutoCreateRefTerm = "ActorsToIgnore"))
	static TArray<AActor*> FindMeleeTargets(const UObject* WorldContextObject, FVector Center, float Radius, const TArray<AActor*>& ActorsToIgnore);

	/** True if the actor is alive, can currently be damaged and has something that reacts to damage. */
	UFUNCTION(BlueprintPure, Category = "Combat")
	static bool CanReceiveDamage(const AActor* Actor);

	/**
	 * The tag that makes an actor hittable scenery: her swings can land on it, but it is never the
	 * thing she locks on to, turns towards, or shows a lock-on marker over.
	 *
	 * Put it on anything that should be punchable without being an opponent - a training dummy, a
	 * breakable crate. It needs no class and no component, so a Blueprint only has to add the tag.
	 */
	static const FName NoLockOnTag;

	/** False only for an actor carrying NoLockOnTag. Everything else that can be hit can be locked. */
	UFUNCTION(BlueprintPure, Category = "Combat")
	static bool CanBeLockedOn(const AActor* Actor);

	/**
	 * Split one melee query into the two questions it used to answer at once.
	 *
	 * FindMeleeTargets answers "what can she hit", and BP_Player_Sa::FindNearestEnemy used that same
	 * list to pick what she locks on to - so anything hittable was automatically a lock-on target,
	 * and a practice dummy would have dragged her swings and her camera round to it.
	 *
	 * The return value is what may be locked on to. bAnythingNearby is whether there was anything at
	 * all, which is what the fight itself turns on: she cannot attack out of combat, so a dummy has
	 * to put her in combat without becoming her target.
	 */
	UFUNCTION(BlueprintPure, Category = "Combat", meta = (AutoCreateRefTerm = "Targets"))
	static TArray<AActor*> FilterLockOnTargets(const TArray<AActor*>& Targets, bool& bAnythingNearby);

	/**
	 * False once the actor has died, whichever system it comes from: the Boss AI Toolkit
	 * (BPC_Boss_Behavior Health <= 0), or an AI Behavior System enemy (its "Dead?" flag).
	 * Corpses stay in the world for a while; this keeps them out of soft-lock and combat mode.
	 */
	UFUNCTION(BlueprintPure, Category = "Combat")
	static bool IsAlive(const AActor* Actor);

	/** True only while the dodge montage's i-frame notify is open, so one window decides every damage path. */
	UFUNCTION(BlueprintPure, Category = "Combat", meta = (DefaultToSelf = "Actor"))
	static bool IsDodgeInvincible(const AActor* Actor);

	/**
	 * Is the attack this actor is playing a Heavy hit (its combo tree's finisher)? False for anything
	 * without a combat component. BP_Player_Sa's GetStaggerInfo answers enemies with this.
	 */
	UFUNCTION(BlueprintPure, Category = "Combat", meta = (DefaultToSelf = "Attacker"))
	static bool IsHeavyHit(const AActor* Attacker);

	/** The sound of Attacker's punch landing: its presentation component's heavy one for a finisher, the light one otherwise. */
	UFUNCTION(BlueprintPure, Category = "Combat|Attack", meta = (DefaultToSelf = "Attacker"))
	static USoundBase* GetPunchHitSound(const AActor* Attacker);

	/**
	 * True while the mercy frames after a hit are running. Unrelated to the dodge window: this one
	 * clears bCanBeDamaged, so damage is refused by the engine before any event fires and nothing
	 * needs to read this to be correct. It is here for the HUD, the debug overlay and for AI that
	 * would rather not waste a turn swinging at someone who cannot be hit.
	 */
	UFUNCTION(BlueprintPure, Category = "Combat", meta = (DefaultToSelf = "Actor"))
	static bool IsHitInvincible(const AActor* Actor);

	/**
	 * Was this hit dodged at the last moment? True pays out the reward (heal, slow motion, delegate) once.
	 *
	 * Not pure, and not a substitute for IsDodgeInvincible: the i-frame window alone decides whether the
	 * hit lands, and the whole window keeps denying damage whether or not this returns true. Call it on
	 * the branch that already knows the hit was dodged, and hang the feedback off the true side.
	 */
	UFUNCTION(BlueprintCallable, Category = "Combat", meta = (DefaultToSelf = "Actor"))
	static bool TryPerfectDodge(AActor* Actor);

	/**
	 * The one entry point for melee input from Blueprint: an attack button or the dodge button.
	 * Forwards to the actor's UVTGCombatComponent; Rejected if it has none.
	 */
	UFUNCTION(BlueprintCallable, Category = "Combat", meta = (DefaultToSelf = "Actor"))
	static EVTGActionResult RequestCombatAction(AActor* Actor, EVTGCombatAction Action);

	/** Is this permission (Buffer / Attack / Dodge / Move) open on the montage the actor is playing? */
	UFUNCTION(BlueprintPure, Category = "Combat", meta = (DefaultToSelf = "Actor"))
	static bool IsActionWindowOpen(const AActor* Actor, EVTGActionWindow Window);

	/** True while any cancel (Attack, Dodge or Move) is open: the tail of the current move may be cut. */
	UFUNCTION(BlueprintPure, Category = "Combat", meta = (DefaultToSelf = "Actor"))
	static bool IsCancelWindowOpen(const AActor* Actor);

	/**
	 * Freeze an actor for a moment of hit stop. Applied by the attacker to both sides of a hit, so the
	 * freeze matches; both unfreeze on the same frame because the timer runs on world time.
	 * A freeze already running on the actor that ends later wins; a longer one extends it.
	 */
	UFUNCTION(BlueprintCallable, Category = "Combat")
	static void ApplyHitStop(AActor* Actor, float Duration, float TimeDilation = 0.05f);

	/**
	 * The re-dodge lock: true until the last dodge reaches its Dodge bar. The Blueprint's dodge gate
	 * reads this; it is UVTGCombatComponent::IsDodgeLocked.
	 */
	UFUNCTION(BlueprintPure, Category = "Combat", meta = (DefaultToSelf = "Actor"))
	static bool IsDodgeCommitted(const AActor* Actor);

	/**
	 * Push the attacker at what it is swinging at, for the length of the wind-up.
	 *
	 * The target comes from the attacker's own CurrentTarget - the same actor the attack graph just
	 * turned to face - so the lunge and the facing can never disagree.
	 */
	UFUNCTION(BlueprintCallable, Category = "Combat", meta = (DefaultToSelf = "Attacker"))
	static void StartAttackLunge(AActor* Attacker);

	/**
	 * The three things a landed melee hit owes the player, in one call: freeze, shake, and freeze the victim too.
	 *
	 * Freezing only the attacker reads as a frame hitch rather than an impact, which is why this takes the
	 * same target list the damage loop just used instead of leaving the enemy running at full speed.
	 */
	/**
	 * Put the player into combat if she is not already, and do nothing if she is.
	 *
	 * The Blueprint only exposes ToggleCombatMode, which is a trap for anything automatic: called
	 * twice it puts her back out again, and a level that wants to start in combat has no business
	 * knowing whether something else already did it. This reads InCombat first, so it is safe to
	 * call from BeginPlay, from a trigger, and from both.
	 *
	 * Returns true if this call is what entered combat.
	 */
	UFUNCTION(BlueprintCallable, Category = "Combat", meta = (DefaultToSelf = "Player"))
	static bool EnsureCombatMode(AActor* Player);

	/** Damage of the attack Actor is playing: its animation's attack type x repetition decay (VTGCombatComponent). */
	UFUNCTION(BlueprintPure, Category = "Combat|Attack", meta = (DefaultToSelf = "Actor"))
	static float GetAttackDamage(const AActor* Actor);
	/** Hit stop of the attack Actor is playing, same rule as GetAttackDamage. */
	UFUNCTION(BlueprintPure, Category = "Combat|Attack", meta = (DefaultToSelf = "Actor"))
	static float GetAttackHitStop(const AActor* Actor);
	/** Where that attack strikes from: the joint its montage's Hit VFX bar names, else the actor. */
	UFUNCTION(BlueprintPure, Category = "Combat|Attack", meta = (DefaultToSelf = "Actor"))
	static FVector GetAttackCenter(const AActor* Actor);
	/**
	 * How far that attack reaches, in cm: its attack type's Radius, or Fallback when the type leaves it
	 * at 0. Fallback is what the hit search used before the radius moved into the combo tree, so an
	 * attack type nobody has tuned keeps the reach it has always had.
	 */
	UFUNCTION(BlueprintPure, Category = "Combat|Attack", meta = (DefaultToSelf = "Actor"))
	static float GetAttackRadius(const AActor* Actor, float Fallback);
	/**
	 * Equip the next melee weapon owned, wrapping round (the switch button). Does nothing when only
	 * her fists are owned, or in a state where she could not attack.
	 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Weapon", meta = (DefaultToSelf = "Actor"))
	static EVTGActionResult CycleMeleeWeapon(AActor* Actor);
	/** Remember a melee weapon as owned, so the switch button can reach it. Equipping one also does this. */
	UFUNCTION(BlueprintCallable, Category = "Combat|Weapon", meta = (DefaultToSelf = "Actor"))
	static void GrantMeleeWeapon(AActor* Actor, uint8 Weapon);
	/**
	 * Is the melee weapon in her hand right now, rather than on her back or put away for the peace?
	 *
	 * This exists for ABP_Sa, which cannot call anything impure from the AnimGraph and so cannot ask
	 * the component itself. The hammer stance hangs on this, so the stance can never outlive the
	 * hammer: an empty hammer stance, held from a story pickup until the first fight, was the bug.
	 */
	UFUNCTION(BlueprintPure, Category = "Combat|Weapon", meta = (DefaultToSelf = "Actor"))
	static bool IsMeleeWeaponInHand(const AActor* Actor);
	/** Back to her fists with nothing owned: what entering a level fresh does. */
	UFUNCTION(BlueprintCallable, Category = "Combat|Weapon", meta = (DefaultToSelf = "Actor"))
	static void ResetMeleeLoadout(AActor* Actor);

	UFUNCTION(BlueprintCallable, Category = "Combat", meta = (DefaultToSelf = "Attacker", AutoCreateRefTerm = "Targets"))
	static void PlayMeleeHitFeedback(AActor* Attacker, const TArray<AActor*>& Targets, float HitStopSeconds,
	                                 TSubclassOf<class UCameraShakeBase> CameraShake, float CameraShakeScale = .05f);
};
