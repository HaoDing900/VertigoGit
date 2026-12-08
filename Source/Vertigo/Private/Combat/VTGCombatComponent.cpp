#include "Combat/VTGCombatComponent.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "Animation/AnimNotifyQueue.h"
#include "Combat/VTGActionWindowNotify.h"
#include "Combat/VTGChargeHoldNotify.h"
#include "Combat/VTGComboTree.h"
#include "Combat/VTGHitEffectNotify.h"
#include "Combat/VTGCombatPresentation.h"
#include "Combat/VTGCombatStatics.h"
#include "Combat/VTGStateCue.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/WeaponBase_ISX.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "EnhancedPlayerInput.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "TimerManager.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"

namespace
{
namespace VTGCombo
{
// The Blueprint owns these names; reading them by reflection keeps this component free of a
// Blueprint dependency, the same way the presentation component already reads them.
bool Flag(const UObject* Object, FName Name, bool bMissing)
{
    const auto* Property = Object ? FindFProperty<FBoolProperty>(Object->GetClass(), Name) : nullptr;
    return Property ? Property->GetPropertyValue_InContainer(Object) : bMissing;
}
void SetFlag(UObject* Object, FName Name, bool bValue)
{
    if (auto* Property = Object ? FindFProperty<FBoolProperty>(Object->GetClass(), Name) : nullptr)
        Property->SetPropertyValue_InContainer(Object, bValue);
}
double Number(const UObject* Object, FName Name, double Missing)
{
    const auto* Property = Object ? FindFProperty<FNumericProperty>(Object->GetClass(), Name) : nullptr;
    if (!Property)
        return Missing;
    const void* Value = Property->ContainerPtrToValuePtr<void>(Object);
    return Property->IsInteger() ? double(Property->GetSignedIntPropertyValue(Value))
                                 : Property->GetFloatingPointPropertyValue(Value);
}
void SetInteger(UObject* Object, FName Name, int32 Value)
{
    if (auto* Property = Object ? FindFProperty<FNumericProperty>(Object->GetClass(), Name) : nullptr)
        if (Property->IsInteger())
            Property->SetIntPropertyValue(Property->ContainerPtrToValuePtr<void>(Object), int64(Value));
}
/** What a Blueprint function handed back: its first object output and its first bool output. */
struct FCallResult
{
    bool bFound = false;
    UObject* Object = nullptr;
    bool bHasBool = false;
    bool bBool = false;
};
/** Run a Blueprint function and read its outputs back. Inputs not named in Numbers keep their defaults. */
FCallResult Call(UObject* Object, FName Name, const TMap<FName, double>& Numbers = TMap<FName, double>())
{
    FCallResult Result;
    UFunction* Function = Object && !Name.IsNone() ? Object->FindFunction(Name) : nullptr;
    if (!Function)
        return Result;
    Result.bFound = true;
    FStructOnScope Arguments(Function);
    for (const auto& Pair : Numbers)
        if (auto* Number = FindFProperty<FNumericProperty>(Function, Pair.Key))
            Number->SetFloatingPointPropertyValue(Number->ContainerPtrToValuePtr<void>(Arguments.GetStructMemory()), Pair.Value);
    Object->ProcessEvent(Function, Arguments.GetStructMemory());
    for (TFieldIterator<FProperty> It(Function); It; ++It)
    {
        if (!It->HasAnyPropertyFlags(CPF_OutParm | CPF_ReturnParm))
            continue;
        if (const auto* AsObject = CastField<FObjectPropertyBase>(*It); AsObject && !Result.Object)
            Result.Object = AsObject->GetObjectPropertyValue_InContainer(Arguments.GetStructMemory());
        else if (const auto* AsBool = CastField<FBoolProperty>(*It); AsBool && !Result.bHasBool)
        {
            Result.bHasBool = true;
            Result.bBool = AsBool->GetPropertyValue_InContainer(Arguments.GetStructMemory());
        }
    }
    return Result;
}
const TCHAR* Describe(EVTGCombatAction Action)
{
    switch (Action)
    {
    case EVTGCombatAction::AttackLeft:
        return TEXT("L");
    case EVTGCombatAction::AttackRight:
        return TEXT("R");
    case EVTGCombatAction::AttackCharge:
        return TEXT("C");
    case EVTGCombatAction::Dodge:
        return TEXT("Dodge");
    default:
        return TEXT("None");
    }
}
const TCHAR* Describe(EVTGActionResult Result)
{
    switch (Result)
    {
    case EVTGActionResult::Started:
        return TEXT("Started");
    case EVTGActionResult::Buffered:
        return TEXT("Buffered");
    case EVTGActionResult::Dropped:
        return TEXT("Dropped");
    default:
        return TEXT("Rejected");
    }
}
} // namespace VTGCombo
} // namespace

UVTGCombatComponent::UVTGCombatComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
}

// =================================================================================================
//  Requests
// =================================================================================================

EVTGActionResult UVTGCombatComponent::RequestAction(EVTGCombatAction Action)
{
    EVTGActionResult Result = EVTGActionResult::Rejected;
    FVTGComboStep Probe;
    FString ProbeInputs;
    if (Action != EVTGCombatAction::None && AcceptsInput(Action))
    {
        if (VTGCombat::IsAttack(Action) && !ResolveAttack(VTGCombat::InputOf(Action), Probe, ProbeInputs))
        {
            // No move for this button from here (a finisher's own button, a blocked transition): drop
            // it outright. Never buffered, so it can never push out a press that was going somewhere.
            Result = EVTGActionResult::Dropped;
        }
        else if (CanTakeOver(Action))
        {
            Result = Execute(Action);
        }
        else if (IsWindowOpen(EVTGActionWindow::Buffer) || Action == EVTGCombatAction::AttackCharge)
        {
            // A full charge is never "too early": the player committed to it a second ago, not now.
            // It waits in the same slot as any press - for the same cancel window, never around it.
            // One slot, newest wins: each press can move the chain on by one step at most, so
            // mashing can never skip a move and letting go leaves at most one more to come.
            Buffered = Action;
            BufferedAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.;
            Result = EVTGActionResult::Buffered;
            OnActionBuffered.Broadcast(Action, NAME_None);
        }
        else
        {
            Result = EVTGActionResult::Dropped;
        }
    }
    // The Blueprint's Punch may raise its own attack flags before asking. Whatever the answer was,
    // the flags leave here saying what is actually playing.
    MirrorFlags(VTGCombat::IsAttack(Current.Action), Current.Depth);
    Log(FString::Printf(TEXT("request %s -> %s (current %s, buffered %s)"), VTGCombo::Describe(Action),
                        VTGCombo::Describe(Result), *Current.Move.ToString(), VTGCombo::Describe(Buffered)));
    return Result;
}

