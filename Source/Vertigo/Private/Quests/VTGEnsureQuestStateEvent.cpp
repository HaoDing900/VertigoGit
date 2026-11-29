#include "Quests/VTGEnsureQuestStateEvent.h"
#include "Audio/VTGUIFeedbackLibrary.h"
#include "NarrativeComponent.h"
#include "Quest.h"
#include "QuestSM.h"
#include "QuestBlueprintGeneratedClass.h"
#include "QuestTask.h"
#include "UObject/UnrealType.h"

void UVTGEnsureQuestStateEvent::ExecuteEvent_Implementation(APawn*,APlayerController*,UNarrativeComponent* Component)
{
    if (Component) UVTGUIFeedbackLibrary::PlayQuestFeedback(Component);
    if(!Component || !Quest || StateID.IsNone())return;
    auto* QuestClass=Cast<UQuestBlueprintGeneratedClass>(Quest.Get());
    auto* Template=QuestClass?QuestClass->GetQuestTemplate():nullptr;
    FName Requested=StateID;
    if(Template && !Template->GetState(Requested) && StateID.ToString().IsNumeric())Requested=FName(*(TEXT("QuestState_")+StateID.ToString()));
    if(!Template || !Template->GetState(Requested)){UE_LOG(LogTemp,Error,TEXT("Ensure Quest State rejected invalid ID '%s' in %s. Valid States: %s"),*StateID.ToString(),*Quest->GetName(),*FString::Join(GetQuestStateOptions(),TEXT(", ")));return;}
    UQuest* Instance=Component->GetQuestInstance(Quest);
    auto LogState=[&](const TCHAR* Result){UE_LOG(LogTemp,Display,TEXT("Ensure Quest State: %s requested=%s current=%s completion=%d result=%s"),*Quest->GetName(),*StateID.ToString(),Instance && Instance->GetCurrentState()?*Instance->GetCurrentState()->GetID().ToString():TEXT("None"),Instance?int32(Instance->GetQuestCompletion()):-1,Result);};
    LogState(TEXT("requested"));
    if(!Instance){Instance=Component->BeginQuest(Quest,Requested);LogState(TEXT("began quest"));return;}
    UQuestState* Target=Instance->GetState(Requested);
    if(!Target){UE_LOG(LogTemp,Warning,TEXT("Ensure Quest State: missing STATE '%s' in %s"),*StateID.ToString(),*Quest->GetName());return;}
    if(Instance->GetCurrentState()==Target && !bForceRequestedState){LogState(TEXT("already at requested state"));return;}
    if(bForceRequestedState)
    {
        if(Instance->GetQuestCompletion()!=EQuestCompletion::QC_Started){Component->RestartQuest(Quest,Requested);Instance=Component->GetQuestInstance(Quest);LogState(TEXT("explicit restart at requested state"));return;}
        struct FArgs{UQuestState* NewState;};FArgs Args{Target};Instance->ProcessEvent(Instance->FindFunctionChecked(TEXT("EnterState")),&Args);LogState(TEXT("explicitly entered requested state"));
        if(Instance->GetCurrentState()!=Target)UE_LOG(LogTemp,Warning,TEXT("Requested state was entered, then its active tasks/events immediately advanced the quest. Check outgoing branch tasks, retroactive settings and state events."));
        return;
    }
    // Replaying a reminder can optionally preserve already completed/later progress.
    if(Instance->GetQuestCompletion()!=EQuestCompletion::QC_Started){LogState(TEXT("preserved completed quest"));return;}
    if(auto* P=FindFProperty<FArrayProperty>(Instance->GetClass(),TEXT("ReachedStates"))){FScriptArrayHelper Values(P,P->ContainerPtrToValuePtr<void>(Instance));auto* Item=CastFieldChecked<FObjectPropertyBase>(P->Inner);for(int I=0;I<Values.Num();++I)if(Item->GetObjectPropertyValue(Values.GetRawPtr(I))==Target){LogState(TEXT("preserved already reached state"));return;}}
    struct FArgs{UQuestState* NewState;};FArgs Args{Target};Instance->ProcessEvent(Instance->FindFunctionChecked(TEXT("EnterState")),&Args);
    LogState(TEXT("entered requested state"));
}
TArray<FString> UVTGEnsureQuestStateEvent::GetQuestStateOptions() const
{
    TArray<FString> IDs;
    if(auto* Class=Cast<UQuestBlueprintGeneratedClass>(Quest.Get()))if(auto* Template=Class->GetQuestTemplate())
        for(auto* State:Template->GetStates())if(State)IDs.AddUnique(State->GetID().ToString());
    IDs.Sort();return IDs;
}
FString UVTGEnsureQuestStateEvent::GetGraphDisplayText_Implementation()
{
    FString Result=FString::Printf(TEXT("Quest %s / State ID %s [%s]"),*GetNameSafe(Quest.Get()),*StateID.ToString(),bForceRequestedState?TEXT("EXACT"):TEXT("preserve later progress"));
    if(auto* Class=Cast<UQuestBlueprintGeneratedClass>(Quest.Get()))if(auto* Template=Class->GetQuestTemplate())
    {
        FName ID=StateID;if(!Template->GetState(ID) && StateID.ToString().IsNumeric())ID=FName(*(TEXT("QuestState_")+StateID.ToString()));
        if(auto* State=Template->GetState(ID))for(auto* Branch:State->GetPresentationBranches())if(Branch)for(auto* Task:Branch->QuestTasks)if(Task && !Task->DescriptionOverride.IsEmpty())Result+=TEXT("\nDisplays: ")+Task->DescriptionOverride.ToString();
    }
    return Result;
}

