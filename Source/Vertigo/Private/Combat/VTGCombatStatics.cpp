#include "Combat/VTGCombatStatics.h"
#include "Combat/VTGHitEffectNotify.h"
#include "Combat/VTGHitboxDebug.h"

#include "Combat/VTGDamageable.h"
#include "Combat/VTGCombatComponent.h"
#include "Combat/VTGComboTree.h"
#include "Combat/VTGStateCue.h"
#include "Combat/VTGWeaponDissolve.h"
#include "UI/VTGHealthSource.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "Kismet/KismetSystemLibrary.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "AIController.h"
#include "BrainComponent.h"
#include "UObject/StructOnScope.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Camera/CameraShakeBase.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Combat/VTGCombatPresentation.h"

void UVTGCombatStatics::RemoveActorsTogether(const UObject* Context,const TArray<AActor*>& Actors,float DelaySeconds)
{
 auto* World=GEngine?GEngine->GetWorldFromContextObject(Context,EGetWorldErrorMode::ReturnNull):nullptr;if(!World)return;
 TArray<TWeakObjectPtr<AActor>> Pending;
 for(auto* Actor:Actors)if(IsValid(Actor)){Actor->SetLifeSpan(0);Pending.Add(Actor);}
 auto Remove=[Pending](){for(const auto& Weak:Pending)if(auto* Actor=Weak.Get();IsValid(Actor) && !Actor->IsActorBeingDestroyed())Actor->Destroy();};
 if(DelaySeconds<=0){Remove();return;}
 FTimerHandle Timer;World->GetTimerManager().SetTimer(Timer,FTimerDelegate::CreateLambda(MoveTemp(Remove)),DelaySeconds,false);
}

bool UVTGCombatStatics::TryAnimationOnlyDeath(AActor* Actor, UAnimSequence* Animation)
{
 auto* Character=Cast<ACharacter>(Actor);
 if(!Character || !Animation || !Character->GetMesh())return false;
 Character->SetCanBeDamaged(false);
 Character->GetCharacterMovement()->StopMovementImmediately();
 Character->GetCharacterMovement()->DisableMovement();
 if(auto* AI=Cast<AAIController>(Character->GetController()))if(auto* Brain=AI->GetBrainComponent())Brain->StopLogic(TEXT("Animation-only death"));
 if(auto* P=FindFProperty<FObjectPropertyBase>(Actor->GetClass(),TEXT("AIBehaviorsComponent")))
  if(auto* Behavior=P->GetObjectPropertyValue_InContainer(Actor))
   if(auto* F=Behavior->FindFunction(TEXT("SetState")))
   {FStructOnScope Args(F);if(auto* State=FindFProperty<FByteProperty>(F,TEXT("State")))State->SetPropertyValue_InContainer(Args.GetStructMemory(),3);Behavior->ProcessEvent(F,Args.GetStructMemory());}
 Character->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 auto* Mesh=Character->GetMesh();
 if(auto* Anim=Mesh->GetAnimInstance())Anim->Montage_Stop(0.f);
 Mesh->SetSimulatePhysics(false);
 Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 Mesh->PlayAnimation(Animation,false); // Single-node playback holds the last pose; no physics handoff.
 return true;
}

TArray<AActor*> UVTGCombatStatics::FindMeleeTargets(const UObject* WorldContextObject, FVector Center, float Radius, const TArray<AActor*>& ActorsToIgnore)
{
	TArray<AActor*> Overlapping;
	const TArray<TEnumAsByte<EObjectTypeQuery>> ObjectTypes{ UEngineTypes::ConvertToObjectType(ECC_Pawn) };
	UKismetSystemLibrary::SphereOverlapActors(WorldContextObject, Center, Radius, ObjectTypes, nullptr, ActorsToIgnore, Overlapping);

	// The asker is a damageable pawn too; never hand it back to itself (the Blueprint node's hidden
	// world-context pin is the calling actor).
	const AActor* Self = Cast<AActor>(WorldContextObject);
	if (!Self)
	{
		if (const UActorComponent* Component = Cast<UActorComponent>(WorldContextObject))
		{
			Self = Component->GetOwner();
		}
	}

	Overlapping.RemoveAll([Self](const AActor* Actor) { return Actor == Self || !CanReceiveDamage(Actor); });
	// The sweep every melee hit is decided by. Half a second, because a swing's hitbox is open for
	// two or three frames and that is not long enough to compare against the effect that stands for it.
	UVTGHitboxDebug::DrawHitboxSphere(WorldContextObject, EVTGHitboxKind::PlayerAttack, Center, Radius, .5f);
	return Overlapping;
}