bool UVTGCombatComponent::IsWindowOpen(EVTGActionWindow Window) const
{
    const FAnimMontageInstance* Instance = ActiveInstance();
    return Instance && UVTGActionWindowNotify::IsOpenAt(Instance->Montage, Window, Instance->GetPosition());
}

void UVTGCombatComponent::Interrupt(bool bStopMontage)
{
    // A switch waiting out its delay is abandoned, never completed: whatever took the move away
    // (a cutscene, a death) would otherwise put a weapon into her hands a fraction of a second later.
    CancelWeaponSwitch();
    EndCharge();
    UAnimMontage* Montage = Current.Montage.Get();
    const bool bWasActing = Current.Action != EVTGCombatAction::None;
    Release(EVTGActionEnd::Interrupted);
    if (bStopMontage && bWasActing && Montage)
        if (UAnimInstance* Instance = Anim())
            Instance->Montage_Stop(.1f, Montage);
}

UVTGComboTree* UVTGCombatComponent::GetActiveTree() const
{
    const AActor* Owner = GetOwner();
    const auto* Weapon = Owner ? FindFProperty<FByteProperty>(Owner->GetClass(), WeaponVariable) : nullptr;
    if (Weapon && Weapon->Enum)
    {
        const int64 Value = Weapon->GetPropertyValue_InContainer(Owner);
        const FName Key(*Weapon->Enum->GetDisplayNameTextByValue(Value).ToString());
        if (const TObjectPtr<UVTGComboTree>* Tree = WeaponTrees.Find(Key); Tree && *Tree)
            return *Tree;
    }
    return DefaultTree;
}

// =================================================================================================
//  The weapon in hand
// =================================================================================================

const UEnum* UVTGCombatComponent::WeaponEnum() const
{
    const AActor* Owner = GetOwner();
    const auto* Weapon = Owner ? FindFProperty<FByteProperty>(Owner->GetClass(), WeaponVariable) : nullptr;
    return Weapon ? Weapon->Enum : nullptr;
}

uint8 UVTGCombatComponent::GetEquippedWeapon() const
{
    return uint8(FMath::Clamp(int32(VTGCombo::Number(GetOwner(), WeaponVariable, 0.)), 0, 255));
}

bool UVTGCombatComponent::IsWeaponOwned(uint8 Weapon) const
{
    // Her fists are not a pickup: they are always there, so nothing has to remember them.
    return Weapon == 0 || (int32(VTGCombo::Number(GetOwner(), OwnedWeaponsVariable, 0.)) & (1 << Weapon)) != 0;
}

TArray<uint8> UVTGCombatComponent::GetOwnedWeapons() const
{
    TArray<uint8> Owned;
    const UEnum* Enum = WeaponEnum();
    // No enum (a test pawn, a stripped owner): her fists, and whatever is in hand.
    const int32 Count = Enum ? Enum->NumEnums() - 1 : 1;
    for (int32 Index = 0; Index < Count; ++Index)
    {
        const int64 Value = Enum ? Enum->GetValueByIndex(Index) : 0;
        if (Value >= 0 && Value < 32 && IsWeaponOwned(uint8(Value)))
            Owned.AddUnique(uint8(Value));
    }
    Owned.AddUnique(GetEquippedWeapon());
    Owned.Sort();
    return Owned;
}

void UVTGCombatComponent::GrantWeapon(uint8 Weapon)
{
    if (Weapon == 0 || Weapon >= 32 || IsWeaponOwned(Weapon))
        return;
    VTGCombo::SetInteger(GetOwner(), OwnedWeaponsVariable,
                         int32(VTGCombo::Number(GetOwner(), OwnedWeaponsVariable, 0.)) | (1 << Weapon));
    Log(FString::Printf(TEXT("own weapon %d"), Weapon));
}

void UVTGCombatComponent::ResetLoadout()
{
    VTGCombo::SetInteger(GetOwner(), OwnedWeaponsVariable, 0);
    bSwitchPending = false;
    CancelWeaponSwitch();
    if (GetEquippedWeapon() != 0)
        EquipWeapon(GetOwner(), 0);
    NoticeWeaponChange();
    Log(TEXT("loadout reset to fists"));
}

bool UVTGCombatComponent::EquipWeapon(AActor* Owner, int64 Weapon)
{
    const auto* Default = GetDefault<UVTGCombatComponent>();
    UFunction* Equip = Owner ? Owner->FindFunction(Default->EquipFunction) : nullptr;
    if (!Equip)
        return false;
    FStructOnScope Args(Equip);
    // The event's own parameter carries the same name as the variable it sets.
    auto* Parameter = FindFProperty<FNumericProperty>(Equip, Default->WeaponVariable);
    if (!Parameter)
        return false;
    Parameter->SetIntPropertyValue(Parameter->ContainerPtrToValuePtr<void>(Args.GetStructMemory()), uint64(Weapon));
    Owner->ProcessEvent(Equip, Args.GetStructMemory());
    return true;
}

EVTGActionResult UVTGCombatComponent::RequestWeaponCycle()
{
    EVTGActionResult Result = EVTGActionResult::Rejected;
    // Nothing to switch to, or a state where she could not attack either: the press is not refused so
    // much as absent - it must not clear a chain, stop a montage or raise a flag. Same gate as the
    // attack buttons, so a weapon can never come out somewhere a punch could not.
    // A second press while a switch is already on its way changes nothing: it is not a queue, and
    // re-announcing would restart the swap animation halfway through itself.
    if (GetOwnedWeapons().Num() > 1 && AcceptsInput(EVTGCombatAction::AttackLeft) && !IsWeaponSwitchPending())
    {
        if (Current.Action == EVTGCombatAction::None || !IsCurrentPlaying())
            Result = CycleWeaponNow() ? EVTGActionResult::Started : EVTGActionResult::Rejected;
        else if (IsWindowOpen(EVTGActionWindow::Attack))
            Result = CycleWeaponNow() ? EVTGActionResult::Started : EVTGActionResult::Rejected;
        else
        {
            // Wait for this move's own Attack bar. Not a queue: pressing again changes nothing.
            bSwitchPending = true;
            Result = EVTGActionResult::Buffered;
        }
    }
    Log(FString::Printf(TEXT("switch weapon -> %s (current %s, pending %d)"), VTGCombo::Describe(Result),
                        *Current.Move.ToString(), bSwitchPending));
    return Result;
}

