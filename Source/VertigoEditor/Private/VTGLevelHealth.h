#pragma once
#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"

class UBlueprint;
class UEdGraphNode;
class AActor;
class UWorld;

/**
 * Level health check: the things in a BPLM that break saves/loads WITHOUT any compile error.
 * Runs automatically when Play starts (every BPLM in the PIE world), and on demand with the console
 * command VTG.LevelHealth. Results go to the Message Log page "VTG Level Health".
 *
 *   Must   (red)    certainly wrong: a stage switch with no Default, a repeated checkpoint name
 *   Likely (yellow) usually wrong: Do Once / Gate / FlipFlop - their state is not saved
 *   Look   (grey)   a guess: a destroy or a visual change in an event that Hard Initiate does not redo
 *
 * Any node whose comment contains "VTG:OK" is never reported - that is how a checked false alarm
 * stays quiet. Only Must puts a line on screen.
 */
namespace VTGLevelHealth
{
enum class ESeverity : uint8 { Must, Likely, Look };

struct FIssue
{
    ESeverity Severity = ESeverity::Look;
    FString Owner;
    FString Text;
    TWeakObjectPtr<UEdGraphNode> Node;
    TWeakObjectPtr<AActor> Actor;   // for issues about a placed actor rather than a graph node
};

/** Instance is optional: with it, actor variables resolve to the placed actor (its tags, its label). */
TArray<FIssue> Check(UBlueprint* Blueprint, const AActor* Instance = nullptr);

/**
 * The stages and sub-stages the level managers in World actually handle, read from their Hard
 * Initiate: the cases of the stage switch, and under each the cases of the sub-stage switch nested in
 * it. SubStages[NAME_None] holds sub-stage cases not under any stage case.
 */
struct FStageTree
{
    TArray<FName> Stages;
    TMap<FName, TArray<FName>> SubStages;
    TArray<FName> AllSubStages() const;
};
FStageTree GatherStages(const UWorld* World);

/** VTG Sub-Stage Start problems in World: duplicates (Must), a sub-stage with none or a start
    matching nothing (Look). */
TArray<FIssue> CheckStarts(const UWorld* World);

/** Every level manager in World, reported to the Message Log. Returns the number of Must issues. */
int32 CheckWorld(UWorld* World, bool bOnScreen);

void Startup();
void Shutdown();
}
