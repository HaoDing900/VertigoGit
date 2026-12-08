#pragma once

#include "Animation/AnimNotifies/AnimNotify.h" // FBranchingPointNotifyPayload
#include "Combat/VTGCombatTypes.h"
#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "VTGCombatComponent.generated.h"

class UAnimInstance;
class UAnimMontage;
class UInputAction;
class UInputComponent;
class USceneComponent;
class UVTGComboTree;
struct FAnimMontageInstance;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FVTGCombatActionSignature, EVTGCombatAction, Action, FName, Move);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FVTGCombatActionEndSignature, EVTGCombatAction, Action, EVTGActionEnd, Reason);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FVTGWeaponSignature, uint8, Weapon);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FVTGChargeSignature, EVTGChargePhase, From, EVTGChargePhase, To);

/**
 * The one owner of melee control: which attack plays next, when an attack or dodge may take over,
 * the one-slot input buffer, and handing the character back to movement.
 *
 * Everything else stays where it was. The Blueprint keeps deciding WHETHER a button is a punch at all
 * (gun or fist, its own gates and dialogue) and keeps doing what a hit does (DealPunchDmg); the
 * presentation component keeps the feel (lunge, camera, hit reactions). This component only answers
 * "what plays now", and reads every timing off the montage that is playing.
 *
 *   Input  ── RequestAction ──►  not busy?           → start now
 *                                 its window open?    → take over now (cancel)
 *                                 Buffer open?        → keep it (one slot, newest wins)
 *                                 otherwise           → drop it
 *   Tick   ── buffered + its window opened  → start it
 *          ── Move window open + stick held → stop the move, hand back to locomotion
 *
 * Busy means: playing a hit reaction, or the active montage is an authored action (it is in a combo
 * tree or carries any VTG Action Window). Any other montage - a walk-stop, an idle fidget - is not
 * a reason to refuse an attack.
 */
UCLASS(ClassGroup = (Vertigo), meta = (BlueprintSpawnableComponent))
class VERTIGO_API UVTGCombatComponent : public UActorComponent
{
    GENERATED_BODY()

  public:
    UVTGCombatComponent();

    /** The single input entry point: attacks and dodges both come through here. */
    UFUNCTION(BlueprintCallable, Category = "Combat")
    EVTGActionResult RequestAction(EVTGCombatAction Action);

    /** Is this permission open on the montage playing right now? */
    UFUNCTION(BlueprintPure, Category = "Combat")
    bool IsWindowOpen(EVTGActionWindow Window) const;

    /**
     * Forced interrupt from outside (death, cutscene, story lock): clears the buffer and lets go of
     * the current move. Hit reactions do not need to call this - a montage that replaces ours is
     * noticed on its own.
     */
    UFUNCTION(BlueprintCallable, Category = "Combat")
    void Interrupt(bool bStopMontage = true);

    UFUNCTION(BlueprintPure, Category = "Combat")
    EVTGCombatAction GetCurrentAction() const { return Current.Action; }

    /** Combo tree Id of the attack playing ("L02"), None when not attacking. The LOGICAL move: an override may play another montage. */
    UFUNCTION(BlueprintPure, Category = "Combat")
    FName GetCurrentMove() const { return Current.Move; }
    /** The montage actually playing for the current action. */
    UFUNCTION(BlueprintPure, Category = "Combat")
    UAnimMontage* GetCurrentMontage() const { return Current.Montage.Get(); }
    /** The presses of the current chain, from its start: "LRL". Empty outside a chain. */
    UFUNCTION(BlueprintPure, Category = "Combat")
    FString GetChainInputs() const { return ChainInputs; }