bool UVTGCombatComponent::CycleWeaponNow()
{
    const TArray<uint8> Owned = GetOwnedWeapons();
    const int32 At = Owned.IndexOfByKey(GetEquippedWeapon());
    if (Owned.Num() < 2)
        return false;
    const uint8 Next = Owned[(FMath::Max(0, At) + 1) % Owned.Num()];

    // Hand the move back to movement first, exactly as the stick does in the Move window: the new
    // weapon's moves belong to another tree, so the chain cannot continue across the switch.
    UAnimMontage* Montage = Current.Montage.Get();
    const bool bWasActing = Current.Action != EVTGCombatAction::None;
    if (bWasActing)
    {
        const bool bWasAttack = VTGCombat::IsAttack(Current.Action);
        Release(EVTGActionEnd::Cancelled);
        if (!bWasAttack)
            LockMovement(false);
        if (UAnimInstance* Instance = Anim(); Instance && Montage)
            Instance->Montage_Stop(MoveCancelBlendOut, Montage);
    }
    bSwitchPending = false;
    // A press waiting in the buffer is kept on purpose: "L, E, L" means both, and the second L now
    // resolves through the new weapon's tree, which is its opener. Clearing it here would make the
    // switch eat the punch queued behind it - the whole reason a switch is not a buffer slot.
    ChainInputs.Reset();

    // Announce it before equipping, so a swap animation can play the old weapon away. Without a
    // listener WeaponSwitchDelay stays 0 and the next line equips immediately - the switch is as
    // instant as it ever was, and nothing here has to know whether anybody is animating it.
    PendingWeapon = Next;
    OnWeaponWillChange.Broadcast(Next);
    if (WeaponSwitchDelay > 0.f && GetWorld())
    {
        GetWorld()->GetTimerManager().SetTimer(SwitchTimer, this, &UVTGCombatComponent::FinishWeaponSwitch,
                                               WeaponSwitchDelay, false);
        return true;
    }
    FinishWeaponSwitch();
    return GetEquippedWeapon() == Next;
}

void UVTGCombatComponent::FinishWeaponSwitch()
{
    if (PendingWeapon == INDEX_NONE)
        return;
    const uint8 Next = uint8(PendingWeapon);
    PendingWeapon = INDEX_NONE;
    if (GetWorld())
        GetWorld()->GetTimerManager().ClearTimer(SwitchTimer);
    if (EquipWeapon(GetOwner(), Next))
        NoticeWeaponChange();
}

void UVTGCombatComponent::CancelWeaponSwitch()
{
    PendingWeapon = INDEX_NONE;
    if (GetWorld())
        GetWorld()->GetTimerManager().ClearTimer(SwitchTimer);
}

void UVTGCombatComponent::NoticeWeaponChange()
{
    const uint8 Weapon = GetEquippedWeapon();
    if (SeenWeapon == int32(Weapon))
        return;
    SeenWeapon = int32(Weapon);
    // However it got into her hands - a pickup, a switch, a load - having held it is owning it. One
    // rule, so a pickup only has to equip and no second place can disagree about what she has.
    GrantWeapon(Weapon);
    OnWeaponChanged.Broadcast(Weapon);
}

// =================================================================================================
//  Starting things
// =================================================================================================

EVTGActionResult UVTGCombatComponent::Execute(EVTGCombatAction Action)
{
    // Whatever was waiting is either this press or older than it.
    Buffered = EVTGCombatAction::None;
    const EVTGActionResult Result = Action == EVTGCombatAction::Dodge ? StartDodge()
                                                                      : StartAttack(VTGCombat::InputOf(Action));
    if (Result == EVTGActionResult::Started)
    {
        if (Action == EVTGCombatAction::AttackCharge)
            if (const UVTGComboTree* Tree = GetActiveTree())
                UVTGStateCues::PlayStateCue(GetOwner(), Tree->Charge.ReleaseCue);
        OnActionStarted.Broadcast(Action, Current.Move);
    }
    return Result;
}

EVTGActionResult UVTGCombatComponent::StartAttack(EVTGAttackInput Input, bool bLunge)
{
    UVTGComboTree* Tree = GetActiveTree();
    UAnimInstance* Instance = Anim();
    if (!Tree || !Instance)
        return EVTGActionResult::Rejected;

    FVTGComboStep Step;
    FString Inputs;
    if (!ResolveAttack(Input, Step, Inputs))
        return EVTGActionResult::Rejected;

    // Let go of the old move BEFORE playing the new one: its blend-out callback may arrive at once or
    // a frame later, and either way it must find nothing of its own left to clean up.
    Release(EVTGActionEnd::Cancelled, /*bChainContinues*/ true);
    FaceTarget();
    LockMovement(true);
    if (bLunge)
        UVTGCombatStatics::StartAttackLunge(GetOwner());
    const float Played = Step.BlendIn >= 0.f
                             ? Instance->Montage_PlayWithBlendIn(Step.Montage, FAlphaBlendArgs(Step.BlendIn), Step.PlayRate)
                             : Instance->Montage_Play(Step.Montage, Step.PlayRate);
    if (Played <= 0.f)
    {
        LockMovement(false);
        ChainInputs.Reset();
        return EVTGActionResult::Rejected;
    }
    const int32 Depth = FMath::Max(0, Tree->Depth(Step.Move->Id));
    Track(VTGCombat::ActionOf(Input), Step.Move->Id, Depth, Instance->GetActiveInstanceForMontage(Step.Montage));
    ChainInputs = Inputs;
    // How hard it lands comes from the animation's attack type, scaled down if the pattern repeats.
    CurrentLap = Step.Lap;
    CurrentScale = Step.Scale;
    CurrentDamage = Step.Type ? Step.Type->Damage * Step.Scale : 0.f;
    CurrentHitStop = Step.Type ? Step.Type->HitStop * Step.Scale : 0.f;
    CurrentPosture = Step.Type ? Step.Type->Posture * Step.Scale : 0.f;
    // Reach is not a reward, so repetition does not shrink it: a tired punch still lands where it lands.
    CurrentRadius = Step.Type ? Step.Type->Radius : 0.f;
    if (!Step.Type)
        UE_LOG(LogTemp, Warning, TEXT("[VTGCombo] %s plays %s with no attack type: it deals no damage"),
               *Step.Move->Id.ToString(), *GetNameSafe(Step.Montage));
    MirrorFlags(true, Depth);
    return EVTGActionResult::Started;
}

