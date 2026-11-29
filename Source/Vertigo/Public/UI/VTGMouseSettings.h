#pragma once
#include "CoreMinimal.h"
#include "InputModifiers.h"
#include "VTGMouseSettings.generated.h"

/** Local device preference, independent of story saves and the current map. */
UCLASS(config=GameUserSettings)
class VERTIGO_API UVTGMouseSettings : public UObject
{
 GENERATED_BODY()
public:
 UPROPERTY(config) float Sensitivity=1.f;
 static float GetSensitivity();
 static void SetSensitivity(float Value);
};

/** Attach to mouse look mappings only; preserves authored axis ratios and gamepad tuning. */
UCLASS(meta=(DisplayName="VTG Mouse Sensitivity"))
class VERTIGO_API UVTGMouseSensitivityModifier : public UInputModifier
{
 GENERATED_BODY()
protected:
 virtual FInputActionValue ModifyRaw_Implementation(const UEnhancedPlayerInput* PlayerInput,FInputActionValue CurrentValue,float DeltaTime) override;
};
