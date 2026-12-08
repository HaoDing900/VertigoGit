#include "Combat/VTGEggCharge.h"
#include "Combat/VTGPosture.h"

#include "Combat/VTGCombatStatics.h"
#include "Combat/VTGAttackDirector.h"
#include "Combat/VTGDamageTypes.h"
#include "GameFramework/DamageType.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Combat/VTGHitboxDebug.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/UnrealType.h"

namespace VTGEgg
{
/** Blueprint property names carry a GUID suffix; match on the author-visible part. */
FProperty* Field(const UStruct* Owner, const FName& Name)
{
	const FString Wanted = Name.ToString();
	for (TFieldIterator<FProperty> It(Owner); It; ++It)
		if (It->GetName() == Wanted || It->GetName().StartsWith(Wanted + TEXT("_")))
			return *It;
	return nullptr;
}
float Number(const UObject* Object, const FName& Name, float Fallback)
{
	if (!Object)
		return Fallback;
	if (auto* Property = CastField<FNumericProperty>(Field(Object->GetClass(), Name)))
	{
		const void* Value = Property->ContainerPtrToValuePtr<void>(Object);
		return Property->IsInteger() ? float(Property->GetSignedIntPropertyValue(Value))
		                             : float(Property->GetFloatingPointPropertyValue(Value));
	}
	return Fallback;
}
bool Flag(const UObject* Object, const FName& Name, bool Fallback)
{
	if (Object)
		if (auto* Property = CastField<FBoolProperty>(Field(Object->GetClass(), Name)))
			return Property->GetPropertyValue_InContainer(Object);
	return Fallback;
}
/** Call a no-return Blueprint function with one bool, which is all this needs from the toolkit. */
void CallWithBool(UObject* Object, const TCHAR* FunctionName, bool Value)
{
	UFunction* Function = Object ? Object->FindFunction(FName(FunctionName)) : nullptr;
	if (!Function || Function->ParmsSize == 0)
		return;
	uint8* Params = (uint8*)FMemory_Alloca(Function->ParmsSize);
	FMemory::Memzero(Params, Function->ParmsSize);
	for (TFieldIterator<FProperty> It(Function); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
		if (auto* Bool = CastField<FBoolProperty>(*It); Bool && !It->HasAnyPropertyFlags(CPF_ReturnParm))
		{
			Bool->SetPropertyValue_InContainer(Params, Value);
			break;
		}
	Object->ProcessEvent(Function, Params);
}
bool CallReturningBool(UObject* Object, const TCHAR* FunctionName, bool Fallback)
{
	UFunction* Function = Object ? Object->FindFunction(FName(FunctionName)) : nullptr;
	if (!Function || Function->ParmsSize == 0)
		return Fallback;
	uint8* Params = (uint8*)FMemory_Alloca(Function->ParmsSize);
	FMemory::Memzero(Params, Function->ParmsSize);
	Object->ProcessEvent(Function, Params);
	for (TFieldIterator<FProperty> It(Function); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
		if (auto* Bool = CastField<FBoolProperty>(*It); Bool && It->HasAnyPropertyFlags(CPF_ReturnParm))
			return Bool->GetPropertyValue_InContainer(Params);
	return Fallback;
}
} // namespace VTGEgg

UVTGEggChargeComponent::UVTGEggChargeComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// Placeholders the author asked for: both are existing project systems, and both are a knob.
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> GasAsset(
	    TEXT("/Game/Characters/Monster/SeaMonsterBoss/FX/NS_Egg_ToxicGas_Small.NS_Egg_ToxicGas_Small"));
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> AcidAsset(
	    TEXT("/Game/Resource/VFX/BloodPack/Hit/Niagara/NS_BulletHit_GreenErosion_Small.NS_BulletHit_GreenErosion_Small"));
	if (GasAsset.Succeeded())
		GasSystem = GasAsset.Object;
	if (AcidAsset.Succeeded())
		AcidBurst = AcidAsset.Object;
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> WarnAsset(
	    TEXT("/Game/Resource/VFX/Basic_VFX/Niagara/NS_Basic_Impact_Red.NS_Basic_Impact_Red"));
	if (WarnAsset.Succeeded())
		WarningEffect = WarnAsset.Object;
	// Both default to the toolkit's damage type, and neither to a bare UDamageType: Sa's own damage
	// graph casts the type to the Boss AI Toolkit's interface and scores anything that fails that
	// cast as literally zero, so a plain C++ damage type hits for nothing at all. -Apply then swaps
	// the ram's for a Blueprint deriving from it, which is what lets her tell the two apart.
	static ConstructorHelpers::FClassFinder<UDamageType> ToolkitDamage(
	    TEXT("/Game/AI/BossAIToolkit/Blueprints/DamageTypes/BP_DamageType_Default"));
	if (ToolkitDamage.Succeeded())
	{
		ImpactDamageType = ToolkitDamage.Class;
		GasDamageType = ToolkitDamage.Class;
	}

}

void UVTGEggChargeComponent::BeginPlay()
{
	Super::BeginPlay();
	SetComponentTickInterval(FMath::Max(0.f, WatchInterval));
	if (AActor* Owner = GetOwner())
		Owner->OnTakeAnyDamage.AddUniqueDynamic(this, &ThisClass::HandleDamage);
	if (auto* Character = Cast<ACharacter>(GetOwner()); Character && Character->GetMesh())
	{
		MeshRest = Character->GetMesh()->GetRelativeRotation();
		bMeshRestKnown = true;
	}
}

void UVTGEggChargeComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (AActor* Owner = GetOwner())
		Owner->OnTakeAnyDamage.RemoveDynamic(this, &ThisClass::HandleDamage);
	// Anything this component switched on belongs to it: leave the Egg exactly as it was found.
	SetGas(false);
	ShowWarning(false);
	RestMesh();
	if (bHoldingTurn)
		TellBehaviourBusy(false);
	if (State != EVTGEggChargeState::Idle)
		UVTGAttackDirectorStatics::FinishedAttacking(GetOwner());
	if (IsValid(GasPool))
		GasPool->DestroyComponent();
	if (IsValid(Warning))
		Warning->DestroyComponent();
	Super::EndPlay(Reason);
}