    /**
     * Damage of the attack playing: its montage's attack type, times the repetition decay. What the
     * Blueprint's DealPunchDmg applies - the chain position no longer decides it.
     */
    UFUNCTION(BlueprintPure, Category = "Combat")
    float GetAttackDamage() const { return CurrentDamage; }
    /** Hit stop of the attack playing, same rule as GetAttackDamage. */
    UFUNCTION(BlueprintPure, Category = "Combat")
    float GetAttackHitStop() const { return CurrentHitStop; }
    /** Posture damage of the attack playing, same rule as GetAttackDamage. Enemies read it through UVTGPostureComponent. */
    UFUNCTION(BlueprintPure, Category = "Combat")
    float GetAttackPosture() const { return CurrentPosture; }
    /**
     * How far the attack playing reaches, in cm: its attack type's Radius. 0 means the type has none,
     * and the Blueprint's hit search keeps its own radius - so a weapon nobody has tuned reaches
     * exactly as far as it always did.
     */
    UFUNCTION(BlueprintPure, Category = "Combat")
    float GetAttackRadius() const { return CurrentRadius; }
    /** Which lap of a repeating pattern the attack playing is in (1 = not repeating), and its reward scale. */
    UFUNCTION(BlueprintPure, Category = "Combat")
    int32 GetCurrentLap() const { return CurrentLap; }
    UFUNCTION(BlueprintPure, Category = "Combat")
    float GetRepetitionScale() const { return CurrentScale; }
    /**
     * Does the attack playing land as a Heavy hit? True for its button's finisher - the move the
     * combo tree lets nothing of the same button follow. What enemies are told when they ask how
     * hard they were hit (the Boss AI Toolkit's GetStaggerInfo), and so what may break an ability.
     */
    UFUNCTION(BlueprintPure, Category = "Combat")
    bool IsHeavyHit() const;
    /**
     * Where the attack playing strikes from: the striking joint its montage's Hit VFX bar names (a fist,
     * a foot), else the character. The Blueprint centres its hit search here.
     */
    UFUNCTION(BlueprintPure, Category = "Combat")
    FVector GetAttackCenter() const;

    UFUNCTION(BlueprintPure, Category = "Combat")
    EVTGCombatAction GetBufferedAction() const { return Buffered; }
    /**
     * The montage instance the attack playing belongs to, or INDEX_NONE between attacks.
     *
     * A key for "this one swing": a montage may carry more than one Notify_Damage and every one of
     * them reaches DealPunchDmg, so anything that must pay out once per attack rather than once per
     * damage window dedupes on this. A replay of the same asset gets a new id.
     */
    UFUNCTION(BlueprintPure, Category = "Combat")
    int32 GetAttackInstanceId() const { return Current.Instance; }

    // ---- holding LMB -------------------------------------------------------------------------

    /** Where the held LMB is right now. Rules: the tree's Charge settings, Docs/Combat/Charge.zh-CN.md. */
    UFUNCTION(BlueprintPure, Category = "Combat|Charge")
    EVTGChargePhase GetChargePhase() const { return ChargePhase; }
    /** Hold time counted so far, seconds (stops counting while it may not, resets when the charge is lost). */
    UFUNCTION(BlueprintPure, Category = "Combat|Charge")
    float GetChargeSeconds() const { return ChargeSeconds; }
    /** 0 until the hold becomes a charge, then up to 1 at Ready. For a meter, if anybody wants one. */
    UFUNCTION(BlueprintPure, Category = "Combat|Charge")
    float GetChargeProgress() const;
    /** Is the attack playing the charge move - its wind-up while held, or the strike after letting go? */
    UFUNCTION(BlueprintPure, Category = "Combat|Charge")
    bool IsChargeAttack() const { return Current.Action == EVTGCombatAction::AttackCharge; }
    /** Is she in the charge move's wind-up with LMB still down (frozen on its VTG Charge Hold once she gets there)? */
    UFUNCTION(BlueprintPure, Category = "Combat|Charge")
    bool IsChargePosing() const { return bChargePosing; }
    /** The charge move's montage reached its VTG Charge Hold marker: freeze there if the button is still down. */
    void ReachChargeHold(int32 MontageInstanceID);

