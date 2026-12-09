#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGPostureCommandlet.generated.h"

/**
 * Sets up posture (Docs/Combat/Posture.md) in the assets, and checks it.
 *
 * -run=VTGPosture            read-only: what is there now - rows, who carries the component, the
 *                            health widget's layout, CombatLab1's player start / nav / enemies.
 * -run=VTGPosture -Apply     creates what is missing, never retunes what exists (idempotent; a value
 *                            someone tuned is left alone). Backups in Scripts/Posture/Backup/.
 *                              DT_EnemyTypes            rows Human / Egg / SewerBoss with the starting values
 *                              combo trees              each attack type's Posture, where still the C++ default
 *                              BP_Enm_BarFighter        a Posture component on row Human (the human template)
 *                              WBP_EnemyHealthBar       a thin ProgressBar_Posture under the health bar
 *                              WBP_BossHealthBar        the same, under the boss HUD bar
 *                              BP_Boss_SeaMonster_L3Sewer  a Posture component on row SewerBoss (first time only:
 *                                                       that row's Interrupt Anything -> Nothing)
 *                              CombatLab1               one BP_Enm_BarFighter in front of the player start
 * -run=VTGPosture -Test      the bar's rules on a spawned actor, and that the names it reads in the two
 *                            enemy kits still exist. Exit code = failures.
 */
UCLASS()
class UVTGPostureCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGPostureCommandlet();
    virtual int32 Main(const FString& Params) override;
};
