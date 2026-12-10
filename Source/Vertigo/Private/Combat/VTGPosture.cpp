#include "Combat/VTGPosture.h"

#include "AIController.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "Blueprint/UserWidget.h"
#include "BrainComponent.h"
#include "Combat/VTGAttackDirector.h"
#include "Combat/VTGComboTree.h"
#include "Combat/VTGCombatComponent.h"
#include "Combat/VTGCombatPresentation.h"
#include "Combat/VTGCombatStatics.h"
#include "Combat/VTGCombatTypes.h"
#include "Combat/VTGHitEffectNotify.h"
#include "Combat/VTGStateCue.h"
#include "Components/ProgressBar.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/KismetSystemLibrary.h"
#include "UI/VTGBossHealthBar.h"
#include "UI/VTGBossHealthBarComponent.h"

const FName UVTGPostureComponent::BarWidgetName(TEXT("ProgressBar_Posture"));
const FName UVTGPostureComponent::ArmorBarWidgetName(TEXT("ProgressBar_Armor"));
const FName UVTGPostureComponent::KitAIState(TEXT("CurrentState"));
const FName UVTGPostureComponent::KitAIHealth(TEXT("CurrentHealth"));
const FName UVTGPostureComponent::KitAIResetState(TEXT("ResetState"));
const FName UVTGPostureComponent::KitToolkitPlaying(TEXT("IsPlayingAbility"));
const FName UVTGPostureComponent::KitToolkitHealth(TEXT("Health"));
// Two kits, two names for the same thing: the notify state over an attack's active frames. Both are
// AnimNotify_PlayMontageNotifyWindow subclasses, so both have a start and an end to read. Matching only the
// first one meant every Boss AI Toolkit attack looked like a montage with no hit window at all - attack armor,
// poise and "act again after being cut off" were all silently off for toolkit enemies.
const TCHAR* UVTGPostureComponent::KitHitWindow = TEXT("HitCollision");
const TCHAR* UVTGPostureComponent::KitHitWindowToolkit = TEXT("Notify_Damage");
TOptional<float> UVTGPostureComponent::ForcedGuardRoll;

namespace VTGPostureKit
{

bool ReadInt(const UObject* Object, FName Name, int64& Out)
{
    const FProperty* Property = Object ? Object->GetClass()->FindPropertyByName(Name) : nullptr;
    if (const FEnumProperty* Enum = CastField<FEnumProperty>(Property))
    {
        Out = Enum->GetUnderlyingProperty()->GetSignedIntPropertyValue(Enum->ContainerPtrToValuePtr<void>(Object));
        return true;
    }
    if (const FNumericProperty* Number = CastField<FNumericProperty>(Property); Number && Number->IsInteger())
    {
        Out = Number->GetSignedIntPropertyValue(Number->ContainerPtrToValuePtr<void>(Object));
        return true;
    }
    return false;
}

bool ReadReal(const UObject* Object, FName Name, double& Out)
{
    const FNumericProperty* Number = Object ? CastField<FNumericProperty>(Object->GetClass()->FindPropertyByName(Name)) : nullptr;
    if (!Number)
        return false;
    const void* Value = Number->ContainerPtrToValuePtr<void>(Object);
    Out = Number->IsFloatingPoint() ? Number->GetFloatingPointPropertyValue(Value) : double(Number->GetSignedIntPropertyValue(Value));
    return true;
}

bool WriteReal(UObject* Object, FName Name, double Value)
{
    FNumericProperty* Number = Object ? CastField<FNumericProperty>(Object->GetClass()->FindPropertyByName(Name)) : nullptr;
    if (!Number || !Number->IsFloatingPoint())
        return false;
    Number->SetFloatingPointPropertyValue(Number->ContainerPtrToValuePtr<void>(Object), Value);
    return true;
}

bool CallBool(UObject* Object, FName Name, bool& Out)
{
    UFunction* Function = Object ? Object->FindFunction(Name) : nullptr;
    const FBoolProperty* Return = Function ? CastField<FBoolProperty>(Function->GetReturnProperty()) : nullptr;
    if (!Return || Function->NumParms != 1)
        return false;
    uint8* Params = static_cast<uint8*>(FMemory_Alloca(Function->ParmsSize));
    FMemory::Memzero(Params, Function->ParmsSize);
    Object->ProcessEvent(Function, Params);
    Out = Return->GetPropertyValue_InContainer(Params);
    return true;
}
} // namespace VTGPostureKit

namespace
{
const TCHAR* PhaseName(EVTGGuardPhase Phase)
{
    switch (Phase)
    {
    case EVTGGuardPhase::Guard:
        return TEXT("guard");
    case EVTGGuardPhase::Armor:
        return TEXT("armor");
    case EVTGGuardPhase::Counter:
        return TEXT("counter");
    default:
        return TEXT("none");
    }
}

/** Sa, swinging: her combat component says the current action is an attack. */
bool IsSaAttack(const AActor* Causer)
{
    const UVTGCombatComponent* Combat = Causer ? Causer->FindComponentByClass<UVTGCombatComponent>() : nullptr;
    return Combat && VTGCombat::IsAttack(Combat->GetCurrentAction());
}

UAnimInstance* AnimOf(const AActor* Owner)
{
    const ACharacter* Character = Cast<ACharacter>(Owner);
    return Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
}

/**
 * The bar's after-break flicker, step by step: how long, how white the bar is, how lit the whole bar is.
 * A light that is failing, not a clean flash: on, out, a stutter, out longer, a weak flick, out, steady,
 * a last dip, back. Sums to UVTGPostureComponent::BarFlashSeconds.
 */
struct FFlickerStep
{
    float Seconds, White, Light;
};
constexpr FFlickerStep Flicker[] = {
    {.05f, 1.f, 1.f}, {.05f, 0.f, .15f}, {.03f, 1.f, 1.f}, {.08f, 0.f, .15f}, {.02f, .7f, .8f},
    {.04f, 0.f, .15f}, {.06f, 1.f, 1.f}, {.04f, 0.f, .3f}, {.08f, .5f, 1.f},
};
constexpr float FlickerSum(int32 I = 0)
{
    return I == UE_ARRAY_COUNT(Flicker) ? 0.f : Flicker[I].Seconds + FlickerSum(I + 1);
}
static_assert(FlickerSum() > UVTGPostureComponent::BarFlashSeconds - .001f && FlickerSum() < UVTGPostureComponent::BarFlashSeconds + .001f,
              "BarFlashSeconds must be the flicker table's length");

/** Where the flicker is at Time seconds in. */
const FFlickerStep& FlickerAt(float Time)
{
    for (const FFlickerStep& Step : Flicker)
    {
        if (Time < Step.Seconds)
            return Step;
        Time -= Step.Seconds;
    }
    return Flicker[UE_ARRAY_COUNT(Flicker) - 1];
}

/** Is this notify one of the two kits' hit windows - the state over an attack's active frames? */
bool IsHitWindow(const FAnimNotifyEvent& Notify)
{
    if (!Notify.NotifyStateClass)
        return false;
    const FString Name = Notify.NotifyStateClass->GetClass()->GetName();
    return Name.Contains(UVTGPostureComponent::KitHitWindow) || Name.Contains(UVTGPostureComponent::KitHitWindowToolkit);
}

/** Share of the bar back during a break with BreakLeft to go: 0 through the flicker, then a steady climb to full. */
float BreakRefill(const FVTGEnemyTypeRow& Type, float BreakLeft)
{
    const float Elapsed = Type.BreakSeconds - BreakLeft;
    const float Climb = Type.BreakSeconds - UVTGPostureComponent::BarFlashSeconds;
    if (Climb <= KINDA_SMALL_NUMBER)
        return BreakLeft <= 0.f ? 1.f : 0.f;
    return FMath::Clamp((Elapsed - UVTGPostureComponent::BarFlashSeconds) / Climb, 0.f, 1.f);
}
} // namespace

UVTGPostureComponent::UVTGPostureComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
}

FDataTableRowHandle UVTGPostureComponent::HitEffectFor(bool bFinisher) const
{
    const FVTGEnemyTypeRow* Type = GetEnemyType();
    if (!Type)
        return {};
    const bool bCrust = Type->MaxArmor > 0.f && (IsArmored() || (bArmorBroken && ArmorBrokeFrame == GFrameCounter));
    FDataTableRowHandle Out = bCrust && !Type->HitEffectWhileArmored.RowName.IsNone() ? Type->HitEffectWhileArmored : Type->HitEffect;
    if (!Out.DataTable || Out.RowName.IsNone())
        return {};
    // Size is the last part of the class: a finisher goes one up, when the table has that size filled in.
    const FString Name = Out.RowName.ToString();
    if (bFinisher && Name.EndsWith(TEXT(".Mid")))
    {
        FDataTableRowHandle Large = Out;
        Large.RowName = FName(Name.LeftChop(4) + TEXT(".Large"));
        if (UVTGStateCues::HasContent(Large))
            return Large;
    }
    return Out;
}

bool UVTGPostureComponent::PlayHitEffect(AActor* Victim, const AActor* Attacker, const FVector& At, const FRotator& Facing)
{
    const UVTGPostureComponent* Self = Victim ? Victim->FindComponentByClass<UVTGPostureComponent>() : nullptr;
    const FDataTableRowHandle Cue = Self ? Self->HitEffectFor(UVTGCombatStatics::IsHeavyHit(Attacker)) : FDataTableRowHandle();
    return !Cue.RowName.IsNone() && UVTGStateCues::PlayStateCueAt(Victim, Cue, At, Facing);
}

