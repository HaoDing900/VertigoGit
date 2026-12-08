#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGComboCommandlet.generated.h"

/**
 * Melee combo v2: input buffer, the four action windows, and the L/R combo trees (Docs/CombatLevelNote.md).
 *
 * -Inspect   read-only. Dumps the Blueprint graphs this pass touches (Punch, ExcuteCombo, DodgeSystem,
 *            the IA_Dodge / IA_Fire events, DealPunchDmg) and every montage's windows, to the log and
 *            to Saved/VTGCombo/Inspect.txt. Send that file when -Apply refuses.
 * -Apply     write, idempotent, backups in Scripts/Combo/Backup:
 *              kick montages from the KickCombo sequences, windows on every combo and dodge
 *              montage (only the kinds a montage is missing - hand-tuned bars are never moved),
 *              ANS_ComboWindow merged into Attack windows, the two combo trees, IA_AttackRight on RMB,
 *              the Combat component on BP_Player_Sa, and its Punch / dodge input routed through it.
 *            Refuses - and saves nothing of the Blueprint - if the graph is not shaped as expected.
 * -Reset     with -Apply: re-derive every window and rebuild both trees from scratch.
 * -ResetTrees with -Apply: rebuild the trees from the specs in VTGComboCommandlet.cpp, leaving every
 *            window bar as it is. Use after changing the specs; hand edits to the tree assets are lost.
 * -Test      the regression suite, in a temporary game world.
 * (no flag)  verify the wiring, then the regression suite.
 */
UCLASS()
class UVTGComboCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGComboCommandlet();
    virtual int32 Main(const FString& Params) override;
};
