#pragma once
#include "Animation/AnimNotifies/AnimNotify.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "Blueprint/UserWidget.h"
#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "Combat/VTGDamageTypes.h"
#include "Combat/VTGHitDaze.h"
#include "Engine/DataTable.h"
#include "UI/VTGHealthSource.h"
#include "VTGCombatPresentation.generated.h"
class UNiagaraSystem;
class USoundBase;
class UCameraShakeBase;
class UTexture2D;
class UAnimMontage;
class UNiagaraComponent;

/** Presentation only: damage stays in the existing Blueprints, attack control in UVTGCombatComponent. */
UCLASS(ClassGroup = (Vertigo), meta = (BlueprintSpawnableComponent))
class VERTIGO_API UVTGEnemyFeedbackComponent : public UActorComponent
{
    GENERATED_BODY()
  public:
    UVTGEnemyFeedbackComponent();
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Feedback") FText DisplayName;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Feedback") TObjectPtr<UNiagaraSystem> HitEffect;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Feedback") TObjectPtr<UNiagaraSystem> DeathEffect;
    UPROPERTY(EditAnywhere, Category="Combat") bool bEndsSewerCombatOnDeath = false;
    UPROPERTY(EditAnywhere,Category="Feedback") TObjectPtr<UAnimMontage> HitReactionMontage;
    UPROPERTY(EditAnywhere,Category="Feedback") float HitReactionMinInterval=.2f;
    /** Hit effect on this socket of the mesh. Empty: at the actor, moved by HitEffectOffset. */
    UPROPERTY(EditAnywhere,Category="Feedback") FName HitEffectSocketName;
    /** Where the hit effect plays when no socket is set, in cm in the actor's own frame (X ahead, Z up). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Feedback") FVector HitEffectOffset = FVector(0.f, 0.f, 35.f);
    /** Where the death effect plays, in cm in the actor's own frame (X ahead, Z up). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Feedback") FVector DeathEffectOffset = FVector::ZeroVector;

    /**
     * The alarm over its head while an attack is winding up - the same one the Egg's charge raises,
     * and the reason a slow telegraphed swing is readable instead of unfair. Empty is off, which is
     * the default, so enemies that had no warning before still have none.
     *
     * Nothing has to call it: UVTGPostureComponent raises it for the whole of an attack montage's
     * wind-up, which it already knows from the montage's hit window. So the warning is exactly as
     * long as the wind-up, and stays right when the montage's rate or the window's edges move.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Feedback|Attack Warning") TObjectPtr<UNiagaraSystem> WarningEffect;
    /** Above the top of the owner's capsule. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Feedback|Attack Warning") float WarningHeight = 25.f;
    /** A system built for a bullet hole is too small to read as a telegraph across a room. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Feedback|Attack Warning") float WarningScale = 4.f;
    /** Re-fired this often, which reads as an alarm rather than one puff. 0 fires it once. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Feedback|Attack Warning") float WarningPulseSeconds = .22f;
    /**
     * On: only montages carrying a "VTG Attack Warning" window warn, exactly there. Off: a montage without one
     * also warns, from its start until its first hit window. For an enemy where only some moves should warn.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Feedback|Attack Warning") bool bWarnOnlyWhereMarked = false;

    /** Keep the warning up for this much longer. Called every frame of a wind-up; safe to spam. */
    UFUNCTION(BlueprintCallable, Category="Feedback|Attack Warning")
    void ShowAttackWarning(float Seconds);

  protected:
    virtual void BeginPlay() override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction *Fn) override;

  private:
    friend struct FVTGHUDUnificationRegression;
    UFUNCTION() void OwnerDestroyed(AActor *Actor);
    void CheckHealth();
    void PulseWarning(float DeltaTime);
    FVTGHealthSource Source;
    float LastHealth = -1.f;
    bool bDeathPlayed = false;
    float LastHitReactionTime=-1000.f;
    UPROPERTY(Transient) TObjectPtr<UNiagaraComponent> Warning;
    float WarningLeft = 0.f;
    float NextWarningPulseIn = 0.f;
};

/** Timed visual burst. Explicit deactivation also handles looping Niagara systems. */
UCLASS()
class VERTIGO_API UVTGAttackEffectNotify : public UAnimNotify
{
    GENERATED_BODY()
  public:
    UPROPERTY(EditAnywhere, Category = "Effect") TObjectPtr<UNiagaraSystem> Effect;
    UPROPERTY(EditAnywhere, Category = "Effect") TObjectPtr<UNiagaraSystem> MediumEffect;
    UPROPERTY(EditAnywhere, Category = "Effect") TObjectPtr<UNiagaraSystem> LargeEffect;
    UPROPERTY(EditAnywhere, Category = "Effect") float ActiveSeconds = 1.5f;
    /** Per-attack Niagara speed; does not change animation or gameplay time. */
    UPROPERTY(EditAnywhere, Category = "Effect", meta=(ClampMin="0.01")) float EffectPlayRate = 1.f;
    UPROPERTY(EditAnywhere, Category = "Effect", meta=(ClampMin="0.01")) float EffectScale = 1.f;
    /** If positive, scale this effect to the current BossAI area ability Radius. */
    UPROPERTY(EditAnywhere, Category = "Effect", meta=(ClampMin="0")) float EffectReferenceRadius = 0.f;
    UPROPERTY(EditAnywhere, Category = "Effect") FName SocketName;
    /**
     * Aim the burst at whoever the attack is aimed at instead of using the attacker's actor rotation.
     * A boss that never turns its root still reads as hitting forwards, which is what the splash has to show.
     */
    UPROPERTY(EditAnywhere, Category = "Effect") bool bOrientToTarget = false;
    /** Drop it straight down onto the floor under where it would play - for an attacker that hovers. */
    UPROPERTY(EditAnywhere, Category = "Effect") bool bOnGround = false;
    /** Ride on Socket Name while it plays (an aura on a body that moves), instead of staying where it started. */
    UPROPERTY(EditAnywhere, Category = "Effect") bool bFollowSocket = false;
    /** Use a smoke hazard with a shared, authored particle/damage lifetime. */
    UPROPERTY(EditAnywhere, Category = "Smoke Damage") bool bPersistentSmokeDamage = false;
    UPROPERTY(EditAnywhere, Category = "Smoke Damage") float SmokeLifetime = 3.f;
    UPROPERTY(EditAnywhere, Category = "Smoke Damage") float SmokeDamageDelay = .3f;
    UPROPERTY(EditAnywhere, Category = "Smoke Damage") float SmokeSafeFadeSeconds = .6f;
    UPROPERTY(EditAnywhere, Category = "Smoke Damage") float SmokeTickInterval = .5f;
    UPROPERTY(EditAnywhere, Category = "Smoke Damage") float SmokeTickMultiplier = .2f;
    virtual void Notify(USkeletalMeshComponent *Mesh, UAnimSequenceBase *Animation,
                        const FAnimNotifyEventReference &Ref) override;
};

/** Broadcast once a perfect dodge has been paid for, with the health it actually restored. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FVTGPerfectDodgeSignature, float, HealthRestored);
/** Broadcast on each landed melee hit: where it landed, and how heavy it was (0..1). */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FVTGHitLandedSignature, AActor *, Target, FVector, Location, float, Weight);
/**
 * What the camera does when something hits Sa.
 *
 * One of these per kind of damage, because being rammed and standing in a gas cloud have no
 * business looking the same: the ram earns a dent and a lunge in, the cloud earns a nudge. It costs
 * nothing to have several - the camera work itself is the same two floats being interpolated on one
 * actor, and which struct they came from makes no difference to a frame.
 */