bool UVTGPostureComponent::HasHitEffect(const AActor* Victim)
{
    const UVTGPostureComponent* Self = Victim ? Victim->FindComponentByClass<UVTGPostureComponent>() : nullptr;
    const FVTGEnemyTypeRow* Type = Self ? Self->GetEnemyType() : nullptr;
    return Type && (!Type->HitEffect.RowName.IsNone() || !Type->HitEffectWhileArmored.RowName.IsNone());
}

const FVTGEnemyTypeRow* UVTGPostureComponent::GetEnemyType() const
{
    return EnemyType.DataTable ? EnemyType.GetRow<FVTGEnemyTypeRow>(TEXT("UVTGPostureComponent")) : nullptr;
}

float UVTGPostureComponent::GetMaxPosture() const
{
    const FVTGEnemyTypeRow* Type = GetEnemyType();
    return Type ? Type->MaxPosture : 0.f;
}

float UVTGPostureComponent::GetMaxArmor() const
{
    const FVTGEnemyTypeRow* Type = GetEnemyType();
    return Type ? Type->MaxArmor : 0.f;
}

void UVTGPostureComponent::ArmorScalesOf(const AActor* Causer, float& OutPosture, float& OutDamage)
{
    OutPosture = 1.f;
    OutDamage = 1.f;
    const auto* Combat = Causer ? Causer->FindComponentByClass<UVTGCombatComponent>() : nullptr;
    const UVTGComboTree* Tree = Combat ? Combat->GetActiveTree() : nullptr;
    if (!Tree)
        return;
    OutPosture = FMath::Max(0.f, Tree->ArmorPostureScale);
    OutDamage = FMath::Clamp(Tree->ArmorDamageScale, 0.f, 1.f);
}

bool UVTGPostureComponent::Ignores() const
{
    const FVTGEnemyTypeRow* Type = GetEnemyType();
    return !Type || Type->Break == EVTGPostureBreak::None || Type->MaxPosture <= 0.f;
}

bool UVTGPostureComponent::Guards() const
{
    return !Ignores() && GetEnemyType()->GuardAfterHits > 0;
}

void UVTGPostureComponent::EnsureInitialized()
{
    if (bInitialized)
        return;
    bInitialized = true;
    Posture = GetMaxPosture();
    // The crust, for the individuals that wear one. Nothing restores it later: once off, off.
    Armor = bStartArmored && !bArmorBroken ? GetMaxArmor() : 0.f;
    if (bStartArmored && GetMaxArmor() <= 0.f)
        UE_LOG(LogTemp, Warning, TEXT("[VTGCombat] posture: %s starts armoured but its row '%s' has MaxArmor 0, so it has no crust"),
               *GetNameSafe(GetOwner()), *EnemyType.RowName.ToString());
    if (!GetEnemyType())
        UE_LOG(LogTemp, Warning, TEXT("[VTGCombat] posture: %s has no DT_EnemyTypes row picked, it ignores posture"),
               *GetNameSafe(GetOwner()));
}

void UVTGPostureComponent::BeginPlay()
{
    Super::BeginPlay();
    EnsureInitialized();
    if (const FVTGEnemyTypeRow* Type = GetEnemyType())
    {
        // Everything this enemy might play mid-fight, loaded now so the first use does not hitch.
        LoadedCue.Reset();
        LoadedCue.Append(UVTGStateCues::Preload(UVTGStateCues::BreakCueOr(Type->BreakCue)));
        LoadedCue.Append(UVTGStateCues::Preload(Type->HitEffect));
        LoadedCue.Append(UVTGStateCues::Preload(Type->HitEffectWhileArmored));
        for (const FDataTableRowHandle* Cue : {&Type->GuardCue, &Type->ArmorCue, &Type->AttackArmorCue, &Type->PushOffCue,
                                               &Type->PoiseCue, &Type->ArmorBreakCue})
            LoadedCue.Append(UVTGStateCues::Preload(*Cue));
        TArray<const TSoftObjectPtr<UAnimMontage>*> Montages = {&Type->BreakMontage, &Type->GuardMontage,     &Type->CounterMontage, &Type->HitFront,
                                                                &Type->HitBack,      &Type->HitLeft,          &Type->HitRight,
                                                                &Type->ArmorBreakMontage};
        for (const TSoftObjectPtr<UAnimMontage>& FollowUp : Type->FollowUps)
            Montages.Add(&FollowUp);
        for (const TSoftObjectPtr<UAnimMontage>* Montage : Montages)
            if (UAnimMontage* Loaded = Montage->LoadSynchronous())
                LoadedCue.Add(Loaded);
    }
    if (AActor* Owner = GetOwner())
        Owner->OnTakeAnyDamage.AddUniqueDynamic(this, &ThisClass::HandleAnyDamage);
    if (UAnimInstance* Anim = AnimOf(GetOwner()))
    {
        Anim->OnMontageBlendingOut.AddUniqueDynamic(this, &ThisClass::HandleMontageBlendingOut);
        Anim->OnMontageStarted.AddUniqueDynamic(this, &ThisClass::HandleMontageStarted);
        BoundAnim = Anim;
    }
    RefreshBar();
    RefreshArmorBar();
    SyncInterrupt(); // the table, not whatever the toolkit blueprint had in InterruptedBy
}

void UVTGPostureComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    if (AActor* Owner = GetOwner())
        Owner->OnTakeAnyDamage.RemoveDynamic(this, &ThisClass::HandleAnyDamage);
    if (UAnimInstance* Anim = BoundAnim.Get())
    {
        Anim->OnMontageBlendingOut.RemoveDynamic(this, &ThisClass::HandleMontageBlendingOut);
        Anim->OnMontageStarted.RemoveDynamic(this, &ThisClass::HandleMontageStarted);
    }
    BoundAnim.Reset();
    Super::EndPlay(Reason);
}

bool UVTGPostureComponent::IsAttacking(const AActor* Enemy)
{
    if (!Enemy)
        return false;
    if (const auto* Self = Enemy->FindComponentByClass<UVTGPostureComponent>())
        if (Self->Phase == EVTGGuardPhase::Armor || Self->Phase == EVTGGuardPhase::Counter)
            return true;
    for (UActorComponent* Component : Enemy->GetComponents())
    {
        int64 State = 0;
        if (VTGPostureKit::ReadInt(Component, UVTGPostureComponent::KitAIState, State) && Component->GetClass()->GetName().Contains(TEXT("AIBehaviors")))
            return State == UVTGPostureComponent::KitAIAttacking;
        bool bPlaying = false;
        if (VTGPostureKit::CallBool(Component, UVTGPostureComponent::KitToolkitPlaying, bPlaying))
            return bPlaying;
    }
    return false;
}

int32 UVTGPostureComponent::SideOf(const AActor* Enemy, const FVector& From)
{
    if (!Enemy)
        return 0;
    const FVector Local = Enemy->GetActorTransform().InverseTransformVectorNoScale((From - Enemy->GetActorLocation()).GetSafeNormal2D());
    if (Local.IsNearlyZero())
        return 0;
    const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X)); // + = to the enemy's right
    if (FMath::Abs(Yaw) <= 45.f)
        return 0;
    if (FMath::Abs(Yaw) >= 135.f)
        return 1;
    return Yaw > 0.f ? 3 : 2;
}

float UVTGPostureComponent::HitWindowStart(const UAnimMontage* Montage)
{
    if (!Montage)
        return 0.f;
    float Start = Montage->GetPlayLength();
    for (const FAnimNotifyEvent& Notify : Montage->Notifies)
        if (IsHitWindow(Notify))
            Start = FMath::Min(Start, Notify.GetTriggerTime());
    return Start;
}

float UVTGPostureComponent::HitWindowEnd(const UAnimMontage* Montage)
{
    if (!Montage)
        return 0.f;
    float End = -1.f;
    for (const FAnimNotifyEvent& Notify : Montage->Notifies)
        if (IsHitWindow(Notify))
            End = FMath::Max(End, Notify.GetEndTriggerTime());
    return End < 0.f ? Montage->GetPlayLength() : End;
}

float UVTGPostureComponent::PostureFromHit(AActor* Causer, const AActor* Victim, bool bConsume)
{
    const UVTGCombatComponent* Combat = Causer ? Causer->FindComponentByClass<UVTGCombatComponent>() : nullptr;
    if (!Combat || !VTGCombat::IsAttack(Combat->GetCurrentAction()))
        return 0.f;
    float Amount = Combat->GetAttackPosture();
    if (Amount <= 0.f)
        return 0.f;
    const UVTGCombatSettings* Settings = GetDefault<UVTGCombatSettings>();
    if (IsAttacking(Victim))
        Amount *= Settings->CounterPostureMultiplier;
    if (bConsume)
        if (auto* Presentation = Causer->FindComponentByClass<UVTGPlayerPresentationComponent>())
            if (Presentation->ConsumePerfectDodgeFollowUp(Settings->PerfectDodgeFollowUpSeconds))
                Amount *= Settings->PerfectDodgePostureMultiplier;
    return Amount;
}

// ---- the hit, as BP_AI_Base's damage event asks about it ------------------------------------------

