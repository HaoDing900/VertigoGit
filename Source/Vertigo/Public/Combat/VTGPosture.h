#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/DataTable.h"
#include "VTGPosture.generated.h"

class UAnimMontage;
class UProgressBar;

/** What happens when an enemy's posture bar empties. */
UENUM(BlueprintType)
enum class EVTGPostureBreak : uint8
{
    /** This kind of enemy ignores posture: no bar, no break, no guard. Eggs. */
    None,
    /** It stops acting for BreakSeconds and takes hits it cannot answer. */
    FreeHits,
    /** Reserved for a finishing move. Until one exists it plays out exactly like FreeHits. */
    Execution,
};

/** Where an enemy is in its answer to being pressed: guard up, then a counter it will not be stopped from. */
UENUM(BlueprintType)
enum class EVTGGuardPhase : uint8
{
    /** Taking hits normally. */
    None,
    /** Guard up: hits from the front are blocked - no hit reaction, damage per Sa's weapon, extra posture. */
    Guard,
    /** Winding up the counter: hits land (damage, posture) but do not stop it. Ends when the counter's hit window opens. */
    Armor,
    /** The counter's swing and recovery: hits react normally again and cut it short. */
    Counter,
};

/**
 * What can stop one of an enemy's attacks: a cell of DT_EnemyTypes' Interrupt columns.
 * Read only while it is attacking, and only inside the montage's VTG Interruptible windows (a montage
 * with none: its whole length). Outside them nothing stops the attack. Docs/Combat/EnemyInterrupt.zh-CN.md.
 */
UENUM(BlueprintType)
enum class EVTGInterruptBy : uint8
{
    /** Any of Sa's hits. */
    Anything UMETA(DisplayName = "Any hit"),
    /** Only a finisher (the toolkit's Heavy HitType, UVTGCombatStatics::IsHeavyHit). */
    Finisher UMETA(DisplayName = "Finisher only"),
    /** Nothing: it always finishes the attack. Health and posture still go, and a hit that empties a bar still breaks it. */
    Nothing UMETA(DisplayName = "Nothing"),
};

/**
 * One kind of enemy: one row of DT_EnemyTypes. An enemy Blueprint names its row on its Posture
 * component and carries no numbers of its own, so every enemy of a kind is retuned with one edit.
 * What Sa deals is on her side: each attack type's Posture, each weapon's GuardDamageScale.
 * Rules and formula: Docs/Combat/Posture.md. Current values: Balance section 7.
 */
USTRUCT(BlueprintType)
struct VERTIGO_API FVTGEnemyTypeRow : public FTableRowBase
{
    GENERATED_BODY()

    /** Length of the bar. A full bar is what a fresh enemy has. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Posture", meta = (ClampMin = "1"))
    float MaxPosture = 100.f;
    /** Seconds without taking posture before the bar starts to refill. Keep pressure on or lose it. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Posture", meta = (ClampMin = "0", ForceUnits = "s"))
    float RegenDelay = 1.5f;
    /** Refill speed once it has started, posture per second. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Posture", meta = (ClampMin = "0"))
    float RegenPerSecond = 30.f;
    /** What an empty bar does to this kind of enemy. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Posture")
    EVTGPostureBreak Break = EVTGPostureBreak::FreeHits;
    /** How long a break lasts. The bar flickers out empty, then climbs back from 0 over the rest of it - the window to
     *  punish - and is full when it ends. Real seconds: hit stop does not stretch it. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Posture", meta = (ClampMin = "0", ForceUnits = "s",
                                                                           EditCondition = "Break != EVTGPostureBreak::None"))
    float BreakSeconds = 2.f;
    /** Optional: played when the bar empties, in place of that hit's own reaction (the knock-back). Empty = the enemy
     *  just stands there for the break. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Posture", meta = (EditCondition = "Break != EVTGPostureBreak::None"))
    TSoftObjectPtr<UAnimMontage> BreakMontage;
    /** With the break montage: slide back this far, in cm, away from where he faces. 0 = he stays put. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Posture", meta = (ClampMin = "0", ForceUnits = "cm", EditCondition = "Break != EVTGPostureBreak::None"))
    float BreakPushDistance = 0.f;
    /** Over this long, fast first and easing out. Counted on the enemy's own clock, so it waits out hit stop with the animation. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Posture", meta = (ClampMin = "0.01", ForceUnits = "s", EditCondition = "Break != EVTGPostureBreak::None"))
    float BreakPushSeconds = .3f;
    /** Sound + effect the moment the bar empties: a row of DT_CombatStateCues. Empty = DefaultGlassBreak (the glass
     *  burst most enemies share); pick another row to change it, or a row with nothing in it for silence. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Posture", meta = (RowType = "/Script/Vertigo.VTGStateCueRow",
                                                                           EditCondition = "Break != EVTGPostureBreak::None"))
    FDataTableRowHandle BreakCue;
    /** Show the thin bar under the health bar (only while it is not full). */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Posture", meta = (EditCondition = "Break != EVTGPostureBreak::None"))
    bool bShowPostureBar = true;

