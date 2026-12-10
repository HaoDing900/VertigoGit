#include "Combat/VTGHitboxDebug.h"

#include "Combat/VTGCombatStatics.h"
#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "Components/PrimitiveComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"

namespace VTGHitbox
{
// On by default. The reason to draw hitboxes at all is to catch the ones that disagree with their
// effects, and a switch that starts off never catches anything.
static TAutoConsoleVariable<int32> CVarShow(TEXT("VTG.ShowHitboxes"), 1,
                                            TEXT("Draw combat hitboxes in the world. 1 = on (default), 0 = off."),
                                            ECVF_Default);
static TAutoConsoleVariable<int32> CVarKinds(
    TEXT("VTG.ShowHitboxes.Kinds"), 0x1f,
    TEXT("Which hitbox kinds to draw, one bit each: 1 player attack, 2 enemy attack, 4 hazard, 8 contact, "
         "16 invulnerable. Default 31 (all)."),
    ECVF_Default);

/** Toolkit ability actors are Blueprints, so they are recognised by what they carry. */
const TCHAR* AbilityBaseClass = TEXT("/Game/AI/BossAIToolkit/Blueprints/Abilities/BP_BossAbility_Base.BP_BossAbility_Base_C");

bool Enabled()
{
	return CVarShow.GetValueOnAnyThread() != 0;
}
} // namespace VTGHitbox

bool UVTGHitboxDebug::IsHitboxKindVisible(EVTGHitboxKind Kind)
{
#if ENABLE_DRAW_DEBUG
	if (!VTGHitbox::Enabled())
		return false;
	return (VTGHitbox::CVarKinds.GetValueOnAnyThread() & (1 << int32(Kind))) != 0;
#else
	return false;
#endif
}

FLinearColor UVTGHitboxDebug::HitboxKindColour(EVTGHitboxKind Kind, bool bActive)
{
	// Hue carries the meaning; value carries whether it is live. Both stay readable against the
	// sewer's own palette, which is why nothing here is blue or brown.
	FLinearColor Colour = FLinearColor::White;
	switch (Kind)
	{
	case EVTGHitboxKind::PlayerAttack:
		Colour = FLinearColor(0.1f, 1.f, 0.2f);
		break;
	case EVTGHitboxKind::EnemyAttack:
		Colour = FLinearColor(1.f, 0.12f, 0.12f);
		break;
	case EVTGHitboxKind::Hazard:
		Colour = FLinearColor(1.f, 0.85f, 0.05f);
		break;
	case EVTGHitboxKind::Contact:
		Colour = FLinearColor(0.f, 0.8f, 1.f);
		break;
	case EVTGHitboxKind::Invulnerable:
		Colour = FLinearColor(1.f, 0.2f, 1.f);
		break;
	default:
		break;
	}
	return bActive ? Colour : Colour * 0.3f;
}

void UVTGHitboxDebug::DrawHitboxSphere(const UObject* WorldContextObject, EVTGHitboxKind Kind, FVector Centre,
                                       float Radius, float Seconds, bool bActive)
{
#if ENABLE_DRAW_DEBUG
	if (!IsHitboxKindVisible(Kind) || Radius <= 0.f)
		return;
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	if (!World)
		return;
	DrawDebugSphere(World, Centre, Radius, 20, HitboxKindColour(Kind, bActive).ToFColor(true), false,
	                Seconds > 0.f ? Seconds : -1.f, 0, bActive ? 2.f : 1.f);
#endif
}

void UVTGHitboxDebug::DrawHitboxCapsule(const UObject* WorldContextObject, EVTGHitboxKind Kind, FVector Centre,
                                        float HalfHeight, float Radius, FRotator Rotation, float Seconds, bool bActive)
{
#if ENABLE_DRAW_DEBUG
	if (!IsHitboxKindVisible(Kind) || Radius <= 0.f)
		return;
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	if (!World)
		return;
	DrawDebugCapsule(World, Centre, HalfHeight, Radius, Rotation.Quaternion(),
	                 HitboxKindColour(Kind, bActive).ToFColor(true), false, Seconds > 0.f ? Seconds : -1.f, 0,
	                 bActive ? 2.f : 1.f);
#endif
}

