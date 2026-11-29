#include "Audio/VTGAudioSettings.h"
#include "AudioDevice.h"
#include "Engine/World.h"
#include "Misc/ConfigCacheIni.h"
#include "UObject/UObjectIterator.h"

float UVTGAudioSettings::GetVolume()
{
 const float Value=GetDefault<UVTGAudioSettings>()->MasterVolume;
 return FMath::IsFinite(Value)?FMath::Clamp(Value,0.f,MaxVolume):1.f;
}
float UVTGAudioSettings::VolumeToSlider(float Gain)
{
 return FMath::IsFinite(Gain)?FMath::Clamp(Gain*UnitySliderValue,0.f,1.f):UnitySliderValue;
}
float UVTGAudioSettings::SliderToVolume(float SliderValue)
{
 return FMath::IsFinite(SliderValue)?FMath::Clamp(SliderValue,0.f,1.f)/UnitySliderValue:1.f;
}
void UVTGAudioSettings::SetVolume(float Value)
{
 if(!FMath::IsFinite(Value))return;
 auto* Settings=GetMutableDefault<UVTGAudioSettings>();
 const float Clamped=FMath::Clamp(Value,0.f,MaxVolume);
 if(!FMath::IsNearlyEqual(Settings->MasterVolume,Clamped))
 {Settings->MasterVolume=Clamped;Settings->SaveConfig(CPF_Config,*GGameUserSettingsIni);}
 for(TObjectIterator<UVTGAudioSettingsSubsystem> It;It;++It)if(!It->IsTemplate())It->Apply();
}
bool UVTGAudioSettingsSubsystem::DoesSupportWorldType(EWorldType::Type Type) const{return Type==EWorldType::Game || Type==EWorldType::PIE;}
TStatId UVTGAudioSettingsSubsystem::GetStatId() const {RETURN_QUICK_DECLARE_CYCLE_STAT(UVTGAudioSettingsSubsystem,STATGROUP_Tickables);}
void UVTGAudioSettingsSubsystem::Tick(float){Apply();}
void UVTGAudioSettingsSubsystem::Apply()
{
 if(!GetWorld())return;
 auto Device=GetWorld()->GetAudioDevice();if(!Device.IsValid())return;
 const float Volume=UVTGAudioSettings::GetVolume();
 if(LastDevice!=Device.GetDeviceID() || LastVolume!=Volume)
 {Device->SetTransientPrimaryVolume(Volume);LastDevice=Device.GetDeviceID();LastVolume=Volume;}
}