bool UVTGCombatComponent::ResolveAttack(EVTGAttackInput Input, FVTGComboStep& Out, FString& OutInputs) const
{
    const UVTGComboTree* Tree = GetActiveTree();
    if (!Tree)
        return false;
    // A chain continues only from an attack of ours that is still playing; anything else (idle, a
    // dodge, a move handed back to locomotion) starts a new chain from its first press.
    const bool bChain = VTGCombat::IsAttack(Current.Action) && IsCurrentPlaying();
    OutInputs = (bChain ? ChainInputs : FString());
    OutInputs.AppendChar(VTGCombat::LetterOf(Input));
    return Tree->Resolve(bChain ? Current.Move : NAME_None, OutInputs, Out);
}

float UVTGCombatComponent::SkipDodgeStart(FAnimMontageInstance& Instance)
{
    UAnimMontage* Montage = Instance.Montage;
    const float From = Instance.GetPosition();
    if (!Montage || DodgeStartTime <= From)
        return 0.f;
    const float Start = FMath::Min(DodgeStartTime, Montage->GetPlayLength());
    // A jump fires nothing on the way: play the one-off notifies it passes over (the cloth sound), in order.
    // Notify states need no help - one that is still open at Start begins on the next tick as usual.
    const UAnimInstance* Instance_ = Anim();
    USkeletalMeshComponent* Mesh = Instance_ ? Instance_->GetOwningComponent() : nullptr;
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
        if (Mesh && Event.Notify && Event.GetTriggerTime() >= From && Event.GetTriggerTime() < Start)
            Event.Notify->Notify(Mesh, Montage, FAnimNotifyEventReference(&Event, Montage));
    Instance.SetPosition(Start);
    return Start - From;
}

EVTGActionResult UVTGCombatComponent::StartDodge()
{
    AActor* Owner = GetOwner();
    // The re-dodge lock first, so a refused dodge never disturbs the attack it would have cancelled.
    if (!Owner || !Owner->FindFunction(DodgeFunction) || IsDodgeLocked())
        return EVTGActionResult::Rejected;

    const FAnimMontageInstance* Before = ActiveInstance();
    const int32 BeforeId = Before ? Before->GetInstanceID() : INDEX_NONE;
    const FActive Previous = Current;
    const bool bWasPosing = bChargePosing;
    Release(EVTGActionEnd::Cancelled);
    // DodgeSystem picks its montage from the stick, exactly as IA_Dodge used to hand it over.
    const FVector2D Stick = MoveInput();
    TMap<FName, double> Direction;
    Direction.Add(TEXT("DodgeForward"), Stick.Y);
    Direction.Add(TEXT("DodgeRight"), Stick.X);
    VTGCombo::Call(Owner, DodgeFunction, Direction);

    FAnimMontageInstance* After = ActiveInstance();
    if (After && After->GetInstanceID() != BeforeId)
    {
        const float Skipped = SkipDodgeStart(*After);
        // Lock re-dodging until this montage reaches its Dodge bar (no bar: until it ends), in real
        // seconds. Set after DodgeSystem ran, because its own gate reads this same lock.
        float BarStart = After->Montage->GetPlayLength(), BarEnd = 0.f;
        UVTGActionWindowNotify::FindWindow(After->Montage, EVTGActionWindow::Dodge, BarStart, BarEnd);
        const float Rate = FMath::Max(.01f, After->GetPlayRate() * After->Montage->RateScale);
        DodgeLockedUntil = GetWorld()->GetTimeSeconds() + FMath::Max(0.f, BarStart - Skipped) / Rate;
        Track(EVTGCombatAction::Dodge, NAME_None, 0, After);
        return EVTGActionResult::Started;
    }
    // The Blueprint said no for a reason of its own; put the attack back exactly as it was.
    Current = Previous;
    if (VTGCombat::IsAttack(Current.Action) && IsCurrentPlaying())
    {
        bChargePosing = bWasPosing;
        LockMovement(true);
        MirrorFlags(true, Current.Depth);
    }
    else
    {
        Current = FActive();
    }
    return EVTGActionResult::Rejected;
}

void UVTGCombatComponent::Track(EVTGCombatAction Action, FName Move, int32 Depth, FAnimMontageInstance* Instance)
{
    Current = FActive();
    if (!Instance || !Instance->Montage)
        return;
    Current.Action = Action;
    Current.Move = Move;
    Current.Depth = Depth;
    Current.Montage = Instance->Montage.Get();
    Current.Instance = Instance->GetInstanceID();
    BindAnim(Anim());
    Log(FString::Printf(TEXT("start %s %s (%s)"), VTGCombo::Describe(Action), *Move.ToString(),
                        *GetNameSafe(Instance->Montage)));
}

void UVTGCombatComponent::Release(EVTGActionEnd Reason, bool bChainContinues)
{
    if (Reason == EVTGActionEnd::Interrupted)
    {
        Buffered = EVTGCombatAction::None;
        bSwitchPending = false;
    }
    if (Current.Action == EVTGCombatAction::None)
        return;
    const FActive Ended = Current;
    Current = FActive();
    // Whatever took the charge move away (a kick, a dodge, a hit) took its wind-up with it.
    if (Ended.Action == EVTGCombatAction::AttackCharge)
        bChargePosing = false;
    if (!bChainContinues)
        ChainInputs.Reset();
    if (VTGCombat::IsAttack(Ended.Action))
    {
        MirrorFlags(false, 0);
        LockMovement(false);
        // The chain is over (not just handed to its next move): let the Blueprint's own reset bring
        // down every flag its old attack path used to raise, exactly as a finished combo always did.
        if (!bChainContinues)
            VTGCombo::Call(GetOwner(), ChainEndFunction);
    }
    Log(FString::Printf(TEXT("end %s %s (%s)"), VTGCombo::Describe(Ended.Action), *Ended.Move.ToString(),
                        Reason == EVTGActionEnd::Finished    ? TEXT("finished")
                        : Reason == EVTGActionEnd::Cancelled ? TEXT("cancelled")
                                                             : TEXT("interrupted")));
    OnActionEnded.Broadcast(Ended.Action, Reason);
}

