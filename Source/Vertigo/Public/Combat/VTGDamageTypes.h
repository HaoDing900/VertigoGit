#pragma once

#include "CoreMinimal.h"
#include "GameFramework/DamageType.h"
#include "VTGDamageTypes.generated.h"

/**
 * How hard a hit lands on Sa: what decides her knockback, camera, flinch and mercy frames.
 *
 * Decided by the damage type, never by the amount - the amount only costs health. Each damage type
 * is filed under one of these in the player's hit table (UVTGPlayerPresentationComponent::HitWeights).
 */
UENUM(BlueprintType)
enum class EVTGHitWeight : uint8
{
	/** Standing in something: gas, acid. Health and a small camera nudge; she keeps doing what she was. */
	Light,
	/** Struck: a punch, the Egg's ram. */
	Normal,
	/** Struck by something huge. */
	Heavy,
};

/** One row of the hit table: everything a hit of that weight does to her. */
USTRUCT(BlueprintType)
struct VERTIGO_API FVTGHitWeightRow
{
	GENERATED_BODY()

	/** How far it shoves her, centimetres along the ground. 0: she stays put. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hit", meta = (ClampMin = "0", ForceUnits = "cm"))
	float Knockback = 0.f;
	/** How long she is out of control; the flinch montage is retimed to it. 0: no flinch, nothing interrupted. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hit", meta = (ClampMin = "0", ForceUnits = "s"))
	float Stun = 0.f;
	/** Mercy frames from the moment it lands. Keep it at least Stun, or a crowd can chain her while she is helpless. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hit", meta = (ClampMin = "0", ForceUnits = "s"))
	float Invincible = 0.f;
	/** FOV dent (x HitPunchFOV), how far the camera closes in, and the shake. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hit")
	float CameraPunch = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hit", meta = (ClampMin = "0", ForceUnits = "cm"))
	float CameraPull = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hit")
	TSubclassOf<class UCameraShakeBase> Shake;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hit")
	float ShakeScale = 0.f;
	/**
	 * For the whole Stun she cannot walk either, not only not attack or dodge. A flinch she can step
	 * out of reads as a flinch; a knock she can step out of reads as a bug.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hit")
	bool bLockMovement = false;
	/**
	 * Seconds of the dazed screen: colour drains to black and white, the edges go dark, the picture loses
	 * focus and drifts. 0: none. How it looks is the component's Daze settings (Combat|Hit Reaction|Daze);
	 * this is only how long. Measured off "being hit heavy.mp4": about one second, then colour snaps back.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hit", meta = (ClampMin = "0", ForceUnits = "s"))
	float Daze = 0.f;
};

/**
 * Something struck you. A damage type with no entry of its own in the hit table counts as Normal
 * when it derives from this, Light otherwise.
 *
 * (Sa's damage graph scores any type outside the Boss AI Toolkit's family as zero, so a type that
 * really hurts her is a Blueprint deriving from the toolkit's and is filed in the table instead.)
 */
UCLASS()
class VERTIGO_API UVTGImpactDamageType : public UDamageType
{
	GENERATED_BODY()
};