    /**
     * The re-dodge lock: true from the start of a dodge until it reaches its own Dodge bar.
     *
     * Measured from when the dodge started, not from what is playing now, so cancelling a dodge into
     * movement or an attack does not shorten it - otherwise dodge -> walk -> dodge chains i-frames
     * end to end. Attacks are not affected. Drag the start of the Dodge bar on the dodge montage to tune.
     */
    UFUNCTION(BlueprintPure, Category = "Combat")
    bool IsDodgeLocked() const;

    /** The tree for the weapon in hand: WeaponTrees[weapon] if there is one, else DefaultTree. */
    UFUNCTION(BlueprintPure, Category = "Combat")
    UVTGComboTree* GetActiveTree() const;

    // ---- the weapon in hand ------------------------------------------------------------------
    //
    // Two different facts, so two different places to keep them:
    //
    //   CurrentMeleeWeapon (Blueprint)  what is in her hands right now. The story lock sets it to
    //                                   the unarmed entry for a cutscene and never puts the weapon
    //                                   back, so it cannot also mean "she has one".
    //   OwnedWeaponsVariable (Blueprint) what she picked up in this level, one bit per E_MeleeType
    //                                   value. The unarmed entry is always owned. Equipping a weapon
    //                                   grants it, so a pickup only has to equip - there is nothing
    //                                   to wire and no second way to get a weapon.
    //
    // Weapons belong to the level: entering a map fresh clears both (AVTGLevelManagerBase), while
    // loading a save restores them like any other saved variable.

    /**
     * The switch button: equip the next weapon owned, wrapping round. Nothing is owned but her fists
     * (or the gate below refuses) and it does nothing at all - no montage, no sound, and the chain
     * she is in is left alone.
     *
     * During an attack it waits for that attack's Attack bar - the moment another attack could have
     * taken over - and then hands the move back to movement, exactly as pushing the stick does. So
     * switching can never cut a hit short, and never skips a recovery that an attack could not skip.
     */
    UFUNCTION(BlueprintCallable, Category = "Combat|Weapon")
    EVTGActionResult RequestWeaponCycle();

    /** The E_MeleeType value in hand (0 = fists). */
    UFUNCTION(BlueprintPure, Category = "Combat|Weapon")
    uint8 GetEquippedWeapon() const;
    /** Every E_MeleeType value she owns right now, lowest first; always contains 0. */
    UFUNCTION(BlueprintPure, Category = "Combat|Weapon")
    TArray<uint8> GetOwnedWeapons() const;
    UFUNCTION(BlueprintPure, Category = "Combat|Weapon")
    bool IsWeaponOwned(uint8 Weapon) const;
    /** Remember this weapon as owned. Equipping one already does this; a pickup needs nothing else. */
    UFUNCTION(BlueprintCallable, Category = "Combat|Weapon")
    void GrantWeapon(uint8 Weapon);
    /** Fists only, nothing owned: what entering a level fresh does. Never called on a load. */
    UFUNCTION(BlueprintCallable, Category = "Combat|Weapon")
    void ResetLoadout();
    /** Run the owner's own equipment event (EquipFunction) for this E_MeleeType value. */
    static bool EquipWeapon(AActor* Owner, int64 Weapon);

    // ---- config ------------------------------------------------------------------------------

    /** Combo tree when nothing more specific matches - empty hands. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Combo")
    TObjectPtr<UVTGComboTree> DefaultTree;

    /**
     * Per melee weapon, keyed by the display name of the owner's CurrentMeleeWeapon (E_MeleeType):
     * "SmolHammer" -> the hammer tree. A new weapon is a new enum entry plus a row here.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Combo")
    TMap<FName, TObjectPtr<UVTGComboTree>> WeaponTrees;

    /** The right-button attack. Bound by this component directly; the left button comes via Punch. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Input")
    TObjectPtr<UInputAction> RightAttackAction;

    /**
     * LMB (IA_Fire), read every frame to know whether it is still held. Its press still goes to the
     * Blueprint's Punch exactly as before; this component only watches how long it stays down.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Input")
    TObjectPtr<UInputAction> ChargeAction;

    /** The weapon switch button (E). Bound by this component, like the right button. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Input")
    TObjectPtr<UInputAction> SwitchWeaponAction;

    /** Read for Move Cancel, so the stick counts even while the Blueprint ignores movement in a swing. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Input")
    TObjectPtr<UInputAction> MoveAction;

    /** How far the stick has to be pushed before it cancels a recovery into movement. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Input", meta = (ClampMin = "0", ClampMax = "1"))
    float MoveCancelDeadzone = .3f;

    /** Blend out of the move when movement takes over. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Input", meta = (ClampMin = "0", ForceUnits = "s"))
    float MoveCancelBlendOut = .15f;

    /** Log every request and its result. Filter the output log with "VTGCombo". */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Debug")
    bool bDebugLog = false;