float UVTGPostureComponent::ResolveIncomingHit(AActor* Victim, float Damage, AActor* Causer, UAnimMontage* DefaultHitMontage, bool& bReact,
                                               UAnimMontage*& HitMontage)
{
    bReact = true;
    HitMontage = DefaultHitMontage;
    UVTGPostureComponent* Self = Victim ? Victim->FindComponentByClass<UVTGPostureComponent>() : nullptr;
    if (!Self)
        return Damage;
    FVTGIncomingHit Hit;
    Hit.bSaAttack = IsSaAttack(Causer);
    if (Causer)
    {
        Hit.From = Causer->GetActorLocation();
        Hit.Causer = Causer;
        Hit.Side = SideOf(Victim, Hit.From);
        Hit.bFromFront = FVector::DotProduct(Victim->GetActorForwardVector(), (Hit.From - Victim->GetActorLocation()).GetSafeNormal2D()) >= 0.f;
        Hit.bFinisher = UVTGCombatStatics::IsHeavyHit(Causer);
        if (const auto* Combat = Causer->FindComponentByClass<UVTGCombatComponent>())
            if (const UVTGComboTree* Tree = Combat->GetActiveTree())
                Hit.GuardDamageScale = Tree->GuardDamageScale;
        ArmorScalesOf(Causer, Hit.ArmorPostureScale, Hit.ArmorDamageScale);
    }
    return Self->ResolveHit(Damage, Hit, DefaultHitMontage, bReact, HitMontage);
}

float UVTGPostureComponent::ResolveArmoredHit(AActor* Victim, float Damage, AActor* Causer, bool& bReact)
{
    bReact = true;
    UVTGPostureComponent* Self = Victim ? Victim->FindComponentByClass<UVTGPostureComponent>() : nullptr;
    if (!Self)
        return Damage;
    Self->EnsureInitialized();
    if (!Self->IsArmored() || Self->IsOwnerDead())
        return Damage;
    FVTGIncomingHit Hit;
    Hit.bSaAttack = IsSaAttack(Causer);
    Hit.Causer = Causer;
    ArmorScalesOf(Causer, Hit.ArmorPostureScale, Hit.ArmorDamageScale);
    // The shattering hit's reaction is the shatter montage itself, so the kit must not also play its own:
    // one montage slot, and the two would kick each other out.
    const FVTGEnemyTypeRow* Type = Self->GetEnemyType();
    bReact = (!Type || !Type->bArmorBlocksHitReact) && !Self->WouldShatter(Hit);
    return Damage * Hit.ArmorDamageScale;
}

float UVTGPostureComponent::ResolveHit(float Damage, const FVTGIncomingHit& Hit, UAnimMontage* DefaultHitMontage, bool& bReact,
                                       UAnimMontage*& HitMontage)
{
    EnsureInitialized();
    if (Hit.bSaAttack && Hit.Causer)
        LastHitter = const_cast<AActor*>(Hit.Causer);
    const bool bBreaks = WouldBreak(Hit);
    const bool bWasOpen = Phase == EVTGGuardPhase::None;
    const float Out = DecideHit(Damage, Hit, DefaultHitMontage, bReact, HitMontage);
    // A flinch from Sa counts toward the hit-stun limit. Not the breaking hit's knock-back, and not the hit that put
    // the guard up or one taken around it: the guard is already its answer.
    if (bReact && Hit.bSaAttack && !bBreaks && !bBroken && bWasOpen && Phase == EVTGGuardPhase::None)
        NoteReaction();
    return Out;
}

float UVTGPostureComponent::DecideHit(float Damage, const FVTGIncomingHit& Hit, UAnimMontage* DefaultHitMontage, bool& bReact,
                                      UAnimMontage*& HitMontage)
{
    Pending = EGuarded::No;
    ResolvedFrame = GFrameCounter;
    bResolvedBlocked = false;
    bReact = true;
    HitMontage = DefaultHitMontage;
    const FVTGEnemyTypeRow* Type = GetEnemyType();
    if (!Type || IsOwnerDead())
        return Damage;
    const TSoftObjectPtr<UAnimMontage>* Sides[] = {&Type->HitFront, &Type->HitBack, &Type->HitLeft, &Type->HitRight};
    if (UAnimMontage* Side = Sides[FMath::Clamp(Hit.Side, 0, 3)]->LoadSynchronous())
        HitMontage = Side;
    // A crust in front of the posture bar: while it holds, hits do not make it flinch and only the weapon's
    // ArmorDamageScale reaches the flesh. The hit that shatters it plays the shatter montage as its reaction.
    if (IsArmored())
    {
        if (WouldShatter(Hit))
        {
            if (UAnimMontage* Shatter = Type->ArmorBreakMontage.LoadSynchronous())
                HitMontage = Shatter;
        }
        else if (Phase == EVTGGuardPhase::None && IsAttacking(GetOwner()))
        {
            // Its attacks follow the Interrupt columns, the crust's cell; out of an attack the shell decides alone.
            bReact = InterruptAllows(GetCurrentInterruptBy(), Hit.bFinisher);
        }
        else if (Type->bArmorBlocksHitReact)
        {
            bReact = false;
        }
        return Damage * FMath::Clamp(Hit.ArmorDamageScale, 0.f, 1.f);
    }
    // The hit that empties the bar plays the break's knock-back instead, so the two never fight over the slot.
    const bool bBreaks = WouldBreak(Hit);
    if (bBreaks)
        if (UAnimMontage* Break = Type->BreakMontage.LoadSynchronous())
            HitMontage = Break;
    // The Interrupt columns and the montage's windows: this hit is not one that stops this attack now.
    if (!bBreaks && Phase == EVTGGuardPhase::None && IsAttacking(GetOwner()) && !InterruptAllows(GetCurrentInterruptBy(), Hit.bFinisher))
    {
        bReact = false;
        const UAnimInstance* Anim = AnimOf(GetOwner());
        const FAnimMontageInstance* Instance = Anim ? Anim->GetActiveMontageInstance() : nullptr;
        if (Instance && Instance->GetInstanceID() != ArmorCueInstance)
        {
            ArmorCueInstance = Instance->GetInstanceID();
            UVTGStateCues::PlayStateCue(GetOwner(), Type->AttackArmorCue);
        }
        return Damage;
    }
    // An attack past its first blow shrugs the hit off - unless this hit breaks it.
    if (!bBreaks && InAttackArmor())
    {
        bReact = false;
        const UAnimInstance* Anim = AnimOf(GetOwner());
        const FAnimMontageInstance* Instance = Anim ? Anim->GetActiveMontageInstance() : nullptr;
        if (Instance && Instance->GetInstanceID() != ArmorCueInstance)
        {
            ArmorCueInstance = Instance->GetInstanceID();
            UVTGStateCues::PlayStateCue(GetOwner(), Type->AttackArmorCue);
        }
        return Damage;
    }
    // Past its hit-stun limit: no flinch. The hit still counts toward the guard below.
    if (!bBreaks && bPoised && Phase == EVTGGuardPhase::None)
        bReact = false;
    if (bBroken || !Guards())
        return Damage;
    if (Hit.bSaAttack)
        LastHitFrom = Hit.From;

    switch (Phase)
    {
    case EVTGGuardPhase::Guard:
        if (!Hit.bSaAttack || !Hit.bFromFront)
        {
            bGuardPosed = false; // the back is open: it reacts, then the guard pose comes back; the clock keeps running
            return Damage;
        }
        bReact = false;
        Pending = Hit.bFinisher ? EGuarded::BlockedFinisher : EGuarded::Blocked;
        FaceToward(Hit.From);
        PlayMontage(Type->GuardMontage);
        bGuardPosed = true;
        bResolvedBlocked = true;
        PlayGuardCue(*Type, Hit.Causer);
        // Still standing strong: shove her off and answer at once (next tick, outside this hit). Weak: just hold.
        ++BlocksThisGuard;
        if (Type->PushOffAbove > 0.f && Hit.Causer && BlocksThisGuard >= FMath::Max(1, Type->PushOffAfterBlocks) &&
            Posture >= Type->PushOffAbove * Type->MaxPosture - KINDA_SMALL_NUMBER)
        {
            PushOffBy = const_cast<AActor*>(Hit.Causer);
            SetComponentTickEnabled(true);
        }
        return Damage * FMath::Clamp(Hit.GuardDamageScale, 0.f, 1.f);
    case EVTGGuardPhase::Armor:
        bReact = false; // it takes the hit and keeps winding up
        return Damage;
    case EVTGGuardPhase::Counter:
        EndGuard(); // a hit after the swing cuts the recovery short
        return Damage;
    default:
        break;
    }
    if (!Hit.bSaAttack)
        return Damage;
    const UWorld* World = GetWorld();
    const double Now = World ? World->GetTimeSeconds() : 0.0;
    if (LastStringHit < 0.0 || Now - LastStringHit > Type->GuardHitGap)
        StringHits = 0;
    LastStringHit = Now;
    ++StringHits;
    const float Chance = GuardChanceAt(StringHits);
    if (Chance >= 1.f || (Chance > 0.f && ForcedGuardRoll.Get(FMath::FRand()) < Chance))
        RaiseGuard(Hit.From);
    return Damage;
}

float UVTGPostureComponent::GuardChanceAt(int32 Hits) const
{
    const FVTGEnemyTypeRow* Type = GetEnemyType();
    if (!Type || Type->GuardAfterHits <= 0)
        return 0.f;
    if (Hits >= Type->GuardAfterHits)
        return 1.f;
    if (Hits < 2)
        return 0.f;
    return FMath::Clamp(Type->GuardChance + Type->GuardChanceStep * float(Hits - 2), 0.f, 1.f);
}

