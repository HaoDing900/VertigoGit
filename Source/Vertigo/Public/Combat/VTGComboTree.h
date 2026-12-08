#pragma once

#include "Combat/VTGCombatTypes.h"
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Engine/DataTable.h"
#include "UObject/ObjectSaveContext.h"
#include "VTGComboTree.generated.h"

class UAnimMontage;

/**
 * One kind of attack and how hard it lands: "left light", "right heavy". Damage, hit stop and posture live
 * here once, not per move, so retuning every light punch is one edit.
 */
USTRUCT(BlueprintType)
struct VERTIGO_API FVTGAttackType
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack Type")
    FName Name;
    /** Base damage of one hit, before repetition decay. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack Type", meta = (ClampMin = "0", EditCondition = "!bDerived"))
    float Damage = 10.f;
    /** Hit stop on a hit, in seconds; the hit's camera kick scales with it. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack Type", meta = (ClampMin = "0", ForceUnits = "s", EditCondition = "!bDerived"))
    float HitStop = .07f;
    /**
     * How much of an enemy's posture bar one hit takes, before repetition decay and the situation
     * multipliers (Project Settings -> Vertigo Combat -> Posture). The enemy side - bar length, regen,
     * what a break does - is its row in DT_EnemyTypes. Rules: Docs/Combat/Posture.md.
     */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack Type", meta = (ClampMin = "0", EditCondition = "!bDerived"))
    float Posture = 10.f;
    /**
     * How far this attack reaches, in cm: the radius of the hit search around the striking joint
     * (the joint itself is the Hit VFX bar's Socket - see FVTGComboMove::Montage). 0 = whatever the
     * Blueprint's own FindMeleeTargets radius was, so an attack that has never been tuned keeps
     * reaching exactly as far as it did.
     */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack Type", meta = (ClampMin = "0", ForceUnits = "cm", EditCondition = "!bDerived"))
    float Radius = 0.f;

    /**
     * Derive this row from another one instead of typing numbers: the full charge is "LeftHeavy, posture
     * x2". When set, Damage, HitStop, Posture and Radius above are copied from that row and scaled by
     * the two multipliers below, every time the tree is loaded, saved or edited - so retuning the base
     * row retunes this one too, and anything typed into those four fields here is overwritten.
     * Against armour nothing extra is needed: the crust takes posture, so posture x2 is armour x2.
     */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack Type|Derived")
    FName BaseType;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack Type|Derived", meta = (ClampMin = "0", DisplayName = "Damage x Base"))
    float DamageScale = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack Type|Derived", meta = (ClampMin = "0", DisplayName = "Posture x Base"))
    float PostureScale = 1.f;

    /**
     * Set by UVTGComboTree::RefreshDerivedTypes while this row really is copied from BaseType: it greys out
     * the four numbers above in the editor, so a calculated value never looks like one to type over.
     */
    UPROPERTY(Transient)
    bool bDerived = false;
};

/**
 * Holding LMB: one weapon's whole charge rule. The same code runs it for every weapon; only these
 * numbers differ. Rules and timeline: Docs/Combat/Charge.zh-CN.md.
 *
 * The press is still a normal Left attack - holding never delays it. Held long enough, the hold
 * charges; let go once fully charged and the tree's Charge move (Input = Charge) is asked for like
 * any other press: it takes over in the playing move's Attack window, or waits in the buffer.
 * Let go earlier and nothing more happens - that press already was the normal attack.
 */
USTRUCT(BlueprintType)
struct VERTIGO_API FVTGChargeSettings
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Charge")
    bool bEnabled = false;
    /**
     * On: the hold keeps charging while right attacks play (fists - kick, kick, then let go).
     * Off: a right attack resets the charge to zero, and the hold only counts while no attack of
     * hers is playing or the playing one is already in its Attack window (the hammer).
     */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Charge", meta = (EditCondition = "bEnabled"))
    bool bChargeDuringRightAttack = false;
    /** Held this long (counted time) before it is a charge at all: below it a press is just a press. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Charge", meta = (EditCondition = "bEnabled", ClampMin = "0", ForceUnits = "s"))
    float HoldThreshold = .2f;
    /** Then this long more to be fully charged. Only a full charge does anything when let go. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Charge", meta = (EditCondition = "bEnabled", ClampMin = "0.01", ForceUnits = "s"))
    float FullChargeTime = .8f;

    /** DT_CombatStateCues rows. Start: the hold became a charge. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Charge|Feedback", meta = (RowType = "/Script/Vertigo.VTGStateCueRow"))
    FDataTableRowHandle StartCue;
    /** Runs from Start until the charge ends, however it ends. Use a looping sound / effect; stopped by the component. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Charge|Feedback", meta = (RowType = "/Script/Vertigo.VTGStateCueRow"))
    FDataTableRowHandle LoopCue;
    /** Fully charged: short and unmistakable - the player should not need to look anywhere to know. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Charge|Feedback", meta = (RowType = "/Script/Vertigo.VTGStateCueRow"))
    FDataTableRowHandle ReadyCue;
    /** A full charge let go and its attack started. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Charge|Feedback", meta = (RowType = "/Script/Vertigo.VTGStateCueRow"))
    FDataTableRowHandle ReleaseCue;
    /** Played on each enemy the charge attack lands on, at the hit, on top of the usual finisher feedback. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Charge|Feedback", meta = (RowType = "/Script/Vertigo.VTGStateCueRow"))
    FDataTableRowHandle ImpactCue;
};

/** One logical move: its name, its button, what it plays by default, and where it may lead. */
USTRUCT(BlueprintType)
struct VERTIGO_API FVTGComboMove
{
    GENERATED_BODY()