    /**
     * Every dodge montage starts this far in, in montage seconds (the montage editor's timeline), so the
     * first frames of the animation are skipped. The assets are not touched: their notifies stay where they
     * are, and a one-off notify that falls in the skipped part (the cloth sound) still plays. 0 = from the start.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Dodge", meta = (ClampMin = "0", ForceUnits = "s"))
    float DodgeStartTime = .02f;

    // ---- Blueprint bridge: the character's own functions this component drives by name -------

    /** Plays a dodge, with the Blueprint's own direction choice and gates. */
    UPROPERTY(EditDefaultsOnly, Category = "Combat|Blueprint Bridge")
    FName DodgeFunction = TEXT("DodgeSystem");

    /** Applies one hit; called when the attack montage's damage notify window opens. */
    UPROPERTY(EditDefaultsOnly, Category = "Combat|Blueprint Bridge")
    FName DamageFunction = TEXT("DealPunchDmg");

    /** Picks the target to face; its object output (or CurrentTarget) is the one the swing turns to. */
    UPROPERTY(EditDefaultsOnly, Category = "Combat|Blueprint Bridge")
    FName TargetFunction = TEXT("FindNearestEnemy");

    /** Run when an attack chain ends (not when it moves on to its next move), so the Blueprint's own flags come down. */
    UPROPERTY(EditDefaultsOnly, Category = "Combat|Blueprint Bridge")
    FName ChainEndFunction = TEXT("ResetCombo");

    /** Equips an E_MeleeType value: shows the mesh, picks the locomotion set, raises the owner's own flags. */
    UPROPERTY(EditDefaultsOnly, Category = "Combat|Blueprint Bridge")
    FName EquipFunction = TEXT("EquipMeleeWeapon");

    /** The owner's byte/enum variable holding what is in her hands. */
    UPROPERTY(EditDefaultsOnly, Category = "Combat|Blueprint Bridge")
    FName WeaponVariable = TEXT("CurrentMeleeWeapon");

    /** The owner's integer variable holding one bit per owned E_MeleeType value. Tick SaveGame on it. */
    UPROPERTY(EditDefaultsOnly, Category = "Combat|Blueprint Bridge")
    FName OwnedWeaponsVariable = TEXT("OwnedMeleeMask");

    // ---- events ------------------------------------------------------------------------------

    UPROPERTY(BlueprintAssignable, Category = "Combat")
    FVTGCombatActionSignature OnActionStarted;

    UPROPERTY(BlueprintAssignable, Category = "Combat")
    FVTGCombatActionSignature OnActionBuffered;

    UPROPERTY(BlueprintAssignable, Category = "Combat")
    FVTGCombatActionEndSignature OnActionEnded;

    /** The held LMB moved between phases: None -> Holding -> Charging -> Ready, or back to None however it ended. */
    UPROPERTY(BlueprintAssignable, Category = "Combat|Charge")
    FVTGChargeSignature OnChargePhaseChanged;

    /** The weapon in hand changed, however it changed (switch, pickup, story lock, load). For the HUD. */
    UPROPERTY(BlueprintAssignable, Category = "Combat|Weapon")
    FVTGWeaponSignature OnWeaponChanged;