bool UVTGPostureComponent::InAttackArmor() const
{
    const FVTGEnemyTypeRow* Type = GetEnemyType();
    // The counter combo's swings (Counter phase) are its own attacks; its wind-ups (Armor phase) are armored anyway.
    const bool bOwnAttack = Phase == EVTGGuardPhase::None || Phase == EVTGGuardPhase::Counter;
    const bool bPoisedAttack = bPoised && Phase == EVTGGuardPhase::None;
    if (!Type || !(Type->bAttackArmor || bPoisedAttack) || bBroken || !bOwnAttack || IsOwnerDead() || !IsAttacking(GetOwner()))
        return false;
    const UAnimInstance* Anim = AnimOf(GetOwner());
    const UAnimMontage* Montage = Anim ? Anim->GetCurrentActiveMontage() : nullptr;
    if (!Montage)
        return false;
    // A montage without a hit window is not an attack (a hit reaction, the guard); its "first blow" never comes.
    const float FirstBlow = HitWindowStart(Montage);
    if (FirstBlow >= Montage->GetPlayLength())
        return false;
    return bPoisedAttack || Anim->Montage_GetPosition(Montage) >= FirstBlow;
}

bool UVTGPostureComponent::WouldShatter(const FVTGIncomingHit& Hit) const
{
    if (!IsArmored() || bBroken || Ignores() || !Hit.bSaAttack || !Hit.Causer)
        return false;
    const float Amount = PostureFromHit(const_cast<AActor*>(Hit.Causer), GetOwner(), false) * FMath::Max(0.f, Hit.ArmorPostureScale);
    return Amount > 0.f && Amount >= Armor - KINDA_SMALL_NUMBER;
}

bool UVTGPostureComponent::WouldBreak(const FVTGIncomingHit& Hit) const
{
    // Nothing reaches the posture bar while the crust is in front of it.
    if (bBroken || Ignores() || IsArmored() || !Hit.bSaAttack || !Hit.Causer)
        return false;
    float Amount = PostureFromHit(const_cast<AActor*>(Hit.Causer), GetOwner(), false);
    const FVTGEnemyTypeRow* Type = GetEnemyType();
    if (Phase == EVTGGuardPhase::Guard && Hit.bFromFront)
        Amount *= Hit.bFinisher ? Type->GuardFinisherPostureMultiplier : Type->GuardPostureMultiplier;
    return Amount > 0.f && Amount >= Posture - KINDA_SMALL_NUMBER;
}

bool UVTGPostureComponent::BlocksHitFrom(const AActor* Victim, const AActor* Attacker)
{
    const UVTGPostureComponent* Self = Victim ? Victim->FindComponentByClass<UVTGPostureComponent>() : nullptr;
    if (!Self || !Attacker)
        return false;
    if (Self->ResolvedFrame == GFrameCounter)
        return Self->bResolvedBlocked;
    // Not decided yet this frame: the same test ResolveHit's Guard case is about to make.
    if (Self->Phase != EVTGGuardPhase::Guard || Self->bBroken || !Self->Guards() || Self->IsOwnerDead() || !IsSaAttack(Attacker))
        return false;
    return FVector::DotProduct(Victim->GetActorForwardVector(),
                               (Attacker->GetActorLocation() - Victim->GetActorLocation()).GetSafeNormal2D()) >= 0.f;
}

void UVTGPostureComponent::PlayGuardCue(const FVTGEnemyTypeRow& Type, const AActor* Causer)
{
    AActor* Owner = GetOwner();
    if (!Causer)
    {
        UVTGStateCues::PlayStateCue(Owner, Type.GuardCue);
        return;
    }
    // Exactly where the normal impact effect would have gone, which UVTGHitEffectNotify now skips for this hit.
    const UVTGHitEffectNotify* OpenBar = UVTGHitEffectNotify::OpenOn(Causer);
    const FVector At = UVTGHitEffectNotify::ImpactPoint(Causer, Owner, OpenBar ? OpenBar->Socket : NAME_None,
                                                        OpenBar ? OpenBar->Offset : FVector::ZeroVector);
    const FRotator Toward = (Owner->GetActorLocation() - Causer->GetActorLocation()).GetSafeNormal2D().Rotation();
    UVTGStateCues::PlayStateCueAt(Owner, Type.GuardCue, At, Toward);
}

void UVTGPostureComponent::HandleAnyDamage(AActor* Damaged, float Damage, const UDamageType* DamageType, AController* InstigatedBy,
                                           AActor* Causer)
{
    const EGuarded Guarded = Pending;
    Pending = EGuarded::No;
    EnsureInitialized();
    if (Ignores() || bBroken || IsOwnerDead())
        return;
    float Amount = PostureFromHit(Causer, GetOwner(), true);
    if (Amount <= 0.f)
        return;
    const FVTGEnemyTypeRow* Type = GetEnemyType();
    // The crust takes it instead, scaled by what this weapon is worth against a shell. This is where the
    // hammer earns its place: the move's own posture is the same, the scale is what differs.
    if (IsArmored())
    {
        float PostureScale = 1.f, DamageScale = 1.f;
        ArmorScalesOf(Causer, PostureScale, DamageScale);
        // The shell absorbed its share of the blow. Both kits have already taken the whole of it off health
        // by now, so this is where the difference is paid back - same frame, before anything reads health again.
        GiveBackHealth(Damage * (1.f - FMath::Clamp(DamageScale, 0.f, 1.f)));
        const float TookArmor = ApplyPosture(Amount * PostureScale);
        // The shell held: no flinch. (When it shattered, BreakArmor already owns the animation.)
        // Not when the toolkit was allowed to stop an attack for this hit: then the reaction is the point.
        if (!bArmorBroken && Type->bArmorBlocksHitReact && !(bAttackingAtSync && InterruptAllows(RuleAtSync, UVTGCombatStatics::IsHeavyHit(Causer))))
            SwallowReaction();
        UE_LOG(LogTemp, Display, TEXT("[VTGCombat] armor: %s -%.1f (%s x%.2f, %.0f%% damage through) -> %.0f / %.0f%s"),
               *GetNameSafe(GetOwner()), TookArmor, *GetNameSafe(Causer), PostureScale, DamageScale * 100.f, Armor, GetMaxArmor(),
               bArmorBroken ? TEXT("  SHATTER") : TEXT(""));
        return;
    }
    if (Guarded == EGuarded::Blocked)
        Amount *= Type->GuardPostureMultiplier;
    else if (Guarded == EGuarded::BlockedFinisher)
        Amount *= Type->GuardFinisherPostureMultiplier;
    const float Taken = ApplyPosture(Amount);
    // One line per hit, the numbers the Combat Lab is tuning.
    UE_LOG(LogTemp, Display, TEXT("[VTGCombat] posture: %s -%.1f (%s)%s -> %.0f / %.0f%s"), *GetNameSafe(GetOwner()), Taken,
           *GetNameSafe(Causer),
           Guarded == EGuarded::Blocked ? TEXT(" blocked") : Guarded == EGuarded::BlockedFinisher ? TEXT(" blocked finisher") : TEXT(""), Posture,
           GetMaxPosture(), bBroken ? TEXT("  BREAK") : TEXT(""));
}

float UVTGPostureComponent::ApplyPosture(float Amount)
{
    EnsureInitialized();
    if (Ignores() || bBroken || Amount <= 0.f)
        return 0.f;
    // The crust is in front of the bar: it is drained first, it never refills, and when it empties it is gone.
    if (IsArmored())
    {
        const float TookArmor = FMath::Min(Amount, Armor);
        Armor -= TookArmor;
        SinceHit = 0.f;
        if (Armor <= KINDA_SMALL_NUMBER)
        {
            Armor = 0.f;
            if (!IsOwnerDead())
                BreakArmor();
        }
        RefreshArmorBar();
        RefreshBar();
        return TookArmor;
    }
    const float Taken = FMath::Min(Amount, Posture);
    Posture -= Taken;
    SinceHit = 0.f;
    SetComponentTickEnabled(true);
    if (Posture <= KINDA_SMALL_NUMBER)
    {
        Posture = 0.f;
        if (!IsOwnerDead())
            BeginBreak();
    }
    RefreshBar();
    return Taken;
}

bool UVTGPostureComponent::IsOwnerDead() const
{
    const AActor* Owner = GetOwner();
    if (!Owner || Owner->IsActorBeingDestroyed())
        return true;
    double Health = 0.0;
    if (VTGPostureKit::ReadReal(Owner, UVTGPostureComponent::KitAIHealth, Health))
        return Health <= 0.0;
    for (const UActorComponent* Component : Owner->GetComponents())
        if (Component->GetClass()->FindFunctionByName(UVTGPostureComponent::KitToolkitPlaying) &&
            VTGPostureKit::ReadReal(Component, UVTGPostureComponent::KitToolkitHealth, Health))
            return Health <= 0.0;
    return false;
}

// ---- break --------------------------------------------------------------------------------------