    /** Short stable name ("L01", "R02"). Next lists and overrides refer to it; logs and tests print it. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move")
    FName Id;

    /** The button this move answers to. Charge = the release of a full LMB hold (see the tree's Charge settings). */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move")
    EVTGAttackInput Input = EVTGAttackInput::Left;

    /**
     * What plays. Its timing - hit, trail, impact effect, and the Buffer / Attack / Dodge / Move bars -
     * lives on the montage itself, so the tree never repeats a number.
     */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move")
    TObjectPtr<UAnimMontage> Montage;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move", meta = (ClampMin = "0.1"))
    float PlayRate = 1.f;

    /**
     * How hard this montage hits: a Name from AttackTypes. It belongs to the animation - an override
     * that plays this montage somewhere else hits with this type too.
     */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move")
    FName AttackType;

    /**
     * The default rule: moves a press during this one's Attack window may lead to, by Id. The first
     * entry for the pressed button wins. No entry for a button = that button cannot cancel this move
     * (it plays out its recovery). A move with no entry for its own button is its button's finisher.
     */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move")
    TArray<FName> Next;
};

/**
 * An exception to the default rule for one exact input sequence, counted from the start of the chain
 * ("LRL" = left, right, left from idle). Changes only that step: what plays, what it counts as for the
 * rest of the chain, or that the press does nothing there.
 */
USTRUCT(BlueprintType)
struct VERTIGO_API FVTGComboOverride
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Override")
    bool bEnabled = true;
    /** L, R and C (a full charge let go) from the start of the chain, the last letter being this press: "LRL", "RC". */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Override")
    FString Inputs;
    /** This press does nothing here: the transition is removed (the move plays out its recovery). */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Override")
    bool bBlock = false;
    /**
     * The move this step counts as, which decides what may follow. None = what the default rule gives.
     * Set it to a finisher when Montage borrows a finisher's animation, so it cannot be cancelled like a light.
     */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Override", meta = (EditCondition = "!bBlock"))
    FName Move;
    /** What plays instead. Empty = the move's own montage. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Override", meta = (EditCondition = "!bBlock"))
    TObjectPtr<UAnimMontage> Montage;
    /** Only for a montage no move owns (a new derived attack): how hard it hits. Otherwise the montage's own type. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Override", meta = (EditCondition = "!bBlock"))
    FName AttackType;
    /** 0 = the move's own play rate. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Override", meta = (EditCondition = "!bBlock", ClampMin = "0"))
    float PlayRate = 0.f;
    /** Blend into this step, seconds. Negative = the montage's own Blend In. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Override", meta = (EditCondition = "!bBlock"))
    float BlendIn = -1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Override")
    FString Note;
};

/** What one press resolves to. Plain C++: the component, the combo list and the tests all read it. */
struct VERTIGO_API FVTGComboStep
{
    const FVTGComboMove* Move = nullptr;        // logical move: decides what may follow
    UAnimMontage* Montage = nullptr;           // what plays
    const FVTGAttackType* Type = nullptr;      // how hard it hits
    const FVTGComboOverride* Override = nullptr;
    float PlayRate = 1.f;
    float BlendIn = -1.f;
    /** Which lap of a repeating pattern this press is in (1 = not repeating), and the reward scale it earns. */
    int32 Lap = 1;
    float Scale = 1.f;
};

/**
 * A combo tree: every move of one fighting style, how they connect, the exceptions, and how hard
 * each kind of attack lands. One asset per style (unarmed, hammer, ...) and the single place to edit
 * combos: the combat component, the generated combo list and the tests all resolve through it.
 */
UCLASS(BlueprintType)
class VERTIGO_API UVTGComboTree : public UPrimaryDataAsset
{
    GENERATED_BODY()

