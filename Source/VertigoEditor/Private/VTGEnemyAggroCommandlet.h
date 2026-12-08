#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGEnemyAggroCommandlet.generated.h"

/**
 * Human enemies' pressure: how often they attack, how long a hit freezes them, the armor on their
 * attacks once the first blow is out, and the hologram on a blocked hit.
 * Rules: Docs/Combat/Posture.md, Docs/CombatLevelNote.md.
 *
 * -Inspect   read-only: BT_Main's tree, the hit-stop calls in BP_AI_Base, the AI component values of each
 *            human enemy, the Human row and the GuardBlock cue row.
 * -Apply     write, only where the value is still the one it replaces (a tuned value is left alone).
 * (no flag)  tests.
 */
UCLASS()
class UVTGEnemyAggroCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGEnemyAggroCommandlet();
    virtual int32 Main(const FString& Params) override;
};
