#pragma once

#include "Animation/AnimNotifies/AnimNotify.h"
#include "CoreMinimal.h"
#include "VTGChargeHoldNotify.generated.h"

class UAnimMontage;

/**
 * "A charge that is still being held stops here."
 *
 * Sits on a charge move's montage at the end of the wind-up. While the player keeps LMB down, the
 * montage plays the wind-up and freezes on exactly this frame; letting go with a full charge carries
 * on from it into the strike. Letting go before full cancels the wind-up instead.
 *
 * A native branching point, so the freeze lands on this frame and not a frame later: the montage
 * stops advancing the moment it reaches the marker, before anything after it can fire. Drag it to
 * change which pose she charges in. Rules: Docs/Combat/Charge.zh-CN.md.
 */
UCLASS(meta = (DisplayName = "VTG Charge Hold"))
class VERTIGO_API UVTGChargeHoldNotify : public UAnimNotify
{
    GENERATED_BODY()

  public:
    UVTGChargeHoldNotify();

    virtual FString GetNotifyName_Implementation() const override;
    virtual void BranchingPointNotify(FBranchingPointNotifyPayload& Payload) override;
#if WITH_EDITOR
    virtual bool CanBePlaced(UAnimSequenceBase* Animation) const override;
#endif

    /** Where Montage's hold marker sits, montage seconds. False when it has none (it is then never held). */
    static bool FindHold(const UAnimMontage* Montage, float& OutTime);
};