void UVTGHitboxDebug::DrawHitboxComponent(UPrimitiveComponent* Component, EVTGHitboxKind Kind, float Seconds,
                                          bool bActive)
{
#if ENABLE_DRAW_DEBUG
	if (!Component || !IsHitboxKindVisible(Kind))
		return;
	if (auto* Capsule = Cast<UCapsuleComponent>(Component))
	{
		DrawHitboxCapsule(Component, Kind, Capsule->GetComponentLocation(), Capsule->GetScaledCapsuleHalfHeight(),
		                  Capsule->GetScaledCapsuleRadius(), Capsule->GetComponentRotation(), Seconds, bActive);
		return;
	}
	// Everything else is drawn from its own collision bounds, which is what the trace will use anyway.
	const FBoxSphereBounds Bounds = Component->CalcBounds(Component->GetComponentTransform());
	if (Component->IsA<USphereComponent>())
	{
		DrawHitboxSphere(Component, Kind, Bounds.Origin, Bounds.SphereRadius, Seconds, bActive);
		return;
	}
	DrawDebugBox(Component->GetWorld(), Bounds.Origin, Bounds.BoxExtent, FQuat::Identity,
	             HitboxKindColour(Kind, bActive).ToFColor(true), false, Seconds > 0.f ? Seconds : -1.f, 0,
	             bActive ? 2.f : 1.f);
#endif
}

bool UVTGHitboxDebugSubsystem::IsTickable() const
{
#if ENABLE_DRAW_DEBUG
	return VTGHitbox::Enabled() && GetWorld() && !GetWorld()->IsPaused();
#else
	return false;
#endif
}

TStatId UVTGHitboxDebugSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UVTGHitboxDebugSubsystem, STATGROUP_Tickables);
}

void UVTGHitboxDebugSubsystem::Tick(float DeltaTime)
{
#if ENABLE_DRAW_DEBUG
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	if (!World)
		return;

	// Sa, while anything is denying damage - the dodge window, or the mercy frames after a hit.
	// Drawn over her body because that is the shape the denial applies to, and because neither
	// state shows up in any effect of ours.
	if (UVTGHitboxDebug::IsHitboxKindVisible(EVTGHitboxKind::Invulnerable))
		if (APawn* Player = UGameplayStatics::GetPlayerPawn(World, 0);
		    Player && (UVTGCombatStatics::IsDodgeInvincible(Player) || UVTGCombatStatics::IsHitInvincible(Player)))
			if (auto* Character = Cast<ACharacter>(Player); Character && Character->GetCapsuleComponent())
				UVTGHitboxDebug::DrawHitboxComponent(Character->GetCapsuleComponent(), EVTGHitboxKind::Invulnerable);

	if (!UVTGHitboxDebug::IsHitboxKindVisible(EVTGHitboxKind::EnemyAttack))
		return;
	// A toolkit ability actor only exists while its ability is running, so finding them is the same
	// as finding every enemy attack currently in the air - no Blueprint has to opt in.
	static const UClass* AbilityBase = LoadClass<AActor>(nullptr, VTGHitbox::AbilityBaseClass);
	if (!AbilityBase)
		return;
	// BP_Ability_Hitbox and friends do not hit with their own shapes: at BeginPlay they gather the boss's
	// components whose tag matches the ability (e.g. "head") into the base class's Hitboxes array and trace
	// those while CanDealDamage is set. Those shapes belong to the boss, so they are drawn from the array.
	static const FArrayProperty* HitboxesProp = AbilityBase ? FindFProperty<FArrayProperty>(AbilityBase, TEXT("Hitboxes")) : nullptr;
	static const FBoolProperty* DealingProp = AbilityBase ? FindFProperty<FBoolProperty>(AbilityBase, TEXT("CanDealDamage")) : nullptr;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Ability = *It;
		if (!Ability->IsA(AbilityBase))
			continue;
		for (UActorComponent* Component : Ability->GetComponents())
			if (auto* Shape = Cast<UPrimitiveComponent>(Component);
			    Shape && Shape->GetCollisionEnabled() != ECollisionEnabled::NoCollision)
				UVTGHitboxDebug::DrawHitboxComponent(Shape, EVTGHitboxKind::EnemyAttack);
		const auto* Objects = HitboxesProp ? CastField<FObjectPropertyBase>(HitboxesProp->Inner) : nullptr;
		if (!Objects)
			continue;
		const bool bDealing = DealingProp && DealingProp->GetPropertyValue_InContainer(Ability);
		FScriptArrayHelper Array(HitboxesProp, HitboxesProp->ContainerPtrToValuePtr<void>(Ability));
		for (int32 i = 0; i < Array.Num(); ++i)
			if (auto* Shape = Cast<UPrimitiveComponent>(Objects->GetObjectPropertyValue(Array.GetRawPtr(i))))
				UVTGHitboxDebug::DrawHitboxComponent(Shape, EVTGHitboxKind::EnemyAttack, 0.f, bDealing);
	}
#endif
}