bool UVTGCombatStatics::IsAlive(const AActor* Actor)
{
	if (!IsValid(Actor))
	{
		return false;
	}
	// AI Behavior System enemies (BP_AI_Base) flag their death on the actor.
	if (const FBoolProperty* Dead = FindFProperty<FBoolProperty>(Actor->GetClass(), TEXT("Dead?")))
	{
		if (Dead->GetPropertyValue_InContainer(Actor))
		{
			return false;
		}
	}

	// Boss AI Toolkit bosses and summons keep health on their behavior component (its "IsAlive?"
	// interface function is an empty stub, so it can't be asked).
	FVTGHealthSource Health;
	if (Health.Find(Actor, TEXT("Health"), TEXT("MaxHealth")))
	{
		return Health.GetHealth() > 0.f;
	}
	return true;
}

bool UVTGCombatStatics::CanReceiveDamage(const AActor* Actor)
{
	if (!IsValid(Actor) || !Actor->CanBeDamaged() || !IsAlive(Actor))
	{
		return false;
	}

	const UClass* Class = Actor->GetClass();
	if (Class->ImplementsInterface(UVTGDamageable::StaticClass()))
	{
		return true;
	}

	// Enemy Blueprints take damage through these events: BP_AI_Base handles Point/Any, BP_Boss_Base
	// handles Point/Radial. Asking for the events instead of the classes keeps both AI systems - and
	// anything added later - hittable without this list growing.
	return Class->IsFunctionImplementedInScript(GET_FUNCTION_NAME_CHECKED(AActor, ReceivePointDamage))
		|| Class->IsFunctionImplementedInScript(GET_FUNCTION_NAME_CHECKED(AActor, ReceiveAnyDamage))
		|| Class->IsFunctionImplementedInScript(GET_FUNCTION_NAME_CHECKED(AActor, ReceiveRadialDamage));
}

const FName UVTGCombatStatics::NoLockOnTag(TEXT("VTGNoLockOn"));

bool UVTGCombatStatics::CanBeLockedOn(const AActor* Actor)
{
	return IsValid(Actor) && !Actor->ActorHasTag(NoLockOnTag);
}

TArray<AActor*> UVTGCombatStatics::FilterLockOnTargets(const TArray<AActor*>& Targets, bool& bAnythingNearby)
{
	bAnythingNearby = !Targets.IsEmpty();
	TArray<AActor*> Lockable = Targets;
	Lockable.RemoveAll([](const AActor* Actor) { return !CanBeLockedOn(Actor); });
	return Lockable;
}

bool UVTGCombatStatics::IsDodgeInvincible(const AActor* Actor)
{
	if (!IsValid(Actor))
	{
		return false;
	}
	const auto* Presentation = Actor->FindComponentByClass<UVTGPlayerPresentationComponent>();
	return Presentation && Presentation->bDodgeInvincible;
}

bool UVTGCombatStatics::IsHitInvincible(const AActor* Actor)
{
	if (!IsValid(Actor))
	{
		return false;
	}
	const auto* Presentation = Actor->FindComponentByClass<UVTGPlayerPresentationComponent>();
	return Presentation && Presentation->IsHitInvincible();
}

bool UVTGCombatStatics::TryPerfectDodge(AActor* Actor)
{
	if (!IsValid(Actor))
	{
		return false;
	}
	auto* Presentation = Actor->FindComponentByClass<UVTGPlayerPresentationComponent>();
	return Presentation && Presentation->TryPerfectDodge();
}

