#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGCombatRegistryCommandlet.generated.h"

/**
 * Writes Docs/Combat/Registry.generated.md from the assets themselves.
 *
 * The combat system is the part of this project that grows sideways: another enemy, another attack
 * on that enemy, another damage profile, another combo in another module. Hand-written tables of
 * that are wrong within a week - someone tunes a number in the editor, and the only copy of the old
 * number is the document nobody updated.
 *
 * So no document lists rows. This reads the live assets and prints them, and the printed file is
 * committed. Two things follow, and they are the whole point:
 *
 *   - UPDATING is tuning. Change the asset in the editor, re-run this, commit. There is no document
 *     to remember to edit, so there is nothing to forget.
 *   - TRACING is `git log -p Docs/Combat/Registry.generated.md`. Every tuning pass in the project's
 *     history, as a diff, on one file, for free. Nobody has to write a changelog by hand again.
 *
 * Discovery is by convention rather than by a list, so a new enemy or a new montage appears here
 * without anyone adding it: enemy Blueprints are found by the project's own BP_Enm / BP_Boss /
 * BP_SeaMonster / BP_Enemy naming, their knobs by any component whose class starts with VTG,
 * damage types by what they derive from, and the player's knobs by reflection over the component.
 * Conventions are stated in the output so a thing that fails to show up is diagnosable.
 *
 * -Write     generate the file (default).
 * -Print     log it instead of writing, for a quick look.
 */
UCLASS()
class UVTGCombatRegistryCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGCombatRegistryCommandlet();
    virtual int32 Main(const FString& Params) override;
};
