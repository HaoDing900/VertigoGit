#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "VTGAudioSettings.generated.h"

UCLASS(config=GameUserSettings)
class VERTIGO_API UVTGAudioSettings : public UObject
{
 GENERATED_BODY()
public:
 // Saved values remain actual gain, so existing player settings keep their loudness.
 static constexpr float UnitySliderValue=.8f;
 static constexpr float MaxVolume=1.f/UnitySliderValue;
 UPROPERTY(config) float MasterVolume=1.f;
 static float GetVolume();
 static void SetVolume(float Value);
 static float VolumeToSlider(float Gain);
 static float SliderToVolume(float SliderValue);
};

/** Applies the saved master gain to the world's actual audio device, including newly loaded maps. */
UCLASS()
class VERTIGO_API UVTGAudioSettingsSubsystem : public UTickableWorldSubsystem
{
 GENERATED_BODY()
public:
 virtual bool DoesSupportWorldType(EWorldType::Type Type) const override;
 virtual void Tick(float DeltaTime) override;
 virtual bool IsTickableWhenPaused() const override {return true;}
 virtual TStatId GetStatId() const override;
 void Apply();
private:
 uint32 LastDevice=MAX_uint32;
 float LastVolume=-1.f;
};
