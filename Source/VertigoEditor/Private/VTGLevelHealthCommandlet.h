#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGLevelHealthCommandlet.generated.h"

/**
 * The level health check (VTGLevelHealth) without opening the editor.
 *
 * (no args)        every BPLM under LevelNSequence/In_Level, Blueprint only (actor tags unknown)
 * -Map=<map path>  the level managers placed in that map, with their actor references resolved
 * -Only=<part>     only BPLMs whose path contains this
 * -SelfTest        regression on a throwaway Blueprint; prints LEVEL HEALTH TESTS PASSED
 */
UCLASS()
class UVTGLevelHealthCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGLevelHealthCommandlet();
    virtual int32 Main(const FString& Params) override;
};
