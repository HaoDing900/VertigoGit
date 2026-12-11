#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGSubStageScopeCommandlet.generated.h"

/**
 * The smart actors (BPA_0SmartTrigger, BPA_SmartProp, BPA_StageBlockingVolume, BP_0CameraLockPoint,
 * BP_0ISXInteractiveCollision; their child Blueprints inherit) and sub-stages.
 *
 * (no args)  verify, read-only: each has the Gone In Sub-Stages list (instance-editable, category
 *            Sub-Stage) and its Destroy if Not on Stage removes with Destroy Actor (No Save).
 *            Exit 1 on any miss - the runtime finds the list by name, so a rename would silently
 *            switch the feature off.
 * -Apply     make it so, compile, save. Run with the editor closed.
 */
UCLASS()
class UVTGSubStageScopeCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGSubStageScopeCommandlet();
    virtual int32 Main(const FString& Params) override;
};