    /**
     * A crust: a second bar in FRONT of the posture bar, for a kind of enemy that can be wearing armour.
     * It is drained first and it never refills - when it empties the shell comes off for good, the enemy
     * is open for ArmorBreakSeconds, and from then on it fights as the bare version of itself. Which
     * individuals start with it on is the enemy Blueprint's bStartArmored, not this row, so both forms
     * share one row and one set of numbers. 0 = this kind has no armoured form.
     * Rules: Docs/Combat/AbyssLeech.zh-CN.md.
     */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Armor", meta = (ClampMin = "0"))
    float MaxArmor = 0.f;
    /** How long it is open for after the shell comes off. Real seconds: hit stop does not stretch it. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Armor", meta = (ClampMin = "0", ForceUnits = "s", EditCondition = "MaxArmor > 0"))
    float ArmorBreakSeconds = 2.5f;
    /** Played when the shell shatters, in place of that hit's own reaction. Empty = it just stands there. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Armor", meta = (EditCondition = "MaxArmor > 0"))
    TSoftObjectPtr<UAnimMontage> ArmorBreakMontage;
    /** The moment it shatters: a row of DT_CombatStateCues. Empty = silent. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Armor", meta = (RowType = "/Script/Vertigo.VTGStateCueRow", EditCondition = "MaxArmor > 0"))
    FDataTableRowHandle ArmorBreakCue;
    /** While the shell is on, hits do not make it flinch: no hit reaction, no hit stop. The shattering hit still does. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Armor", meta = (EditCondition = "MaxArmor > 0"))
    bool bArmorBlocksHitReact = true;
    /** Show the armour bar. While it is up the posture bar stays hidden: one bar to read at a time. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Armor", meta = (EditCondition = "MaxArmor > 0"))
    bool bShowArmorBar = true;

    /**
     * What this kind of enemy is made of: played where each of Sa's blows lands, next to her own impact spark.
     * A row of DT_HitEffects ("Blood.Cyan.Mid"); a finisher plays its ".Large" sibling when that row has something in
     * it. Empty = none from here (the enemy's Combat Feedback HitEffect still plays, as before this table existed).
     * Rules: Docs/Combat/HitEffects.zh-CN.md.
     */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hit Effect", meta = (RowType = "/Script/Vertigo.VTGHitEffectRow"))
    FDataTableRowHandle HitEffect;
    /** The same while its crust is on ("Impact.Rock"). Empty = HitEffect. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hit Effect", meta = (RowType = "/Script/Vertigo.VTGHitEffectRow", EditCondition = "MaxArmor > 0"))
    FDataTableRowHandle HitEffectWhileArmored;

    /** Hits from Sa in one unbroken string before the guard goes up; that hit still lands. 0 = never guards. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guard", meta = (ClampMin = "0"))
    int32 GuardAfterHits = 0;
    /**
     * Chance the guard goes up early, on the second hit of a string. The first hit always lands; from the second
     * on, each hit rolls this chance plus GuardChanceStep per hit after the second. At GuardAfterHits it is certain.
     * 0 and 0 = always exactly GuardAfterHits hits.
     */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guard", meta = (ClampMin = "0", ClampMax = "1", EditCondition = "GuardAfterHits > 0"))
    float GuardChance = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guard", meta = (ClampMin = "0", ClampMax = "1", EditCondition = "GuardAfterHits > 0"))
    float GuardChanceStep = 0.f;
    /** A pause longer than this between Sa's hits starts the count again. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guard", meta = (ClampMin = "0", ForceUnits = "s", EditCondition = "GuardAfterHits > 0"))
    float GuardHitGap = 1.f;
    /** How long the guard pose stays up before the counter starts: how early this kind hits back. Counted from the
     *  moment the pose shows (after the hit reaction that raised it), in real seconds. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guard", meta = (ClampMin = "0", ForceUnits = "s", EditCondition = "GuardAfterHits > 0"))
    float GuardSeconds = 1.f;
    /** Posture a blocked hit takes, times this. Blocking turns damage into posture. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guard", meta = (ClampMin = "0", EditCondition = "GuardAfterHits > 0"))
    float GuardPostureMultiplier = 1.5f;
    /** Instead of the one above when the blocked hit is a finisher (a Heavy). The answer to a raised guard. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guard", meta = (ClampMin = "0", EditCondition = "GuardAfterHits > 0"))
    float GuardFinisherPostureMultiplier = 3.f;
    /** Played when the guard goes up and on every blocked hit. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guard", meta = (EditCondition = "GuardAfterHits > 0"))
    TSoftObjectPtr<UAnimMontage> GuardMontage;
    /** The counter: an attack montage of this enemy's own, damage window and all. Empty = the guard just drops. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guard", meta = (EditCondition = "GuardAfterHits > 0"))
    TSoftObjectPtr<UAnimMontage> CounterMontage;
    /** Every blocked hit: a row of DT_CombatStateCues. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guard", meta = (RowType = "/Script/Vertigo.VTGStateCueRow", EditCondition = "GuardAfterHits > 0"))
    FDataTableRowHandle GuardCue;
    /** The counter's wind-up starting (it cannot be stopped now): a row of DT_CombatStateCues. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guard", meta = (RowType = "/Script/Vertigo.VTGStateCueRow", EditCondition = "GuardAfterHits > 0"))
    FDataTableRowHandle ArmorCue;

    /**
     * Once one of its attacks has thrown its first blow (the first hit window of the montage has opened), hits do not
     * stop it until that attack ends: health and posture still go, no hit reaction, no hit stop. A hit that empties
     * the bar still breaks it. The wind-up before the first blow can be interrupted as usual.
     */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack Armor")
    bool bAttackArmor = false;
    /** The first hit an attack shrugs off: a row of DT_CombatStateCues. Once per attack. Empty = silent. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack Armor", meta = (RowType = "/Script/Vertigo.VTGStateCueRow", EditCondition = "bAttackArmor"))
    FDataTableRowHandle AttackArmorCue;

    /**
     * The guard answers instead of waiting: a block while the bar is at least this full shoves Sa back and goes
     * straight into the counter (and its follow-ups). Below it the guard only holds, and can be broken.
     * Share of the bar, 0..1. 0 = never shoves; the counter comes only when GuardSeconds run out.
     */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Push Off", meta = (ClampMin = "0", ClampMax = "1", EditCondition = "GuardAfterHits > 0"))
    float PushOffAbove = 0.f;
    /** Blocks in one guard before it shoves. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Push Off", meta = (ClampMin = "1", EditCondition = "PushOffAbove > 0"))
    int32 PushOffAfterBlocks = 1;
    /** How far Sa slides, in cm. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Push Off", meta = (ClampMin = "0", ForceUnits = "cm", EditCondition = "PushOffAbove > 0"))
    float PushOffDistance = 0.f;
    /** How long Sa cannot act after it. No damage either way. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Push Off", meta = (ClampMin = "0", ForceUnits = "s", EditCondition = "PushOffAbove > 0"))
    float PushOffStun = 0.f;
    /** The shove: a row of DT_CombatStateCues. Empty = silent. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Push Off", meta = (RowType = "/Script/Vertigo.VTGStateCueRow", EditCondition = "PushOffAbove > 0"))
    FDataTableRowHandle PushOffCue;

    /**
     * The counter does not stop at one swing: it runs on into this many of these moves (picked at random, never the
     * same one twice in a row), each starting once the last one's blows are out plus FollowUpGap. Each move is
     * unstoppable until its first blow, like the counter; with bAttackArmor on, to its end. A hit that empties the
     * bar still breaks it. Empty list or 0 = the counter alone.
     */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo", meta = (EditCondition = "GuardAfterHits > 0"))
    TArray<TSoftObjectPtr<UAnimMontage>> FollowUps;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo", meta = (ClampMin = "0", EditCondition = "GuardAfterHits > 0"))
    int32 FollowUpsMin = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo", meta = (ClampMin = "0", EditCondition = "GuardAfterHits > 0"))
    int32 FollowUpsMax = 0;
    /** Seconds after a move's last blow before the next move starts: the recovery it skips. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo", meta = (ClampMin = "0", ForceUnits = "s", EditCondition = "GuardAfterHits > 0"))
    float FollowUpGap = .1f;
    /** During each move's wind-up it turns to Sa and steps in until the gap between them is this, in cm. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo", meta = (ClampMin = "0", ForceUnits = "cm", EditCondition = "GuardAfterHits > 0"))
    float ComboReach = 0.f;
    /** How fast it steps in, cm per second. 0 = it swings from where it stands. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo", meta = (ClampMin = "0", EditCondition = "GuardAfterHits > 0"))
    float ComboStepSpeed = 0.f;

    /**
     * Hit stun has a limit: after this many hit reactions inside PoiseWindow seconds it stops flinching (damage and
     * posture still go) and its next attack is unstoppable from the start to its end. That lasts until that attack
     * is over, or PoiseSeconds if it does not attack. A hit that empties the bar still breaks it. 0 = no limit.
     */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Poise", meta = (ClampMin = "0"))
    int32 PoiseAfterReactions = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Poise", meta = (ClampMin = "0", ForceUnits = "s", EditCondition = "PoiseAfterReactions > 0"))
    float PoiseWindow = 3.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Poise", meta = (ClampMin = "0", ForceUnits = "s", EditCondition = "PoiseAfterReactions > 0"))
    float PoiseSeconds = 2.f;
    /** The moment it stops flinching: a row of DT_CombatStateCues. Empty = silent. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Poise", meta = (RowType = "/Script/Vertigo.VTGStateCueRow", EditCondition = "PoiseAfterReactions > 0"))
    FDataTableRowHandle PoiseCue;

    /**
     * What stops its attacks while its crust is on (only for enemies with MaxArmor; the individual has to start
     * armoured). One cell per protection layer: this is the outer one, Interrupt below is the posture bar's.
     */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interrupt", meta = (EditCondition = "MaxArmor > 0"))
    EVTGInterruptBy InterruptWhileArmored = EVTGInterruptBy::Nothing;
    /**
     * What stops its attacks once there is no crust in front of the posture bar (or it never had one).
     * Timing is on the montage (VTG Interruptible windows); this only says which hits count.
     * bAttackArmor, the guard's counter and Poise still apply on top: any of them saying "no" wins.
     */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interrupt")
    EVTGInterruptBy Interrupt = EVTGInterruptBy::Anything;