APawn* UVTGEggChargeComponent::Player() const
{
	return GetWorld() ? UGameplayStatics::GetPlayerPawn(GetWorld(), 0) : nullptr;
}

UActorComponent* UVTGEggChargeComponent::Behaviour() const
{
	if (bBrainResolved)
		return Brain.Get();
	AActor* Owner = GetOwner();
	if (!Owner)
		return nullptr;
	bBrainResolved = true;
	// The toolkit's behaviour component is a Blueprint class, so it is found by what it can do -
	// once, at the first question, instead of on every look around.
	for (UActorComponent* Component : Owner->GetComponents())
		if (Component && Component->FindFunction(TEXT("IsPlayingAbility")))
		{
			Brain = Component;
			break;
		}
	return Brain.Get();
}

void UVTGEggChargeComponent::Steer(bool bWaiting)
{
	if (!bSteerWhileWaiting)
		return;
	UActorComponent* Toolkit = Behaviour();
	if (!Toolkit)
		return;
	// Written on the toolkit's own behaviour component, which is what its tree already reads to
	// decide where to stand. Nothing here calls for a move: steering the existing movement beats
	// adding a second thing that moves the same actor.
	const float Want = bWaiting ? WaitRange : ChargeRange;
	if (auto* Range = CastField<FNumericProperty>(VTGEgg::Field(Toolkit->GetClass(), TEXT("DesiredRange"))))
	{
		void* Value = Range->ContainerPtrToValuePtr<void>(Toolkit);
		if (!FMath::IsNearlyEqual(float(Range->GetFloatingPointPropertyValue(Value)), Want, 1.f))
			Range->SetFloatingPointPropertyValue(Value, Want);
	}
	// Circling while it waits is what turns "no turn for you" into pressure rather than a pause.
	if (auto* Strafe = CastField<FBoolProperty>(VTGEgg::Field(Toolkit->GetClass(), TEXT("CircleStrafe"))))
		Strafe->SetPropertyValue_InContainer(Toolkit, bWaiting);
}
void UVTGEggChargeComponent::TellBehaviourBusy(bool bBusy)
{
	bHoldingTurn = bBusy;
	VTGEgg::CallWithBool(Behaviour(), TEXT("SetPlayingAbility"), bBusy);
}

