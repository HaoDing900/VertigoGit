#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGSpawnEmergeCommandlet.generated.h"

/**
 * Enemies coming out of a goo puddle when spawned during play (UVTGSpawnEmergeComponent).
 *
 * -run=VTGSpawnEmerge           read-only: the two tables and which enemies carry the component, with their row.
 * -run=VTGSpawnEmerge -Apply    make what is missing: DT_SpawnSounds (row SeaMonsterGoon), DT_SpawnEmerge (rows
 *                               EggGoo, LeechGoo), and a "SpawnEmerge" component on BP_SeaMonster_Egg and
 *                               BP_Enm_AbyssLeech (the Crust leech inherits it). Rows and components that already
 *                               exist are left alone, so values tuned in the editor stay.
 * Backups: Scripts/SpawnEmerge/Backup. Rules: Docs/Combat/SpawnEmerge.zh-CN.md.
 */
UCLASS()
class UVTGSpawnEmergeCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    virtual int32 Main(const FString& Params) override;
};
