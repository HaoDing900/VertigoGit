#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGEnemyCuesCommandlet.generated.h"

/**
 * What enemies look and sound like when things happen to them. Rules for people: Docs/Combat/HitEffects.zh-CN.md.
 *
 * (no flag) read-only: the hit-effect classes, which enemy type uses which, the break cues, and the sound / effect
 *           notifies on the leech's and egg's montages.
 * -Apply    write, backs up first (Scripts/EnemyCues/Backup):
 *           always, idempotent:
 *           - DT_CombatStateCues: PostureBreak renamed DefaultGlassBreak (what an empty BreakCue plays), enemy rows
 *             that pointed at it emptied; ArmorBreak_Rock added;
 *           - DT_HitEffects created with the starting classes (missing rows only);
 *           - the leech's and egg's sound waves get the SA_General attenuation when they have none;
 *           - their audio components get the idle sound when they have none.
 *           once (Scripts/EnemyCues/Written.txt marks it; afterwards the table cells and notifies are the user's):
 *           - DT_EnemyTypes: AbyssLeech / Egg hit effects, the leech's ArmorBreakCue;
 *           - Play Sound notifies on their montages, the leech swing's trail, the AOE effect.
 * -Test     against the real assets.
 */
UCLASS()
class UVTGEnemyCuesCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGEnemyCuesCommandlet();
    virtual int32 Main(const FString& Params) override;
};