    /** Hit reaction by the side Sa hits from. Empty = the enemy's own single hit animation. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hit Reaction")
    TSoftObjectPtr<UAnimMontage> HitFront;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hit Reaction")
    TSoftObjectPtr<UAnimMontage> HitBack;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hit Reaction")
    TSoftObjectPtr<UAnimMontage> HitLeft;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hit Reaction")
    TSoftObjectPtr<UAnimMontage> HitRight;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FVTGPostureBreakSignature, EVTGPostureBreak, Outcome);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FVTGPostureRecoverSignature);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FVTGArmorBrokenSignature);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FVTGGuardPhaseSignature, EVTGGuardPhase, Phase);

/** One incoming hit, as the guard sees it. Built from the damage causer by ResolveIncomingHit; tests build it by hand. */
struct FVTGIncomingHit
{
    /** Sa, mid-attack: the only hits that count toward the guard and that the guard stops. */
    bool bSaAttack = false;
    /** From the enemy's front half. The back is never guarded. */
    bool bFromFront = true;
    /** A finisher (Heavy): takes GuardFinisherPostureMultiplier off a guard. */
    bool bFinisher = false;
    /** The weapon's GuardDamageScale. */
    float GuardDamageScale = 0.f;
    /** The weapon's ArmorPostureScale and ArmorDamageScale: what it does to a crust. */
    float ArmorPostureScale = 1.f;
    float ArmorDamageScale = 1.f;
    /** Which of the row's hit reactions: 0 front, 1 back, 2 left, 3 right. */
    int32 Side = 0;
    /** Where the hit came from; the guard turns to face it. */
    FVector From = FVector::ZeroVector;
    /** Who hit. A blocked hit plays the GuardCue where this attacker's blow lands; null: on the enemy. */
    const AActor* Causer = nullptr;
};

/**
 * An enemy's posture bar and its guard. Put it on the enemy Blueprint, pick its DT_EnemyTypes row,
 * done: it listens to the owner's damage, asks the damage causer how much posture that hit carries,
 * and empties, breaks and refills on its own.
 *
 * The guard (AI Behavior System enemies): BP_AI_Base's damage event first asks ResolveIncomingHit what
 * this hit does - how much health it takes, whether the enemy's own hit reaction plays, and which
 * one. Within GuardAfterHits hits of a string the guard goes up. A block while the bar is still above
 * PushOffAbove shoves Sa off and starts the counter at once; otherwise GuardSeconds later, unless the bar
 * emptied first. The counter runs on into FollowUps, each move unstoppable until its first blow.
 * An attack cut off by a hit reaction restarts the AI once the reaction lets go, and past the row's
 * Poise limit hits stop making it flinch. Rules: Docs/Combat/Posture.md section 3.
 *
 * A break or a guard (and its counter combo) pauses the owner's AI brain; that is the whole of "not acting on its own".
 */
UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))
class VERTIGO_API UVTGPostureComponent : public UActorComponent
{
    GENERATED_BODY()