void UVTGPostureComponent::BeginBreak()
{
    const FVTGEnemyTypeRow* Type = GetEnemyType();
    bBroken = true;
    BreakLeft = Type->BreakSeconds;
    // A break beats whatever the guard was doing, the counter and its combo included, and ends any poise.
    Counter.Reset();
    FollowUpsLeft = 0;
    PushOffBy.Reset();
    bAttackCut = false;
    EndPoise();
    StringHits = 0;
    LastStringHit = -1.0;
    SetPhase(EVTGGuardPhase::None);
    PauseBrain(TEXT("Posture break"));
    CancelKitAbilities();
    RecoverLeft = 0.f;
    // The push-back runs with the break montage: straight back from where he faces, the way he reels.
    PushLeft = 0.f;
    if (Type->BreakPushDistance > 0.f && GetOwner()->GetRootComponent())
    {
        PushDirection = -GetOwner()->GetActorForwardVector().GetSafeNormal2D() * Type->BreakPushDistance;
        PushLeft = Type->BreakPushSeconds;
    }
    if (ACharacter* Character = Cast<ACharacter>(GetOwner()))
    {
        if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
            Movement->StopMovementImmediately();
        // The breaking hit usually started the knock-back already (ResolveHit swapped it in); do not restart it.
        const UAnimMontage* Break = Type->BreakMontage.LoadSynchronous();
        const UAnimInstance* Anim = AnimOf(Character);
        if (!Break || !Anim || !Anim->Montage_IsPlaying(Break))
        {
            Character->StopAnimMontage();
            PlayMontage(Type->BreakMontage);
        }
    }
    UE_LOG(LogTemp, Display, TEXT("[VTGCombat] posture break: %s (%s) for %.2fs, %s"), *GetNameSafe(GetOwner()),
           *EnemyType.RowName.ToString(), Type->BreakSeconds, *UEnum::GetValueAsString(Type->Break));
    UVTGStateCues::PlayStateCue(GetOwner(), UVTGStateCues::BreakCueOr(Type->BreakCue));
    OnPostureBroken.Broadcast(Type->Break);
}

void UVTGPostureComponent::HideCrust()
{
    AActor* Owner = GetOwner();
    if (!Owner)
        return;
    for (const FName& Name : CrustComponents)
    {
        bool bFound = false;
        for (UActorComponent* Component : Owner->GetComponents())
        {
            if (Component->GetFName() != Name)
                continue;
            bFound = true;
            if (auto* Scene = Cast<USceneComponent>(Component))
            {
                Scene->SetHiddenInGame(true);
                Scene->SetVisibility(false, true);
            }
            // The shell was something her swings could land on; off means off, collision too.
            if (auto* Primitive = Cast<UPrimitiveComponent>(Component))
                Primitive->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        }
        if (!bFound)
            UE_LOG(LogTemp, Warning, TEXT("[VTGCombat] armor: %s has no component named '%s' to take off"), *GetNameSafe(Owner),
                   *Name.ToString());
    }
}

void UVTGPostureComponent::GiveBackHealth(float Amount)
{
    AActor* Owner = GetOwner();
    if (!Owner || Amount <= 0.f)
        return;
    // Whichever kit this enemy comes from: BP_AI_Base keeps CurrentHealth on the actor, the Boss AI
    // Toolkit keeps Health on its behavior component. Max comes from the same place, so a shell can
    // never heal past full (see Docs/Combat/CombatLevelNote - health is only ever written clamped).
    auto Restore = [Amount](UObject* On, FName Health, FName Max) {
        double Now = 0.0, Ceiling = 0.0;
        if (!VTGPostureKit::ReadReal(On, Health, Now))
            return false;
        const double Want = VTGPostureKit::ReadReal(On, Max, Ceiling) && Ceiling > 0.0 ? FMath::Min(Now + Amount, Ceiling) : Now + Amount;
        return VTGPostureKit::WriteReal(On, Health, Want);
    };
    if (Restore(Owner, KitAIHealth, FName("MaxHealth")))
        return;
    for (UActorComponent* Component : Owner->GetComponents())
        if (Component->GetClass()->FindFunctionByName(KitToolkitPlaying) && Restore(Component, KitToolkitHealth, FName("MaxHealth")))
            return;
}

void UVTGPostureComponent::BreakArmor()
{
    const FVTGEnemyTypeRow* Type = GetEnemyType();
    if (!Type || bArmorBroken)
        return;
    Armor = 0.f;
    bArmorBroken = true;
    ArmorBrokeFrame = GFrameCounter;
    // The same stop a posture break is, and for the same reason: pausing the behaviour tree does not touch an
    // attack that is already playing. Cutting the montage is what closes its hit window - both kits put the
    // window on the montage as a notify state - and the paused tree is what keeps it from starting another.
    bBroken = true;
    bBreakIsArmor = true;
    BreakLeft = Type->ArmorBreakSeconds;
    Counter.Reset();
    FollowUpsLeft = 0;
    PushOffBy.Reset();
    bAttackCut = false;
    EndPoise();
    StringHits = 0;
    LastStringHit = -1.0;
    SetPhase(EVTGGuardPhase::None);
    PauseBrain(TEXT("Armor break"));
    CancelKitAbilities();
    RecoverLeft = 0.f;
    PushLeft = 0.f;
    if (ACharacter* Character = Cast<ACharacter>(GetOwner()))
    {
        if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
            Movement->StopMovementImmediately();
        // The shattering hit usually started it already (the hit reaction swapped it in); do not restart it.
        const UAnimMontage* Shatter = Type->ArmorBreakMontage.LoadSynchronous();
        const UAnimInstance* Anim = AnimOf(Character);
        if (!Shatter || !Anim || !Anim->Montage_IsPlaying(Shatter))
        {
            Character->StopAnimMontage();
            PlayMontage(Type->ArmorBreakMontage);
        }
    }
    SetComponentTickEnabled(true);
    UE_LOG(LogTemp, Display, TEXT("[VTGCombat] armor break: %s (%s) open for %.2fs, no shell from here on"), *GetNameSafe(GetOwner()),
           *EnemyType.RowName.ToString(), Type->ArmorBreakSeconds);
    UVTGStateCues::PlayStateCue(GetOwner(), Type->ArmorBreakCue);
    HideCrust();
    OnArmorBroken.Broadcast();
    RefreshArmorBar();
}

void UVTGPostureComponent::EndBreak()
{
    const bool bWasArmor = bBreakIsArmor;
    bBroken = false;
    bBreakIsArmor = false;
    Posture = GetMaxPosture();
    SinceHit = 0.f;
    const bool bDead = IsOwnerDead();
    ResumeBrain(bWasArmor ? TEXT("Armor break over") : TEXT("Posture break over"));
    if (bWasArmor)
    {
        // Its attack task may still be waiting out the swing the shatter cut short.
        if (!bDead)
            RestartBrain();
        // The posture bar was never drained, so there is nothing to flash back: it simply becomes the bar now.
        RecoverLeft = 0.f;
        SetComponentTickEnabled(WantsTick());
        RefreshArmorBar();
        RefreshBar();
        return;
    }
    RecoverLeft = bDead ? 0.f : BarRecoverSeconds;
    SetComponentTickEnabled(RecoverLeft > 0.f);
    if (!bDead)
        OnPostureRecovered.Broadcast();
}

// ---- guard --------------------------------------------------------------------------------------

void UVTGPostureComponent::SetPhase(EVTGGuardPhase Next)
{
    if (Phase == Next)
        return;
    Phase = Next;
    UE_LOG(LogTemp, Display, TEXT("[VTGCombat] guard: %s -> %s"), *GetNameSafe(GetOwner()), PhaseName(Next));
    OnGuardPhaseChanged.Broadcast(Next);
    if (WantsTick())
        SetComponentTickEnabled(true);
}

void UVTGPostureComponent::RaiseGuard(const FVector& Toward)
{
    const FVTGEnemyTypeRow* Type = GetEnemyType();
    GuardLeft = Type->GuardSeconds;
    bGuardPosed = false;
    StringHits = 0;
    LastStringHit = -1.0;
    BlocksThisGuard = 0;
    PushOffBy.Reset();
    bAttackCut = false;
    EndPoise();
    PauseBrain(TEXT("Guard"));
    FaceToward(Toward);
    SetPhase(EVTGGuardPhase::Guard);
}

AActor* UVTGPostureComponent::ComboTarget() const
{
    return LastHitter.Get();
}

void UVTGPostureComponent::StartCounter()
{
    const FVTGEnemyTypeRow* Type = GetEnemyType();
    UAnimMontage* Montage = Type ? Type->CounterMontage.LoadSynchronous() : nullptr;
    const int32 Usable = Type ? Type->FollowUps.Num() : 0;
    FollowUpsLeft = Usable > 0 ? FMath::RandRange(FMath::Max(0, Type->FollowUpsMin), FMath::Max(Type->FollowUpsMin, Type->FollowUpsMax)) : 0;
    if (!Cast<ACharacter>(GetOwner()) || !Montage || !PlayComboMove(Montage))
    {
        EndGuard();
        return;
    }
    UVTGStateCues::PlayStateCue(GetOwner(), Type->ArmorCue);
}