    /**
     * The player pressed the switch button and this weapon is about to replace what she holds.
     *
     * Only the switch button fires it - a pickup, the story lock holstering for a cutscene, a load
     * and a level reset all reach OnWeaponChanged with no warning at all. So this event is also the
     * answer to "did the player ask for this?", which is the one thing a swap animation needs to know
     * and the one thing a list of causes would keep getting wrong as new causes appear.
     */
    UPROPERTY(BlueprintAssignable, Category = "Combat|Weapon")
    FVTGWeaponSignature OnWeaponWillChange;

    /**
     * How long the switch waits between OnWeaponWillChange and actually equipping, so something can
     * play the old weapon away first. Runtime only, set by whoever animates the swap (the weapon
     * dissolve component); 0 means the swap is instant, which is what it is with nothing listening.
     *
     * The wait is abandoned, not completed, if anything takes the move away while it runs: a cutscene,
     * a death, a level reset. She keeps the weapon she had rather than finishing a switch nobody can
     * see any more.
     */
    UPROPERTY(Transient, BlueprintReadWrite, Category = "Combat|Weapon", meta = (ClampMin = "0", ForceUnits = "s"))
    float WeaponSwitchDelay = 0.f;

    /** A switch has been announced and is waiting out WeaponSwitchDelay. */
    UFUNCTION(BlueprintPure, Category = "Combat|Weapon")
    bool IsWeaponSwitchPending() const { return PendingWeapon != INDEX_NONE; }

  protected:
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

  private:
    friend struct FVTGComboRegression;

    /** What currently owns the character. Instance is the montage instance id, so a replay of the same asset is not confused with this one. */
    struct FActive
    {
        EVTGCombatAction Action = EVTGCombatAction::None;
        FName Move;
        int32 Depth = 0;
        TWeakObjectPtr<UAnimMontage> Montage;
        int32 Instance = INDEX_NONE;
    };
    FActive Current;
    EVTGCombatAction Buffered = EVTGCombatAction::None;
    /** When the buffered press came in, for the tree's optional BufferSeconds. */
    double BufferedAt = 0.;
    /** The presses of the chain playing, from its start ("LRL"); cleared whenever the chain ends. */
    FString ChainInputs;
    float CurrentDamage = 0.f;
    float CurrentHitStop = 0.f;
    float CurrentPosture = 0.f;
    float CurrentRadius = 0.f;
    int32 CurrentLap = 1;
    float CurrentScale = 1.f;
    /** World time the last dodge reaches its Dodge bar; set when a dodge starts, never shortened. */
    double DodgeLockedUntil = -1.;

    // The held LMB. One counter and the phase read off it; nothing else to keep in step.
    EVTGChargePhase ChargePhase = EVTGChargePhase::None;
    float ChargeSeconds = 0.f;
    /** The tree the charge is counting for: another weapon in hand is another charge. */
    TWeakObjectPtr<const UVTGComboTree> ChargeTree;
    /** The loop cue's sound and effect, stopped the moment the charge ends. */
    TArray<TWeakObjectPtr<USceneComponent>> ChargeLoop;
    /** Tests hold the button through this instead of a real player input. */
    TOptional<bool> ChargeHeldOverride;
    /**
     * The charge move is playing as the wind-up of a hold that is still going: it freezes on its
     * VTG Charge Hold; its own Attack and Dodge bars let a kick or a dodge take it over. Cleared the moment the
     * button comes up (the strike then plays on as an ordinary attack) or the charge is lost.
     */
    bool bChargePosing = false;

    /**
     * A switch press that arrived while an attack still owned the character, waiting for its Attack
     * bar. Deliberately NOT the buffer slot: the buffer holds one press and the newest wins, so a
     * switch sharing it would eat the attack queued behind it (and the other way round).
     */
    bool bSwitchPending = false;
    /** The weapon seen last frame, so a change from anywhere grants it and reaches the HUD once. */
    int32 SeenWeapon = INDEX_NONE;
    /** The weapon announced by OnWeaponWillChange and not equipped yet; INDEX_NONE when none is. */
    int32 PendingWeapon = INDEX_NONE;
    FTimerHandle SwitchTimer;