  public:
    UVTGPostureComponent();

    /** Which kind of enemy this is: a row of DT_EnemyTypes. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Posture", meta = (RowType = "/Script/Vertigo.VTGEnemyTypeRow"))
    FDataTableRowHandle EnemyType;

    /**
     * This one is wearing its crust: the row's Armor bar is drained before the posture bar, once, for good.
     * The armoured and the bare form of one creature are two Blueprints that differ in this bool and in
     * which meshes they show - not two rows, so there is one place to retune both.
     */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Armor")
    bool bStartArmored = false;

    /**
     * Components to hide when the shell shatters, by name: the crust mesh and anything attached to it.
     * Their collision goes off with them, so the shell stops being something her swings can land on.
     *
     * A name list rather than a Blueprint graph on purpose - the shell coming off is one fact, and an
     * armoured creature should need no wiring at all beyond saying which parts are the shell.
     */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Armor")
    TArray<FName> CrustComponents;

    /** Take posture from any source. Returns what was taken (0 while broken or for an enemy that ignores posture). */
    UFUNCTION(BlueprintCallable, Category = "Posture")
    float ApplyPosture(float Amount);

    UFUNCTION(BlueprintPure, Category = "Posture")
    float GetPosture() const { return Posture; }
    UFUNCTION(BlueprintPure, Category = "Posture")
    float GetMaxPosture() const;
    UFUNCTION(BlueprintPure, Category = "Posture")
    bool IsBroken() const { return bBroken; }
    UFUNCTION(BlueprintPure, Category = "Posture|Guard")
    EVTGGuardPhase GetGuardPhase() const { return Phase; }