float UVTGEggChargeComponent::HealthShare(float Percent) const
{
	const float Max = VTGEgg::Number(Player(), PlayerMaxHealthProperty, 100.f);
	return FMath::Max(1.f, Max * FMath::Max(0.f, Percent));
}

bool UVTGEggChargeComponent::CanStart() const
{
	AActor* Owner = GetOwner();
	APawn* Victim = Player();
	if (!Owner || !Victim || !UVTGCombatStatics::IsAlive(Owner))
		return false;
	const FVector Here = Owner->GetActorLocation();
	const FVector There = Victim->GetActorLocation();
	if (FMath::Abs(There.Z - Here.Z) > HeightTolerance)
		return false;
	const float Distance = FVector::Dist2D(Here, There);
	if (Distance > NoticeRadius || Distance < MinimumRadius)
		return false;
	UActorComponent* Toolkit = Behaviour();
	if (bRequireInCombat && !VTGEgg::Flag(Toolkit, TEXT("InCombat"), true))
		return false;
	// Never start on top of the Egg's own Gas Burst: the toolkit owns that slot while it runs.
	if (VTGEgg::CallReturningBool(Toolkit, TEXT("IsPlayingAbility"), false))
		return false;
	if (!bRequireLineOfSight)
		return true;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(EggCharge), false, Owner);
	Query.AddIgnoredActor(Victim);
	FHitResult Wall;
	return !GetWorld()->LineTraceSingleByChannel(Wall, Here + FVector(0, 0, 40), There + FVector(0, 0, 40),
	                                             ECC_Visibility, Query);
}

bool UVTGEggChargeComponent::TryStartCharge()
{
	if (State != EVTGEggChargeState::Idle || !CanStart())
		return false;
	// Asked last, after everything cheap has already said yes, so a refusal never costs a trace and
	// the director is never handed a turn the Egg was not going to take anyway.
	if (bObeyAttackDirector)
	{
		LastRefusal = UVTGAttackDirectorStatics::AskToAttackWithReason(GetOwner());
		if (LastRefusal != EVTGAttackRefusal::Allowed && LastRefusal != EVTGAttackRefusal::AlreadyHolding)
			return false;
	}
	Target = Player();
	TellBehaviourBusy(true);
	ShowWarning(true);
	// What the player's off-screen marker runs on. Declared once here, for the whole attack plus a
	// little past the landing, rather than left to the permission: the permission is released the
	// instant the charge lands, which is the one frame the marker is most worth seeing.
	UVTGAttackDirectorStatics::WarnIncomingAttack(GetOwner(), NoticeSeconds + WindupSeconds + ChargeSeconds);
	Enter(EVTGEggChargeState::Notice, NoticeSeconds);
	return true;
}

void UVTGEggChargeComponent::InterruptCharge(float Damage)
{
	if (State == EVTGEggChargeState::Idle)
		return;
	// Recover is already the punished state; a hit landing there just lands, it interrupts nothing.
	const float Bar = State == EVTGEggChargeState::Charge ? ChargeInterruptDamage : WindupInterruptDamage;
	if (State != EVTGEggChargeState::Recover && Damage > 0.f && Damage < Bar)
		return;
	SetGas(false);
	ShowWarning(false);
	RestMesh();
	TellBehaviourBusy(false);
	if (const UWorld* World = GetWorld())
		ReadyAt = World->GetTimeSeconds() + FMath::Max(0.f, InterruptCooldown);
	UVTGAttackDirectorStatics::FinishedAttacking(GetOwner());
	Enter(EVTGEggChargeState::Idle, 0.f);
}

void UVTGEggChargeComponent::HandleDamage(AActor*, float Damage, const UDamageType*, AController*, AActor* Causer)
{
	if (Damage <= 0.f)
		return;
	// The charge is not a montage, so its timing is its own states (and their damage bars, below); which
	// hits count is the enemy table's, like every other attack. Recovery is not an attack any more.
	if (State != EVTGEggChargeState::Recover)
		if (const auto* Posture = GetOwner() ? GetOwner()->FindComponentByClass<UVTGPostureComponent>() : nullptr)
			if (!UVTGPostureComponent::InterruptAllows(Posture->GetInterruptRule(), UVTGCombatStatics::IsHeavyHit(Causer)))
				return;
	InterruptCharge(Damage);
}