    TWeakObjectPtr<UAnimInstance> BoundAnim;
    TWeakObjectPtr<UInputComponent> BoundInput;
    uint32 RightBinding = 0;
    uint32 SwitchBinding = 0;

    EVTGActionResult Execute(EVTGCombatAction Action);
    /** Count the held LMB on, move its phase, and ask for the Charge move when a Ready hold is let go. */
    void TickCharge(float DeltaTime);
    bool IsChargeHeld() const;
    /** The charge is over - let go, lost, or spent: back to None, loop cue stopped. Never asks for anything. */
    void EndCharge();
    void SetChargePhase(EVTGChargePhase Phase);
    /** Start the charge move as the wind-up of the hold, when it may take over now. */
    void TryStartChargePose();
    /** Let go with a full charge while posing: on from the frozen frame into the strike. */
    void LetGoChargePose();
    /** The wind-up is abandoned (let go early, or the charge was lost): stop it, if it is still ours. */
    void CancelChargePose();
    /** bLunge: the step towards the target an attack takes as it starts. A charge's wind-up takes it when it is let go. */
    EVTGActionResult StartAttack(EVTGAttackInput Input, bool bLunge = true);
    /** What this button would play now: the chain's next step, or an opener from idle. False = nothing (the press does not take over). */
    bool ResolveAttack(EVTGAttackInput Input, struct FVTGComboStep& Out, FString& OutInputs) const;
    EVTGActionResult StartDodge();
    /** Jump a dodge that just started to DodgeStartTime, playing any one-off notify it jumps over. Returns the montage seconds skipped. */
    float SkipDodgeStart(struct FAnimMontageInstance& Instance);
    /**
     * Stop owning the current action. Interrupted also forgets the buffered press. bChainContinues is
     * set only when the next attack of the same chain is about to start.
     */
    void Release(EVTGActionEnd Reason, bool bChainContinues = false);
    void Track(EVTGCombatAction Action, FName Move, int32 Depth, FAnimMontageInstance* Instance);

    bool AcceptsInput(EVTGCombatAction Action) const;
    /** The enum behind the owner's weapon variable, or null when the owner has no such variable. */
    const UEnum* WeaponEnum() const;
    /** Equip the next owned weapon after the one in hand and hand the current move back. */
    bool CycleWeaponNow();
    /** Put the announced weapon in her hands: the end of a WeaponSwitchDelay, or the whole switch when there is none. */
    void FinishWeaponSwitch();
    /** Forget an announced switch without equipping it. Anything that takes the move away calls this. */
    void CancelWeaponSwitch();
    void OnSwitchWeaponPressed();
    /** Grant whatever is in hand and tell the HUD, once per change, from wherever the change came. */
    void NoticeWeaponChange();
    /** Could this action start right now, cutting in if something is playing? */
    bool CanTakeOver(EVTGCombatAction Action) const;
    bool IsBusy() const;
    bool IsAuthored(const UAnimMontage* Montage) const;
    /** The move stick, X = right, Y = forward: what DodgeSystem and Move Cancel both read. */
    FVector2D MoveInput() const;
    bool HasMoveIntent() const;
    /** Our montage instance still exists (playing or blending out). */
    bool IsCurrentAlive() const;
    /** Our montage instance is still the active, not-blending-out one. */
    bool IsCurrentPlaying() const;

    UAnimInstance* Anim() const;
    FAnimMontageInstance* ActiveInstance() const;
    void BindAnim(UAnimInstance* Instance);
    void BindInput();
    void OnRightAttackPressed();

    void FaceTarget();
    void LockMovement(bool bLocked);
    /** Keep the Blueprint's own flags (IsAttacking, ComboIndex) true to what is playing; other systems read them. */
    void MirrorFlags(bool bAttacking, int32 Depth);
    void Log(const FString& Message) const;

    UFUNCTION()
    void HandleMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted);
    UFUNCTION()
    void HandleMontageNotifyBegin(FName NotifyName, const FBranchingPointNotifyPayload& Payload);
};