/**
 * One edge marker: an attack is coming from a direction the camera is not looking at.
 *
 * Worked out on the component and handed to the widget, because the maths needs a player
 * controller and a paint pass is the wrong place to be asking the world questions.
 */
struct FVTGEdgeWarning
{
    /** Where to draw it, already clamped inside the viewport, in widget-local pixels. */
    FVector2D Centre = FVector2D::ZeroVector;
    /** Which way the threat is, radians, 0 = right. The arrow points along it. */
    float Angle = 0.f;
    /** 0..1 over one blink: drives brightness and how far the converging rings have come in. */
    float Pulse = 0.f;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FVTGHitTakenSignature, FVector, Direction, float, Damage);

/**
 * Dodge invulnerability, owned by the authored notify window alone.
 *
 * The Blueprint notify this replaces looked up BP_Player_May on Begin and BP_Player_Sa on End, so on Sa
 * it only ever ran its End half: no i-frames, and the player mesh left on PhysicsOnly after every dodge.
 * Reading the flag instead of clearing bCanBeDamaged keeps the damage events firing, so the same window
 * can both deny the hit and pay out the perfect-dodge slow motion.
 */
UCLASS()
class VERTIGO_API UVTGDodgeInvincibleNotify : public UAnimNotifyState
{
    GENERATED_BODY()
  public:
    virtual void NotifyBegin(USkeletalMeshComponent *Mesh, UAnimSequenceBase *Animation, float TotalDuration,
                             const FAnimNotifyEventReference &Ref) override;
    virtual void NotifyEnd(USkeletalMeshComponent *Mesh, UAnimSequenceBase *Animation,
                           const FAnimNotifyEventReference &Ref) override;
    virtual FString GetNotifyName_Implementation() const override;
};

/**
 * When an enemy's overhead attack warning is up, drawn on the montage.
 *
 * Optional. A montage without one warns from its start until its first hit window (Notify_Damage) opens;
 * a montage with one warns exactly while this window runs - drag its ends to make the warning earlier,
 * later, longer or shorter. Several on one montage each light on their own: one per swing of a
 * multi-swing attack, dark in between. Read by UVTGPostureComponent each frame, so it needs that and UVTGEnemyFeedbackComponent (with a
 * WarningEffect) on the enemy; the notify itself does nothing when it fires.
 */
UCLASS(meta = (DisplayName = "VTG Attack Warning"))
class VERTIGO_API UVTGAttackWarningNotify : public UAnimNotifyState
{
    GENERATED_BODY()
  public:
    virtual FString GetNotifyName_Implementation() const override { return TEXT("Attack Warning"); }
};

/**
 * When Sa's attack can be cut short by a normal hit (普通击), drawn on her attack montages.
 *
 * A montage with none of these can always be interrupted - that is how every montage behaved before
 * they existed. A montage with at least one is ARMOURED everywhere outside them: a normal hit there
 * still costs health, blood and a camera nudge, but she keeps swinging - no flinch, no shove, no mercy
 * frames. A heavy hit (重击) interrupts anywhere; a light one (轻击) never does.
 *
 * Preset by -run=VTGInterrupt -Apply: the wind-up before the strike and the recovery after it are
 * interruptible, the strike itself (the "6 Hit VFX" bar) is not. Drag the ends to change it.
 * Rules: Docs/Combat/SaInterrupt.zh-CN.md.
 */
UCLASS(meta = (DisplayName = "VTG Interruptible"))
class VERTIGO_API UVTGInterruptibleNotify : public UAnimNotifyState
{
    GENERATED_BODY()
  public:
    virtual FString GetNotifyName_Implementation() const override { return TEXT("Interruptible"); }
    /** True when the montage has at least one of these windows. */
    static bool HasAny(const UAnimMontage* Montage);
    /** True when a normal hit at this montage position would interrupt (no windows at all counts as yes). */
    static bool IsInterruptibleAt(const UAnimMontage* Montage, float Position);
};

UCLASS()
class VERTIGO_API UVTGPlayerHearts : public UUserWidget
{
    GENERATED_BODY()
  public:
    UPROPERTY() TObjectPtr<UTexture2D> Full;
    UPROPERTY() TObjectPtr<UTexture2D> Empty;
    UPROPERTY() TObjectPtr<UTexture2D> Hurt;
    /** Drawn in place of Empty for the hearts RAW has rusted shut. Null: they draw as plain empty ones. */
    UPROPERTY() TObjectPtr<UTexture2D> Rusty;
    /** Drawn over the whole screen on a hit, at the hit flash's opacity. Null: plain red. */
    UPROPERTY() TObjectPtr<UTexture2D> HitOverlay;
    float HitOverlayOpacity = .35f;
    /** HealFlash is the mirror of HitFlash: it tints the filled hearts when health goes back up. */
    float Health = 100, MaxHealth = 100, HitFlash = 0, HealFlash = 0;
    /**
     * How many hearts at the right-hand end are rusted shut: drawn with Rusty, never filled.
     *
     * MaxHealth stays the body she would have had medicated, so one heart is always the same slice
     * of the bar and a rusted one reads as capacity taken away rather than the whole bar shrinking.
     * What actually holds her health below them is the pawn's own MaxHealth_Normal, which the
     * presentation component lowers to match; this number only says how to draw that.
     */
    int32 RustyCount = 0;
    /**
     * The AuxPump meter under the hearts: how full, and whether it has started leaking.
     *
     * The charge is otherwise invisible until its effects are authored, and a reward the player
     * cannot see arrive or drain away reads as the game doing things at random. The meter is also
     * the whole tutorial: a bar that fills as she fights needs no sentence explaining it.
     */
    float Charge = 0, ChargeMax = 100;
    bool bLeaking = false;
    /** Sits over the left end of the bar and shows whenever the bar does. Null: the bar alone. */
    UPROPERTY() TObjectPtr<UTexture2D> PumpIcon;
    /** Metal rim and dark track of the bar. Null: a plain dark track. */
    UPROPERTY() TObjectPtr<UMaterialInterface> PumpTrim;
    /** Water light laid over the blue. Null: flat blue. */
    UPROPERTY() TObjectPtr<UMaterialInterface> PumpCaustic;
    /** Opacity of the name under the bar. The presentation component fades it out. */
    float PumpNameAlpha = 1.f;
    /**
     * Lock-on reticle, in this widget's local space. A size of zero means there is nothing to mark.
     *
     * The player already picks a target every time it swings and every combat tick; until now that
     * choice was invisible, so a miss looked like a bug rather than a wrong angle.
     */
    FVector2D TargetCentre = FVector2D::ZeroVector;
    float TargetSize = 0.f;
    FLinearColor TargetColour = FLinearColor(1.f, .15f, .15f, .9f);
    /** Attacks happening where the camera is not pointing, one marker each. */
    TArray<FVTGEdgeWarning> EdgeWarnings;
    FLinearColor EdgeWarningColour = FLinearColor(1.f, .1f, .12f, 1.f);
    float EdgeWarningSize = 34.f;
    /** Each heart represents exactly one eighth of maximum health, including partial hearts. */
    float GetHeartFill(int32 Index) const;