bool UVTGPostureComponent::PlayComboMove(UAnimMontage* Montage)
{
    ACharacter* Character = Cast<ACharacter>(GetOwner());
    if (!Character || !Montage)
        return false;
    const AActor* Target = ComboTarget();
    FaceToward(Target ? Target->GetActorLocation() : LastHitFrom);
    Character->StopAnimMontage();
    if (Character->PlayAnimMontage(Montage) <= 0.f)
        return false;
    const FVTGEnemyTypeRow* Type = GetEnemyType();
    Counter = Montage;
    ArmorUntil = HitWindowStart(Montage);
    // Hand over once its blows are out, skipping the recovery; a move with no hit window plays out.
    ChainAt = FMath::Min(HitWindowEnd(Montage) + (Type ? Type->FollowUpGap : 0.f), Montage->GetPlayLength());
    SetPhase(EVTGGuardPhase::Armor);
    UVTGAttackDirectorStatics::WarnIncomingAttack(GetOwner(), FMath::Max(.3f, ArmorUntil));
    UE_LOG(LogTemp, Display, TEXT("[VTGCombat] combo: %s plays %s (%d more)"), *GetNameSafe(GetOwner()), *Montage->GetName(), FollowUpsLeft);
    return true;
}

bool UVTGPostureComponent::ChainNext()
{
    const FVTGEnemyTypeRow* Type = GetEnemyType();
    const AActor* Target = ComboTarget();
    if (!Type || FollowUpsLeft <= 0 || bBroken || IsOwnerDead() || !Target || Target->IsActorBeingDestroyed())
        return false;
    // Any move but the one just thrown, when there is a choice.
    TArray<UAnimMontage*> Choices;
    for (const TSoftObjectPtr<UAnimMontage>& FollowUp : Type->FollowUps)
        if (UAnimMontage* Loaded = FollowUp.LoadSynchronous())
            Choices.AddUnique(Loaded);
    if (Choices.Num() > 1)
        Choices.Remove(Counter.Get());
    if (Choices.IsEmpty())
        return false;
    --FollowUpsLeft;
    return PlayComboMove(Choices[FMath::RandHelper(Choices.Num())]);
}

void UVTGPostureComponent::PushOff()
{
    const FVTGEnemyTypeRow* Type = GetEnemyType();
    AActor* By = PushOffBy.Get();
    PushOffBy.Reset();
    if (!Type || !By || Phase != EVTGGuardPhase::Guard || bBroken)
        return;
    LastHitter = By;
    if (auto* Presentation = By->FindComponentByClass<UVTGPlayerPresentationComponent>())
        Presentation->PlayShove(GetOwner()->GetActorLocation(), Type->PushOffDistance, Type->PushOffStun);
    else if (auto* Combat = By->FindComponentByClass<UVTGCombatComponent>())
        Combat->Interrupt(true);
    UVTGStateCues::PlayStateCue(GetOwner(), Type->PushOffCue);
    UE_LOG(LogTemp, Display, TEXT("[VTGCombat] guard: %s shoves %s off (bar %.0f / %.0f)"), *GetNameSafe(GetOwner()), *GetNameSafe(By), Posture,
           Type->MaxPosture);
    StartCounter();
}

void UVTGPostureComponent::EndGuard()
{
    Counter.Reset();
    FollowUpsLeft = 0;
    PushOffBy.Reset();
    StringHits = 0;
    LastStringHit = -1.0;
    SetPhase(EVTGGuardPhase::None);
    if (!bBroken)
        ResumeBrain(TEXT("Guard over"));
}

void UVTGPostureComponent::PauseBrain(const TCHAR* Why)
{
    const APawn* Pawn = Cast<APawn>(GetOwner());
    AAIController* AI = Pawn ? Cast<AAIController>(Pawn->GetController()) : nullptr;
    if (!AI)
        return;
    AI->StopMovement();
    if (UBrainComponent* Brain = AI->GetBrainComponent(); Brain && !bPausedBrain && Brain->IsRunning())
    {
        Brain->PauseLogic(Why);
        bPausedBrain = true;
    }
}

void UVTGPostureComponent::CancelKitAbilities()
{
    // Boss AI Toolkit: BPC_Boss_Behavior keeps the spawned ability actors in ActiveAbilities. An Area ability
    // puts its telegraph down on BeginPlay and only takes it away when its damage notify fires - which a cut
    // montage never reaches. DestroyAbility is the toolkit's own cleanup (RemoveTelegraph + DestroyActor);
    // its ResetAbility timer drops the dead entries later.
    AActor* Owner = GetOwner();
    if (!Owner)
        return;
    for (UActorComponent* Component : Owner->GetComponents())
    {
        const FArrayProperty* List = Component ? FindFProperty<FArrayProperty>(Component->GetClass(), TEXT("ActiveAbilities")) : nullptr;
        const FObjectPropertyBase* Inner = List ? CastField<FObjectPropertyBase>(List->Inner) : nullptr;
        if (!Inner)
            continue;
        TArray<AActor*, TInlineAllocator<4>> Abilities;
        FScriptArrayHelper Array(List, List->ContainerPtrToValuePtr<void>(Component));
        for (int32 Index = 0; Index < Array.Num(); ++Index)
            if (AActor* Ability = Cast<AActor>(Inner->GetObjectPropertyValue(Array.GetRawPtr(Index))); IsValid(Ability))
                Abilities.Add(Ability);
        for (AActor* Ability : Abilities)
            if (UFunction* Destroy = Ability->FindFunction(TEXT("DestroyAbility")); Destroy && Destroy->NumParms == 0)
            {
                UE_LOG(LogTemp, Display, TEXT("[VTGCombat] break cancels %s's %s"), *GetNameSafe(Owner), *GetNameSafe(Ability));
                Ability->ProcessEvent(Destroy, nullptr);
            }
    }
}

void UVTGPostureComponent::ResumeBrain(const TCHAR* Why)
{
    if (!bPausedBrain)
        return;
    bPausedBrain = false;
    if (IsOwnerDead())
        return;
    const APawn* Pawn = Cast<APawn>(GetOwner());
    if (AAIController* AI = Pawn ? Cast<AAIController>(Pawn->GetController()) : nullptr)
        if (UBrainComponent* Brain = AI->GetBrainComponent())
            Brain->ResumeLogic(Why);
}

void UVTGPostureComponent::FaceToward(const FVector& Where)
{
    AActor* Owner = GetOwner();
    const FVector To = Owner ? (Where - Owner->GetActorLocation()).GetSafeNormal2D() : FVector::ZeroVector;
    if (!To.IsNearlyZero())
        Owner->SetActorRotation(FRotator(0.f, To.Rotation().Yaw, 0.f));
}

UAnimMontage* UVTGPostureComponent::PlayMontage(const TSoftObjectPtr<UAnimMontage>& Montage)
{
    ACharacter* Character = Cast<ACharacter>(GetOwner());
    UAnimMontage* Loaded = Montage.LoadSynchronous();
    return Character && Loaded && Character->PlayAnimMontage(Loaded) > 0.f ? Loaded : nullptr;
}

bool UVTGPostureComponent::WantsTick() const
{
    return bWatchAttack || (!Ignores() && (bBroken || RecoverLeft > 0.f || PushLeft > 0.f || Posture < GetMaxPosture() || Phase != EVTGGuardPhase::None ||
                          bPoised || bAttackCut || PushOffBy.IsValid() || !ReactTimes.IsEmpty()));
}

// ---- clock --------------------------------------------------------------------------------------

void UVTGPostureComponent::Advance(float Seconds)
{
    EnsureInitialized();
    const FVTGEnemyTypeRow* Type = GetEnemyType();
    if (!Type || IsOwnerDead())
    {
        if (Phase != EVTGGuardPhase::None)
            EndGuard();
        SetComponentTickEnabled(false);
        RefreshBar();
        RefreshArmorBar();
        return;
    }
    if (!bBroken && RecoverLeft > 0.f)
        RecoverLeft = FMath::Max(0.f, RecoverLeft - Seconds);
    Clock += Seconds;
    ReactTimes.RemoveAll([&](double At) { return Clock - At > Type->PoiseWindow; });
    if (bBroken)
    {
        BreakLeft -= Seconds;
        if (BreakLeft <= 0.f)
            EndBreak();
        else if (!bBreakIsArmor)
            Posture = Type->MaxPosture * BreakRefill(*Type, BreakLeft);
    }
    else if (Posture < Type->MaxPosture)
    {
        SinceHit += Seconds;
        if (SinceHit >= Type->RegenDelay)
            Posture = FMath::Min(Type->MaxPosture, Posture + Type->RegenPerSecond * Seconds);
    }

    UAnimInstance* Anim = AnimOf(GetOwner());
    if (Phase == EVTGGuardPhase::Guard && PushOffBy.IsValid())
        PushOff();
    else if (Phase == EVTGGuardPhase::Guard)
    {
        // The guard pose waits for the hit reaction that raised it to finish.
        if (!bGuardPosed && (!Anim || !Anim->IsAnyMontagePlaying()))
        {
            PlayMontage(Type->GuardMontage);
            bGuardPosed = true;
        }
        // The clock runs only while the guard is visibly up: the player always gets to see it before the counter.
        if (bGuardPosed)
            GuardLeft -= Seconds;
        if (GuardLeft <= 0.f)
            StartCounter();
    }
    else if (Phase == EVTGGuardPhase::Armor || Phase == EVTGGuardPhase::Counter)
    {
        UAnimMontage* Montage = Counter.Get();
        if (!Anim || !Montage || !Anim->Montage_IsPlaying(Montage))
        {
            if (!ChainNext())
                EndGuard();
        }
        else
        {
            const float At = Anim->Montage_GetPosition(Montage);
            if (Phase == EVTGGuardPhase::Armor && At >= ArmorUntil)
                SetPhase(EVTGGuardPhase::Counter);
            if (Phase == EVTGGuardPhase::Counter && FollowUpsLeft > 0 && At >= ChainAt && !ChainNext())
                FollowUpsLeft = 0; // nothing to chain into: this one plays out
        }
    }

    // Poise: waits for its next attack, armors that one to its end, then lets go.
    if (bPoised)
    {
        const FAnimMontageInstance* Instance = Anim ? Anim->GetActiveMontageInstance() : nullptr;
        const bool bAttackMontage = Instance && Instance->Montage && HitWindowStart(Instance->Montage) < Instance->Montage->GetPlayLength();
        if (PoiseInstance == INDEX_NONE && bAttackMontage && Phase == EVTGGuardPhase::None && IsAttacking(GetOwner()))
            PoiseInstance = Instance->GetInstanceID();
        if (PoiseInstance != INDEX_NONE ? !Instance || Instance->GetInstanceID() != PoiseInstance : (PoiseLeft -= Seconds) <= 0.f)
            EndPoise();
    }

    // An attack was cut off: once the hit reaction is over, the AI starts again instead of waiting that attack out.
    if (bAttackCut && Phase == EVTGGuardPhase::None && !bBroken && !bPausedBrain)
    {
        // GetCurrentActiveMontage skips montages already blending out: the reaction letting go is enough.
        const UAnimMontage* Playing = Anim ? Anim->GetCurrentActiveMontage() : nullptr;
        if (!Anim || (Playing && HitWindowStart(Playing) < Playing->GetPlayLength()))
            bAttackCut = false; // already swinging again
        else if (!Playing)
        {
            bAttackCut = false;
            RestartBrain();
        }
    }
    if (!WantsTick())
        SetComponentTickEnabled(false);
    RefreshBar();
    RefreshArmorBar();
}

void UVTGPostureComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    // World time, not this actor's: enemies freeze themselves for hit stop (CustomTimeDilation 0),
    // and a break or guard that paused on every hit would last as long as the player kept hitting.
    const UWorld* World = GetWorld();
    // The push-back is the opposite: it belongs to the animation, so it runs on this actor's clock (DeltaTime
    // is already scaled by CustomTimeDilation) and holds still through hit stop the way the montage does.
    SyncInterrupt();
    AdvancePush(DeltaTime);
    AdvanceStepIn(DeltaTime);
    Advance(World ? World->GetDeltaSeconds() : DeltaTime);
    WarnWindUp();
}

void UVTGPostureComponent::WarnWindUp()
{
    AActor* Owner = GetOwner();
    auto* Feedback = Owner ? Owner->FindComponentByClass<UVTGEnemyFeedbackComponent>() : nullptr;
    if (!Feedback || !Feedback->WarningEffect || IsOwnerDead())
        return;
    const UAnimInstance* Anim = AnimOf(Owner);
    const UAnimMontage* Montage = Anim ? Anim->GetCurrentActiveMontage() : nullptr;
    if (!Montage)
        return;
    // "VTG Attack Warning" windows on the montage say exactly when, each on its own: a two-swing attack
    // draws one before each swing and goes dark in between. Without any: an attack is a montage with a hit
    // window, and the wind-up is everything before the first window opens.
    const float Position = Anim->Montage_GetPosition(Montage);
    bool bAnyWindow = false;
    float Until = -1.f;
    for (const FAnimNotifyEvent& Notify : Montage->Notifies)
        if (Cast<UVTGAttackWarningNotify>(Notify.NotifyStateClass))
        {
            bAnyWindow = true;
            if (Position >= Notify.GetTriggerTime() && Position < Notify.GetEndTriggerTime())
                Until = FMath::Max(Until, Notify.GetEndTriggerTime());
        }
    if (!bAnyWindow)
    {
        if (Feedback->bWarnOnlyWhereMarked)
            return;
        Until = HitWindowStart(Montage);
        if (Until >= Montage->GetPlayLength() || Position >= Until)
            return;
    }
    if (Until < 0.f)
        return;
    const float Rate = FMath::Max(KINDA_SMALL_NUMBER, FMath::Abs(Anim->Montage_GetPlayRate(Montage) * Montage->RateScale));
    Feedback->ShowAttackWarning((Until - Position) / Rate);
}

bool UVTGPostureComponent::IsFreshReaction(const UAnimInstance* Anim, const UAnimMontage* Montage) const
{
    if (!Anim || !Montage)
        return false;
    // An attack keeps playing - that is what the shell is for.
    if (HitWindowStart(Montage) < Montage->GetPlayLength())
        return false;
    if (const FVTGEnemyTypeRow* Type = GetEnemyType())
        if (Montage == Type->BreakMontage.Get() || Montage == Type->ArmorBreakMontage.Get())
            return false;
    // Only one that has just begun: a long intro that was already playing is not a reaction to this hit.
    return Anim->Montage_GetPosition(Montage) <= .1f;
}

void UVTGPostureComponent::SwallowReaction()
{
    const UWorld* World = GetWorld();
    SwallowReactsUntil = World ? World->GetTimeSeconds() + .1 : -1.0;
    ACharacter* Character = Cast<ACharacter>(GetOwner());
    UAnimInstance* Anim = AnimOf(Character);
    UAnimMontage* Playing = Anim ? Anim->GetCurrentActiveMontage() : nullptr;
    if (IsFreshReaction(Anim, Playing))
        Anim->Montage_Stop(.05f, Playing);
}

EVTGInterruptBy UVTGPostureComponent::GetInterruptRule() const
{
    const FVTGEnemyTypeRow* Type = GetEnemyType();
    if (!Type)
        return EVTGInterruptBy::Anything;
    return IsArmored() ? Type->InterruptWhileArmored : Type->Interrupt;
}

EVTGInterruptBy UVTGPostureComponent::GetCurrentInterruptBy() const
{
    const UAnimInstance* Anim = AnimOf(GetOwner());
    const UAnimMontage* Montage = Anim ? Anim->GetCurrentActiveMontage() : nullptr;
    if (Montage && HitWindowStart(Montage) < Montage->GetPlayLength() &&
        !UVTGInterruptibleNotify::IsInterruptibleAt(Montage, Anim->Montage_GetPosition(Montage)))
        return EVTGInterruptBy::Nothing;
    return GetInterruptRule();
}

void UVTGPostureComponent::SyncInterrupt()
{
    AActor* Owner = GetOwner();
    if (!Owner || !GetEnemyType())
        return;
    const UAnimInstance* Anim = AnimOf(Owner);
    const UAnimMontage* Playing = Anim ? Anim->GetCurrentActiveMontage() : nullptr;
    const bool bAttackMontage = Playing && HitWindowStart(Playing) < Playing->GetPlayLength();
    if (!bAttackMontage)
        bWatchAttack = false;
    bAttackingAtSync = bAttackMontage && IsAttacking(Owner);
    RuleAtSync = GetCurrentInterruptBy();
    // The toolkit's own field: E_HitType Light / Heavy, matched by display name so a reordered enum still maps.
    for (UActorComponent* Component : Owner->GetComponents())
    {
        auto* List = Component ? FindFProperty<FArrayProperty>(Component->GetClass(), TEXT("InterruptedBy")) : nullptr;
        const auto* Inner = List ? CastField<FByteProperty>(List->Inner) : nullptr;
        if (!Inner || !Inner->Enum)
            continue;
        TArray<uint8, TInlineAllocator<2>> Want;
        for (int32 Index = 0; Index < Inner->Enum->NumEnums() - 1; ++Index)
        {
            const bool bHeavy = Inner->Enum->GetDisplayNameTextByIndex(Index).ToString().Contains(TEXT("Heavy"));
            if (InterruptAllows(RuleAtSync, bHeavy))
                Want.Add(uint8(Inner->Enum->GetValueByIndex(Index)));
        }
        FScriptArrayHelper Array(List, List->ContainerPtrToValuePtr<void>(Component));
        bool bSame = Array.Num() == Want.Num();
        for (int32 Index = 0; bSame && Index < Want.Num(); ++Index)
            bSame = *Array.GetRawPtr(Index) == Want[Index];
        if (!bSame)
        {
            Array.Resize(Want.Num());
            for (int32 Index = 0; Index < Want.Num(); ++Index)
                *Array.GetRawPtr(Index) = Want[Index];
        }
        break;
    }
}

void UVTGPostureComponent::HandleMontageStarted(UAnimMontage* Montage)
{
    // Every montage start re-reads the rule (a toolkit ability always starts one, so InterruptedBy is right
    // before its first hit can land - Gas Burst too, which has no hit window). One of its attacks also keeps
    // the tick on whatever the bars say, so the warning shows and InterruptedBy follows the windows.
    if (Montage && GetEnemyType())
    {
        SyncInterrupt();
        if (HitWindowStart(Montage) < Montage->GetPlayLength())
        {
            bWatchAttack = true;
            SetComponentTickEnabled(true);
        }
    }
    const UWorld* World = GetWorld();
    if (!World || World->GetTimeSeconds() > SwallowReactsUntil || !IsArmored())
        return;
    UAnimInstance* Anim = AnimOf(GetOwner());
    if (IsFreshReaction(Anim, Montage))
        Anim->Montage_Stop(.05f, Montage);
}