    /** What is left of the crust. 0 for an enemy that never had one, and for one whose shell is off. */
    UFUNCTION(BlueprintPure, Category = "Armor")
    float GetArmor() const { return Armor; }
    UFUNCTION(BlueprintPure, Category = "Armor")
    float GetMaxArmor() const;
    /** Is the shell still on? While it is, hits go to the armour bar and the posture bar is untouched. */
    UFUNCTION(BlueprintPure, Category = "Armor")
    bool IsArmored() const { return Armor > KINDA_SMALL_NUMBER; }
    /** Has it come off in this life? */
    UFUNCTION(BlueprintPure, Category = "Armor")
    bool IsArmorBroken() const { return bArmorBroken; }

    /**
     * The DT_HitEffects row a blow shows on this enemy right now: the crust's while it is on (the blow that shatters
     * it included), the bare one otherwise, the ".Large" sibling for a finisher. Empty when the row picks none.
     */
    FDataTableRowHandle HitEffectFor(bool bFinisher) const;
    /** Play Victim's HitEffectFor(Attacker) at At. False when Victim has no posture bar or its row picks none. */
    static bool PlayHitEffect(AActor* Victim, const AActor* Attacker, const FVector& At, const FRotator& Facing);
    /** Does Victim's enemy type pick a hit effect? Then its Combat Feedback HitEffect stays quiet, so it shows one. */
    static bool HasHitEffect(const AActor* Victim);

    /** The row's rule for the protection layer it is on now (crust, or the posture bar). */
    UFUNCTION(BlueprintPure, Category = "Interrupt")
    EVTGInterruptBy GetInterruptRule() const;
    /**
     * The rule this instant: the layer's rule inside a VTG Interruptible window of the attack it is playing
     * (or anywhere in a montage with none), Nothing outside them.
     */
    UFUNCTION(BlueprintPure, Category = "Interrupt")
    EVTGInterruptBy GetCurrentInterruptBy() const;
    /** Does a hit of this kind get through this rule? */
    static bool InterruptAllows(EVTGInterruptBy Rule, bool bFinisher)
    {
        return Rule == EVTGInterruptBy::Anything || (Rule == EVTGInterruptBy::Finisher && bFinisher);
    }

    /**
     * One incoming hit as the crust answers it, for a Boss AI Toolkit enemy whose TakeDamageBoss override
     * asks before it touches health: returns the damage to pass on (the weapon's ArmorDamageScale through
     * a shell, the full amount without one), and bReact says whether the hit reaction should play.
     *
     * Why a Blueprint has to ask: the toolkit's damage path never goes through ResolveIncomingHit (that is
     * the other kit's, called from BP_AI_Base), and OnTakeAnyDamage - where the posture bars are kept - only
     * hears about a hit after health is already gone. So the one place a crust can soften a hit is here.
     */
    UFUNCTION(BlueprintCallable, Category = "Armor", meta = (DefaultToSelf = "Victim"))
    static float ResolveArmoredHit(AActor* Victim, float Damage, AActor* Causer, bool& bReact);

    /** The bar just emptied. Execution moves will hook here. */
    UPROPERTY(BlueprintAssignable, Category = "Posture")
    FVTGPostureBreakSignature OnPostureBroken;
    /** The break is over and the bar is full again. */
    UPROPERTY(BlueprintAssignable, Category = "Posture")
    FVTGPostureRecoverSignature OnPostureRecovered;
    /**
     * The crust just shattered: hide the crust mesh here. Fires once in a life and never un-fires - there
     * is no regrowing it, and nothing remembers it across a save either: a reloaded enemy wears its shell again.
     */
    UPROPERTY(BlueprintAssignable, Category = "Armor")
    FVTGArmorBrokenSignature OnArmorBroken;
    /** Guard up, counter wind-up, counter swing, back to normal. */
    UPROPERTY(BlueprintAssignable, Category = "Posture|Guard")
    FVTGGuardPhaseSignature OnGuardPhaseChanged;

    /**
     * Called by BP_AI_Base's damage event before it touches health. Returns the damage to subtract;
     * bReact says whether the enemy's own hit reaction (hit stop, montage, knock-back) plays, and
     * HitMontage is the one to play. Enemies without this component pass straight through.
     */
    UFUNCTION(BlueprintCallable, Category = "Posture|Guard", meta = (DefaultToSelf = "Victim"))
    static float ResolveIncomingHit(AActor* Victim, float Damage, AActor* Causer, UAnimMontage* DefaultHitMontage, bool& bReact,
                                    UAnimMontage*& HitMontage);

