#include "VTGAbilityWarnCommandlet.h"

#include "Combat/VTGAttackDirector.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "HAL/FileManager.h"
#include "K2Node_CallFunction.h"
#include "K2Node_Event.h"
#include "K2Node_ExecutionSequence.h"
#include "FileHelpers.h"
#include "K2Node_Self.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/UnrealType.h"

namespace VTGAbilityWarn
{
const TCHAR* BaseClass = TEXT("/Game/AI/BossAIToolkit/Blueprints/Abilities/BP_BossAbility_Base.BP_BossAbility_Base");

void Dump(UBlueprint* Blueprint)
{
    UE_LOG(LogTemp, Display, TEXT("WARN blueprint %s parent=%s"), *Blueprint->GetName(),
           *GetNameSafe(Blueprint->ParentClass));
    for (const FBPVariableDescription& Variable : Blueprint->NewVariables)
        UE_LOG(LogTemp, Display, TEXT("WARN   var %s : %s"), *Variable.VarName.ToString(),
               *Variable.VarType.PinCategory.ToString());
    if (UClass* Class = Blueprint->GeneratedClass)
        for (TFieldIterator<FProperty> It(Class); It; ++It)
            if (It->GetOwnerClass() == Class)
                UE_LOG(LogTemp, Display, TEXT("WARN   prop %s : %s"), *It->GetName(), *It->GetCPPType());

    TArray<UEdGraph*> Graphs;
    Blueprint->GetAllGraphs(Graphs);
    for (UEdGraph* Graph : Graphs)
    {
        UE_LOG(LogTemp, Display, TEXT("WARN graph %s (%d nodes)"), *Graph->GetName(), Graph->Nodes.Num());
        for (UEdGraphNode* Node : Graph->Nodes)
        {
            FString Links;
            for (UEdGraphPin* Pin : Node->Pins)
                if (Pin->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec && Pin->Direction == EGPD_Output)
                    for (UEdGraphPin* Other : Pin->LinkedTo)
                        Links += FString::Printf(TEXT("[%s]->%s "), *Pin->PinName.ToString(),
                                                 *Other->GetOwningNode()->GetName());
            UE_LOG(LogTemp, Display, TEXT("WARN   %s | %s | %s"), *Node->GetName(),
                   *Node->GetNodeTitle(ENodeTitleType::ListView).ToString(), *Links);
        }
    }
}

/** The toolkit keeps its one copy of the ability's own start here: BeginPlay on the base class. */
UEdGraph* EventGraph(UBlueprint* Blueprint)
{
    for (UEdGraph* Graph : Blueprint->UbergraphPages)
        if (Graph->GetName() == TEXT("EventGraph"))
            return Graph;
    return Blueprint->UbergraphPages.Num() ? Blueprint->UbergraphPages[0] : nullptr;
}

/**
 * Where the call goes: straight after the node that fills in BossRef, which is the first moment
 * the ability knows who is attacking. Earlier would warn about nobody; later would be inside the
 * hitbox loop and run once per tag.
 */
UK2Node_VariableSet* SetBossRef(UEdGraph* Graph)
{
    for (UEdGraphNode* Node : Graph->Nodes)
        if (auto* Set = Cast<UK2Node_VariableSet>(Node);
            Set && Set->VariableReference.GetMemberName() == FName("BossRef"))
            return Set;
    return nullptr;
}

void Backup(UObject* Object)
{
    const FString File = FPackageName::LongPackageNameToFilename(Object->GetOutermost()->GetName(),
                                                                FPackageName::GetAssetPackageExtension());
    const FString To = FPaths::ProjectDir() / TEXT("Scripts/AbilityWarn/Backup") / FPaths::GetCleanFilename(File);
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(To), true);
    if (IFileManager::Get().FileExists(*File) && !IFileManager::Get().FileExists(*To))
        check(IFileManager::Get().Copy(*To, *File) == COPY_OK);
}

