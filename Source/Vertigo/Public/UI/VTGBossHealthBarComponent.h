#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "UI/VTGHealthSource.h"
#include "VTGBossHealthBarComponent.generated.h"

class UVTGBossHealthBar;
class UMaterialInterface;

/**
 * Puts a UVTGBossHealthBar on the player's HUD while this boss is fighting.
 *
 * Add it to any boss Blueprint. It reads health and combat state from a sibling component that
 * exposes the properties named below - by default the Boss AI Toolkit's BPC_Boss_Behavior
 * (Health / MaxHealth / InCombat). The bar fades in when combat starts, follows health, stays on
 * screen empty for a moment after the kill, then fades out. If combat ends without a kill
 * (the toolkit resets the boss when the player leaves), it fades out right away.
 */
UCLASS(ClassGroup = (Vertigo), meta = (BlueprintSpawnableComponent))
class VERTIGO_API UVTGBossHealthBarComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UVTGBossHealthBarComponent();

	UFUNCTION(BlueprintCallable,Category="Boss Health Bar") void SetPresentationAllowed(bool bAllowed);
	UFUNCTION(BlueprintPure,Category="Boss Health Bar") bool IsPresentationAllowed() const {return bPresentationAllowed;}

	/** The bar on the HUD, or null until the fight first starts (it is created then). The Posture component
	 *  draws its posture / armour bars into it, the same way it does into a head-bar widget. */
	UVTGBossHealthBar* GetBarWidget() const { return Bar; }

	/** Name shown above the bar. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boss Health Bar")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boss Health Bar")
	TSubclassOf<UVTGBossHealthBar> BarClass;

	/** Optional translucent material over the remaining health; configured per boss. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Boss Health Bar|Caustics")
	TObjectPtr<UMaterialInterface> CausticOverlayMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Boss Health Bar|Caustics",meta=(ClampMin="0",ClampMax="1"))
	float CausticOverlayOpacity=0.4f;

	/** Seconds the emptied bar stays up after the boss dies. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boss Health Bar")
	float HideDelayAfterDeath = 2.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boss Health Bar")
	int32 ViewportZOrder = 10;

	/** Property names on the health source component (numeric, numeric, bool). */
	UPROPERTY(EditAnywhere, Category = "Boss Health Bar|Source")
	FName HealthProperty = TEXT("Health");

	UPROPERTY(EditAnywhere, Category = "Boss Health Bar|Source")
	FName MaxHealthProperty = TEXT("MaxHealth");

	UPROPERTY(EditAnywhere, Category = "Boss Health Bar|Source")
	FName InCombatProperty = TEXT("InCombat");

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	bool bPresentationAllowed=true;
	bool FindHealthSource();

	FVTGHealthSource Source;
	FBoolProperty* InCombatProp = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UVTGBossHealthBar> Bar;

	float DeadFor = -1.f;
};
