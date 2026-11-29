#pragma once
#include "Commandlets/Commandlet.h"
#include "UI/VTGMainMenu.h"
#include "VTGMainMenuFlowCommandlet.generated.h"
UCLASS()
class UVTGMainMenuFlowCommandlet:public UCommandlet
{
 GENERATED_BODY()
public:
 UVTGMainMenuFlowCommandlet();
 virtual int32 Main(const FString& Params) override;
};

/** Replaces only travel during QA; the production sequence player and completion path remain real. */
UCLASS()
class UVTGMenuFlowTestMenu:public UVTGMainMenu
{
 GENERATED_BODY()
public:
 int32 TravelCount=0;
protected:
 virtual void TravelToNewGame() override { ++TravelCount; }
};
