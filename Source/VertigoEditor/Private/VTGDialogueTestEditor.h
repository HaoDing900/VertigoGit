#pragma once
#include "CoreMinimal.h"

class UClass;

/**
 * "试玩对白": play one dialogue (or the BPLM event that starts it) without walking the level up to it.
 *
 * Two entries, one mechanism:
 *  - right-click a node in the dialogue editor  -> 从这句开始试玩
 *  - right-click a row in BPLM 对白清点          -> 试玩
 * The game is started if it is not running (with the toolbar's Stage / Sub pick), otherwise the test
 * runs in the game that is already playing.
 *
 * The request stays set, so pressing Play again repeats it - until the "试玩中" button next to Play is
 * clicked, another map is opened, or the editor is closed. It is never written to disk.
 */
namespace VTGDialogueTestEditor
{
/**
 * @param Event         None = begin the dialogue directly. Otherwise the parameterless BPLM event to call.
 * @param EventStartID  The StartFromID that event's own Begin Dialogue passes (redirected to StartFromID).
 * @param EntryID       What "Dialogue Started From ID" conditions should see: the entry the game would use.
 */
void Start(UClass* DialogueClass, FName StartFromID, FName Event, FName EventStartID, FName EntryID, const FString& Label);
void Clear();

void Startup();
void Shutdown();
}
