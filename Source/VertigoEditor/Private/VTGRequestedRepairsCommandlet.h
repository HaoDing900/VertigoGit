#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGRequestedRepairsCommandlet.generated.h"
UCLASS()
class UVTGRequestedRepairsCommandlet : public UCommandlet
{
 GENERATED_BODY()
public:
 UVTGRequestedRepairsCommandlet();
 virtual int32 Main(const FString& Params) override;
};
