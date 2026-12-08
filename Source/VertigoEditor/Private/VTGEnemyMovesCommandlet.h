#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGEnemyMovesCommandlet.generated.h"

/**
 * Human enemies' moves: their attack list, the posture-break knock-back.
 * Rules: Docs/Combat/Posture.md (break), Docs/CombatLevelNote.md (attacks).
 *
 * -Inspect   read-only: every montage the human enemies reference, its notifies and their settings,
 *            and the limbs' speed over the new animations (where a blow lands).
 * -Apply     write, only what is missing: the break montage on the Human row, the new attack montage
 *            with the existing attacks' notifies, and that attack in each human enemy's list.
 * (no flag)  tests.
 */
UCLASS()
class UVTGEnemyMovesCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGEnemyMovesCommandlet();
    virtual int32 Main(const FString& Params) override;
};