// =================================================================================================
//  Every frame: buffered presses, movement taking over, and noticing a move that was taken away
// =================================================================================================

void UVTGCombatComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    BindInput();
    // A weapon can arrive from anywhere - a pickup, the story lock letting go, a load - so the one
    // place that notices is here, not at each of those call sites.
    NoticeWeaponChange();

    // A move whose montage instance vanished without telling us (the anim instance was rebuilt, the
    // mesh changed) is treated as taken away, so nothing stays locked behind a montage that is gone.
    // One that is merely blending out is left to HandleMontageBlendingOut, which knows whether it
    // finished or was interrupted.
    if (Current.Action != EVTGCombatAction::None && !IsCurrentAlive())
        Release(EVTGActionEnd::Interrupted);

    // Before the buffer: a full charge let go this frame is a press like any other.
    TickCharge(DeltaTime);

    // Before the buffer, so "L, E, L" switches and then plays the new weapon's opener instead of the
    // old weapon's next move. A switch that is no longer allowed (she died, a cutscene took over)
    // simply goes away, like a buffered press does.
    if (bSwitchPending)
    {
        if (!AcceptsInput(EVTGCombatAction::AttackLeft) || GetOwnedWeapons().Num() < 2)
            bSwitchPending = false;
        else if (Current.Action == EVTGCombatAction::None || !IsCurrentPlaying() || IsWindowOpen(EVTGActionWindow::Attack))
            CycleWeaponNow();
    }

    if (Buffered != EVTGCombatAction::None)
    {
        const EVTGCombatAction Waiting = Buffered;
        const UVTGComboTree* Tree = GetActiveTree();
        const bool bStale = Tree && Tree->BufferSeconds > 0.f && GetWorld()->GetTimeSeconds() - BufferedAt > Tree->BufferSeconds;
        // A press waiting for an announced weapon to arrive is neither stale nor refused: that wait
        // belongs to the swap animation, not to the player. "L, E, L" still means both, and the
        // second L still has to resolve through the NEW weapon's tree, which is why it must not fire
        // before the weapon is in her hand.
        if (IsWeaponSwitchPending())
            BufferedAt = GetWorld()->GetTimeSeconds();
        else if (!AcceptsInput(Waiting) || bStale)
            Buffered = EVTGCombatAction::None;
        else if (CanTakeOver(Waiting))
            Execute(Waiting);
    }

    // Movement takes the tail of a move only when nothing else is queued: a buffered attack is a
    // clearer intent than a stick that happens to be held.
    if (Current.Action != EVTGCombatAction::None && Buffered == EVTGCombatAction::None &&
        IsWindowOpen(EVTGActionWindow::Move) && HasMoveIntent())
    {
        UAnimMontage* Montage = Current.Montage.Get();
        const bool bWasAttack = VTGCombat::IsAttack(Current.Action);
        Release(EVTGActionEnd::Cancelled);
        if (!bWasAttack)
            LockMovement(false); // a dodge left in MOVE_None by its Blueprint is handed back too
        if (UAnimInstance* Instance = Anim(); Instance && Montage)
            Instance->Montage_Stop(MoveCancelBlendOut, Montage);
    }
}

void UVTGCombatComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    if (UAnimInstance* Instance = BoundAnim.Get())
    {
        Instance->OnMontageBlendingOut.RemoveDynamic(this, &ThisClass::HandleMontageBlendingOut);
        Instance->OnPlayMontageNotifyBegin.RemoveDynamic(this, &ThisClass::HandleMontageNotifyBegin);
    }
    if (auto* Input = Cast<UEnhancedInputComponent>(BoundInput.Get()))
    {
        Input->RemoveBindingByHandle(RightBinding);
        Input->RemoveBindingByHandle(SwitchBinding);
    }
    CancelWeaponSwitch();
    EndCharge();
    Super::EndPlay(Reason);
}

// =================================================================================================
//  Holding LMB
// =================================================================================================
//
//  One counter, ChargeSeconds, and the phase read off it against the tree's two times:
//
//      press ── Holding ── HoldThreshold ── Charging ── + FullChargeTime ── Ready ── let go ──► strike
//
//  The press itself is the Blueprint's Punch, a normal Left attack, untouched. Once the hold is a
//  charge and the move playing may be taken over (its Attack window, or nothing playing), the charge
//  move starts as the WIND-UP: it plays to its VTG Charge Hold marker and freezes there. Let go full
//  and it carries on from that frame into the strike; let go early and the wind-up is dropped. The
//  wind-up's own Attack and Dodge bars let a kick or a dodge take it over. A weapon decides one thing: whether a right
//  attack keeps the count (fists) or throws it away (hammer, which also waits for its own attack's
//  Attack window before counting).

void UVTGCombatComponent::TickCharge(float DeltaTime)
{
    const UVTGComboTree* Tree = GetActiveTree();
    const FVTGChargeSettings* Settings = Tree && Tree->Charge.bEnabled ? &Tree->Charge : nullptr;
    // Another weapon in hand is another charge: what was counted belonged to the weapon that left.
    if (ChargeTree.Get() != Tree)
    {
        EndCharge();
        ChargeTree = Tree;
    }
    if (!Settings || !IsChargeHeld())
    {
        // Let go. Only a full charge asks for anything: a shorter hold already was its normal attack.
        const bool bFull = Settings && ChargePhase == EVTGChargePhase::Ready;
        if (bFull && bChargePosing)
        {
            LetGoChargePose();
            EndCharge();
            return;
        }
        EndCharge(); // drops a wind-up let go early
        // Full before the wind-up could start (a kick still owned her): the whole move, through the buffer.
        if (bFull)
            RequestAction(EVTGCombatAction::AttackCharge);
        return;
    }

    // Held where it cannot count: the charge is lost, not paused. Still held afterwards, it counts
    // again from zero - progress never carries over a dodge, a hit or (on the hammer) a kick.
    const AActor* Owner = GetOwner();
    const auto* Presentation = Owner ? Owner->FindComponentByClass<UVTGPlayerPresentationComponent>() : nullptr;
    const bool bPlaying = Current.Action != EVTGCombatAction::None && IsCurrentPlaying();
    const bool bExclusive = !Settings->bChargeDuringRightAttack;
    if (!AcceptsInput(EVTGCombatAction::AttackCharge) || (Presentation && Presentation->IsInHitStun()) ||
        (Current.Action == EVTGCombatAction::Dodge && IsCurrentAlive()) ||
        (bExclusive && Current.Action == EVTGCombatAction::AttackRight && bPlaying))
    {
        EndCharge();
        return;
    }
    // Exclusive: her own attack owns her until its Attack window - the same moment another attack could
    // take over. Until then the hold waits without counting, and without losing what it has. Her own
    // wind-up is the charge itself, so it always counts.
    if (bExclusive && !bChargePosing && VTGCombat::IsAttack(Current.Action) && bPlaying && !IsWindowOpen(EVTGActionWindow::Attack))
        return;

    ChargeSeconds += DeltaTime;
    SetChargePhase(ChargeSeconds >= Settings->HoldThreshold + Settings->FullChargeTime ? EVTGChargePhase::Ready
                   : ChargeSeconds >= Settings->HoldThreshold                          ? EVTGChargePhase::Charging
                                                                                       : EVTGChargePhase::Holding);
    if (!bChargePosing && (ChargePhase == EVTGChargePhase::Charging || ChargePhase == EVTGChargePhase::Ready))
        TryStartChargePose();
}