bool UVTGCombatStatics::IsCancelWindowOpen(const AActor* Actor)
{
	return IsActionWindowOpen(Actor, EVTGActionWindow::Attack) || IsActionWindowOpen(Actor, EVTGActionWindow::Dodge) ||
		   IsActionWindowOpen(Actor, EVTGActionWindow::Move);
}

bool UVTGCombatStatics::IsActionWindowOpen(const AActor* Actor, EVTGActionWindow Window)
{
	const UVTGCombatComponent* Combat = IsValid(Actor) ? Actor->FindComponentByClass<UVTGCombatComponent>() : nullptr;
	return Combat && Combat->IsWindowOpen(Window);
}

EVTGActionResult UVTGCombatStatics::RequestCombatAction(AActor* Actor, EVTGCombatAction Action)
{
	UVTGCombatComponent* Combat = IsValid(Actor) ? Actor->FindComponentByClass<UVTGCombatComponent>() : nullptr;
	if (!Combat)
	{
		UE_LOG(LogTemp, Warning, TEXT("[VTGCombo] %s has no VTGCombatComponent; combat input ignored"), *GetNameSafe(Actor));
		return EVTGActionResult::Rejected;
	}
	return Combat->RequestAction(Action);
}

void UVTGCombatStatics::ApplyHitStop(AActor* Actor, float Duration, float TimeDilation)
{
	if (!IsValid(Actor) || Duration <= 0.f)
	{
		return;
	}
	UWorld* World = Actor->GetWorld();
	if (!World)
	{
		return;
	}
	// One freeze per actor. Overlapping ones (a RAW discharge riding on the punch that set it off) keep
	// whichever ends later: a short one must never thaw the actor in the middle of a long one.
	static TMap<TWeakObjectPtr<AActor>, FTimerHandle> Freezes;
	for (auto It = Freezes.CreateIterator(); It; ++It)
		if (!It->Key.IsValid())
			It.RemoveCurrent();
	FTimerManager& Timers = World->GetTimerManager();
	FTimerHandle& Handle = Freezes.FindOrAdd(Actor);
	if (Timers.IsTimerActive(Handle) && Timers.GetTimerRemaining(Handle) >= Duration)
		return;
	Actor->CustomTimeDilation = FMath::Clamp(TimeDilation, 0.f, 1.f);
	// World time, not the actor's dilated time, so the freeze lasts what was asked for and both
	// actors of one hit come back on the same frame.
	const TWeakObjectPtr<AActor> Weak(Actor);
	Timers.SetTimer(
		Handle,
		FTimerDelegate::CreateWeakLambda(Actor,
		                                 [Weak]()
		                                 {
			                                 if (AActor* Thawed = Weak.Get())
				                                 Thawed->CustomTimeDilation = 1.f;
			                                 Freezes.Remove(Weak);
		                                 }),
		Duration, false);
}

bool UVTGCombatStatics::IsDodgeCommitted(const AActor* Actor)
{
	if (!IsValid(Actor))
	{
		return false;
	}
	const auto* Combat = Actor->FindComponentByClass<UVTGCombatComponent>();
	return Combat && Combat->IsDodgeLocked();
}

void UVTGCombatStatics::StartAttackLunge(AActor* Attacker)
{
	if (!IsValid(Attacker))
	{
		return;
	}
	auto* Presentation = Attacker->FindComponentByClass<UVTGPlayerPresentationComponent>();
	if (!Presentation)
	{
		return;
	}
	AActor* Target = nullptr;
	if (const auto* Property = FindFProperty<FObjectPropertyBase>(Attacker->GetClass(), TEXT("CurrentTarget")))
	{
		Target = Cast<AActor>(Property->GetObjectPropertyValue_InContainer(Attacker));
	}
	// Swinging at nothing stays on the spot: a lunge into empty air reads as a slide, not an attack.
	if (IsAlive(Target))
	{
		Presentation->StartAttackLunge(Target);
	}
}

float UVTGCombatStatics::GetAttackDamage(const AActor* Actor)
{
	const auto* Combat = Actor ? Actor->FindComponentByClass<UVTGCombatComponent>() : nullptr;
	return Combat ? Combat->GetAttackDamage() : 0.f;
}

