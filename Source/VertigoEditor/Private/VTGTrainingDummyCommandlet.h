#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGTrainingDummyCommandlet.generated.h"

/**
 * Something to practise combos on, and the one change to combat that makes such a thing possible.
 *
 * -Apply     write: split BP_Player_Sa::FindNearestEnemy's single melee query into "is anything
 *            hittable nearby" (which is what turns the fight on) and "what may she lock on to"
 *            (which now skips anything carrying UVTGCombatStatics::NoLockOnTag); then create
 *            /Game/ThirdPerson/Blueprints/BP_TrainingDummy from AVTGTrainingDummy. BP_Player_Sa is
 *            backed up first, and running it again does nothing.
 * (no flag)  report what is on disk, then the tests.
 *
 * The tests: the dummy is found by the very query her swings use, it is filtered out of the lock-on
 * list while still reporting that something is nearby, an ordinary enemy is not filtered out, a hit
 * rocks it and it stands back up, hits inside the combo gap add up and a pause starts a new combo,
 * and FindNearestEnemy really is wired the new way.
 */
UCLASS()
class UVTGTrainingDummyCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGTrainingDummyCommandlet();
    virtual int32 Main(const FString& Params) override;
};
