#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGAbyssLeechCommandlet.generated.h"

/**
 * The Abyss Leech: a creature stuck to the ground, in two forms - bare, and wearing a calcified crust
 * that comes off for good when its armour bar empties. The teaching enemy for the weapon loop
 * (press it -> switch to the hammer -> break the shell -> switch back to fists), and the standing
 * regression enemy in the Combat Lab.
 *
 * Rules, what is placeholder and what is not: Docs/Combat/AbyssLeech.zh-CN.md.
 * Numbers: Docs/Combat/Balance.generated.md (section 7) and Registry.generated.md - never here.
 *
 * -Inspect   read-only: the Boss AI Toolkit's own field names (phases table row struct, the behavior
 *            component's settable properties, an ability's AbilityInfo), the leech's bones, and what
 *            of the leech already exists on disk. Everything the Blueprint pass has to be written
 *            against, printed rather than guessed.
 * -Apply     write: the armour bar in WBP_EnemyHealthBar, the AbyssLeech row in DT_EnemyTypes, each
 *            weapon's two numbers against a crust, and the leech's montages with a hit window on each
 *            attack. Idempotent - running it twice changes nothing, and once the row exists it is the
 *            user's: -Apply will not write over it. Assets are backed up first.
 * -Reset     write: throw the DT_EnemyTypes row away, so the next -Apply writes the placeholders again.
 * (no flag)  inspect.
 */
UCLASS()
class UVTGAbyssLeechCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGAbyssLeechCommandlet();
    virtual int32 Main(const FString& Params) override;
};