void UVTGEggChargeComponent::Enter(EVTGEggChargeState Next, float Seconds)
{
	// Backstop for a PostAttackGap set longer than the recovery: going idle always gives the turn
	// back, so the Egg can never be left permanently "busy" and unable to do anything again.
	if (Next == EVTGEggChargeState::Idle && bHoldingTurn)
		TellBehaviourBusy(false);
	State = Next;
	StateAge = 0.f;
	StateLength = FMath::Max(0.f, Seconds);
	// Only Idle can afford to look around slowly; the attack itself wants every frame.
	SetComponentTickInterval(Next == EVTGEggChargeState::Idle ? FMath::Max(0.f, WatchInterval) : 0.f);
	OnEggChargeState.Broadcast(Next, StateLength);
}

void UVTGEggChargeComponent::ShowWarning(bool bVisible)
{
	if (!bVisible)
	{
		if (IsValid(Warning))
			Warning->Deactivate();
		NextWarningPulseIn = 0.f;
		return;
	}
	if (!bShowWarning || !WarningEffect || !GetOwner())
		return;
	float Lift = WarningHeight;
	if (auto* Capsule = Cast<UCapsuleComponent>(GetOwner()->GetRootComponent()))
		Lift += Capsule->GetScaledCapsuleHalfHeight();
	if (!IsValid(Warning))
		// The last two arguments are the point: no auto-activate, because the pulse below owns when it
		// plays, and no pre-cull check, because Niagara's significance culling is allowed to drop a
		// small system at distance - which for a decoration is correct and for a telegraph is the
		// attack becoming unannounced.
		Warning = UNiagaraFunctionLibrary::SpawnSystemAttached(WarningEffect, GetOwner()->GetRootComponent(), NAME_None,
		                                                       FVector(0.f, 0.f, Lift), FRotator::ZeroRotator,
		                                                       EAttachLocation::KeepRelativeOffset, false, false,
		                                                       ENCPoolMethod::None, false);
	if (!IsValid(Warning))
		return;
	Warning->SetRelativeLocation(FVector(0.f, 0.f, Lift));
	Warning->SetRelativeScale3D(FVector(FMath::Max(.01f, WarningScale)));
	// Re-fired rather than restarted, so a system that is already playing is not cut short.
	Warning->Activate(true);
	NextWarningPulseIn = WarningPulseSeconds;
	// Where the warning is, drawn dim, so "I cannot see it" can be told apart from "it is not
	// there": if the marker is up and nothing shows, the system is the problem, not the wiring.
	UVTGHitboxDebug::DrawHitboxSphere(this, EVTGHitboxKind::EnemyAttack,
	                                  GetOwner()->GetActorLocation() + FVector(0.f, 0.f, Lift),
	                                  FMath::Max(10.f, WarningScale * 12.f), NoticeSeconds + WindupSeconds, false);
	UE_LOG(LogTemp, Verbose, TEXT("[VTGEgg] warning %s at %.0fcm up, scale %.1f"), *GetNameSafe(WarningEffect), Lift,
	       WarningScale);
}
void UVTGEggChargeComponent::PulseWarning(float DeltaTime)
{
	if (!IsValid(Warning) || WarningPulseSeconds <= 0.f || NextWarningPulseIn <= 0.f)
		return;
	NextWarningPulseIn -= DeltaTime;
	if (NextWarningPulseIn <= 0.f)
	{
		Warning->Activate(true);
		NextWarningPulseIn = WarningPulseSeconds;
	}
}

void UVTGEggChargeComponent::SetGas(bool bOn)
{
	if (!bOn)
	{
		if (IsValid(Gas))
			Gas->Deactivate();
		return;
	}
	if (!GasSystem || !GetOwner())
		return;
	if (!IsValid(Gas))
		Gas = UNiagaraFunctionLibrary::SpawnSystemAttached(GasSystem, GetOwner()->GetRootComponent(), NAME_None,
		                                                   VentGasOffset, FRotator::ZeroRotator,
		                                                   EAttachLocation::KeepRelativeOffset, false);
	if (IsValid(Gas))
	{
		Gas->SetRelativeLocation(VentGasOffset);
		Gas->SetRelativeScale3D(FVector(FMath::Max(.01f, GasScale)));
		Gas->Activate(true);
	}
}

