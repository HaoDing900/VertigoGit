#include "VTGCombatLabCommandlet.h"

#include "Combat/VTGCombatStatics.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Engine.h"
#include "Engine/LevelScriptBlueprint.h"
#include "Engine/World.h"
#include "FileHelpers.h"
#include "GameFramework/Character.h"
#include "HAL/FileManager.h"
#include "K2Node_CallFunction.h"
#include "K2Node_Event.h"
#include "K2Node_ExecutionSequence.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"

namespace VTGCombatLab
{
const TCHAR* Map = TEXT("/Game/ThirdPerson/Maps/CombatLab/CombatLab1");

void Backup(UObject* Object)
{
    const FString File = FPackageName::LongPackageNameToFilename(Object->GetOutermost()->GetName(),
                                                                FPackageName::GetMapPackageExtension());
    const FString To = FPaths::ProjectDir() / TEXT("Scripts/CombatLab/Backup") / FPaths::GetCleanFilename(File);
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(To), true);
    if (IFileManager::Get().FileExists(*File) && !IFileManager::Get().FileExists(*To))
        check(IFileManager::Get().Copy(*To, *File) == COPY_OK);
}

void Dump(UEdGraph* Graph)
{
    UE_LOG(LogTemp, Display, TEXT("LAB graph %s (%d nodes)"), *Graph->GetName(), Graph->Nodes.Num());
    for (UEdGraphNode* Node : Graph->Nodes)
    {
        FString Links;
        for (UEdGraphPin* Pin : Node->Pins)
            for (UEdGraphPin* Other : Pin->LinkedTo)
                Links += FString::Printf(TEXT("%s->%s.%s "), *Pin->PinName.ToString(),
                                         *Other->GetOwningNode()->GetName(), *Other->PinName.ToString());
        UE_LOG(LogTemp, Display, TEXT("LAB   %s | %s | %s"), *Node->GetName(),
               *Node->GetNodeTitle(ENodeTitleType::ListView).ToString(), *Links);
    }
}

/** The end of whatever BeginPlay already does, so this appends instead of replacing. */
UEdGraphPin* TailOfBeginPlay(UEdGraph* Graph, UK2Node_Event*& OutEvent)
{
    for (UEdGraphNode* Node : Graph->Nodes)
    {
        auto* Event = Cast<UK2Node_Event>(Node);
        if (!Event || Event->EventReference.GetMemberName() != FName("ReceiveBeginPlay"))
            continue;
        OutEvent = Event;
        UEdGraphPin* Exec = Event->FindPin(UEdGraphSchema_K2::PN_Then);
        // Walk the chain to its end; an empty BeginPlay returns its own unconnected exec pin.
        while (Exec && Exec->LinkedTo.Num() > 0)
        {
            UEdGraphNode* Next = Exec->LinkedTo[0]->GetOwningNode();
            // A Sequence is the one branching node this can append to safely, and the Combat Lab's
            // BeginPlay is exactly that: a new output on the end runs after everything already there
            // and disturbs none of it.
            if (auto* Sequence = Cast<UK2Node_ExecutionSequence>(Next))
            {
                Sequence->Modify();
                Sequence->AddInputPin();
                return Sequence->Pins.Last();
            }
            UEdGraphPin* Further = Next->FindPin(UEdGraphSchema_K2::PN_Then);
            if (!Further)
                return nullptr; // Something else that branches: wire it by hand rather than guess.
            Exec = Further;
        }
        return Exec;
    }
    return nullptr;
}

