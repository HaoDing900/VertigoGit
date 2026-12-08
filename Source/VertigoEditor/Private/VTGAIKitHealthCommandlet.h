#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGAIKitHealthCommandlet.generated.h"

/**
 * The AI Behavior System enemies (BP_AI_Base: street goons, the bar fighter) had no max health: every
 * call to the overhead bar's Update Health UI passed a literal 100, so an enemy with more than 100
 * health showed a full bar until it dropped below 100.
 *
 * The fix keeps ONE tuned number. CurrentHealth's default stays what you edit (it is the starting
 * health); BP_AI_Base gains a MaxHealth that BeginPlay copies from it, and the bar reads that.
 *
 * -run=VTGAIKitHealth          read-only: is it wired, every AI-kit enemy's starting health, and every
 *                              placed copy that overrides it. Exit 1 when not wired.
 * -run=VTGAIKitHealth -Apply   idempotent. Also sets BP_Enm_BarFighter's starting health to 200 while it
 *                              is still the inherited 100. Backups in Scripts/AIKitHealth/Backup/.
 */
UCLASS()
class UVTGAIKitHealthCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGAIKitHealthCommandlet();
    virtual int32 Main(const FString& Params) override;
};