void UVTGCombatComponent::TryStartChargePose()
{
    // A press waiting in the buffer is a clearer intent than a button that happens to be down: it goes first.
    if (Buffered != EVTGCombatAction::None || !CanTakeOver(EVTGCombatAction::AttackCharge))
        return;
    FVTGComboStep Step;
    FString Inputs;
    float HoldAt = 0.f;
    // No Charge move from here (not in this move's Next, or blocked), or one without a hold marker:
    // no wind-up. Letting go full then asks for the move the old way, and the tree answers as usual.
    if (!ResolveAttack(EVTGAttackInput::Charge, Step, Inputs) || !UVTGChargeHoldNotify::FindHold(Step.Montage, HoldAt))
        return;
    if (StartAttack(EVTGAttackInput::Charge, /*bLunge*/ false) != EVTGActionResult::Started)
        return;
    bChargePosing = true;
    Log(FString::Printf(TEXT("charge wind-up %s, holds at %.2fs"), *Current.Move.ToString(), HoldAt));
    OnActionStarted.Broadcast(EVTGCombatAction::AttackCharge, Current.Move);
}

void UVTGCombatComponent::ReachChargeHold(int32 MontageInstanceID)
{
    UAnimInstance* Instance = Anim();
    if (!bChargePosing || !Instance || MontageInstanceID != Current.Instance)
        return;
    if (FAnimMontageInstance* Playing = Instance->GetMontageInstanceForID(MontageInstanceID))
    {
        Playing->Pause();
        Log(FString::Printf(TEXT("charge holds at %.2fs"), Playing->GetPosition()));
    }
}

void UVTGCombatComponent::LetGoChargePose()
{
    bChargePosing = false;
    UAnimInstance* Instance = Anim();
    if (FAnimMontageInstance* Playing = Instance && Current.Instance != INDEX_NONE ? Instance->GetMontageInstanceForID(Current.Instance) : nullptr)
        Playing->SetPlaying(true);
    FaceTarget();
    UVTGCombatStatics::StartAttackLunge(GetOwner());
    if (const UVTGComboTree* Tree = ChargeTree.Get())
        UVTGStateCues::PlayStateCue(GetOwner(), Tree->Charge.ReleaseCue);
    Log(TEXT("charge let go: strike"));
}

void UVTGCombatComponent::CancelChargePose()
{
    if (!bChargePosing)
        return;
    bChargePosing = false;
    if (Current.Action != EVTGCombatAction::AttackCharge || !IsCurrentAlive())
        return;
    UAnimMontage* Montage = Current.Montage.Get();
    Release(EVTGActionEnd::Cancelled);
    if (UAnimInstance* Instance = Anim(); Instance && Montage)
        Instance->Montage_Stop(Montage->BlendOut.GetBlendTime(), Montage);
    Log(TEXT("charge wind-up dropped"));
}

bool UVTGCombatComponent::IsChargeHeld() const
{
    if (ChargeHeldOverride.IsSet())
        return ChargeHeldOverride.GetValue();
    const auto* Pawn = Cast<APawn>(GetOwner());
    const auto* Controller = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
    const ULocalPlayer* Player = Controller ? Controller->GetLocalPlayer() : nullptr;
    const auto* Subsystem = Player ? Player->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
    const UEnhancedPlayerInput* Input = Subsystem ? Subsystem->GetPlayerInput() : nullptr;
    return ChargeAction && Input && Input->GetActionValue(ChargeAction).Get<bool>();
}

void UVTGCombatComponent::EndCharge()
{
    CancelChargePose();
    ChargeSeconds = 0.f;
    UVTGStateCues::StopKept(ChargeLoop);
    SetChargePhase(EVTGChargePhase::None);
}

void UVTGCombatComponent::SetChargePhase(EVTGChargePhase Phase)
{
    if (Phase == ChargePhase)
        return;
    const EVTGChargePhase From = ChargePhase;
    ChargePhase = Phase;
    const UVTGComboTree* Tree = ChargeTree.Get();
    const bool bWasCharge = From == EVTGChargePhase::Charging || From == EVTGChargePhase::Ready;
    const bool bIsCharge = Phase == EVTGChargePhase::Charging || Phase == EVTGChargePhase::Ready;
    if (Tree && bIsCharge && !bWasCharge)
    {
        UVTGStateCues::PlayStateCue(GetOwner(), Tree->Charge.StartCue);
        UVTGStateCues::PlayStateCueKept(GetOwner(), Tree->Charge.LoopCue, ChargeLoop);
    }
    // The loop belongs to the charging: full is its own moment (ReadyCue), not more of the same.
    if (Phase == EVTGChargePhase::Ready)
        UVTGStateCues::StopKept(ChargeLoop);
    if (Tree && Phase == EVTGChargePhase::Ready)
        UVTGStateCues::PlayStateCue(GetOwner(), Tree->Charge.ReadyCue);
    Log(FString::Printf(TEXT("charge %d -> %d (%.2fs)"), int32(From), int32(Phase), ChargeSeconds));
    OnChargePhaseChanged.Broadcast(From, Phase);
}