    /** ResolveIncomingHit's decision, on a hit already described. */
    float ResolveHit(float Damage, const FVTGIncomingHit& Hit, UAnimMontage* DefaultHitMontage, bool& bReact, UAnimMontage*& HitMontage);

    /**
     * Does Victim's guard stop Attacker's current hit? Asked by the impact effect (UVTGHitEffectNotify),
     * which swaps the normal impact for the GuardCue. That effect may run just before or just after the
     * damage in the same frame: after, this reports what ResolveHit decided; before, it predicts it.
     */
    static bool BlocksHitFrom(const AActor* Victim, const AActor* Attacker);

    /** The row, or null when EnemyType is unset or names a missing row. */
    const FVTGEnemyTypeRow* GetEnemyType() const;

    /**
     * How much posture one hit from Causer takes off Victim: the attack type's Posture (repetition decay
     * included), times the counter multiplier when Victim is mid-attack, times the perfect-dodge
     * multiplier for the first hit after one. bConsume spends that follow-up; pass false to just look.
     * 0 when Causer is not mid-attack. The guard multipliers come on top, in HandleAnyDamage.
     */
    static float PostureFromHit(AActor* Causer, const AActor* Victim, bool bConsume);

    /** Is the owner swinging or casting right now - the moment a hit counts as a counter. Our own counter included. */
    static bool IsAttacking(const AActor* Enemy);

    /** Which hit reaction: 0 front, 1 back, 2 left, 3 right, by where From is around Enemy. */
    static int32 SideOf(const AActor* Enemy, const FVector& From);

    /** Moves the bar's clock: regen, break and guard timers. Ticking calls it with unscaled world time. */
    void Advance(float Seconds);

    /** Moves the break's push-back on the owner's own clock (hit stop pauses it). Ticking calls it. */
    void AdvancePush(float OwnerSeconds);
    /** Push-back still to go, in seconds. */
    float GetPushLeft() const { return PushLeft; }

    /**
     * The bar after a break, so the refill reads as one event: the emptied bar flickers (a failing light, not one
     * clean flash), climbs back from 0 over the break (posture itself climbs with it), the same flicker when it is
     * full, a moment held full, then it fades away. The flicker's on/off steps are a table in VTGPosture.cpp; BarFlashSeconds is their sum.
     * Real seconds. Exposed for -run=VTGPosture -Test.
     */
    static constexpr float BarFlashSeconds = .45f;
    static constexpr float BarHoldSeconds = .35f;
    static constexpr float BarFadeSeconds = .3f;
    static constexpr float BarRecoverSeconds = BarFlashSeconds + BarHoldSeconds + BarFadeSeconds;
    /** How far through the after-break show the bar is: 0 none (or over), counting down from BarRecoverSeconds. */
    float GetBarRecoverLeft() const { return RecoverLeft; }

    /**
     * What the two enemy kits are read by, by name. Public so -run=VTGPosture -Test can assert they still
     * exist: a rename in either kit would otherwise silently stop counters and death checks.
     *   AI Behavior System: BP_AIBehaviorsComponent.CurrentState (E_State; 1 = attacking), BP_AI_Base.CurrentHealth
     *   Boss AI Toolkit:    BPC_Boss_Behavior.IsPlayingAbility(), BPC_Boss_Behavior.Health
     *   An attack montage's hit window: a notify state whose class name contains KitHitWindow (ANS_HitCollision)
     *                                   or KitHitWindowToolkit (the toolkit's Notify_Damage) - both are
     *                                   AnimNotify_PlayMontageNotifyWindow subclasses with a start and an end.
     */
    static const FName KitAIState;
    static const FName KitAIHealth;
    /** AI Behavior System: BP_AIBehaviorsComponent.ResetState(), no parameters - back to idle after an attack. */
    static const FName KitAIResetState;
    static const FName KitToolkitPlaying;
    static const FName KitToolkitHealth;
    static const TCHAR* KitHitWindow;
    static const TCHAR* KitHitWindowToolkit;
    static constexpr int64 KitAIAttacking = 1;

    /** Name of the bar inside the overhead health widget (WBP_EnemyHealthBar). */
    static const FName BarWidgetName;
    /** And of the crust's bar in the same widget, the one in front of it. */
    static const FName ArmorBarWidgetName;

    /** Montage seconds at which an attack's first hit window opens; the montage's length when it has none. */
    static float HitWindowStart(const UAnimMontage* Montage);

    /** Chance the Hits-th hit of a string raises the guard: 0 for the first, the row's GuardChance ramp after, 1 at GuardAfterHits. */
    float GuardChanceAt(int32 Hits) const;
    /** Tests only: the 0..1 roll every hit makes against GuardChanceAt. Unset = random. */
    static TOptional<float> ForcedGuardRoll;

