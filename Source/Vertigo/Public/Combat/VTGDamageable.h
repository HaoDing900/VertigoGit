#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "VTGDamageable.generated.h"

UINTERFACE(BlueprintType, MinimalAPI)
class UVTGDamageable : public UInterface
{
	GENERATED_BODY()
};

/**
 * Marker: "a melee swing may hit this", for actors that take damage in C++ (TakeDamage) rather than
 * through a Blueprint damage event. UVTGCombatStatics::CanReceiveDamage counts an actor as a target
 * if it implements this, or if its Blueprint handles Point / Any / Radial Damage.
 *
 * Damage itself still travels the engine's ApplyDamage path; this interface carries no functions on
 * purpose. An interface function with a return value gets an empty, silently-false graph in every
 * Blueprint that adds the interface, and a void one would be a second damage pipeline beside the
 * engine's - the reason the old ReceiveCombatHit/FVTGHitEvent pair was removed.
 */
class VERTIGO_API IVTGDamageable
{
	GENERATED_BODY()
};
