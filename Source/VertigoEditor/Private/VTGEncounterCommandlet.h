#pragma once
#include "Commandlets/Commandlet.h"
#include "Components/ActorComponent.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Pawn.h"
#include "VTGEncounterCommandlet.generated.h"

/**
 * Encounter clear: AVTGEncounter (who counts, when it is over) and the slow-motion finish it plays.
 *
 *   -run=VTGEncounter                the regression (default)
 *   -run=VTGEncounter -Place=<map>   list the pawns an encounter could count; add -Write [-Row=Heavy] to place one
 *   -run=VTGEncounter -CreateTable   write: create /Game/Characters/DT_EncounterClear with Light + Heavy
 *                                    rows. Does nothing if the table already exists (it is yours to tune).
 */
UCLASS()
class UVTGEncounterCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGEncounterCommandlet();
    virtual int32 Main(const FString& Params) override;
};

/** Stands in for the Boss AI Toolkit's behavior component: Health + MaxHealth is what IsAlive reads. */
UCLASS()
class UVTGEncounterTestHealth : public UActorComponent
{
    GENERATED_BODY()
  public:
    UPROPERTY() float Health = 100.f;
    UPROPERTY() float MaxHealth = 100.f;
    /** The toolkit's E_CombatTrigger (0 After Spawn) and its way into the fight - what a seed holds and restores. */
    UPROPERTY() uint8 CombatTrigger = 0;
    UPROPERTY() bool bFighting = false;
    UFUNCTION() void SetCombatState(bool InCombat) { bFighting = InCombat; }
};

UCLASS()
class AVTGEncounterTestEnemy : public APawn
{
    GENERATED_BODY()
  public:
    AVTGEncounterTestEnemy()
    {
        RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
        Life = CreateDefaultSubobject<UVTGEncounterTestHealth>(TEXT("Life"));
    }
    UPROPERTY() TObjectPtr<UVTGEncounterTestHealth> Life;
};

/** Sa as far as the encounter cares: a possessed pawn with a Health. */
UCLASS()
class AVTGEncounterTestPlayer : public APawn
{
    GENERATED_BODY()
  public:
    AVTGEncounterTestPlayer() { RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root")); }
    UPROPERTY() int32 Health = 100; // int like BP_Player_Sa's — a float here hid a crash
};

UCLASS()
class UVTGEncounterTestListener : public UObject
{
    GENERATED_BODY()
  public:
    int32 Cleared = 0;
    TWeakObjectPtr<AActor> Last;
    UFUNCTION() void HandleCleared(AActor* LastEnemy)
    {
        ++Cleared;
        Last = LastEnemy;
    }
};