int32 Run(bool bApply)
{
    UBlueprint* Blueprint = LoadObject<UBlueprint>(nullptr, BaseClass);
    checkf(Blueprint, TEXT("missing %s"), BaseClass);
    Dump(Blueprint);
    UEdGraph* Graph = EventGraph(Blueprint);
    check(Graph);

    // Already wired? Then this pass is a no-op, however many times it runs.
    for (UEdGraphNode* Node : Graph->Nodes)
        if (auto* Call = Cast<UK2Node_CallFunction>(Node);
            Call && Call->FunctionReference.GetMemberName() == FName("WarnWhileAlive"))
        {
            UE_LOG(LogTemp, Display, TEXT("WARN %s already raises the marker"), *Blueprint->GetName());
            return 0;
        }
    if (!bApply)
        return 0;

    UK2Node_VariableSet* Set = SetBossRef(Graph);
    checkf(Set, TEXT("BP_BossAbility_Base no longer sets BossRef on BeginPlay - re-read the graph"));
    UEdGraphPin* Then = Set->FindPin(UEdGraphSchema_K2::PN_Then);
    checkf(Then && Then->LinkedTo.Num() == 1, TEXT("Set BossRef does not continue into exactly one node"));
    UEdGraphPin* Rest = Then->LinkedTo[0];

    Backup(Blueprint);
    Blueprint->Modify();
    Graph->Modify();

    auto Place = [&](UEdGraphNode* Node, int32 X, int32 Y)
    {
        Node->NodePosX = Set->NodePosX + X;
        Node->NodePosY = Set->NodePosY + Y;
        Graph->AddNode(Node, false, false);
        Node->CreateNewGuid();
        Node->PostPlacedNewNode();
        Node->AllocateDefaultPins();
        return Node;
    };
    auto* Call = NewObject<UK2Node_CallFunction>(Graph);
    Call->SetFromFunction(UVTGAttackDirectorStatics::StaticClass()->FindFunctionByName(TEXT("WarnWhileAlive")));
    Place(Call, 0, 180);
    auto* Boss = NewObject<UK2Node_VariableGet>(Graph);
    Boss->VariableReference.SetSelfMember(FName("BossRef"));
    Place(Boss, -200, 260);
    // The ability actor itself is the thing whose life the warning follows: the toolkit destroys it
    // when the ability ends, so nothing has to say when the marker comes down.
    auto* Me = NewObject<UK2Node_Self>(Graph);
    Place(Me, -200, 330);

    const UEdGraphSchema_K2* Schema = GetDefault<UEdGraphSchema_K2>();
    check(Schema->TryCreateConnection(Boss->FindPinChecked(TEXT("BossRef")), Call->FindPinChecked(TEXT("Attacker"))));
    check(Schema->TryCreateConnection(Me->FindPinChecked(UEdGraphSchema_K2::PN_Self),
                                      Call->FindPinChecked(TEXT("WhileAlive"))));
    // Spliced in rather than appended: whatever BeginPlay already did still runs, just after this.
    Then->BreakAllPinLinks();
    check(Schema->TryCreateConnection(Then, Call->FindPinChecked(UEdGraphSchema_K2::PN_Execute)));
    check(Schema->TryCreateConnection(Call->FindPinChecked(UEdGraphSchema_K2::PN_Then), Rest));

    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FKismetEditorUtilities::CompileBlueprint(Blueprint);
    checkf(Blueprint->Status != BS_Error, TEXT("BP_BossAbility_Base no longer compiles"));
    TArray<UPackage*> Save{Blueprint->GetOutermost()};
    check(UEditorLoadingAndSavingUtils::SavePackages(Save, /*bOnlyDirty*/ false));
    UE_LOG(LogTemp, Display, TEXT("WARN wired Warn While Alive into %s"), *Blueprint->GetName());
    Dump(Blueprint);
    return 0;
}
} // namespace VTGAbilityWarn

UVTGAbilityWarnCommandlet::UVTGAbilityWarnCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UVTGAbilityWarnCommandlet::Main(const FString& Params)
{
    return VTGAbilityWarn::Run(Params.Contains(TEXT("-Apply")));
}
