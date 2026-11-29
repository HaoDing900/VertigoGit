#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGStandaloneDebugCommandlet.generated.h"
UCLASS()
class UVTGStandaloneDebugCommandlet : public UCommandlet
{
 GENERATED_BODY()
public:
 UVTGStandaloneDebugCommandlet();
 virtual int32 Main(const FString& Params) override;
};
