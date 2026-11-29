#include "Audio/VTGUIFeedbackLibrary.h"
#include "Blueprint/UserWidget.h"
#include "Dialogue.h"
#include "DialogueSM.h"
#include "NarrativeComponent.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"

void UVTGUIFeedbackLibrary::SynchronizeDialogueWidget(UUserWidget* Widget, UNarrativeComponent* NarrativeComponent)
{
    UDialogue* Dialogue = IsValid(NarrativeComponent) ? NarrativeComponent->GetCurrentDialogue() : nullptr;
    if (!IsValid(Widget) || !IsValid(Dialogue) || !Dialogue->IsInitialized() || Dialogue->IsWaitingForPlayerResponse()) return;
    UDialogueNode* Node = const_cast<UDialogueNode*>(Dialogue->GetPresentationNode());
    if (!IsValid(Node) || Node->IsRoutingNode()) return;

    const bool NPC = Node->IsA<UDialogueNode_NPC>();
    UFunction* Present = Widget->FindFunction(NPC ? TEXT("On NPC Dialogue Line Started") : TEXT("On Player Dialogue Line Started"));
    if (!Present) return;

    // These are the widget's presentation handlers, not Narrative's playback delegates.
    // Re-broadcasting a line-start event would duplicate history, audio and story callbacks.
    FStructOnScope Args(Present);
    auto SetObject = [&](FName Name, UObject* Value)
    {
        if (auto* Field = FindFProperty<FObjectPropertyBase>(Present, Name))
            Field->SetObjectPropertyValue_InContainer(Args.GetStructMemory(), Value);
    };
    SetObject(TEXT("Dialogue"), Dialogue);
    SetObject(TEXT("Node"), Node);
    auto CopyStruct = [&](FName Argument, FName Source)
    {
        auto* Dest = FindFProperty<FStructProperty>(Present, Argument);
        auto* Src = FindFProperty<FStructProperty>(UDialogue::StaticClass(), Source);
        if (Dest && Src && Dest->Struct == Src->Struct)
            Dest->CopyCompleteValue(Dest->ContainerPtrToValuePtr<void>(Args.GetStructMemory()), Src->ContainerPtrToValuePtr<void>(Dialogue));
    };
    CopyStruct(TEXT("DialogueLine"), TEXT("CurrentLine"));
    CopyStruct(TEXT("Speaker"), TEXT("CurrentSpeaker"));
    // Preserve an already selected presentation page when the HUD is recreated mid-line.
    if (auto* Line = FindFProperty<FStructProperty>(Present, TEXT("DialogueLine")))
        Line->ContainerPtrToValuePtr<FDialogueLine>(Args.GetStructMemory())->Text = Dialogue->GetPresentationPage();
    Widget->ProcessEvent(Present, Args.GetStructMemory());
}