    /** Montage seconds at which an attack's last hit window closes; the montage's length when it has none. */
    static float HitWindowEnd(const UAnimMontage* Montage);

    /**
     * Is a hit stopped from interrupting the owner's current attack? After its first blow with the row's
     * bAttackArmor on; from its start while poised (the row's Poise).
     */
    bool InAttackArmor() const;

    /** Past the row's hit-stun limit: hits do not make it flinch, and its next attack cannot be stopped. */
    bool IsPoised() const { return bPoised; }
    /** Moves still to come in the current counter combo. */
    int32 GetFollowUpsLeft() const { return FollowUpsLeft; }
    /** One of its attacks was cut off; once its hit reaction is over its AI starts again instead of waiting that attack out. */
    bool HasCutAttack() const { return bAttackCut; }

    /** Bound to the owner's animation: an attack cut off before its end. Public for -run=VTGPosture -Test. */
    UFUNCTION()
    void HandleMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted);

    /** The combo's step-in toward Sa during a wind-up, on the owner's own clock. Ticking calls it. */
    void AdvanceStepIn(float OwnerSeconds);

    /** Bound to the owner's animation: a reaction that starts on an armoured hit is cut before it shows. */
    UFUNCTION()
    void HandleMontageStarted(UAnimMontage* Montage);

  protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

  private:
    /**
     * Keep a Boss AI Toolkit enemy's own InterruptedBy (which its PlayHitReact reads before any of our code
     * hears about the hit) in step with GetCurrentInterruptBy, and remember what it said for HandleAnyDamage.
     */
    void SyncInterrupt();
    /** Ticking through each of its attacks, for the warning and the toolkit's InterruptedBy, at any posture. */
    bool bWatchAttack = false;
    /** GFrameCounter when the crust came off: the blow that did it still hit rock, whichever way round damage and effect run. */
    uint64 ArmorBrokeFrame = 0;
    friend struct FVTGEnemyCuesTest;
    /** What SyncInterrupt last saw: was it attacking, and under which rule. */
    bool bAttackingAtSync = false;
    EVTGInterruptBy RuleAtSync = EVTGInterruptBy::Anything;

    UFUNCTION()
    void HandleAnyDamage(AActor* Damaged, float Damage, const class UDamageType* DamageType, class AController* InstigatedBy,
                         AActor* Causer);

    void EnsureInitialized();
    /** ResolveHit's decision itself; ResolveHit adds the hit-stun count around it. */
    float DecideHit(float Damage, const FVTGIncomingHit& Hit, UAnimMontage* DefaultHitMontage, bool& bReact, UAnimMontage*& HitMontage);
    bool Ignores() const;
    bool Guards() const;
    void BeginBreak();
    void EndBreak();
    /** The shell comes off: it stops acting, the montage cuts whatever it was doing, and it never comes back. */
    void BreakArmor();
    /** Would this hit empty the armour bar? The armour-side twin of WouldBreak. */
    bool WouldShatter(const FVTGIncomingHit& Hit) const;
    /** This weapon's two numbers against a crust, from the attacker's active combo tree. */
    static void ArmorScalesOf(const AActor* Causer, float& OutPosture, float& OutDamage);
    /** Hide (and un-collide) the CrustComponents: the shell is off. */
    void HideCrust();
    /**
     * Give back the share of a hit the shell absorbed, never above the owner's max health.
     *
     * Both kits keep health in a Blueprint variable and subtract from it in their own damage path, which has
     * already run by the time OnTakeAnyDamage reaches us - so softening a hit means putting some of it back,
     * in the same frame, before either kit's health bar next reads the variable.
     */
    void GiveBackHealth(float Amount);
    bool IsOwnerDead() const;
    void RefreshBar();
    UProgressBar* FindBar();

    void SetPhase(EVTGGuardPhase Next);
    void RaiseGuard(const FVector& Toward);
    void StartCounter();
    /** One move of the counter combo: plays it, wind-up armor up to its first blow, turns and steps in to Sa. */
    bool PlayComboMove(UAnimMontage* Montage);
    /** The next follow-up, if any are left. False when the combo is over. */
    bool ChainNext();
    void PushOff();
    void EndGuard();
    /** Starts the AI's behavior tree over (its attack task is waiting out an attack that was cut off). */
    void RestartBrain();
    /** One more hit reaction toward the row's Poise limit. */
    void NoteReaction();
    void EndPoise();
    /** Who the counter combo turns and steps toward: whoever hit it last. */
    AActor* ComboTarget() const;
    void PauseBrain(const TCHAR* Why);
    /** A break cuts the attack montage, so the toolkit ability it started never fires: destroy it (and its ground telegraph). */
    void CancelKitAbilities();
    void ResumeBrain(const TCHAR* Why);
    void FaceToward(const FVector& Where);
    void PlayGuardCue(const FVTGEnemyTypeRow& Type, const AActor* Causer);
    UAnimMontage* PlayMontage(const TSoftObjectPtr<UAnimMontage>& Montage);
    bool WantsTick() const;

    float Posture = 0.f;
    bool bInitialized = false;
    bool bBroken = false;
    /** The break being counted down is the crust's, not the posture bar's: the flesh bar was never drained. */
    bool bBreakIsArmor = false;
    bool bPausedBrain = false;
    /** What is left of the crust, and whether it has already come off in this life. */
    float Armor = 0.f;
    bool bArmorBroken = false;
    TWeakObjectPtr<UProgressBar> ArmorBar;
    UProgressBar* FindArmorBar();
    void RefreshArmorBar();
    /** Seconds since posture was last taken; regen waits for RegenDelay. */
    float SinceHit = 0.f;
    float BreakLeft = 0.f;
    /** After a break: seconds left of the bar's full-again flash and fade. */
    float RecoverLeft = 0.f;
    /** The break's push-back: seconds left, and the direction and distance it covers. */
    float PushLeft = 0.f;
    FVector PushDirection = FVector::ZeroVector;
    /** The bar's own fill colour, read once, so the flashes return to it. */
    FLinearColor BarFill = FLinearColor::White;
    bool bHaveBarFill = false;
    /** Would this hit empty the bar? Read-only: the hit reaction asks before the posture is taken. */
    bool WouldBreak(const FVTGIncomingHit& Hit) const;
    TWeakObjectPtr<UProgressBar> Bar;
    /** The cues' and montages' assets, loaded at BeginPlay so the first use does not hitch. */
    UPROPERTY(Transient)
    TArray<TObjectPtr<UObject>> LoadedCue;

    EVTGGuardPhase Phase = EVTGGuardPhase::None;
    /** Guard: seconds left before the counter. */
    float GuardLeft = 0.f;
    /** Guard: the guard pose has been shown since it went up (it waits for the hit reaction to finish). */
    bool bGuardPosed = false;
    /** Sa's hits in the current string, and the world time of the last one. */
    int32 StringHits = 0;
    double LastStringHit = -1.0;
    /** Where the last hit came from; the counter turns to it. */
    FVector LastHitFrom = FVector::ZeroVector;
    /** The counter montage and the montage seconds its armor lasts to. */
    TWeakObjectPtr<UAnimMontage> Counter;
    float ArmorUntil = 0.f;
    /** What ResolveIncomingHit decided about the hit HandleAnyDamage is about to apply posture for. */
    enum class EGuarded : uint8 { No, Blocked, BlockedFinisher } Pending = EGuarded::No;
    /** GFrameCounter of the last hit ResolveHit decided, and whether that one was blocked. For BlocksHitFrom. */
    uint64 ResolvedFrame = 0;
    bool bResolvedBlocked = false;
    /** The montage instance whose armor last played AttackArmorCue, so it plays once per attack. */
    int32 ArmorCueInstance = INDEX_NONE;

    /** Who hit it last (Sa); the combo turns to and steps toward them. */
    TWeakObjectPtr<AActor> LastHitter;
    /** Blocks since the guard went up, toward PushOffAfterBlocks. */
    int32 BlocksThisGuard = 0;
    /** A block decided on a shove; it happens on the next tick, outside the hit that caused it. */
    TWeakObjectPtr<AActor> PushOffBy;
    /** Counter combo: moves still to come, and the montage seconds at which the current one hands over. */
    int32 FollowUpsLeft = 0;
    float ChainAt = 0.f;
    /** An attack was cut off; the AI restarts once the hit reaction is over. */
    bool bAttackCut = false;
    TWeakObjectPtr<UAnimInstance> BoundAnim;
    /**
     * World time until which a hit reaction starting on this enemy is the shell's to swallow. The Boss
     * AI Toolkit plays its reaction inside TakeDamageBoss, which nothing in C++ sits in front of, and it
     * may run before or after HandleAnyDamage - so both orders are handled: a reaction already started
     * this frame is stopped there, one that starts a moment later is stopped as it starts.
     */
    double SwallowReactsUntil = -1.0;
    /** A reaction that has only just begun, and is not one of this component's own break montages. */
    bool IsFreshReaction(const UAnimInstance* Anim, const UAnimMontage* Montage) const;
    void SwallowReaction();
    /** The attack warning over its head, for the whole of an attack montage's wind-up. */
    void WarnWindUp();
    /** Poise: the component's own clock (real seconds), when recent hit reactions were on it; poised now; seconds left
     *  waiting for an attack; the attack it armors. */
    double Clock = 0.0;
    TArray<double> ReactTimes;
    bool bPoised = false;
    float PoiseLeft = 0.f;
    int32 PoiseInstance = INDEX_NONE;
};
