#include "Combat/VTGAttackDirector.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Combat/VTGCombatPresentation.h"
#include "Combat/VTGCombatStatics.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/UnrealType.h"

namespace VTGDirector
{
/** Blueprint flags, read the way the rest of the combat code reads them. */
bool Flag(const UObject* Object, const TCHAR* Name, bool Fallback)
{
	if (Object)
		if (const auto* Property = FindFProperty<FBoolProperty>(Object->GetClass(), Name))
			return Property->GetPropertyValue_InContainer(Object);
	return Fallback;
}
} // namespace VTGDirector

void UVTGAttackDirector::Sweep()
{
	const UWorld* World = GetWorld();
	const float Now = World ? World->GetTimeSeconds() : 0.f;
	const float Timeout = FMath::Max(.5f, GetDefault<UVTGCombatSettings>()->PermissionTimeout);
	// A holder that died, was destroyed, or simply never said it had finished must not wedge the
	// fight: everyone else would wait forever for a turn that is not coming back.
	Granted.RemoveAll(
	    [&](const FPermission& Each)
	    {
		    AActor* Holder = Each.Attacker.Get();
		    return !IsValid(Holder) || !UVTGCombatStatics::IsAlive(Holder) || Now - Each.GrantedAt > Timeout;
	    });
}

int32 UVTGAttackDirector::AttackersNow()
{
	Sweep();
	return Granted.Num();
}

void UVTGAttackDirector::GetAttackers(TArray<AActor*>& Out)
{
	Sweep();
	Out.Reset(Granted.Num());
	for (const FPermission& Each : Granted)
		if (AActor* Holder = Each.Attacker.Get())
			Out.Add(Holder);
}

void UVTGAttackDirector::Warn(AActor* Attacker, float Seconds)
{
	const UWorld* World = GetWorld();
	if (!IsValid(Attacker) || !World || Seconds <= 0.f)
		return;
	FWarning& Warning = Warnings.FindOrAdd(Attacker);
	// Never shorten one that is already running longer: a second telegraph inside the first must
	// not cut the marker short.
	Warning.Until = FMath::Max(Warning.Until, World->GetTimeSeconds() + Seconds);
}

void UVTGAttackDirector::WarnWhileAlive(AActor* Attacker, AActor* WhileAlive)
{
	if (!IsValid(Attacker) || !IsValid(WhileAlive))
		return;
	FWarning& Warning = Warnings.FindOrAdd(Attacker);
	Warning.WhileAlive = WhileAlive;
}

void UVTGAttackDirector::GetWarnings(TArray<AActor*>& Out)
{
	Out.Reset();
	const UWorld* World = GetWorld();
	if (!World)
		return;
	const float Now = World->GetTimeSeconds();
	for (auto It = Warnings.CreateIterator(); It; ++It)
	{
		AActor* Attacker = It.Key().Get();
		const FWarning& Warning = It.Value();
		// An ability actor still standing means the attack is still happening, whatever the clock
		// says; once it is gone the clock decides, and a warning with neither is simply over.
		const bool bLive = Warning.WhileAlive.IsValid() || Now < Warning.Until;
		// Dropped here rather than on a timer: an enemy that dies mid-telegraph just stops being
		// in the map, and nothing has to notice it died.
		if (!IsValid(Attacker) || !bLive)
		{
			It.RemoveCurrent();
			continue;
		}
		Out.Add(Attacker);
	}
}

bool UVTGAttackDirector::HoldsPermission(const AActor* Attacker) const
{
	return Granted.ContainsByPredicate([Attacker](const FPermission& Each) { return Each.Attacker.Get() == Attacker; });
}

bool UVTGAttackDirector::IsOnScreen(const AActor* Attacker) const
{
	if (ForcedOnScreen.IsSet())
		return ForcedOnScreen.GetValue();
	UWorld* World = GetWorld();
	APlayerController* Viewer = World ? World->GetFirstPlayerController() : nullptr;
	if (!Viewer || !Attacker)
		return true; // No camera to be off the side of: never refuse for a reason that cannot exist.
	FVector2D Screen;
	if (!UGameplayStatics::ProjectWorldToScreen(Viewer, Attacker->GetActorLocation(), Screen))
		return false; // Behind the camera.
	int32 Width = 0;
	int32 Height = 0;
	Viewer->GetViewportSize(Width, Height);
	if (Width <= 0 || Height <= 0)
		return true;
	const float Margin = GetDefault<UVTGCombatSettings>()->OnScreenMargin;
	return Screen.X >= -Margin * Width && Screen.X <= Width * (1.f + Margin) && Screen.Y >= -Margin * Height &&
	       Screen.Y <= Height * (1.f + Margin);
}

