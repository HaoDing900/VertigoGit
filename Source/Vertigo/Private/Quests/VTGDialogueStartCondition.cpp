#include "Quests/VTGDialogueStartCondition.h"
#include "Dialogue.h"
#include "DialogueSM.h"
#include "UObject/UnrealType.h"
#include "VTGPIEStart.h"

bool UVTGDialogueStartCondition::CheckCondition_Implementation(APawn*, APlayerController*, UNarrativeComponent*)
{
    const UDialogueNode* Node = GetTypedOuter<UDialogueNode>();
    const UDialogue* Dialogue = Node ? Node->OwningDialogue : nullptr;
    // Narrative stores launch parameters as a reflected protected property.
    const FStructProperty* Property = FindFProperty<FStructProperty>(UDialogue::StaticClass(), TEXT("PlayParams"));
    if (!Dialogue || !Property || Property->Struct != FDialoguePlayParams::StaticStruct()) return false;
    FName StartedFrom = Property->ContainerPtrToValuePtr<FDialoguePlayParams>(Dialogue)->StartFromID;
#if WITH_EDITOR
    // "试玩对白" starts mid-way; answer with the entry the game would have used to get here.
    FVTGDialogueTest::Get().AliasEntry(Dialogue, StartedFrom);
#endif
    return StartedFrom == StartFromID;
}

FString UVTGDialogueStartCondition::GetGraphDisplayText_Implementation()
{
    return FString::Printf(TEXT("Dialogue %s from %s"), bNot ? TEXT("did not start") : TEXT("started"), *StartFromID.ToString());
}
