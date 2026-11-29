#include "VTGDialogueBindingCommandlet.h"
#include "Audio/VTGUIFeedbackLibrary.h"
#include "Engine/Blueprint.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"
#include "K2Node_AddDelegate.h"
#include "K2Node_CallFunction.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_Self.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "UObject/SavePackage.h"

bool VTGTestDialogueLateBinding();
UVTGDialogueBindingCommandlet::UVTGDialogueBindingCommandlet(){IsEditor=true;IsClient=false;IsServer=false;LogToConsole=true;}
int32 UVTGDialogueBindingCommandlet::Main(const FString& Params)
{
    if (Params.Contains(TEXT("Test"))) return VTGTestDialogueLateBinding() ? 0 : 10;
    auto* BP = LoadObject<UBlueprint>(nullptr,TEXT("/Game/Narrative/NarrativeUI/Widgets/BP_Narrative3Overlay.BP_Narrative3Overlay"));
    if (!BP) return 1;
    UEdGraph* Graph=nullptr;
    for (UEdGraph* G:BP->FunctionGraphs) if(G->GetFName()==TEXT("Bind To Component")) Graph=G;
    if (!Graph) return 2;
    UK2Node_CallFunction* Sync=nullptr;UK2Node_AddDelegate* Tail=nullptr;UK2Node_FunctionEntry* Entry=nullptr;
    for(UEdGraphNode* N:Graph->Nodes)
    {
        if(auto* Call=Cast<UK2Node_CallFunction>(N)) if(Call->FunctionReference.GetMemberName()==GET_FUNCTION_NAME_CHECKED(UVTGUIFeedbackLibrary,SynchronizeDialogueWidget)) Sync=Call;
        if(auto* Bind=Cast<UK2Node_AddDelegate>(N)) if(Bind->DelegateReference.GetMemberName()==TEXT("OnQuestBranchCompleted")) Tail=Bind;
        if(auto* E=Cast<UK2Node_FunctionEntry>(N)) Entry=E;
    }
    if(!Tail || !Entry)return 3;
    if(Params.Contains(TEXT("VerifyOnly")))
    {
        const bool Valid=Sync && Sync->FindPinChecked(TEXT("execute"))->LinkedTo.Contains(Tail->FindPinChecked(TEXT("then"))) &&
            Sync->FindPinChecked(TEXT("NarrativeComponent"))->LinkedTo.Contains(Entry->FindPinChecked(TEXT("Component")));
        UE_LOG(LogTemp,Display,TEXT("Dialogue binding synchronization verified=%d"),Valid);return Valid?0:4;
    }
    if(!Sync)
    {
        const FString File=FPackageName::LongPackageNameToFilename(BP->GetOutermost()->GetName(),FPackageName::GetAssetPackageExtension());
        const FString Backup=FPaths::ProjectDir()/TEXT("Scripts/ClinicCorridorDiagnosis/Backup/BP_Narrative3Overlay.uasset");
        IFileManager::Get().MakeDirectory(*FPaths::GetPath(Backup),true);
        if(!IFileManager::Get().FileExists(*Backup) && IFileManager::Get().Copy(*Backup,*File)!=COPY_OK)return 5;
        Sync=NewObject<UK2Node_CallFunction>(Graph,NAME_None,RF_Transactional);Graph->AddNode(Sync);Sync->CreateNewGuid();
        Sync->SetFromFunction(UVTGUIFeedbackLibrary::StaticClass()->FindFunctionByName(GET_FUNCTION_NAME_CHECKED(UVTGUIFeedbackLibrary,SynchronizeDialogueWidget)));Sync->AllocateDefaultPins();
        Sync->NodePosX=Tail->NodePosX+320;Sync->NodePosY=Tail->NodePosY;
        auto* Self=NewObject<UK2Node_Self>(Graph,NAME_None,RF_Transactional);Graph->AddNode(Self);Self->CreateNewGuid();Self->AllocateDefaultPins();
        Self->NodePosX=Sync->NodePosX;Self->NodePosY=Sync->NodePosY+160;
        const auto* Schema=GetDefault<UEdGraphSchema_K2>();auto* Out=Tail->FindPinChecked(TEXT("then"));auto Next=Out->LinkedTo;Out->BreakAllPinLinks();
        if(!Schema->TryCreateConnection(Out,Sync->FindPinChecked(TEXT("execute"))) ||
           !Schema->TryCreateConnection(Self->FindPinChecked(TEXT("self")),Sync->FindPinChecked(TEXT("Widget"))) ||
           !Schema->TryCreateConnection(Entry->FindPinChecked(TEXT("Component")),Sync->FindPinChecked(TEXT("NarrativeComponent"))))return 6;
        for(auto* P:Next)if(!Schema->TryCreateConnection(Sync->FindPinChecked(TEXT("then")),P))return 7;
        FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);FKismetEditorUtilities::CompileBlueprint(BP);
        if(BP->Status==BS_Error)return 8;
        FSavePackageArgs Save;Save.TopLevelFlags=RF_Public|RF_Standalone;Save.SaveFlags=SAVE_NoError;
        if(!UPackage::SavePackage(BP->GetOutermost(),BP,*File,Save))return 9;
    }
    UE_LOG(LogTemp,Display,TEXT("Dialogue binding synchronization applied"));return 0;
}