  public:
    /** Where a chain starts: the first opener whose Input matches the button is played. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo")
    TArray<FName> Openers;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo", meta = (TitleProperty = "Id"))
    TArray<FVTGComboMove> Moves;

    /** Exceptions for exact sequences from the chain start. At most one enabled entry per sequence. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo", meta = (TitleProperty = "Inputs"))
    TArray<FVTGComboOverride> Overrides;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack Types", meta = (TitleProperty = "Name"))
    TArray<FVTGAttackType> AttackTypes;

    /** Holding LMB with this weapon. Which moves may lead into the charge attack: their Next lists. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Charge")
    FVTGChargeSettings Charge;

    /**
     * How much of a hit's damage gets through when an enemy blocks it (0 = none, 1 = all). Per weapon:
     * bare fists do nothing to a raised guard; a weapon may. A blocked hit always still takes posture -
     * see the enemy's Guard columns in DT_EnemyTypes. Rules: Docs/Combat/Posture.md.
     */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guard", meta = (ClampMin = "0", ClampMax = "1"))
    float GuardDamageScale = 0.f;

    /**
     * Against a crust - an enemy wearing armour, its own bar in front of the posture bar (DT_EnemyTypes'
     * Armor columns) - how much of this weapon's posture the crust takes. Per weapon, so one number says
     * what the weapon is for: bare fists barely dent a shell, a hammer is the answer to one. 1 = the same
     * as bare flesh. This is the whole of "the hammer is the stance weapon": see Docs/Combat/AbyssLeech.zh-CN.md.
     */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Armor", meta = (ClampMin = "0"))
    float ArmorPostureScale = 1.f;
    /** And how much of its damage reaches the flesh under the crust (0 = none, 1 = all). */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Armor", meta = (ClampMin = "0", ClampMax = "1"))
    float ArmorDamageScale = 1.f;

    /** Repeating the same pattern inside one chain earns less: damage and hit stop shrink after FreeLaps laps. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Repetition")
    bool bRepetitionDecay = true;
    /** Laps of one repeating pattern at full reward ("LR" x3 = LRLRLR). */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Repetition", meta = (ClampMin = "1", EditCondition = "bRepetitionDecay"))
    int32 FreeLaps = 3;
    /** Each lap past FreeLaps multiplies the reward by this. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Repetition", meta = (ClampMin = "0", ClampMax = "1", EditCondition = "bRepetitionDecay"))
    float DecayPerLap = .75f;
    /** It never shrinks below this. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Repetition", meta = (ClampMin = "0", ClampMax = "1", EditCondition = "bRepetitionDecay"))
    float DecayFloor = .4f;

    /**
     * How long a buffered press stays valid, seconds. 0 = off: it lives exactly as long as the Buffer
     * windows say, which is the default - two rules for one thing only when asked for.
     */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input", meta = (ClampMin = "0", ForceUnits = "s"))
    float BufferSeconds = 0.f;

    const FVTGComboMove* FindMove(FName Id) const;
    const FVTGComboMove* Opener(EVTGAttackInput Input) const;
    /** The default rule only: the move after From for this button, or null. */
    const FVTGComboMove* Follow(FName From, EVTGAttackInput Input) const;
    /** Steps from the nearest opener (openers are 0). -1 if unreachable. Mirrored into ComboIndex. */
    int32 Depth(FName Id) const;
    bool Contains(const UAnimMontage* Montage) const;
    /** Does Id have no default follow-up on its own button - the end of its button's chain? */
    bool IsFinisher(FName Id) const;

    /**
     * The one resolver. Inputs is the whole chain so far including this press ("LRL", "LLC"); From is the
     * logical move playing (None from idle). Order: the enabled override for exactly these inputs,
     * else the default rule, else nothing - false means the press does not take over.
     */
    bool Resolve(FName From, const FString& Inputs, FVTGComboStep& Out) const;
    /** A whole sequence from idle, every press landing in its Attack window. Stops at the first refused press. */
    TArray<FVTGComboStep> ResolveSequence(const FString& Inputs) const;
    /** The type a montage hits with: its owning move's, else Fallback. */
    const FVTGAttackType* TypeFor(const UAnimMontage* Montage, FName Fallback = NAME_None) const;
    const FVTGAttackType* FindType(FName Name) const;
    /** The lap of the longest-running repeating pattern the last press is in (1 when nothing repeats twice). */
    static int32 Lap(const FString& Inputs);
    /** Reward scale for that lap under this tree's repetition settings. */
    float ScaleForLap(int32 InLap) const;

    /** Everything wrong with the tree, as readable lines; empty means valid. Used by tools and tests. */
    TArray<FString> Validate() const;
    /** Things that work but are probably not meant (a light step wearing a finisher's animation). */
    TArray<FString> Warnings() const;

    /** Copy every derived attack type's numbers from its BaseType row. Runs on load, save and edit. */
    void RefreshDerivedTypes();

    virtual void PostLoad() override;
    virtual void PreSave(FObjectPreSaveContext SaveContext) override;
#if WITH_EDITOR
    virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
#endif

  private:
    const FVTGComboOverride* OverrideFor(const FString& Inputs) const;
};