float UVTGCombatComponent::GetChargeProgress() const
{
    const UVTGComboTree* Tree = ChargeTree.Get();
    if (!Tree || ChargePhase == EVTGChargePhase::None || ChargePhase == EVTGChargePhase::Holding)
        return 0.f;
    return FMath::Clamp((ChargeSeconds - Tree->Charge.HoldThreshold) / FMath::Max(.01f, Tree->Charge.FullChargeTime), 0.f, 1.f);
}

void UVTGCombatComponent::HandleMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted)
{
    // Ours only if it is the montage we are tracking AND our instance of it is no longer playing:
    // an older play of the same asset blending out under the new one says nothing about the new one.
    if (Current.Action == EVTGCombatAction::None || Montage != Current.Montage.Get() || IsCurrentPlaying())
        return;
    Release(bInterrupted ? EVTGActionEnd::Interrupted : EVTGActionEnd::Finished);
}

void UVTGCombatComponent::HandleMontageNotifyBegin(FName NotifyName, const FBranchingPointNotifyPayload& Payload)
{
    // The damage window on an attack montage (the Boss AI Toolkit's Notify_Damage is a montage notify
    // window) used to reach DealPunchDmg through the Blueprint's Play Montage node. That node no
    // longer plays attacks, so the call is forwarded from here - for our own attack instance only.
    if (VTGCombat::IsAttack(Current.Action) && Payload.MontageInstanceID == Current.Instance)
        VTGCombo::Call(GetOwner(), DamageFunction);
}

// =================================================================================================
//  Questions
// =================================================================================================

bool UVTGCombatComponent::AcceptsInput(EVTGCombatAction Action) const
{
    const AActor* Owner = GetOwner();
    if (!Owner || VTGCombo::Flag(Owner, TEXT("IsDead?"), false) || VTGCombo::Number(Owner, TEXT("Health"), 1.) <= 0.)
        return false;
    if (VTGCombo::Flag(Owner, TEXT("IsInCineCutscene_LockInput(NotWorkForMont)"), false))
        return false;
    if (const auto* Presentation = Owner->FindComponentByClass<UVTGPlayerPresentationComponent>();
        Presentation && Presentation->IsStoryCombatLocked())
        return false;
    if (Action == EVTGCombatAction::Dodge)
        return true;
    // An announced switch is still on its way: the weapon burning out of her hand must not land one
    // more hit, and the next swing belongs to the weapon arriving, not the one leaving. The dodge
    // above goes through on purpose - changing weapons is not worth being unable to get out of the way.
    if (IsWeaponSwitchPending())
        return false;
    // The same switches the Blueprint's Punch reads, so the right button cannot attack in a state
    // where the left one would not. A switch the owner does not have does not block.
    if (!VTGCombo::Flag(Owner, TEXT("InCombat"), true) || VTGCombo::Flag(Owner, TEXT("StoryMode?"), false) ||
        !VTGCombo::Flag(Owner, TEXT("CanAttack?"), true) || !VTGCombo::Flag(Owner, TEXT("CanPunch?"), true) ||
        VTGCombo::Flag(Owner, TEXT("HasWeaponInHand"), false))
        return false;
    // A gun in hand makes these buttons fire and aim, not fight.
    if (const auto* Ranged = Owner->FindComponentByClass<UWeaponBase_ISX>(); Ranged && IsValid(Ranged->GetEquippedItem()))
        return false;
    return true;
}

bool UVTGCombatComponent::CanTakeOver(EVTGCombatAction Action) const
{
    if (IsBusy() && !IsWindowOpen(VTGCombat::WindowFor(Action)))
        return false;
    // A dodge also has to be past the re-dodge lock. Until then it waits in the buffer like any early
    // press, instead of being refused and lost.
    return Action != EVTGCombatAction::Dodge || !IsDodgeLocked();
}

FVector UVTGCombatComponent::GetAttackCenter() const
{
    const auto* Character = Cast<ACharacter>(GetOwner());
    if (!Character)
        return GetOwner() ? GetOwner()->GetActorLocation() : FVector::ZeroVector;
    // The joint the montage strikes with is already authored on its Hit VFX bar; one name, one place.
    // It may be a socket on the weapon in her hands (a hammer's head), not on her skeleton.
    if (const UAnimMontage* Montage = Current.Montage.Get())
        for (const FAnimNotifyEvent& Event : Montage->Notifies)
            if (const auto* Bar = Cast<UVTGHitEffectNotify>(Event.NotifyStateClass))
                if (FVector At; UVTGHitEffectNotify::StrikePoint(Character, Bar->Socket, At))
                    return At;
    return Character->GetActorLocation();
}

bool UVTGCombatComponent::IsDodgeLocked() const
{
    const UWorld* World = GetWorld();
    return World && World->GetTimeSeconds() < DodgeLockedUntil;
}

bool UVTGCombatComponent::IsBusy() const
{
    const AActor* Owner = GetOwner();
    if (const auto* Presentation = Owner ? Owner->FindComponentByClass<UVTGPlayerPresentationComponent>() : nullptr;
        Presentation && Presentation->IsInHitStun())
        return true;
    const FAnimMontageInstance* Instance = ActiveInstance();
    return Instance && IsAuthored(Instance->Montage);
}

bool UVTGCombatComponent::IsAuthored(const UAnimMontage* Montage) const
{
    if (!Montage)
        return false;
    if (UVTGActionWindowNotify::HasAny(Montage))
        return true;
    if (DefaultTree && DefaultTree->Contains(Montage))
        return true;
    for (const auto& Pair : WeaponTrees)
        if (Pair.Value && Pair.Value->Contains(Montage))
            return true;
    return false;
}

bool UVTGCombatComponent::IsCurrentAlive() const
{
    UAnimInstance* Instance = Anim();
    return Instance && Current.Instance != INDEX_NONE && Instance->GetMontageInstanceForID(Current.Instance) != nullptr;
}

bool UVTGCombatComponent::IsCurrentPlaying() const
{
    UAnimInstance* Instance = Anim();
    const FAnimMontageInstance* Playing =
        Instance && Current.Instance != INDEX_NONE ? Instance->GetMontageInstanceForID(Current.Instance) : nullptr;
    return Playing && Playing->IsActive();
}