void UVTGEggChargeComponent::RestMesh()
{
	auto* Character = Cast<ACharacter>(GetOwner());
	if (bMeshRestKnown && Character && Character->GetMesh())
		Character->GetMesh()->SetRelativeRotation(MeshRest);
}
void UVTGEggChargeComponent::Spin(float DeltaTime, float Rate)
{
	auto* Character = Cast<ACharacter>(GetOwner());
	USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;
	if (Mesh)
		Mesh->AddRelativeRotation(FRotator(0.f, Rate * DeltaTime, 0.f));
}

void UVTGEggChargeComponent::FaceTarget(float DeltaTime)
{
	AActor* Owner = GetOwner();
	AActor* At = Target.Get();
	if (!Owner || !At)
		return;
	const FRotator Want = (At->GetActorLocation() - Owner->GetActorLocation()).GetSafeNormal2D().Rotation();
	const FRotator Now = Owner->GetActorRotation();
	const FRotator Step = FMath::RInterpConstantTo(FRotator(0, Now.Yaw, 0), FRotator(0, Want.Yaw, 0), DeltaTime, TrackingRate);
	Owner->SetActorRotation(FRotator(Now.Pitch, Step.Yaw, Now.Roll));
}

void UVTGEggChargeComponent::Travel(float DeltaTime)
{
	AActor* Owner = GetOwner();
	if (!Owner)
		return;
	// Knocked off its feet mid-charge: that is the player winning the exchange, so it ends here.
	if (bLaunchEndsCharge)
		if (auto* Character = Cast<ACharacter>(Owner);
		    Character && Character->GetCharacterMovement() && Character->GetCharacterMovement()->IsFalling())
		{
			Land(Owner->GetActorLocation(), false);
			return;
		}
	const float Speed = ChargeDistance / FMath::Max(.01f, ChargeSeconds);
	const FVector Step = Aim * Speed * DeltaTime;
	FHitResult Hit;
	// Swept, because CharacterMovement is not driving this and a wall still has to stop it.
	Owner->SetActorLocation(Owner->GetActorLocation() + Step, true, &Hit);
	Travelled += Step.Size();
	APawn* Victim = Player();
	// Contact, not blast: the acid is wide, but the Egg has to actually reach you to stop.
	const bool bCaught =
	    Victim && FVector::Dist2D(Victim->GetActorLocation(), Owner->GetActorLocation()) <= ContactRadius;
	if (Hit.bBlockingHit)
		Land(Hit.ImpactPoint, bCaught || Hit.GetActor() == Victim);
	else if (bCaught)
		Land(Owner->GetActorLocation(), true);
	else if (StateAge >= StateLength || Travelled >= ChargeDistance)
		Land(Owner->GetActorLocation(), false);
}

void UVTGEggChargeComponent::Hurt(AActor* Victim, float Amount, const FVector& From, bool bOfferPerfectDodge,
                                  TSubclassOf<UDamageType> Type)
{
	AActor* Owner = GetOwner();
	if (!Victim || !Owner || Amount <= 0.f)
		return;
	// One window decides every attack in the game, this one included. A dodged impact is also the
	// only moment that offers the reward: the gas is a hazard, not a swing, and must not pay it.
	if (UVTGCombatStatics::IsDodgeInvincible(Victim))
	{
		if (bOfferPerfectDodge)
			UVTGCombatStatics::TryPerfectDodge(Victim);
		return;
	}
	// The mercy frames after a hit. Clearing bCanBeDamaged would already stop this, but asking
	// outright keeps the Egg's own damage honest and does not depend on that gate being the
	// mechanism; a dodge is also not being offered, because nothing was dodged.
	if (UVTGCombatStatics::IsHitInvincible(Victim))
		return;
	const FVector Direction = (Victim->GetActorLocation() - From).GetSafeNormal();
	FHitResult Hit(Victim, Cast<UPrimitiveComponent>(Victim->GetRootComponent()), Victim->GetActorLocation(),
	               -Direction);
	UGameplayStatics::ApplyPointDamage(Victim, Amount, Direction, Hit, Owner->GetInstigatorController(), Owner, Type);
}