void UVTGPostureComponent::AdvanceStepIn(float OwnerSeconds)
{
    const FVTGEnemyTypeRow* Type = GetEnemyType();
    ACharacter* Owner = Cast<ACharacter>(GetOwner());
    const ACharacter* Target = Cast<ACharacter>(ComboTarget());
    if (Phase != EVTGGuardPhase::Armor || !Type || Type->ComboStepSpeed <= 0.f || !Owner || !Target || OwnerSeconds <= 0.f)
        return;
    // Through the wind-up it keeps turning to her and closes in, so the blow it is winding up reaches.
    FaceToward(Target->GetActorLocation());
    const FVector To = (Target->GetActorLocation() - Owner->GetActorLocation()).GetSafeNormal2D();
    const float Bodies = Owner->GetSimpleCollisionRadius() + Target->GetSimpleCollisionRadius();
    const float Gap = FVector::Dist2D(Target->GetActorLocation(), Owner->GetActorLocation()) - Bodies;
    const float Step = FMath::Min(Gap - Type->ComboReach, Type->ComboStepSpeed * OwnerSeconds);
    if (Step > 0.f && !To.IsNearlyZero())
        Owner->AddActorWorldOffset(To * Step, true);
}

void UVTGPostureComponent::HandleMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted)
{
    // Only one of its own attacks (it has a hit window), cut off by something other than the guard's own moves.
    if (!bInterrupted || !Montage || Montage == Counter.Get() || Phase != EVTGGuardPhase::None || bBroken)
        return;
    if (HitWindowStart(Montage) >= Montage->GetPlayLength())
        return;
    bAttackCut = true;
    SetComponentTickEnabled(true);
}

void UVTGPostureComponent::RestartBrain()
{
    const APawn* Pawn = Cast<APawn>(GetOwner());
    AAIController* AI = Pawn ? Cast<AAIController>(Pawn->GetController()) : nullptr;
    UBrainComponent* Brain = AI ? AI->GetBrainComponent() : nullptr;
    if (!Brain || !Brain->IsRunning() || IsOwnerDead())
        return;
    // The kit marks itself attacking for the whole length of the attack it started; that attack is gone.
    for (UActorComponent* Component : GetOwner()->GetComponents())
        if (Component->GetClass()->GetName().Contains(TEXT("AIBehaviors")))
            if (UFunction* Reset = Component->FindFunction(KitAIResetState); Reset && Reset->NumParms == 0)
            {
                UKismetSystemLibrary::K2_ClearTimer(Component, KitAIResetState.ToString());
                Component->ProcessEvent(Reset, nullptr);
            }
    // Its attack task is waiting out that attack's length; starting the tree over drops the wait.
    Brain->RestartLogic();
    UE_LOG(LogTemp, Display, TEXT("[VTGCombat] attack cut: %s acts again"), *GetNameSafe(GetOwner()));
}

void UVTGPostureComponent::NoteReaction()
{
    const FVTGEnemyTypeRow* Type = GetEnemyType();
    if (!Type || Type->PoiseAfterReactions <= 0 || bPoised || IsOwnerDead())
        return;
    ReactTimes.Add(Clock);
    SetComponentTickEnabled(true); // the clock that ages them out
    if (ReactTimes.Num() < Type->PoiseAfterReactions)
        return;
    ReactTimes.Reset();
    bPoised = true;
    PoiseLeft = Type->PoiseSeconds;
    PoiseInstance = INDEX_NONE;
    SetComponentTickEnabled(true);
    UVTGStateCues::PlayStateCue(GetOwner(), Type->PoiseCue);
    UE_LOG(LogTemp, Display, TEXT("[VTGCombat] poise: %s stops flinching"), *GetNameSafe(GetOwner()));
}

void UVTGPostureComponent::EndPoise()
{
    if (bPoised)
        UE_LOG(LogTemp, Display, TEXT("[VTGCombat] poise: %s over"), *GetNameSafe(GetOwner()));
    bPoised = false;
    PoiseLeft = 0.f;
    PoiseInstance = INDEX_NONE;
}

void UVTGPostureComponent::AdvancePush(float OwnerSeconds)
{
    const FVTGEnemyTypeRow* Type = GetEnemyType();
    AActor* Owner = GetOwner();
    if (PushLeft <= 0.f || !Type || !Owner || OwnerSeconds <= 0.f)
        return;
    // Ease out: covered(p) = 1 - (1 - p)^2 of the distance, p the share of the time gone.
    const float Total = FMath::Max(Type->BreakPushSeconds, KINDA_SMALL_NUMBER);
    auto Covered = [Total](float Left) { const float Rest = FMath::Clamp(Left / Total, 0.f, 1.f); return 1.f - Rest * Rest; };
    const float Before = Covered(PushLeft);
    PushLeft = FMath::Max(0.f, PushLeft - OwnerSeconds);
    Owner->AddActorWorldOffset(PushDirection * (Covered(PushLeft) - Before), true);
    if (!WantsTick())
        SetComponentTickEnabled(false);
}

// ---- bar ----------------------------------------------------------------------------------------

// The bars live in whichever health widget the enemy has: a head bar (a widget component), or a boss's
// HUD bar (UVTGBossHealthBarComponent - created only once the fight starts, so until then this finds
// nothing and is simply asked again on the next refresh).
static UProgressBar* FindBarNamed(const AActor* Owner, FName Name)
{
    if (!Owner)
        return nullptr;
    for (UActorComponent* Component : Owner->GetComponents())
    {
        UUserWidget* User = nullptr;
        if (const UWidgetComponent* Widget = Cast<UWidgetComponent>(Component))
            User = Widget->GetUserWidgetObject();
        else if (const UVTGBossHealthBarComponent* Boss = Cast<UVTGBossHealthBarComponent>(Component))
            User = Boss->GetBarWidget();
        if (User)
            if (UProgressBar* Found = Cast<UProgressBar>(User->GetWidgetFromName(Name)))
                return Found;
    }
    return nullptr;
}

UProgressBar* UVTGPostureComponent::FindBar()
{
    if (Bar.IsValid())
        return Bar.Get();
    UProgressBar* Found = FindBarNamed(GetOwner(), BarWidgetName);
    Bar = Found;
    return Found;
}

UProgressBar* UVTGPostureComponent::FindArmorBar()
{
    if (ArmorBar.IsValid())
        return ArmorBar.Get();
    UProgressBar* Found = FindBarNamed(GetOwner(), ArmorBarWidgetName);
    ArmorBar = Found;
    return Found;
}

void UVTGPostureComponent::RefreshArmorBar()
{
    UProgressBar* Found = FindArmorBar();
    if (!Found)
        return;
    const FVTGEnemyTypeRow* Type = GetEnemyType();
    const float Max = GetMaxArmor();
    // It is up while the shell is, and gone the instant it shatters - the shatter's own cue and montage are
    // the event, so the bar does not need a show of its own the way a posture break does.
    const bool bShow = Type && Type->bShowArmorBar && Max > 0.f && IsArmored() && !IsOwnerDead();
    Found->SetVisibility(bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    if (bShow)
        Found->SetPercent(Armor / Max);
}

void UVTGPostureComponent::RefreshBar()
{
    UProgressBar* Found = FindBar();
    if (!Found)
        return;
    const FVTGEnemyTypeRow* Type = GetEnemyType();
    const float Max = GetMaxPosture();
    if (!bHaveBarFill)
    {
        BarFill = Found->GetFillColorAndOpacity();
        bHaveBarFill = true;
    }
    const bool bRecovering = !bBroken && RecoverLeft > 0.f;
    // While the crust is on - and through the shatter itself - the armour bar is the only bar: one thing to
    // read at a time, and the colour change when it goes is the enemy telling you it changed form.
    const bool bBehindArmor = IsArmored() || bBreakIsArmor;
    const bool bShow = Type && !Ignores() && Type->bShowPostureBar && !IsOwnerDead() && !bBehindArmor &&
                       (bBroken || bRecovering || Posture < Max);
    Found->SetVisibility(bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    if (!bShow)
        return;
    // The bar shows what is LEFT. A break plays out as one event (see BarFlashSeconds):
    // flicker and go empty, fill back up over the break, flicker again when full, hold, fade away.
    const FLinearColor White(1.f, 1.f, 1.f, 1.f);
    float Percent = Max > 0.f ? Posture / Max : 0.f;
    FLinearColor Fill = BarFill;
    float Opacity = 1.f;
    if (bBroken)
    {
        const float Elapsed = Type->BreakSeconds - BreakLeft;
        Percent = BreakRefill(*Type, BreakLeft);
        if (Elapsed < BarFlashSeconds)
        {
            // The emptied bar's track as a failing light: nothing in it, the light going on and off.
            const FFlickerStep& Step = FlickerAt(Elapsed);
            Fill = White.CopyWithNewOpacity(Step.White);
            Opacity = Step.Light;
        }
    }
    else if (bRecovering)
    {
        const float Since = BarRecoverSeconds - RecoverLeft;
        Percent = 1.f;
        if (Since < BarFlashSeconds)
        {
            // The full bar flickers the same way, between white and its own colour.
            const FFlickerStep& Step = FlickerAt(Since);
            Fill = FMath::Lerp(BarFill, White, Step.White);
            Opacity = Step.Light;
        }
        if (RecoverLeft < BarFadeSeconds)
            Opacity = RecoverLeft / BarFadeSeconds;
    }
    Found->SetPercent(Percent);
    Found->SetFillColorAndOpacity(Fill);
    Found->SetRenderOpacity(Opacity);
}
