#include "UI/VTGMouseSettings.h"
#include "Misc/ConfigCacheIni.h"

float UVTGMouseSettings::GetSensitivity()
{
 const float Value=GetDefault<UVTGMouseSettings>()->Sensitivity;
 return FMath::IsFinite(Value)?FMath::Clamp(Value,.25f,3.f):1.f;
}
void UVTGMouseSettings::SetSensitivity(float Value)
{
 if(!FMath::IsFinite(Value))return;
 auto* Settings=GetMutableDefault<UVTGMouseSettings>();
 const float Clamped=FMath::Clamp(Value,.25f,3.f);
 if(FMath::IsNearlyEqual(Settings->Sensitivity,Clamped))return;
 Settings->Sensitivity=Clamped;Settings->SaveConfig(CPF_Config,*GGameUserSettingsIni);
}
FInputActionValue UVTGMouseSensitivityModifier::ModifyRaw_Implementation(const UEnhancedPlayerInput*,FInputActionValue CurrentValue,float)
{
 CurrentValue*=UVTGMouseSettings::GetSensitivity();return CurrentValue;
}
