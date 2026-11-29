#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGDialogueBindingCommandlet.generated.h"

UCLASS()
class UVTGDialogueBindingCommandlet : public UCommandlet
{
    GENERATED_BODY()
public:
    UVTGDialogueBindingCommandlet();
    virtual int32 Main(const FString& Params) override;
};
