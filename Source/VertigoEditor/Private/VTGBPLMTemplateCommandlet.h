#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGBPLMTemplateCommandlet.generated.h"

/**
 * Builds /Game/LevelNSequence/BPLM_Child into a copy-and-rename BPLM template: stage caching,
 * the Hard Initiate stage / sub-stage switches, one Story Checkpoint, the Smart Trigger switch,
 * all inside comment boxes coloured from the VTG Comment Colors presets.
 *
 * -run=VTGBPLMTemplate          refuses if BPLM_Child already has a HardInitiate event
 * -run=VTGBPLMTemplate -Force   clears BPLM_Child's event graph and rebuilds it
 *
 * Only ever writes BPLM_Child. BPLM_BlackMarket is loaded read-only to copy how its Smart Trigger
 * event is bound, and is never saved.
 */
UCLASS()
class UVTGBPLMTemplateCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGBPLMTemplateCommandlet();
    virtual int32 Main(const FString& Params) override;
};
