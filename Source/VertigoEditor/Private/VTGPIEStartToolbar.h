#pragma once
#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "VTGPIEStartToolbar.generated.h"

/**
 * The two dropdowns next to Play: which stage and sub-stage the next Play starts at, per map.
 * Kept in this machine's editor settings (EditorPerProjectUserSettings), never in the map, so
 * picking one does not dirty the umap and cannot be committed by accident.
 */
UCLASS(config = EditorPerProjectUserSettings)
class UVTGPIEStartSettings : public UObject
{
    GENERATED_BODY()
  public:
    /** Map short name -> stage. Missing = the level's own choice. */
    UPROPERTY(config)
    TMap<FString, FString> StageByMap;
    /** Map short name -> sub-stage. Missing = the stage's default flow. */
    UPROPERTY(config)
    TMap<FString, FString> SubStageByMap;
    /** Drop Sa below the editor camera instead of her placed spot / the sub-stage start. */
    UPROPERTY(config)
    bool bFromViewport = false;
    /** Which edition Play runs as: -1 = the project setting, 0 = full game, 1 = demo. Drives VTG.Demo. */
    UPROPERTY(config)
    int32 Edition = -1;
};

namespace VTGPIEStartToolbar
{
void Startup();
void Shutdown();
}
