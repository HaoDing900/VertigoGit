#pragma once
#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "VTGSharedSettingsCommandlet.generated.h"
UCLASS()
class UVTGSharedSettingsCommandlet : public UCommandlet
{
 GENERATED_BODY()
public:
 UVTGSharedSettingsCommandlet();
 virtual int32 Main(const FString& Params) override;
};