FVector2D UVTGCombatComponent::MoveInput() const
{
    const auto* Pawn = Cast<APawn>(GetOwner());
    if (!Pawn)
        return FVector2D::ZeroVector;
    // The action value first: the Blueprint may ignore the stick while a move plays, the input does not.
    // X = right, Y = forward, the way IA_Move is authored.
    if (MoveAction)
        if (const auto* Controller = Cast<APlayerController>(Pawn->GetController()))
            if (const ULocalPlayer* Player = Controller->GetLocalPlayer())
                if (const auto* Subsystem = Player->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
                    if (const UEnhancedPlayerInput* Input = Subsystem->GetPlayerInput())
                        return Input->GetActionValue(MoveAction).Get<FVector2D>();
    // No player input to read (AI, tests): the movement input the pawn was given, in its own frame.
    FVector World = Pawn->GetPendingMovementInputVector();
    if (World.IsNearlyZero())
        World = Pawn->GetLastMovementInputVector();
    return FVector2D(FVector::DotProduct(World, Pawn->GetActorRightVector()),
                     FVector::DotProduct(World, Pawn->GetActorForwardVector()));
}

bool UVTGCombatComponent::HasMoveIntent() const
{
    return MoveInput().Size() > MoveCancelDeadzone;
}

UAnimInstance* UVTGCombatComponent::Anim() const
{
    const auto* Character = Cast<ACharacter>(GetOwner());
    return Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
}

FAnimMontageInstance* UVTGCombatComponent::ActiveInstance() const
{
    const UAnimInstance* Instance = Anim();
    return Instance ? Instance->GetActiveMontageInstance() : nullptr;
}

// =================================================================================================
//  Plumbing
// =================================================================================================

void UVTGCombatComponent::BindAnim(UAnimInstance* Instance)
{
    if (!Instance || BoundAnim.Get() == Instance)
        return;
    if (UAnimInstance* Old = BoundAnim.Get())
    {
        Old->OnMontageBlendingOut.RemoveDynamic(this, &ThisClass::HandleMontageBlendingOut);
        Old->OnPlayMontageNotifyBegin.RemoveDynamic(this, &ThisClass::HandleMontageNotifyBegin);
    }
    Instance->OnMontageBlendingOut.AddUniqueDynamic(this, &ThisClass::HandleMontageBlendingOut);
    Instance->OnPlayMontageNotifyBegin.AddUniqueDynamic(this, &ThisClass::HandleMontageNotifyBegin);
    BoundAnim = Instance;
}

void UVTGCombatComponent::BindInput()
{
    // The pawn rebuilds its input component on every possession, so the binding follows it.
    const auto* Pawn = Cast<APawn>(GetOwner());
    UInputComponent* Input = Pawn ? Pawn->InputComponent.Get() : nullptr;
    if ((!RightAttackAction && !SwitchWeaponAction) || Input == BoundInput.Get())
        return;
    if (auto* Old = Cast<UEnhancedInputComponent>(BoundInput.Get()))
    {
        Old->RemoveBindingByHandle(RightBinding);
        Old->RemoveBindingByHandle(SwitchBinding);
    }
    BoundInput = Input;
    RightBinding = 0;
    SwitchBinding = 0;
    if (auto* Enhanced = Cast<UEnhancedInputComponent>(Input))
    {
        if (RightAttackAction)
            RightBinding = Enhanced->BindAction(RightAttackAction.Get(), ETriggerEvent::Started, this,
                                                &ThisClass::OnRightAttackPressed)
                               .GetHandle();
        if (SwitchWeaponAction)
            SwitchBinding = Enhanced->BindAction(SwitchWeaponAction.Get(), ETriggerEvent::Started, this,
                                                 &ThisClass::OnSwitchWeaponPressed)
                                .GetHandle();
    }
}

void UVTGCombatComponent::OnRightAttackPressed()
{
    RequestAction(EVTGCombatAction::AttackRight);
}

void UVTGCombatComponent::OnSwitchWeaponPressed()
{
    RequestWeaponCycle();
}

void UVTGCombatComponent::FaceTarget()
{
    AActor* Owner = GetOwner();
    if (!Owner)
        return;
    // FindNearestEnemy writes CurrentTarget itself and answers "found one?"; a query that found
    // nothing must not leave the swing turning to a stale target from an earlier fight.
    const VTGCombo::FCallResult Query = VTGCombo::Call(Owner, TargetFunction);
    AActor* Target = Cast<AActor>(Query.Object);
    const auto* Property = FindFProperty<FObjectPropertyBase>(Owner->GetClass(), TEXT("CurrentTarget"));
    if (!Target && Property && (!Query.bHasBool || Query.bBool))
        Target = Cast<AActor>(Property->GetObjectPropertyValue_InContainer(Owner));
    // Turn before the montage starts, yaw only; no target keeps the direction she already had.
    if (!Target || Target == Owner || !UVTGCombatStatics::IsAlive(Target))
        return;
    FVector Towards = Target->GetActorLocation() - Owner->GetActorLocation();
    Towards.Z = 0.f;
    if (Towards.IsNearlyZero())
        return;
    FRotator Facing = Owner->GetActorRotation();
    Facing.Yaw = Towards.Rotation().Yaw;
    Owner->SetActorRotation(Facing);
}

void UVTGCombatComponent::LockMovement(bool bLocked)
{
    auto* Character = Cast<ACharacter>(GetOwner());
    UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
    if (!Movement)
        return;
    if (bLocked)
    {
        // The lunge drives the swing's motion itself (see StartAttackLunge); the movement component sits out.
        Movement->StopMovementImmediately();
        Movement->SetMovementMode(MOVE_None);
    }
    else if (Movement->MovementMode == MOVE_None && !VTGCombo::Flag(Character, TEXT("IsDead?"), false))
    {
        // Never hand movement back to a corpse.
        Movement->SetMovementMode(MOVE_Walking);
    }
}

void UVTGCombatComponent::MirrorFlags(bool bAttacking, int32 Depth)
{
    VTGCombo::SetFlag(GetOwner(), TEXT("IsAttacking"), bAttacking);
    VTGCombo::SetInteger(GetOwner(), TEXT("ComboIndex"), bAttacking ? Depth : 0);
}

void UVTGCombatComponent::Log(const FString& Message) const
{
    if (bDebugLog)
        UE_LOG(LogTemp, Display, TEXT("[VTGCombo] %s"), *Message);
}

bool UVTGCombatComponent::IsHeavyHit() const
{
    const UVTGComboTree* Tree = GetActiveTree();
    return Tree && VTGCombat::IsAttack(Current.Action) && Tree->IsFinisher(Current.Move);
}
