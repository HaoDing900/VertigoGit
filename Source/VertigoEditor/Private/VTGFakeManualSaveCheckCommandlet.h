#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGFakeManualSaveCheckCommandlet.generated.h"
UCLASS()
class UVTGFakeManualSaveCheckCommandlet : public UCommandlet
{
 GENERATED_BODY()
public:
 UVTGFakeManualSaveCheckCommandlet();
 virtual int32 Main(const FString& Params) override;
};