float UVTGCombatStatics::GetAttackHitStop(const AActor* Actor)
{
	const auto* Combat = Actor ? Actor->FindComponentByClass<UVTGCombatComponent>() : nullptr;
	return Combat ? Combat->GetAttackHitStop() : 0.f;
}

FVector UVTGCombatStatics::GetAttackCenter(const AActor* Actor)
{
	const auto* Combat = Actor ? Actor->FindComponentByClass<UVTGCombatComponent>() : nullptr;
	return Combat ? Combat->GetAttackCenter() : Actor ? Actor->GetActorLocation() : FVector::ZeroVector;
}

float UVTGCombatStatics::GetAttackRadius(const AActor* Actor, float Fallback)
{
	const auto* Combat = Actor ? Actor->FindComponentByClass<UVTGCombatComponent>() : nullptr;
	const float Radius = Combat ? Combat->GetAttackRadius() : 0.f;
	return Radius > 0.f ? Radius : Fallback;
}

EVTGActionResult UVTGCombatStatics::CycleMeleeWeapon(AActor* Actor)
{
	auto* Combat = Actor ? Actor->FindComponentByClass<UVTGCombatComponent>() : nullptr;
	return Combat ? Combat->RequestWeaponCycle() : EVTGActionResult::Rejected;
}

void UVTGCombatStatics::GrantMeleeWeapon(AActor* Actor, uint8 Weapon)
{
	if (auto* Combat = Actor ? Actor->FindComponentByClass<UVTGCombatComponent>() : nullptr)
		Combat->GrantWeapon(Weapon);
}

bool UVTGCombatStatics::IsMeleeWeaponInHand(const AActor* Actor)
{
	if (const auto* Dissolve = Actor ? Actor->FindComponentByClass<UVTGWeaponDissolveComponent>() : nullptr)
		return Dissolve->IsWeaponInHand();
	// Nobody takes it out of her hand on this character, so owning one is holding one - which is
	// what every weapon pose did before the dissolve existed.
	const auto* Combat = Actor ? Actor->FindComponentByClass<UVTGCombatComponent>() : nullptr;
	return Combat && Combat->GetEquippedWeapon() != 0;
}

void UVTGCombatStatics::ResetMeleeLoadout(AActor* Actor)
{
	if (auto* Combat = Actor ? Actor->FindComponentByClass<UVTGCombatComponent>() : nullptr)
		Combat->ResetLoadout();
}

