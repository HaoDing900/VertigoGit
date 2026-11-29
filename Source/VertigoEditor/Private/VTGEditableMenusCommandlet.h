#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGEditableMenusCommandlet.generated.h"
UCLASS()
class UVTGEditableMenusCommandlet:public UCommandlet
{
 GENERATED_BODY()
public:
 UVTGEditableMenusCommandlet();
 virtual int32 Main(const FString& Params) override;
};