int32 Run(bool bApply)
{
    UWorld* World = LoadObject<UWorld>(nullptr, Map);
    checkf(World, TEXT("missing %s"), Map);
    ULevelScriptBlueprint* Script = World->PersistentLevel->GetLevelScriptBlueprint(/*bDontCreate*/ false);
    check(Script);
    UEdGraph* Graph = Script->UbergraphPages.Num() ? Script->UbergraphPages[0] : nullptr;
    check(Graph);
    Dump(Graph);

    // Already wired? Then this is a no-op, however many times it runs.
    for (UEdGraphNode* Node : Graph->Nodes)
        if (auto* Call = Cast<UK2Node_CallFunction>(Node);
            Call && Call->FunctionReference.GetMemberName() == FName("EnsureCombatMode"))
        {
            UE_LOG(LogTemp, Display, TEXT("LAB %s already enters combat on BeginPlay"), *Script->GetName());
            return 0;
        }
    if (!bApply)
        return 0;

    UK2Node_Event* BeginPlay = nullptr;
    UEdGraphPin* Tail = TailOfBeginPlay(Graph, BeginPlay);
    if (!BeginPlay)
    {
        BeginPlay = NewObject<UK2Node_Event>(Graph);
        BeginPlay->EventReference.SetExternalMember(FName("ReceiveBeginPlay"), AActor::StaticClass());
        BeginPlay->bOverrideFunction = true;
        BeginPlay->NodePosX = -200;
        BeginPlay->NodePosY = 0;
        Graph->AddNode(BeginPlay, false, false);
        BeginPlay->CreateNewGuid();
        BeginPlay->PostPlacedNewNode();
        BeginPlay->AllocateDefaultPins();
        Tail = BeginPlay->FindPin(UEdGraphSchema_K2::PN_Then);
    }
    checkf(Tail, TEXT("BeginPlay already ends in something this pass will not append to - wire it by hand"));

    Backup(World);
    Script->Modify();
    Graph->Modify();

    auto Spawn = [&](UFunction* Function, int32 X, int32 Y)
    {
        auto* Node = NewObject<UK2Node_CallFunction>(Graph);
        Node->SetFromFunction(Function);
        Node->NodePosX = X;
        Node->NodePosY = Y;
        Graph->AddNode(Node, false, false);
        Node->CreateNewGuid();
        Node->PostPlacedNewNode();
        Node->AllocateDefaultPins();
        return Node;
    };
    UFunction* GetPlayer = UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetPlayerCharacter"));
    UFunction* Enter = UVTGCombatStatics::StaticClass()->FindFunctionByName(TEXT("EnsureCombatMode"));
    check(GetPlayer && Enter);
    UK2Node_CallFunction* Player = Spawn(GetPlayer, 0, 150);
    UK2Node_CallFunction* Combat = Spawn(Enter, 300, 0);

    const UEdGraphSchema_K2* Schema = GetDefault<UEdGraphSchema_K2>();
    verify(Schema->TryCreateConnection(Tail, Combat->FindPinChecked(UEdGraphSchema_K2::PN_Execute)));
    verify(Schema->TryCreateConnection(Player->FindPinChecked(UEdGraphSchema_K2::PN_ReturnValue),
                                       Combat->FindPinChecked(TEXT("Player"))));

    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Script);
    FCompilerResultsLog Results;
    FKismetEditorUtilities::CompileBlueprint(Script, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
    UE_LOG(LogTemp, Display, TEXT("LAB %s compile errors=%d warnings=%d"), *Script->GetName(), Results.NumErrors,
           Results.NumWarnings);
    if (Results.NumErrors || Script->Status == BS_Error)
        return 20;
    // A level Blueprint lives in the map package, so the map is what gets written.
    TArray<UPackage*> Packages{World->GetOutermost()};
    checkf(UEditorLoadingAndSavingUtils::SavePackages(Packages, false), TEXT("could not save %s"), Map);
    UE_LOG(LogTemp, Display, TEXT("LAB wired BeginPlay -> Get Player Character -> Ensure Combat Mode in %s"), Map);
    Dump(Graph);
    return 0;
}
} // namespace VTGCombatLab

UVTGCombatLabCommandlet::UVTGCombatLabCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UVTGCombatLabCommandlet::Main(const FString& Params)
{
    return VTGCombatLab::Run(FParse::Param(*Params, TEXT("Apply")));
}
