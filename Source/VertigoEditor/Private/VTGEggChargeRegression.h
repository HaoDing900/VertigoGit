#pragma once
#include "CoreMinimal.h"
#include "Combat/VTGEggCharge.h"
#include "VTGEggChargeRegression.generated.h"

/**
 * Friend of the Egg's charge component, for its tests.
 *
 * The attack is a tick-driven state machine, and its tick is protected: a test that calls the real
 * tick exercises the same path the game does instead of a copy of it.
 */
struct FVTGEggChargeRegression
{
	static void Tick(UVTGEggChargeComponent* Component, float DeltaTime)
	{
		// The world clock moves with the frame, the way it does in a real one. Anything timed off
		// GetTimeSeconds - cooldowns, the player's mercy frames - is otherwise frozen while the
		// attack it is supposed to be racing runs to completion.
		if (UWorld* World = Component->GetWorld())
			World->TimeSeconds += DeltaTime;
		Component->TickComponent(DeltaTime, LEVELTICK_All, nullptr);
	}
	/** Step a stretch of time in small slices, the way a frame rate would. */
	static void Run(UVTGEggChargeComponent* Component, float Seconds, float Slice = 1.f / 60.f)
	{
		for (float Left = Seconds; Left > 0.f; Left -= Slice)
			Tick(Component, FMath::Min(Slice, Left));
	}
	static float ReadyAt(const UVTGEggChargeComponent* Component) { return Component->ReadyAt; }
	/** A hit arriving the way the game delivers it: through the owner's damage event. */
	static void Damage(UVTGEggChargeComponent* Component, float Amount, AActor* Causer)
	{
		Component->HandleDamage(Component->GetOwner(), Amount, nullptr, nullptr, Causer);
	}
	/** Let the next look around happen now, without waiting out a cooldown in real seconds. */
	static void ReadyNow(UVTGEggChargeComponent* Component) { Component->ReadyAt = -1000.f; }
	static FVector Aim(const UVTGEggChargeComponent* Component) { return Component->Aim; }
	/** True while the component is holding the toolkit off - during the attack and the gap after it. */
	static bool HoldingTurn(const UVTGEggChargeComponent* Component) { return Component->bHoldingTurn; }
	static EVTGEggChargeState State(const UVTGEggChargeComponent* Component) { return Component->State; }
	static int32 GasPulsesPaid(const UVTGEggChargeComponent* Component) { return Component->PulsesPaid; }
	/** Forget any cloud left over from the previous case. */
	static void ClearGas(UVTGEggChargeComponent* Component)
	{
		Component->PoolAge = -1.f;
		Component->PulsesPaid = 0;
	}
};

/** Records what the Egg asked the damage system for, without the player's own graph in the way. */
UCLASS()
class UVTGEggDamageProbe : public UObject
{
	GENERATED_BODY()
  public:
	UPROPERTY() float Total = 0.f;
	UPROPERTY() int32 Hits = 0;
	UFUNCTION() void Took(AActor* Victim, float Damage, const class UDamageType* Type, class AController* By, AActor* Causer)
	{
		Total += Damage;
		++Hits;
	}
};
