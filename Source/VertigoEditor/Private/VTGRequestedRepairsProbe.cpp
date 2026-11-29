#include "HAL/IConsoleManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "UObject/UnrealType.h"

static FAutoConsoleCommandWithWorldAndArgs RequestedRepairsProbe(TEXT("VTG.RequestedProbe"),TEXT("Opt-in PIE diagnosis: alley [hard|fixed]."),FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args,UWorld* World)
{
 if(!World || World->WorldType!=EWorldType::PIE || Args.IsEmpty())return;
 auto* PC=World->GetFirstPlayerController();if(!PC)return;
 for(TActorIterator<AActor> It(World);It;++It)if(It->GetClass()->GetFName()==TEXT("BPLM_AptAlley_C"))
 {
  if(Args.Num()>1)if(auto* F=It->FindFunction(Args[1]==TEXT("hard")?TEXT("HardInitiate"):TEXT("FixedCam_Alley")))It->ProcessEvent(F,nullptr);
  for(const TCHAR* Name:{TEXT("Stage"),TEXT("Player Pawn"),TEXT("Player Controller"),TEXT("FixCam_Alley")})if(auto* P=It->GetClass()->FindPropertyByName(Name)){FString V;P->ExportText_InContainer(0,V,*It,*It,*It,PPF_None);UE_LOG(LogTemp,Display,TEXT("ALLEY_LIVE manager %s=%s"),Name,*V);}
 }
 UE_LOG(LogTemp,Display,TEXT("ALLEY_LIVE t=%f view=%s pending=%s"),World->GetTimeSeconds(),*GetPathNameSafe(PC->GetViewTarget()),*GetPathNameSafe(PC->PlayerCameraManager?PC->PlayerCameraManager->PendingViewTarget.Target:nullptr));
 for(TFieldIterator<FProperty> It(PC->GetClass());It;++It)if(It->GetName().Contains(TEXT("Cam")))
 {FString V;It->ExportText_InContainer(0,V,PC,PC,PC,PPF_None);if(V.Len()<300)UE_LOG(LogTemp,Display,TEXT("ALLEY_LIVE controller %s=%s"),*It->GetName(),*V);}
}));