  protected:
    /** The pump, its bar and its name, below the hearts. */
    void PaintAuxPump(const FGeometry &Geo, FSlateWindowElementList &Out, int32 Layer, double Time) const;
    virtual int32 NativePaint(const FPaintArgs &, const FGeometry &, const FSlateRect &, FSlateWindowElementList &,
                              int32, const FWidgetStyle &, bool) const override;
};

UCLASS(ClassGroup = (Vertigo), meta = (BlueprintSpawnableComponent))
class VERTIGO_API UVTGPlayerPresentationComponent : public UActorComponent
{
    GENERATED_BODY()
  public:
    UVTGPlayerPresentationComponent();
    /**
     * End the perfect-dodge slow motion now if it is running. Whoever takes over the world's time
     * dilation next (the encounter clear) calls this first, so the dodge's own end timer cannot snap
     * the world back to full speed in the middle of the other effect.
     */
    void CancelPerfectDodgeSlowMotion();
    UFUNCTION(BlueprintPure, Category="Combat") bool ResolveCombatState(bool EnemyNearby, bool SewerLevel) const;
    UFUNCTION(BlueprintCallable, Category="Combat") void FinishSewerCombat();
    /** Hold empty hands and suppress combat until explicitly released. Does not own cinematic input/camera. */
    UFUNCTION(BlueprintCallable, Category="Story|Combat") void SetStoryCombatLock(bool Enabled);
    UFUNCTION(BlueprintPure, Category="Story|Combat") bool IsStoryCombatLocked() const { return bStoryCombatLocked; }
    /** True only inside the dodge montage's i-frame notify, never for the whole montage. */
    UPROPERTY(Transient, BlueprintReadOnly, Category="Combat") bool bDodgeInvincible = false;
    /** Called by UVTGDodgeInvincibleNotify. Opening the window also arms one perfect-dodge payout. */
    void SetDodgeInvincible(bool Open);

    // ---------------------------------------------------------------------------------------------
    //  AuxPump: the charge her auxiliary heart builds, and the leakage it spills when it is full.
    //
    //  Nothing here takes a button. She fills it by fighting well - landing hits and dodging at the
    //  last moment - and what she does with it is decided by the drug state, not by an input.
    //
    //  The charge is deliberately NOT saved and never leaves a fight: it lives on this component,
    //  which the save coordinator does not read, and nothing here is marked SaveGame. Putting it on
    //  the progress component or the GameInstance instead would serialise it silently - there is a
    //  regression pinning both (Docs/Combat/DrugState.zh-CN.md).
    // ---------------------------------------------------------------------------------------------

    /** Off: no charge, no leakage, and none of the feedback. Everything else keeps working. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|AuxPump")
    bool bAuxPumpEnabled = true;
    /** Full. Reaching it is what starts the leakage; it is never exceeded. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|AuxPump", meta = (ClampMin = "1"))
    float MaxCharge = 100.f;
    /** One landed attack that is not a finisher. A swing that hits nothing earns nothing. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|AuxPump", meta = (ClampMin = "0"))
    float NormalHitCharge = 5.f;
    /** One landed finisher, or a charge attack - the committed, wound-up hits. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|AuxPump", meta = (ClampMin = "0"))
    float HeavyHitCharge = 10.f;
    /** One perfect dodge. Paid on the same payout the heal is, so it cannot be farmed separately. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|AuxPump", meta = (ClampMin = "0"))
    float PerfectDodgeCharge = 15.f;
    /**
     * Grace before a full pump starts draining, in seconds.
     *
     * Without it the reward can expire before she has had a chance to spend it, which reads as the
     * system lying rather than as a timer.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|AuxPump", meta = (ClampMin = "0", ForceUnits = "s"))
    float LeakageGraceSeconds = 3.f;
    /**
     * How fast a leaking pump drains, per second. 0 means it waits forever.
     *
     * Only while it is leaking: charging never decays. A meter that drains while she is still
     * filling it would turn a reward into a punishment for the players who need it most.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|AuxPump", meta = (ClampMin = "0"))
    float LeakageDecayPerSecond = 8.f;
    /**
     * The same drain while LEASHED. Slower by default: LEASHED spends the leakage on a perfect dodge,
     * which she has to wait for an enemy to give her, where RAW only needs her next landed hit.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|AuxPump", meta = (ClampMin = "0"))
    float LeashedLeakageDecayPerSecond = 3.92f;
    /** The drain for her drug state right now: LeashedLeakageDecayPerSecond or LeakageDecayPerSecond. */
    UFUNCTION(BlueprintPure, Category = "Combat|AuxPump") float GetLeakageDecayPerSecond() const;
    /** Played on her when the pump starts leaking, and stopped the moment it stops. Empty: silence. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|AuxPump")
    FDataTableRowHandle LeakageCue;
    /** How long the leakage's sound takes to fade when it is spent or drains away. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|AuxPump", meta = (ClampMin = "0", ForceUnits = "s"))
    float LeakageFadeOutSeconds = .5f;

    UFUNCTION(BlueprintPure, Category = "Combat|AuxPump") float GetAuxPumpCharge() const { return AuxPumpCharge; }
    /** 0 to 1, for a meter. */
    UFUNCTION(BlueprintPure, Category = "Combat|AuxPump") float GetAuxPumpFraction() const;
    /** Full, and spilling. The next qualifying action is what spends it. */
    UFUNCTION(BlueprintPure, Category = "Combat|AuxPump") bool IsLeaking() const { return bLeaking; }
    /** Add to the charge, clamped at MaxCharge. Filling it starts the leakage. */
    UFUNCTION(BlueprintCallable, Category = "Combat|AuxPump") void AddAuxPumpCharge(float Amount);
    /**
     * A hit of hers landed on something: one payout per attack, whatever the montage does.
     *
     * Called from PlayMeleeHitFeedback, which is the one place a landed melee hit of hers goes
     * through - fists, kick, hammer and charge all reach it, and it already knows the hit connected.
     */
    void NoteAttackLanded();
    /** Empty the pump and take the leakage down with it: a death, a fight ending, a change of pill. */
    UFUNCTION(BlueprintCallable, Category = "Combat|AuxPump") void ResetAuxPump();