bool UVTGAttackDirector::IsPlayerBusy(EVTGAttackRefusal& OutWhy) const
{
	const UVTGCombatSettings* Settings = GetDefault<UVTGCombatSettings>();
	UWorld* World = GetWorld();
	APawn* Player = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
	if (!Player)
		return false;
	if (Settings->bHoldWhilePlayerStunned)
		if (const auto* Presentation = Player->FindComponentByClass<UVTGPlayerPresentationComponent>();
		    Presentation && Presentation->IsInHitStun())
		{
			OutWhy = EVTGAttackRefusal::PlayerStunned;
			return true;
		}
	// Off by default: her own offence should not buy her safety.
	if (Settings->bHoldWhilePlayerAttacking && VTGDirector::Flag(Player, TEXT("IsAttacking"), false))
	{
		OutWhy = EVTGAttackRefusal::PlayerStunned;
		return true;
	}
	return false;
}

EVTGAttackRefusal UVTGAttackDirector::AskToAttack(AActor* Attacker)
{
	if (!IsValid(Attacker))
		return EVTGAttackRefusal::SomeoneElseAttacking;
	Sweep();
	// Asking twice is not a mistake - a move that re-checks each frame should keep its turn.
	if (HoldsPermission(Attacker))
		return EVTGAttackRefusal::AlreadyHolding;

	const UVTGCombatSettings* Settings = GetDefault<UVTGCombatSettings>();
	EVTGAttackRefusal Why = EVTGAttackRefusal::Allowed;
	if (IsPlayerBusy(Why))
		return Why;
	if (Granted.Num() >= FMath::Max(1, Settings->MaxConcurrentAttackers))
		return EVTGAttackRefusal::SomeoneElseAttacking;
	const UWorld* World = GetWorld();
	const float Now = World ? World->GetTimeSeconds() : 0.f;
	if (Now - LastGrantAt < FMath::Max(0.f, Settings->MinSecondsBetweenAttacks))
		return EVTGAttackRefusal::TooSoon;
	if (Settings->bRequireAttackerOnScreen && !IsOnScreen(Attacker))
		return EVTGAttackRefusal::OffScreen;

	Granted.Add({Attacker, Now});
	LastGrantAt = Now;
	UE_LOG(LogTemp, Verbose, TEXT("[VTGCombat] %s may attack (%d of %d swinging)"), *GetNameSafe(Attacker),
	       Granted.Num(), Settings->MaxConcurrentAttackers);
	return EVTGAttackRefusal::Allowed;
}

void UVTGAttackDirector::FinishedAttacking(AActor* Attacker)
{
	Granted.RemoveAll([Attacker](const FPermission& Each) { return Each.Attacker.Get() == Attacker; });
}

namespace
{
UVTGAttackDirector* DirectorFor(const AActor* Attacker)
{
	const UWorld* World = IsValid(Attacker) ? Attacker->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UVTGAttackDirector>() : nullptr;
}
} // namespace

bool UVTGAttackDirectorStatics::AskToAttack(AActor* Attacker)
{
	// One ask, not two: the second would always answer AlreadyHolding and hide the real reason.
	const EVTGAttackRefusal Why = AskToAttackWithReason(Attacker);
	return Why == EVTGAttackRefusal::Allowed || Why == EVTGAttackRefusal::AlreadyHolding;
}

EVTGAttackRefusal UVTGAttackDirectorStatics::AskToAttackWithReason(AActor* Attacker)
{
	UVTGAttackDirector* Director = DirectorFor(Attacker);
	// No director means no rule: never let a missing subsystem stop a fight happening.
	return Director ? Director->AskToAttack(Attacker) : EVTGAttackRefusal::Allowed;
}

void UVTGAttackDirectorStatics::FinishedAttacking(AActor* Attacker)
{
	if (UVTGAttackDirector* Director = DirectorFor(Attacker))
		Director->FinishedAttacking(Attacker);
}

void UVTGAttackDirectorStatics::WarnIncomingAttack(AActor* Attacker, float Seconds)
{
	if (UVTGAttackDirector* Director = DirectorFor(Attacker))
		Director->Warn(Attacker, Seconds);
}

void UVTGAttackDirectorStatics::WarnWhileAlive(AActor* Attacker, AActor* WhileAlive)
{
	if (UVTGAttackDirector* Director = DirectorFor(Attacker))
		Director->WarnWhileAlive(Attacker, WhileAlive);
}

bool UVTGAttackDirectorStatics::HoldsAttackPermission(const AActor* Attacker)
{
	const UVTGAttackDirector* Director = DirectorFor(Attacker);
	return Director && Director->HoldsPermission(Attacker);
}