FVector UVTGEggChargeComponent::ResolveImpactPoint(const FVector& From) const
{
	const AActor* Owner = GetOwner();
	const FRotator Facing(0.f, Owner ? Owner->GetActorRotation().Yaw : 0.f, 0.f);
	FVector At = From + Facing.RotateVector(ImpactOffset);
	UWorld* World = GetWorld();
	if (!bImpactOnGround || !World)
		return At;
	// Down from a little above, ignoring the Egg and the player, so a landing on her or inside the
	// shell still finds the floor under it. Nothing below within 10m: leave it where it was.
	FCollisionQueryParams Query(SCENE_QUERY_STAT(EggImpactGround), false, Owner);
	if (const APawn* Victim = Player())
		Query.AddIgnoredActor(Victim);
	FHitResult Floor;
	if (World->LineTraceSingleByObjectType(Floor, At + FVector(0.f, 0.f, 50.f), At - FVector(0.f, 0.f, 1000.f),
	                                       FCollisionObjectQueryParams(ECC_WorldStatic), Query))
		At = Floor.ImpactPoint;
	return At;
}

void UVTGEggChargeComponent::Land(const FVector& From, bool bCaughtPlayer)
{
	SetGas(false);
	const FVector Where = ResolveImpactPoint(From);
	const FRotator Facing(0.f, GetOwner() ? GetOwner()->GetActorRotation().Yaw : 0.f, 0.f);
	if (AcidBurst && GetWorld())
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), AcidBurst, Where + Facing.RotateVector(AcidOffset),
		                                              FRotator::ZeroRotator, FVector(FMath::Max(.01f, AcidBurstScale)));
	// The cloud it bursts is a place, not a child of the Egg: walking away from it has to work.
	if (GasSeconds > 0.f)
	{
		// The cloud is a damage window first and a picture second: no Niagara still means gas.
		if (GasSystem && GetWorld())
			GasPool = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), GasSystem,
			                                                         Where + Facing.RotateVector(GasPoolOffset),
			                                                         FRotator::ZeroRotator,
			                                                         FVector(FMath::Max(.01f, GasScale)));
		PoolAt = Where;
		PoolAge = 0.f;
		NextPulseAt = FMath::Max(.05f, GasTickInterval);
		PulsesPaid = 0;
	}
	APawn* Victim = Player();
	// The acid bursts where the charge ended, so what decides the hit is standing in it - not
	// whether the Egg's capsule technically touched you on the way.
	const bool bHit = Victim && (bCaughtPlayer || FVector::Dist(Victim->GetActorLocation(), Where) <= ImpactRadius);
	if (bHit)
		Hurt(Victim, HealthShare(ImpactHealthPercent), Where, true, ImpactDamageType);
	OnEggImpact.Broadcast(Where, bHit);
	UE_LOG(LogTemp, Verbose, TEXT("[VTGEgg] charge landed at %s after %.0fcm, player hit=%d"), *Where.ToCompactString(),
	       Travelled, bHit ? 1 : 0);
	// Two frames of acid is not long enough to judge against its effect, so the burst stays up.
	UVTGHitboxDebug::DrawHitboxSphere(this, EVTGHitboxKind::EnemyAttack, Where, ImpactRadius, .6f);
	ShowWarning(false);
	RestMesh();
	// Deliberately still busy: released PostAttackGap into the recovery instead, so the toolkit
	// cannot start the Gas Burst on the same frame the ram ends.
	if (PostAttackGap <= 0.f)
		TellBehaviourBusy(false);
	if (const UWorld* World = GetWorld())
		ReadyAt = World->GetTimeSeconds() + FMath::Max(0.f, Cooldown);
	UVTGAttackDirectorStatics::FinishedAttacking(GetOwner());
	Enter(EVTGEggChargeState::Recover, RecoverSeconds);
}