void UVTGCombatStatics::PlayMeleeHitFeedback(AActor* Attacker, const TArray<AActor*>& Targets, float HitStopSeconds,
                                             TSubclassOf<UCameraShakeBase> CameraShake, float CameraShakeScale)
{
	if (!IsValid(Attacker))
	{
		return;
	}
	if (HitStopSeconds > 0.f)
	{
		ApplyHitStop(Attacker, HitStopSeconds);
		for (AActor* Target : Targets)
		{
			if (Target != Attacker)
			{
				ApplyHitStop(Target, HitStopSeconds);
			}
		}
	}
	if (Targets.IsEmpty())
	{
		return;
	}
	// The impact effect the move's montage asks for at this moment (its VTG Hit Effect bar), if any.
	UVTGHitEffectNotify::PlayFor(Attacker, Targets);
	// How hard the hit was is already decided, once, by its hit stop: heavier hits shake and
	// push the camera more without the attack graph having to say so a second time.
	const float Weight = FMath::GetMappedRangeValueClamped(FVector2f(.05f, .2f), FVector2f(0.f, 1.f), HitStopSeconds);
	if (auto* Presentation = Attacker->FindComponentByClass<UVTGPlayerPresentationComponent>())
	{
		// A hit of hers connected. This is the one place that knows that for every melee attack she
		// has - fists, kick, hammer and charge all arrive here - and it already has the target list,
		// so a swing through three enemies is still one attack and charges once.
		Presentation->NoteAttackLanded();
		Presentation->PlayCameraPunch(.4f + .6f * Weight);
		for (AActor* Target : Targets)
		{
			if (!IsValid(Target) || Target == Attacker)
			{
				continue;
			}
			// Roughly where a fist lands on a standing target; the hit VFX already uses this height.
			const FVector Impact = Target->GetActorLocation() + FVector(0.f, 0.f, 35.f);
			Presentation->FlashHitLight(Impact, .5f + .5f * Weight);
			Presentation->OnHitLanded.Broadcast(Target, Impact, Weight);
		}
	}
	// A full charge landing gets its own mark on top of the finisher feedback it already has.
	if (const auto* Combat = Attacker->FindComponentByClass<UVTGCombatComponent>(); Combat && Combat->IsChargeAttack())
	{
		if (const UVTGComboTree* Tree = Combat->GetActiveTree())
		{
			for (AActor* Target : Targets)
			{
				if (IsValid(Target) && Target != Attacker)
				{
					UVTGStateCues::PlayStateCueAt(Target, Tree->Charge.ImpactCue, Target->GetActorLocation() + FVector(0.f, 0.f, 35.f),
					                              FRotator(0.f, Attacker->GetActorRotation().Yaw, 0.f));
				}
			}
		}
	}
	// Only the player's own camera can be shaken, and only for a hit this attacker actually landed.
	const auto* Controller = Cast<APlayerController>(Attacker->GetInstigatorController());
	APlayerCameraManager* Camera = Controller ? Controller->PlayerCameraManager.Get() : nullptr;
	if (!Camera)
	{
		return;
	}
	if (CameraShake && CameraShakeScale > 0.f)
	{
		Camera->StartCameraShake(CameraShake, CameraShakeScale * (1.f + Weight));
	}
	// A finisher that connects gets a shake of its own, so the heavy hit reads in the camera too.
	if (const auto* Presentation = Attacker->FindComponentByClass<UVTGPlayerPresentationComponent>();
	    Presentation && Presentation->HeavyLandedShakeScale > 0.f && IsHeavyHit(Attacker))
	{
		if (UClass* Heavy = Presentation->HeavyLandedShake.LoadSynchronous())
		{
			Camera->StartCameraShake(Heavy, Presentation->HeavyLandedShakeScale);
		}
	}
}

bool UVTGCombatStatics::EnsureCombatMode(AActor* Player)
{
	if (!IsValid(Player))
	{
		return false;
	}
	// Both halves by reflection, because the flag and the function are the Blueprint's, not ours.
	const FBoolProperty* Flag = FindFProperty<FBoolProperty>(Player->GetClass(), TEXT("InCombat"));
	UFunction* Toggle = Player->FindFunction(TEXT("ToggleCombatMode"));
	if (!Flag || !Toggle)
	{
		UE_LOG(LogTemp, Warning, TEXT("[VTGCombat] %s has no InCombat/ToggleCombatMode to enter combat with"),
		       *GetNameSafe(Player));
		return false;
	}
	if (Flag->GetPropertyValue_InContainer(Player))
	{
		return false;
	}
	Player->ProcessEvent(Toggle, nullptr);
	UE_LOG(LogTemp, Display, TEXT("[VTGCombat] %s entered combat"), *GetNameSafe(Player));
	return true;
}


bool UVTGCombatStatics::IsHeavyHit(const AActor* Attacker)
{
	const auto* Combat = IsValid(Attacker) ? Attacker->FindComponentByClass<UVTGCombatComponent>() : nullptr;
	return Combat && Combat->IsHeavyHit();
}

USoundBase* UVTGCombatStatics::GetPunchHitSound(const AActor* Attacker)
{
	const auto* Presentation = IsValid(Attacker) ? Attacker->FindComponentByClass<UVTGPlayerPresentationComponent>() : nullptr;
	if (!Presentation)
		return nullptr;
	const TSoftObjectPtr<USoundBase>& Pick = IsHeavyHit(Attacker) ? Presentation->PunchHitSoundHeavy : Presentation->PunchHitSound;
	return Pick.LoadSynchronous();
}
