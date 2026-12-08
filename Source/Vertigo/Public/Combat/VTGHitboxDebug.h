#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Subsystems/WorldSubsystem.h"
#include "VTGHitboxDebug.generated.h"

/**
 * What a drawn shape is, which is also what colours it.
 *
 * Hue says what would happen to whom; brightness says whether it is live right now. A dim shape is
 * armed or telegraphed, a bright one is dealing damage this instant - so a single glance answers
 * both "can that reach me" and "is it on".
 */
UENUM(BlueprintType)
enum class EVTGHitboxKind : uint8
{
	/** Green. Sa's own swings. */
	PlayerAttack = 0,
	/** Red. Anything an enemy can hit Sa with. */
	EnemyAttack = 1,
	/** Yellow. Stays after the attack is over: acid, gas, fire. */
	Hazard = 2,
	/** Cyan. Bodies - what a charge has to reach, what blocks a move. */
	Contact = 3,
	/** Magenta. Sa cannot be hit at all right now. */
	Invulnerable = 4,
	Count UMETA(Hidden)
};

/**
 * Draws combat volumes in the world so they can be compared against the effects that stand for them.
 *
 * On by default, because the whole point is to notice a mismatch without going looking for it - a
 * hitbox the VFX does not fill is a hitbox the player cannot read, and that is invisible until it
 * is drawn. Switched from the editor's Vertigo menu, or from the console:
 *
 *   VTG.ShowHitboxes 0|1          everything off / on
 *   VTG.ShowHitboxes.Kinds <mask> bit per EVTGHitboxKind, default all
 *
 * Shipping builds compile the drawing out entirely (DrawDebug* is editor/development only), so the
 * calls scattered through combat code cost nothing in a packaged game.
 */
UCLASS()
class VERTIGO_API UVTGHitboxDebug : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Master switch and per-kind mask in one question; every draw goes through it. */
	UFUNCTION(BlueprintPure, Category = "Combat|Debug")
	static bool IsHitboxKindVisible(EVTGHitboxKind Kind);

	/** The colour this kind draws in, dim when armed and bright when it is live. */
	UFUNCTION(BlueprintPure, Category = "Combat|Debug")
	static FLinearColor HitboxKindColour(EVTGHitboxKind Kind, bool bActive = true);

	/**
	 * Seconds of 0 means one frame, which is what a per-tick caller wants; anything longer leaves the
	 * shape behind so a burst that is gone in two frames can still be looked at.
	 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Debug", meta = (WorldContext = "WorldContextObject"))
	static void DrawHitboxSphere(const UObject* WorldContextObject, EVTGHitboxKind Kind, FVector Centre, float Radius,
	                             float Seconds = 0.f, bool bActive = true);

	UFUNCTION(BlueprintCallable, Category = "Combat|Debug", meta = (WorldContext = "WorldContextObject"))
	static void DrawHitboxCapsule(const UObject* WorldContextObject, EVTGHitboxKind Kind, FVector Centre,
	                              float HalfHeight, float Radius, FRotator Rotation, float Seconds = 0.f,
	                              bool bActive = true);

	/** Whatever shape the component actually is, drawn from its own collision bounds. */
	UFUNCTION(BlueprintCallable, Category = "Combat|Debug")
	static void DrawHitboxComponent(class UPrimitiveComponent* Component, EVTGHitboxKind Kind, float Seconds = 0.f,
	                                bool bActive = true);
};

/**
 * The part that needs no call sites: every frame it draws the volumes that already exist in the
 * world, so enemies written in Blueprint are covered without touching their graphs.
 *
 * Covered here: every live Boss AI Toolkit ability actor's own collision primitives (so the sea
 * monster, the Egg's Gas Burst and anything else built from that kit), and Sa's capsule while her
 * dodge i-frames are open. Everything else - Sa's melee sweep, the Egg's charge radii - draws from
 * the code that owns it, which is the only place that knows when it is live.
 */
UCLASS()
class VERTIGO_API UVTGHitboxDebugSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override
	{
		return Type == EWorldType::Game || Type == EWorldType::PIE;
	}
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	/** Never tick when nothing would be drawn: the switch has to cost nothing when it is off. */
	virtual bool IsTickable() const override;
};
