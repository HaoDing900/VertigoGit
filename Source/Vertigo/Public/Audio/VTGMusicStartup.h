#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "VTGMusicStartup.generated.h"
class UAudioComponent;

UCLASS()
class VERTIGO_API UVTGMusicStartupSubsystem : public UWorldSubsystem
{
 GENERATED_BODY()
public:
 void Schedule(UAudioComponent* Audio,float Delay,bool Fade,float Duration);
 void Cancel(UAudioComponent* Audio);
 virtual void Deinitialize() override;
private:
 friend class FVTGMusicStartupTimingTest;
 TMap<TWeakObjectPtr<UAudioComponent>,FTimerHandle> Pending;
};

UCLASS()
class VERTIGO_API UVTGMusicStartupLibrary : public UBlueprintFunctionLibrary
{
 GENERATED_BODY()
public:
 UFUNCTION(BlueprintCallable,Category="Audio|Music")
 static void ScheduleStartupMusic(UAudioComponent* Audio,float Delay,bool FadeEnabled,float FadeDuration);
 UFUNCTION(BlueprintCallable,Category="Audio|Music")
 static void CancelStartupMusic(UAudioComponent* Audio);
};
