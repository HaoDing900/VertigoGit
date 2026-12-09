#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGInterruptCommandlet.generated.h"

/**
 * When enemy hits stop Sa's attacks. Rules for people: Docs/Combat/SaInterrupt.zh-CN.md.
 *
 * -Inspect  read-only: the hit table, which damage type each enemy deals, every attack montage's strike
 *           bars and Interruptible windows, the heavy reaction clip.
 * -Apply    write, idempotent, backs up first:
 *           - BP_DamageType_Strike (普通击) and BP_DamageType_HeavyStrike (重击), children of the toolkit's
 *             BP_DamageType_Default so her damage graph still scores them, filed in her hit table;
 *           - the human enemies' hits (AI kit BP_CollisionComponent) deal Strike;
 *           - AM_Sa_HitReact_Heavy from Sa_Large_Hit_Inplace, the heavy row's stun 1.5s (clip retimed to it);
 *           - every montage in both combo trees gets VTG Interruptible windows on the wind-up and the
 *             recovery, unless it already has any (then it is the user's and is left alone).
 *           - the sewer boss (DT_SeaMonster_Phases SeaMonster_P1): AcidSpit deals Strike, Headbutt HeavyStrike,
 *             while each is still on a toolkit type (the gas stays the toolkit's poison: light);
 *           The Abyss Leech's own abilities are switched to Strike by -run=VTGAbyssLeech -Apply.
 *           Enemies, once (Scripts/Interrupt/EnemyPresetsWritten.txt marks it done; after that the cells and
 *           windows are the user's): the starting DT_EnemyTypes Interrupt cells, a Posture component on the
 *           Egg (row Egg), and windows on every enemy attack montage - wind-up and recovery, never the blow.
 *           Rules for people: Docs/Combat/EnemyInterrupt.zh-CN.md.
 * -EnemyWindows  after that: presets windows only on enemy attack montages that have none (a new attack);
 *           never touches the table cells. Implies -Apply's other (idempotent) steps.
 * -Test     the decision, against the real assets.
 */
class UAnimMontage;
class UBlueprint;
namespace VTGInterrupt
{
/** An enemy's attack montages (those with a hit window), found through its own data. Also read by -run=VTGBalance. */
TArray<UAnimMontage*> EnemyAttacks(const UBlueprint* Enemy);
} // namespace VTGInterrupt

UCLASS()
class UVTGInterruptCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGInterruptCommandlet();
    virtual int32 Main(const FString& Params) override;
};
