#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "VTGPortraitsCommandlet.generated.h"

/** Generate 512/1024px portrait derivatives and verify their actual render resources. */
UCLASS()
class UVTGPortraitsCommandlet : public UCommandlet
{
    GENERATED_BODY()
public:
    UVTGPortraitsCommandlet();
    virtual int32 Main(const FString& Params) override;
};
