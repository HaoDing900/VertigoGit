#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGNiagaraDumpCommandlet.generated.h"

/**
 * Read-only: what a Niagara system is built from - user parameters, emitters, renderers and their
 * materials, and every module constant (rapid iteration parameter) with its value.
 *
 * -run=VTGNiagaraDump -System=/Game/...,/Game/...
 */
UCLASS()
class UVTGNiagaraDumpCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGNiagaraDumpCommandlet();
    virtual int32 Main(const FString& Params) override;
};
