#pragma once
#include "CoreMinimal.h"

class UBlueprint;
class UDialogueBlueprint;
class UEdGraphNode;

/**
 * "Which dialogues does this level manager start?" as a window.
 *
 * Lists every node in a BPLM (any Blueprint, really) that names a Narrative dialogue class - Begin
 * Dialogue, Play Freemove Dialogue, anything with a dialogue class pin - with the start node, its first
 * line and the event it sits in. Double-click opens the dialogue at that node; right-click has the rest.
 *
 * Open it from the "对白清点" button on a BPLM's Blueprint editor toolbar, or Window > BPLM 对白清点.
 */
namespace VTGDialogueRefs
{
struct FRow
{
    TWeakObjectPtr<UDialogueBlueprint> Dialogue;
    TWeakObjectPtr<UEdGraphNode> Node;
    FString DialogueName; // asset name, or the class name when the class is not a dialogue Blueprint
    FName StartID;        // None = from the dialogue's root
    FString ShortID;      // StartID without the "<asset>_" prefix
    FString FirstLine;    // "Speaker: text" of the first node that actually says something
    FString Event;        // event / function the call hangs off
    FString NodeTitle;
    TArray<FName> Events; // parameterless custom events / functions that lead here - what "试玩" can call
    bool bBroken = false; // the start ID is not a node of that dialogue any more
};

/** Read-only scan of the Blueprint as it is in memory (so unsaved edits count). */
TArray<TSharedPtr<FRow>> Collect(UBlueprint* Blueprint);

void Startup();
void Shutdown();
}