    /**
     * The pump started leaking. bLeashed is her drug state at that moment, bFirstThisSession is true
     * only the first time it has happened since this component started.
     *
     * The two together are what a tutorial needs: "first RAW leakage" and "first LEASHED leakage"
     * are this delegate with both flags read, rather than two more delegates to keep in step.
     */
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FVTGLeakageSignature, bool, bLeashed, bool, bFirstThisSession);
    UPROPERTY(BlueprintAssignable, Category = "Combat|AuxPump") FVTGLeakageSignature OnElectricalLeakageReady;
    /** The leakage ended without being spent: it drained away, she died, or the fight finished. */
    DECLARE_DYNAMIC_MULTICAST_DELEGATE(FVTGLeakageLostSignature);
    UPROPERTY(BlueprintAssignable, Category = "Combat|AuxPump") FVTGLeakageLostSignature OnElectricalLeakageLost;

    // ---- Electrical Discharge: what spends the leakage --------------------------------------------
    //
    // RAW spends it on her next landed hit, LEASHED on her next perfect dodge; the burst is the same
    // either way. It rides on top of what she was doing - no montage, no input lock, the hit or the
    // dodge that set it off resolves exactly as it would have.
    //
    // There is no separate armour amount. The posture component drains a crust before the bar behind
    // it from one number (ApplyPosture), so a second "armour damage" knob would be a second channel
    // the enemy side does not have.

    /** How far the burst reaches from her, in cm. Drawn by the hitbox overlay as one of her attacks. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|AuxPump|Discharge", meta = (ClampMin = "0", ForceUnits = "cm"))
    float DischargeRadius = 350.f;
    /**
     * Posture taken from every enemy in reach, once each. The burst is crowd control first: a human's
     * bar is 80, so the default takes half of everyone's and the next few hits finish the break.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|AuxPump|Discharge", meta = (ClampMin = "0"))
    float DischargePosture = 40.f;
    /**
     * Health taken from each, through the engine's damage path. 0 by default on purpose: real damage
     * also brings each enemy's whole hit reaction with it, which is the part that would start
     * interrupting attacks, and the burst is meant to control a crowd rather than replace hitting it.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|AuxPump|Discharge", meta = (ClampMin = "0"))
    float DischargeDamage = 0.f;
    /** The type DischargeDamage and ArcDamage are dealt as - it is what enemies read as how hard they were hit. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|AuxPump|Discharge")
    TSubclassOf<UDamageType> DischargeDamageType;
    /**
     * Freeze on her and on everything the burst reached: a tier of its own, above her heaviest blow's
     * (AttackTypes.HitStop in the combo trees). A RAW burst rides on the punch that set it off; the
     * longer freeze wins. 0: none.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|AuxPump|Discharge", meta = (ClampMin = "0", ForceUnits = "s"))
    float DischargeHitStop = .16f;
    /** The camera's FOV punch, in the same units as a landed hit's. 0: none. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|AuxPump|Discharge", meta = (ClampMin = "0"))
    float DischargeCameraPunch = 1.f;
    /**
     * The third tier of camera shake: every landed hit shakes Sudden_Cam_Shake_Slight at 0.05-0.1 (from
     * the attack graph), a landed finisher adds HeavyLandedShake at 0.25, and the burst this - a little
     * above a finisher's total. Empty class or 0: no shake. A RAW burst rides on the hit that set it off,
     * so that hit's own shake plays too.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|AuxPump|Discharge")
    TSoftClassPtr<UCameraShakeBase> DischargeShake = TSoftClassPtr<UCameraShakeBase>(FSoftObjectPath(
        TEXT("/Game/OtherMaterials/Vefects/Stylized_Galaxy_Shader/Demo/Shared/Cam/Sudden_Cam_Shake_Slight.Sudden_Cam_Shake_Slight_C")));
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|AuxPump|Discharge", meta = (ClampMin = "0"))
    float DischargeShakeScale = .45f;
    /** The burst itself, played on her. A DT_CombatStateCues row, like every other state's look. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|AuxPump|Discharge")
    FDataTableRowHandle DischargeCue;
    /** Played on each enemy the burst reached, at the row's Socket/Offset. Empty: nothing. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|AuxPump|Discharge")
    FDataTableRowHandle ShockedCue;

    // ---- Leakage Arc: a dodged blow while leaking stings whoever threw it ---------------------------
    //
    // A small, fixed amount, not a discharge: it does not spend the pump (the leakage's own drain is
    // what limits it) and it never interrupts. Interrupting was the first idea, and it cannot work -
    // a dodged blow lands in the middle of the attacker's strike, which is exactly the part no enemy
    // can be interrupted in (CombatLevelNote rule 18). Posture is what it takes instead, so enough
    // arcs on top of her hits still end in a break.

    /** While leaking, a blow she dodges takes ArcPosture off whoever threw it. Off = dodges do nothing extra. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|AuxPump|Leakage Arc")
    bool bLeakageArc = true;
    /** Posture taken from the attacker, once per dodge. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|AuxPump|Leakage Arc", meta = (ClampMin = "0"))
    float ArcPosture = 10.f;
    /** Health taken from the attacker, once per dodge. 0 by default for the same reason as DischargeDamage. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|AuxPump|Leakage Arc", meta = (ClampMin = "0"))
    float ArcDamage = 0.f;
    /**
     * Freeze on the attacker an arc stung, about a light hit's. Only on them: she is mid-dodge and
     * keeps moving. 0: none.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|AuxPump|Leakage Arc", meta = (ClampMin = "0", ForceUnits = "s"))
    float ArcHitStop = .06f;
    /**
     * Played on the attacker an arc stung. Not at the row's Socket: placed on the side of them facing
     * her, at her middle's height - where a spark jumping the gap between them would land.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|AuxPump|Leakage Arc")
    FDataTableRowHandle ArcCue;

    /**
     * Spend the leakage: empty the pump and shock everything within DischargeRadius, once each.
     * Returns how many it reached. Nothing happens unless the pump is leaking.
     *
     * The two triggers call this themselves; it is callable so a tutorial or a debug key can too.
     */
    UFUNCTION(BlueprintCallable, Category = "Combat|AuxPump") int32 TriggerElectricalDischarge();
    /** The leakage was spent. bLeashed says which trigger it was; TargetsHit may be 0 (a burst at nothing). */
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FVTGDischargeSignature, bool, bLeashed, int32, TargetsHit);
    UPROPERTY(BlueprintAssignable, Category = "Combat|AuxPump") FVTGDischargeSignature OnElectricalDischarge;

    /**
     * Perfect dodge: the reward sub-window inside the authored i-frame window.
     *
     * The notify window (~0.44s on each dodge montage) still decides whether a hit is denied at all -
     * that is the normal dodge, and its feel is unchanged. Only a hit that arrives within this many
     * seconds of the window opening was dodged at the last moment, and only that one pays out.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Perfect Dodge", meta=(ClampMin="0", ForceUnits="s"))
    float PerfectDodgeWindow = .10f;
    /**
     * Fraction of MaxHealth_Normal one perfect dodge restores. The heal never exceeds max health.
     *
     * 20%: deliberately more than any single attack in the fight costs - the Egg's ram is 10% and
     * the cloud 5% - so a fight read well enough to dodge on the last frame is winnable from low
     * health rather than merely survivable. Only one payout per dodge window, and the gas never
     * offers one, so this cannot be farmed by standing in a hazard.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Perfect Dodge", meta=(ClampMin="0", ClampMax="1"))
    float PerfectDodgeHealPercent = .20f;
    /** Global time dilation held for the reward. 1 turns the slow motion off and changes nothing else. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Perfect Dodge", meta=(ClampMin=".05", ClampMax="1"))
    float PerfectDodgeSlowMoScale = .4f;
    /** Slow motion length in real seconds; the timer compensates for the dilation it just applied. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Perfect Dodge", meta=(ClampMin="0", ForceUnits="s"))
    float PerfectDodgeSlowMoDuration = .2f;
    /** Keep the player moving at normal speed while the world around them slows. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Perfect Dodge")
    bool bPerfectDodgeKeepsPlayerSpeed = true;
    /** Reserved feedback hook: SFX / VFX / post process can hang off this without touching C++. */
    UPROPERTY(BlueprintAssignable, Category="Combat|Perfect Dodge") FVTGPerfectDodgeSignature OnPerfectDodge;
    /**
     * Laid over every skeletal mesh on the player for the length of the reward, then taken off again.
     * A placeholder emissive is wired up by default; swapping this for the real one changes nothing else.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Perfect Dodge")
    TObjectPtr<UMaterialInterface> PerfectDodgeOverlay;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Perfect Dodge", meta=(ClampMin="0", ForceUnits="s"))
    float PerfectDodgeOverlaySeconds = .25f;
    /**
     * The perfect dodge's own look, two rows of DT_CombatStateCues played on Sa the moment it pays:
     * the flash ("you read it") near her head, and the trail she leaves behind. A trail row sets its
     * Seconds, or a looping trail would never stop. Empty handle: that half is skipped. The pose copies
     * (the old afterimage system) used to be this mark; every one of them was gone for being too expensive.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Perfect Dodge", meta=(RowType="/Script/Vertigo.VTGStateCueRow"))
    FDataTableRowHandle PerfectDodgeFlash;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Perfect Dodge", meta=(RowType="/Script/Vertigo.VTGStateCueRow"))
    FDataTableRowHandle PerfectDodgeTrail;

    /**
     * Combat camera. Both effects are transient offsets over whatever the camera is already doing:
     * they capture the value they found, drive it, and put it back.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Camera", meta=(ClampMin="0"))
    float HitPunchFOV = 4.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Camera", meta=(ClampMin="0", ForceUnits="s"))
    float HitPunchSeconds = .12f;
    /** Motion blur held while the character is dashing or lunging: the reference's background streak. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Camera", meta=(ClampMin="0", ClampMax="1"))
    float DashMotionBlur = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Camera", meta=(ClampMin="0", ForceUnits="s"))
    float DashMotionBlurSeconds = .2f;
    /** Spring arm pulled in over the same window. 0 leaves the arm alone. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Camera", meta=(ClampMin="0", ForceUnits="cm"))
    float DashArmPull = 0.f;

    /** One in-and-out FOV push on the frame a hit lands. Strength is 0..1. */
    UFUNCTION(BlueprintCallable, Category="Combat|Camera") void PlayCameraPunch(float Strength);
    /** Start (or restart) the dash blur and arm pull. */
    UFUNCTION(BlueprintCallable, Category="Combat|Camera") void BeginMotionStreak();

    /**
     * The light a landed hit throws: up on the frame of impact, then a fading pool on the ground.
     * A light rather than a particle, so it needs no art and still lifts the whole impact.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Hit Light", meta=(ClampMin="0"))
    float HitLightIntensity = 12000.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Hit Light", meta=(ClampMin="0", ForceUnits="cm"))
    float HitLightRadius = 420.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Hit Light", meta=(ClampMin="0", ForceUnits="s"))
    float HitLightSeconds = .35f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Hit Light")
    FLinearColor HitLightColour = FLinearColor(1.f, .72f, .35f);
    UFUNCTION(BlueprintCallable, Category="Combat|Hit Light") void FlashHitLight(FVector Location, float Strength);

    /** Reserved hook for weapon smears and impact VFX: fires once per landed melee hit. */
    UPROPERTY(BlueprintAssignable, Category="Combat") FVTGHitLandedSignature OnHitLanded;

    /** Marks whoever the next swing will go to. Drawn in C++, so it needs no widget asset. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Lock On") bool bShowLockOn = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Lock On")
    FLinearColor LockOnColour = FLinearColor(1.f, .15f, .15f, .9f);
    /** Box size as a fraction of the target's own height on screen. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Lock On", meta=(ClampMin="0.1", ClampMax="3"))
    float LockOnScale = .75f;
    /** Whoever the lock-on box is on right now; null when nothing is marked. */
    AActor *GetLockOnTarget() const { return LockOnTarget(); }

    // ---- attacks from off screen -------------------------------------------------------------
    //
    // An attack the camera is not pointing at is the one unfair thing a fight can do, and the
    // reference answers it the same way every time: a red diamond pinned to the edge of the screen
    // with an arrow in it, blinking, with rings converging on it. Measured off the clip at roughly
    // four blinks a second.

    /** Off removes the markers entirely. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Off Screen") bool bShowOffScreenWarning = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Off Screen")
    FLinearColor OffScreenWarningColour = FLinearColor(1.f, .1f, .12f, 1.f);
    /** Half-width of the diamond, in pixels before DPI scaling. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Off Screen") float OffScreenWarningSize = 34.f;
    /** How far in from the edge it sits, so the marker is never half off the screen itself. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Off Screen") float OffScreenWarningMargin = 60.f;
    /** Blinks a second. The reference measures out at about four. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Off Screen") float OffScreenWarningHz = 4.f;
    /**
     * How long a marker stays up after the attack that raised it is over. Without it the marker
     * vanishes on the frame the blow lands, which is the one frame you most need it: you look at
     * the edge of the screen because you were just hit, and by then there is nothing there.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Off Screen") float OffScreenWarningLinger = .6f;

    // ---- being hit -------------------------------------------------------------------------
    //
    // Sa had no reaction of her own: damage took health and nothing on screen said so. These are the
    // four things a hit owes the player, and they are deliberately short - a reaction that locks her
    // out for a second is a punishment, not feedback.
    //
    // The reference clips give no direct guidance here, because in neither of them is the player ever
    // hit; what they do show, on every impact, is a brief camera dent plus a flash rather than a long
    // freeze, so this does the same and leaves hit stop out.

    /** The spray at the contact point. Blank means no blood, everything else still happens. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Hit Reaction")
    TObjectPtr<UNiagaraSystem> HitBlood;
    /** How far up her body the spray sits. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Hit Reaction") float HitBloodHeight = 70.f;
    /** How much to blow the spray up by, so it reads at the distance the camera actually sits at. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Hit Reaction") float HitBloodScale = 2.5f;
    /**
     * The hit table, part 1: what each weight does to her. Tune here.
     *
     * Normal started as exactly what the Egg's ram did, Heavy as 1.6x that, Light as what gas did.
     * Knockback is in centimetres on the ground - the launch speed is solved against her own braking.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Hit Table") FVTGHitWeightRow HeavyHit;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Hit Table") FVTGHitWeightRow NormalHit;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Hit Table") FVTGHitWeightRow LightHit;
    /**
     * The hit table, part 2: which attack is which weight, by damage type. An entry covers every
     * subclass of its type. A type with no entry: Normal if it derives from UVTGImpactDamageType,
     * else Light. File every new attack on the player here.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Hit Table")
    TMap<TSubclassOf<class UDamageType>, EVTGHitWeight> HitWeights;

    /** The weight a damage type lands with: its own entry, else its nearest parent's, else the fallback. */
    UFUNCTION(BlueprintPure, Category="Combat|Hit Table") EVTGHitWeight ResolveHitWeight(TSubclassOf<class UDamageType> Type) const;
    /** The row for a weight. */
    UFUNCTION(BlueprintPure, Category="Combat|Hit Table") FVTGHitWeightRow GetHitRow(EVTGHitWeight Weight) const;

    /**
     * One reaction per window, however many times she is hit inside it. Without this a gas tick and
     * the impact that spawned it would restart the flinch on top of each other. A heavier hit
     * always gets through.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Hit Reaction") float HitReactionCooldown = .35f;
    /** True while that window is open. Unlike the dodge window, this one refuses damage outright. */
    UFUNCTION(BlueprintPure, Category="Combat|Hit Reaction") bool IsHitInvincible() const;
    /** Open it by hand, for a scripted hit or a move that deserves more mercy than its weight gives. */
    UFUNCTION(BlueprintCallable, Category="Combat|Hit Reaction") void OpenHitInvincibility(float Seconds);
    /** Chosen by where the hit came from, relative to the way she is facing. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Hit Reaction|Montages")
    TObjectPtr<class UAnimMontage> HitReactFront;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Hit Reaction|Montages")
    TObjectPtr<class UAnimMontage> HitReactBack;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Hit Reaction|Montages")
    TObjectPtr<class UAnimMontage> HitReactLeft;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Hit Reaction|Montages")
    TObjectPtr<class UAnimMontage> HitReactRight;
    /**
     * A heavy hit (重击) plays this whatever side it came from: she is turned to face the attacker
     * first, and knocked back away from it. Empty: heavy hits use the four above like the rest.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Hit Reaction|Montages")
    TObjectPtr<class UAnimMontage> HitReactHeavy;
    /** Off leaves the shove, the blood and the camera and skips the animation. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Hit Reaction|Montages") bool bPlayHitReactMontage = true;
    /**
     * The dazed screen a hit can leave: drained red-and-cyan colour, glowing lights, dark edges, out of focus, drifting. Played for the
     * hit-table row's Daze seconds (only Heavy has any by default). Preview: console VTG.PreviewHeavyHit.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Hit Reaction|Daze") FVTGHitDazeLook DazeLook;
    /** Play the dazed screen for Seconds, as a hit with that Daze would. For scripted moments too. */
    UFUNCTION(BlueprintCallable, Category="Combat|Hit Reaction|Daze") void PlayDaze(float Seconds);
    UFUNCTION(BlueprintPure, Category="Combat|Hit Reaction|Daze") bool IsDazed() const;
    /** Every reaction, with where it came from and how hard, for sound and anything else. */
    UPROPERTY(BlueprintAssignable, Category="Combat") FVTGHitTakenSignature OnHitTaken;

    /**
     * React to a hit of this weight from somewhere. Bound to the pawn's own damage event, so nothing
     * in her Blueprint has to call it - but it is callable, for scripted shoves that deal no damage.
     */
    UFUNCTION(BlueprintCallable, Category="Combat|Hit Reaction")
    void PlayHitReaction(FVector FromLocation, EVTGHitWeight Weight = EVTGHitWeight::Normal, float Damage = 0.f);

    /**
     * Shoved off a guard: no damage, no blood, no invincibility. Whatever she was doing stops, she slides Distance cm
     * away from FromLocation and cannot act for Stun seconds (the flinch is retimed to it). A real hit still gets
     * through during it. Called by an enemy's guard (UVTGPostureComponent, the row's Push Off).
     */
    UFUNCTION(BlueprintCallable, Category="Combat|Hit Reaction")
    void PlayShove(FVector FromLocation, float Distance, float Stun);

    /** True while she is still playing a hit reaction, which is what the attack director waits on. */
    UFUNCTION(BlueprintPure, Category="Combat|Hit Reaction") bool IsInHitStun() const;
    /**
     * Would a hit of this weight be shrugged off right now? Only a normal hit can be: when the montage
     * she is playing has VTG Interruptible windows and she is outside all of them.
     */
    UFUNCTION(BlueprintPure, Category="Combat|Hit Reaction") bool IsArmouredAgainst(EVTGHitWeight Weight) const;

    /**
     * Gate and pay out one perfect dodge: heal, slow motion, delegate. False means no reward, and the
     * caller must leave the normal dodge alone - the hit is already being denied by the i-frame window.
     *
     * At most one payout per i-frame window, so a multi-hit swing or a damage-over-time field that ticks
     * inside the same dodge cannot be farmed for health.
     */
    UFUNCTION(BlueprintCallable, Category="Combat|Perfect Dodge") bool TryPerfectDodge();
    /**
     * The follow-up reward: true once, for the first hit she lands within Window seconds of a paid
     * perfect dodge. Posture reads it (Project Settings -> Vertigo Combat -> Posture); consuming it is
     * what keeps a crowd caught by one swing from all taking the bonus.
     */
    UFUNCTION(BlueprintCallable, Category="Combat|Perfect Dodge") bool ConsumePerfectDodgeFollowUp(float Window);


    /**
     * Scripted forward motion for one attack: the reference closes distance with the swing itself
     * instead of walking into range and swinging on the spot.
     *
     * Driven here rather than by root motion because the attack graph puts the character in MOVE_None
     * for the duration, where the movement component - and anything built on it - does nothing.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Attack Motion", meta=(ClampMin="0", ForceUnits="cm"))
    float LungeDistance = 260.f;
    /** How long the push lasts. Short enough to land inside the swing's wind-up. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Attack Motion", meta=(ClampMin="0", ForceUnits="s"))
    float LungeDuration = .12f;
    /**
     * The streak she leaves while the lunge carries her: a DT_CombatStateCues row (a Niagara trail
     * whose Seconds stops it). It replaced the pose-copy afterimages, which drew her whole mesh again
     * per ghost. Empty handle: no trail.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Attack Motion", meta=(RowType="/Script/Vertigo.VTGStateCueRow"))
    FDataTableRowHandle LungeTrail;

    /**
     * What her punch sounds like when it lands, light (L1 L2 R1) and heavy (L3 R2, the finishers).
     * Loudness and pitch are not here: each of these is a Sound Cue in a Sound Class
     * (/Game/SFX/Combat/SCL_CombatHit_Light / _Heavy), and the class is the one knob for every hit
     * sound of that weight, enemies' included. DealPunchDmg plays whichever GetPunchHitSound picks.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Hit Sound")
    TSoftObjectPtr<USoundBase> PunchHitSound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/SFX/Combat/SC_SaPunchHit_Light.SC_SaPunchHit_Light")));
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Hit Sound")
    TSoftObjectPtr<USoundBase> PunchHitSoundHeavy = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/SFX/Combat/SC_SaPunchHit_Heavy.SC_SaPunchHit_Heavy")));

    /**
     * A heavy hit (a finisher) that lands shakes her camera once more, on top of the tiny shake every
     * landed hit already has. Empty class or 0: no extra shake.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Attack Feel")
    TSoftClassPtr<UCameraShakeBase> HeavyLandedShake = TSoftClassPtr<UCameraShakeBase>(FSoftObjectPath(
        TEXT("/Game/OtherMaterials/Vefects/Stylized_Galaxy_Shader/Demo/Shared/Cam/Sudden_Cam_Shake_Slight.Sudden_Cam_Shake_Slight_C")));
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Attack Feel", meta=(ClampMin="0"))
    float HeavyLandedShakeScale = .25f;
    /** Never close past this distance from the target, so the lunge stops at arm's length. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Attack Motion", meta=(ClampMin="0", ForceUnits="cm"))
    float LungeStopDistance = 160.f;
    /** Beyond this the target is out of reach and the attack stays on the spot. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Attack Motion", meta=(ClampMin="0", ForceUnits="cm"))
    float LungeMaxTargetDistance = 700.f;

    /** Push the owner at whatever it is attacking. A null target lunges straight forward. */
    UFUNCTION(BlueprintCallable, Category="Combat|Attack Motion") void StartAttackLunge(AActor *Target);
    UFUNCTION(BlueprintCallable, Category="Combat|Attack Motion") void CancelAttackLunge();
    void RefreshBrassKnuckles();
    UPROPERTY(EditAnywhere, Category = "HUD") TObjectPtr<UTexture2D> HeartFull;
    UPROPERTY(EditAnywhere, Category = "HUD") TObjectPtr<UTexture2D> HeartEmpty;
    UPROPERTY(EditAnywhere, Category = "HUD") TObjectPtr<UTexture2D> HeartHurt;
    /** The rusted form of a heart, for the ones RAW has shut. Defaults to UI_SaHealth_Rust. */
    UPROPERTY(EditAnywhere, Category = "HUD") TObjectPtr<UTexture2D> HeartRusty;
    /** The pump drawn at the left end of the charge bar. Defaults to CombatUI_AuxPump. */
    UPROPERTY(EditAnywhere, Category = "HUD") TObjectPtr<UTexture2D> AuxPumpIcon;
    /** The metal rim of the charge bar. Clear it for a plain dark track. */
    UPROPERTY(EditAnywhere, Category = "HUD") TObjectPtr<UMaterialInterface> AuxPumpTrim;
    /** The water light over the blue of the charge bar. Clear it for flat blue. */
    UPROPERTY(EditAnywhere, Category = "HUD") TObjectPtr<UMaterialInterface> AuxPumpCaustic;
    /** How long the name "AuxPump" stays under the bar the first time the bar shows in a fight, before it fades. 0: never shown. */
    UPROPERTY(EditAnywhere, Category = "HUD", meta = (ClampMin = "0", ForceUnits = "s")) float AuxPumpNameSeconds = 2.5f;
    /** Full-screen picture flashed when she is hit (fades out with the hit flash). Empty: a plain red flash. */
    UPROPERTY(EditAnywhere, Category = "HUD") TSoftObjectPtr<UTexture2D> HitOverlay =
        TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/Blueprints/Widget/Texture/InjuredOverlay.InjuredOverlay")));
    /** How opaque the HitOverlay picture is at the instant of the hit (0-1); it then fades out over the same time as before. */
    UPROPERTY(EditAnywhere, Category = "HUD", meta = (ClampMin = "0", ClampMax = "1")) float HitOverlayOpacity = .35f;
    UPROPERTY(EditAnywhere, Category = "HUD") TSubclassOf<UVTGPlayerHearts> ActionHUDClass;
    /** Below the default viewport layer used by Narrative HUD. */
    UPROPERTY(EditAnywhere, Category = "HUD") int32 ActionHUDZOrder = -10;

    // ---------------------------------------------------------------------------------------------
    //  Drug state: RAW rusts two hearts shut, LEASHED gives them back.
    //
    //  Whether she took her pill this morning is a Blueprint bool on the GameInstance, set by the
    //  waking-up scene. Nothing here owns it or writes it - this reads it and makes her body match.
    // ---------------------------------------------------------------------------------------------

    /**
     * How many of the eight hearts RAW rusts shut. 0 turns the penalty off without touching anything
     * else; the rest of the drug state keeps working.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Drug State", meta = (ClampMin = "0", ClampMax = "7"))
    int32 RawRustyHearts = 2;
    /** Off: RAW costs nothing. Here so the penalty can be taken out for a playtest without a rebuild. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Drug State")
    bool bRawHealthPenalty = true;
    /** The GameInstance Blueprint bool that says she is medicated. Missing on the GameInstance: medicated. */
    UPROPERTY(EditAnywhere, Category = "Combat|Drug State")
    FName LeashedFlagName = TEXT("Leashed?");

    /** True when she took her pill, and true whenever the question cannot be asked (see LeashedFlagName). */
    UFUNCTION(BlueprintPure, Category = "Combat|Drug State") bool IsLeashed() const;
    /**
     * The testing override from VTG.DrugOverride: 0 = forced RAW, 1 = forced LEASHED, -1 = none.
     * Always -1 in shipping builds. While it is set, IsLeashed answers with it and ignores Leashed?.
     */
    UFUNCTION(BlueprintPure, Category = "Combat|Drug State") static int32 GetDrugOverride();
    /** Hearts rusted shut right now: RawRustyHearts in RAW, 0 medicated or with the penalty off. */
    UFUNCTION(BlueprintPure, Category = "Combat|Drug State") int32 GetRustyHeartCount() const;
    /** MaxHealth_Normal as her Blueprint authored it, before any rusting. */
    UFUNCTION(BlueprintPure, Category = "Combat|Drug State") float GetBaseMaxHealth() const;
    /** What she can actually hold now: the base less the rusted hearts' share of it. */
    UFUNCTION(BlueprintPure, Category = "Combat|Drug State") float GetEffectiveMaxHealth() const;
    /**
     * Make her body match the drug state: lower MaxHealth_Normal and bring health under it.
     *
     * Idempotent and safe to call at any time - the tick calls it the moment Leashed? changes, so
     * the waking-up scene, a loaded save and a fresh level all arrive through the same door and
     * none of them has to know this exists.
     */
    UFUNCTION(BlueprintCallable, Category = "Combat|Drug State") void ApplyDrugState();

  protected:
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction *Fn) override;
    virtual void BeginPlay() override;
    virtual void EndPlay(EEndPlayReason::Type Reason) override;

  private:
    friend struct FVTGActionHUDRegression;
    friend struct FVTGHUDUnificationRegression;
    UFUNCTION() void HandleOwnerDamaged(AActor *Damaged, float Damage, const class UDamageType *Type,
                                        class AController *By, AActor *Causer);
    /** World time, kept as the double the world clock is: a float rounded up past "now" reads as still stunned. */
    double LastHitReactionAt = -1000.;
    /** The weight and stun of the reaction LastHitReactionAt belongs to. */
    EVTGHitWeight LastHitWeight = EVTGHitWeight::Light;
    float LastHitStun = 0.f;
    /** Whichever arm pull the current camera streak belongs to: a dash's, or a hit's. */
    float ActiveArmPull = 0.f;
    /** True while this component, rather than her Blueprint, is deciding the camera distance and offset. */
    bool bHoldingCombatCamera = false;
    /** The first frame with an arm has been seen (and, at peace, started on the StoryMode offset). */
    bool bCombatCameraStarted = false;
    /** InCombat as of the last frame, and the arm length that frame ended on - to blend across a flip. */
    bool bCameraWasInFight = false;
    float LastArmLength = -1.f;
    /** When the mercy window closes, in world seconds. Negative means closed. */
    mutable float HitInvincibleUntil = -1.f;
    /** True only while this component is the one holding her damage gate shut. */
    mutable bool bHoldingDamageGate = false;
    /** Attacker -> world time its marker may come down, so it outlives the attack by the linger. */
    TMap<TWeakObjectPtr<AActor>, float> EdgeWarningUntil;
    /** Solve the launch speed that skids about Distance centimetres with this character's braking. */
    float SpeedForKnockback(const class ACharacter *Character, float Distance) const;
    /** The shove the last reaction asked for; the engine applies it on the next move. */
    FVector LastHitShove = FVector::ZeroVector;

    friend struct FVTGCombatStage1Regression;
    friend struct FVTGDrugStateRegression;
    UPROPERTY(Transient) TObjectPtr<UVTGPlayerHearts> Hearts;
    float LastHealth = -1;
    /**
     * MaxHealth_Normal as her Blueprint authored it, captured before anything here rewrote it.
     *
     * Read fresh each time instead, and the penalty would compound: 100 becomes 75, and the next
     * RAW morning would take a quarter off the 75. Negative means not captured yet.
     */
    float BaseMaxHealth = -1.f;
    /** Leashed? as of the last frame, or INDEX_NONE before the first read, which forces one apply. */
    int32 LastLeashed = INDEX_NONE;
    /** Re-apply on a change of Leashed?, clamp health every frame either way. */
    void UpdateDrugState();
    /** Health down to GetEffectiveMaxHealth() when something put it above. */
    void ClampHealthToMax();

    /** Charge held right now. Transient and unsaved on purpose - see the AuxPump block above. */
    float AuxPumpCharge = 0.f;
    bool bLeaking = false;
    /**
     * Seconds the pump has been leaking, counted on this component's own tick.
     *
     * Counted rather than read off the world clock so the grace and the drain run on the same clock:
     * her tick is the one that slows in a hit stop and keeps pace in the perfect dodge's slow motion,
     * and a grace on the world clock would quietly disagree with the drain in both.
     */
    float LeakageAge = 0.f;
    /** True while a discharge is resolving, so nothing it sets off can charge or spend the pump again. */
    bool bDischarging = false;
    /** One arc per dodge window, like one perfect dodge per window. Re-armed when a window opens. */
    bool bArcPaid = false;
    /** Shock each target once: the burst's resolution, split from the search so it can be tested. */
    int32 ResolveDischarge(const TArray<AActor *> &Targets);
    /** Posture, then health if any - what both the burst and the arc do to one enemy. Cues are the caller's. */
    void ShockTarget(AActor *Target, float Posture, float Damage);
    /** A blow was dodged while leaking: sting whoever threw it, once for this dodge. */
    void TryLeakageArc(AActor *Causer, EVTGHitWeight Weight);
    /** Where the arc's spark lands on Target: its capsule's side facing her, at her centre's height. */
    FVector ArcSparkPoint(const AActor *Target) const;
    /** One tutorial-worthy first time per component, which is per level and per load. */
    bool bLeakedThisSession = false;
    /** The attack instance the last charge was paid for, so two damage windows pay once. */
    int32 LastChargedAttackInstance = INDEX_NONE;
    /**
     * Charge one landed attack, identified by the montage instance it came from.
     *
     * Split from NoteAttackLanded so the rule can be tested with instance ids rather than with a
     * character mid-swing. INDEX_NONE means nobody is tracking the attack, and two of those cannot
     * be told apart - they each pay, which is the safe way round for something driven by real hits.
     */
    void ChargeForAttack(int32 AttackInstance, bool bHeavy);
    /** The leakage cue's sound and effect while it runs, handed back by PlayStateCueKept. */
    TArray<TWeakObjectPtr<USceneComponent>> LeakageKept;
    /** InCombat as of the last frame, so the end of a fight can empty the pump exactly once. */
    bool bAuxPumpWasInCombat = false;
    /** Seconds the charge bar has been on screen this fight. */
    float AuxPumpNameAge = 0.f;
    /** Drain while leaking, and empty the pump when the fight or the life it belongs to ends. */
    void UpdateAuxPump(float Dt);
    void BeginLeakage();
    /** Spent: it was discharged, and OnElectricalDischarge speaks for it. Otherwise it was lost. */
    void EndLeakage(bool bSpent);
    bool bStoryCombatLocked = false;
    TMap<FName, bool> StoryLockPreviousFlags;
    /**
     * What was in her hands when the lock started, put back when it lets go. INDEX_NONE = nothing to
     * put back. The lock holsters the weapon for the cutscene; without this it would be gone for
     * good, and a hammer she picked up this level would silently become fists at the first cutscene.
     */
    int32 StoryLockPreviousWeapon = INDEX_NONE;
    void EnforceStoryCombatLock();
    /** Heal through the Blueprint's own item heal where it exists, so clamping stays in one place. */
    float HealForPerfectDodge();
    void StartPerfectDodgeSlowMotion();
    void EndPerfectDodgeSlowMotion();
    /** World seconds the current i-frame window opened at; negative when no window is open. */
    float DodgeWindowOpenTime = -1.f;
    bool bPerfectDodgePaid = false;
    /** World seconds of the last paid perfect dodge whose follow-up is still unspent; negative = none. */
    double PerfectDodgeFollowUpFrom = -1.0;
    /** What this component set the pawn's dilation to, so a hit stop that took over is not stomped. */
    float SlowMoPlayerDilation = 0.f;
    FTimerHandle SlowMoTimer;
    /** Runs before the HUD half of the tick, so it works with no player controller (and in tests). */
    void UpdateAttackLunge(float DeltaTime);
    void UpdateCombatCamera(float DeltaTime);
    /** A hit she swung through: health is already gone, this is only the blood and the nudge. */
    void PlayArmouredHit(FVector FromLocation, EVTGHitWeight Weight, float Damage);
    /** Hold (or give back) her controller's move-input lock for a stun that has bLockMovement. */
    void HoldMovementLock(float Seconds);
    void UpdateMovementLock();
    /** The controller this component told to ignore move input, and until when. Counted, so given back exactly once. */
    TWeakObjectPtr<class AController> MoveLockedController;
    double MoveLockUntil = -1.0;
    /** Hold the combat camera at the distance the Vertigo menu asked for, or give it back. */
    void ApplyCombatCameraDistance(float DeltaTime);
    /** Whichever camera the pawn is currently looking through; null during a cinematic view target. */
    class UCameraComponent *ActiveCamera() const;
    void SetMeshOverlay(UMaterialInterface *Material);
    void ClearPerfectDodgeOverlay();
    /** The camera modifier PlayDaze added to her camera manager, kept to restart it. */
    TWeakObjectPtr<class UVTGHitDazeModifier> DazeModifier;
    float PunchElapsed = -1.f, PunchStrength = 0.f, PunchBaseFOV = 0.f;
    float StreakElapsed = -1.f, StreakPreviousBlur = 0.f, StreakBaseArm = 0.f;
    bool bStreakOverrodeBlur = false;
    void UpdateLockOn(class APlayerController *Controller);
    /** Work out an edge marker for every attacker the camera is not showing. */
    void UpdateOffScreenWarnings(class APlayerController *Controller);
    /**
     * Where one marker goes, split out from the projection so it can be checked without a viewport.
     * Projected is in pixels and may be anywhere, including behind the camera.
     */
    static bool PinToEdge(FVector2D Projected, bool bProjected, FVector2D Screen, float Margin, float Scale,
                          float Pulse, FVTGEdgeWarning &Out);
    /** Null when there is nothing to mark: out of combat, no target, or the target is already dead. */
    AActor *LockOnTarget() const;
    /** Screen maths kept apart from the projection so it can be checked without a viewport. */
    void SetLockOnBox(FVector2D CentrePixels, float PixelsPerMetre, float HeightCm, float ViewportScale);
    FVector2D LockOnCentre = FVector2D::ZeroVector;
    float LockOnSize = 0.f;
    void UpdateHitLights(float DeltaTime);
    UPROPERTY(Transient) TArray<TObjectPtr<class UPointLightComponent>> HitLights;
    /** The perfect-dodge and lunge cue assets, loaded at BeginPlay so the first payout does not hitch. */
    UPROPERTY(Transient) TArray<TObjectPtr<UObject>> LoadedDodgeCues;
    TArray<float> HitLightAge;
    TArray<float> HitLightStrength;
    TWeakObjectPtr<class UCameraComponent> PunchCamera;
    TWeakObjectPtr<class USpringArmComponent> StreakArm;
    FTimerHandle OverlayTimer;
    float LungeElapsed = -1.f;
    FVector LungeDirection = FVector::ZeroVector;
    float LungeRemaining = 0.f;
};