void UVTGEggChargeComponent::PulseGas(float DeltaTime)
{
	if (PoolAge < 0.f)
		return;
	PoolAge += DeltaTime;
	if (PoolAge >= GasSeconds)
	{
		PoolAge = -1.f;
		if (IsValid(GasPool))
			GasPool->Deactivate();
		return;
	}
	if (PoolAge < NextPulseAt || PulsesPaid >= GasDamageTimes)
		return;
	APawn* Victim = Player();
	const bool bInside = Victim && FVector::Dist2D(Victim->GetActorLocation(), PoolAt) <= GasRadius;
	// Standing in it but untouchable (the ram's mercy frames, a dodge): the bite waits for the
	// first frame she can be hurt instead of being spent on nothing. Otherwise a tick shorter than
	// the ram's mercy frames means the cloud can never hurt the player it was just dropped on.
	if (bInside && (UVTGCombatStatics::IsHitInvincible(Victim) || UVTGCombatStatics::IsDodgeInvincible(Victim)))
		return;
	NextPulseAt = PoolAge + FMath::Max(.05f, GasTickInterval);
	if (!bInside)
		return;
	++PulsesPaid;
	Hurt(Victim, HealthShare(GasHealthPercent), PoolAt, false, GasDamageType);
	UVTGHitboxDebug::DrawHitboxSphere(this, EVTGHitboxKind::Hazard, PoolAt, GasRadius, GasTickInterval);
}

void UVTGEggChargeComponent::TickComponent(float DeltaTime, ELevelTick TickType,
                                           FActorComponentTickFunction* Function)
{
	Super::TickComponent(DeltaTime, TickType, Function);
	// The cloud outlives the attack, so it is the one thing that runs in every state.
	PulseGas(DeltaTime);
	StateAge += DeltaTime;
	switch (State)
	{
	case EVTGEggChargeState::Idle:
		Watch();
		break;
	case EVTGEggChargeState::Notice:
		PulseWarning(DeltaTime);
		FaceTarget(DeltaTime);
		if (StateAge >= StateLength)
		{
			SetGas(true);
			Enter(EVTGEggChargeState::Windup, WindupSeconds);
		}
		break;
	case EVTGEggChargeState::Windup:
		PulseWarning(DeltaTime);
		FaceTarget(DeltaTime);
		// Armed, not live: dim, so what the acid will cover can be read before it goes off.
		if (AActor* Owner = GetOwner())
			UVTGHitboxDebug::DrawHitboxSphere(this, EVTGHitboxKind::EnemyAttack, Owner->GetActorLocation(),
			                                  ImpactRadius, 0.f, false);
		Spin(DeltaTime, WindupSpinRate);
		if (StateAge >= StateLength)
		{
			// The aim freezes here. Everything after this point is dodged, not out-turned.
			if (AActor* Owner = GetOwner())
				Aim = Owner->GetActorForwardVector().GetSafeNormal2D();
			Travelled = 0.f;
			ShowWarning(false);
			Enter(EVTGEggChargeState::Charge, ChargeSeconds);
		}
		break;
	case EVTGEggChargeState::Charge:
	{
		Spin(DeltaTime, ChargeSpinRate);
		// CharacterMovement is still live so the Egg keeps its floor and can still be launched;
		// what it must not do is carry velocity of its own into a swept move.
		auto* Character = Cast<ACharacter>(GetOwner());
		if (Character && Character->GetCharacterMovement())
			Character->GetCharacterMovement()->Velocity = FVector::ZeroVector;
		if (AActor* Owner = GetOwner())
			UVTGHitboxDebug::DrawHitboxSphere(this, EVTGHitboxKind::Contact, Owner->GetActorLocation(),
			                                  ContactRadius);
		Travel(DeltaTime);
		break;
	}
	case EVTGEggChargeState::Recover:
		// The gap, counted from the landing. After it the Egg is open again in every sense: the
		// toolkit may pick its next ability and a hit will knock a reaction out of it.
		if (bHoldingTurn && StateAge >= FMath::Max(0.f, PostAttackGap))
			TellBehaviourBusy(false);
		if (StateAge >= StateLength)
			Enter(EVTGEggChargeState::Idle, 0.f);
		break;
	}
}

void UVTGEggChargeComponent::Watch()
{
	const UWorld* World = GetWorld();
	if (!World || World->GetTimeSeconds() < ReadyAt)
		return;
	// The Egg has two moves on two clocks. Losing the roll hands this turn to Gas Burst instead of
	// charging every single time the cooldown comes up.
	if (FMath::FRand() > ChargeChance)
	{
		ReadyAt = World->GetTimeSeconds() + FMath::Max(.1f, RerollSeconds);
		Steer(true);
		return;
	}
	// Whether it got a turn is also what decides where it wants to stand, so the two answers come
	// from the same question rather than from two that could disagree.
	Steer(!TryStartCharge());
}
