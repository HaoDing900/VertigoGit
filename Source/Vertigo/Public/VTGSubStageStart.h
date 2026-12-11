#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "VTGSubStageStart.generated.h"

class UArrowComponent;
class UBillboardComponent;
class UCapsuleComponent;

/**
 * Where Sa stands when the level is rebuilt at a sub-stage.
 *
 * Place one per sub-stage and pick its name. The capsule is where she stands, the arrow where she
 * and the camera face. Used when:
 *   - a save is loaded and its sub-stage matches (not on a combat checkpoint resume - that has its own
 *     respawn point)
 *   - Play is pressed with that sub-stage picked in the toolbar
 * Never on normal play: walking into the sub-stage does not move her.
 * Applied after the save restore and BEFORE the level manager's Hard Initiate, so the Hard Initiate
 * already sees her in place. Invisible and collision-free in game.
 */
UCLASS(meta = (DisplayName = "VTG Sub-Stage Start"))
class VERTIGO_API AVTGSubStageStart : public AActor
{
    GENERATED_BODY()

  public:
    AVTGSubStageStart();

    /** The sub-stage this is the start of. The list comes from the level managers' Hard Initiate switches. */
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Sub-Stage", meta = (GetOptions = "GetSubStageOptions"))
    FName SubStage;

    /** Off = ignored, as if it were not placed. Sa then stays where the save had her. */
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Sub-Stage")
    bool bEnabled = true;

    UFUNCTION()
    TArray<FString> GetSubStageOptions() const;

    /** The enabled start for SubStage in World, or null. */
    static AVTGSubStageStart* Find(const UWorld* World, FName SubStage);

    /** Put player 0's pawn at Target: capsule centre at its location, body and camera facing its yaw. */
    static bool PlacePlayer(UWorld* World, const FTransform& Target);

    /**
     * The Blueprint variable (array of names) that the smart actors - triggers, props, blocking volumes,
     * camera points, ISX collisions - carry: "Gone In Sub-Stages". When the level is rebuilt at one of
     * the listed sub-stages, the actor removes itself without the save recording it, so a one-shot
     * trigger from an earlier part of the level cannot fire a second time. Found by name because those
     * actors are plain Blueprints; -run=VTGSubStageScope asserts the name is still there.
     */
    static const FName GoneInSubStagesProperty;

    /** Removes (Destroy Actor (No Save)) every actor in World whose Gone In Sub-Stages lists SubStage.
        Returns how many. */
    static int32 RemoveActorsGoneIn(UWorld* World, FName SubStage);

#if WITH_EDITOR
    /** Filled by the editor module, which can read Blueprint graphs. */
    static TFunction<TArray<FString>(const UWorld*)> SubStageOptionsProvider;
#endif

  private:
#if WITH_EDITORONLY_DATA
    UPROPERTY()
    TObjectPtr<UCapsuleComponent> Capsule;
    UPROPERTY()
    TObjectPtr<UArrowComponent> Arrow;
    UPROPERTY()
    TObjectPtr<UBillboardComponent> Sprite;
#endif
};
