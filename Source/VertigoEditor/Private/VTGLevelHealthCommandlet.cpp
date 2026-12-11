#include "VTGLevelHealthCommandlet.h"
#include "VTGLevelHealth.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/Engine.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "K2Node_CallFunction.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_MacroInstance.h"
#include "K2Node_SwitchName.h"
#include "K2Node_VariableGet.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Save/VTGSaveCoordinator.h"
#include "VTGLevelManagerBase.h"
#include "VTGLevelStatics.h"
#include "VTGSubStageStart.h"

namespace LevelHealthCmd
{
using namespace VTGLevelHealth;

int32 Count(const TArray<FIssue>& Issues, ESeverity Severity)
{
    return Issues.FilterByPredicate([Severity](const FIssue& I) { return I.Severity == Severity; }).Num();
}

void Print(const TArray<FIssue>& Issues)
{
    for (const FIssue& I : Issues)
        UE_LOG(LogTemp, Display, TEXT("  %s %s"),
               I.Severity == ESeverity::Must ? TEXT("MUST  ") : I.Severity == ESeverity::Likely ? TEXT("LIKELY") : TEXT("LOOK  "),
               *I.Text);
}

template <typename TNode> TNode* Add(UEdGraph* Graph)
{
    auto* Node = NewObject<TNode>(Graph);
    Graph->AddNode(Node, false, false);
    Node->CreateNewGuid();
    Node->PostPlacedNewNode();
    return Node;
}

UK2Node_CallFunction* Call(UEdGraph* Graph, UClass* Owner, const TCHAR* Function)
{
    auto* Node = Add<UK2Node_CallFunction>(Graph);
    UFunction* F = Owner->FindFunctionByName(Function);
    check(F);
    Node->SetFromFunction(F);
    Node->AllocateDefaultPins();
    return Node;
}

void Link(UEdGraphNode* From, const TCHAR* Out, UEdGraphNode* To, const TCHAR* In)
{
    UEdGraphPin* A = From->FindPin(Out);
    UEdGraphPin* B = To->FindPin(In);
    check(A && B);
    check(GetDefault<UEdGraphSchema_K2>()->TryCreateConnection(A, B));
}

UK2Node_SwitchName* StageSwitch(UEdGraph* Graph, UEdGraphNode* After)
{
    auto* Switch = Add<UK2Node_SwitchName>(Graph);
    Switch->PinNames.Add(TEXT("L1.A"));
    Switch->AllocateDefaultPins();
    Link(Call(Graph, AVTGLevelManagerBase::StaticClass(), TEXT("GetSubStage")), TEXT("ReturnValue"), Switch, TEXT("Selection"));
    if (After) Link(After, TEXT("then"), Switch, TEXT("execute"));
    return Switch;
}

UK2Node_CallFunction* Checkpoint(UEdGraph* Graph, UEdGraphNode* After, const TCHAR* Function, const TCHAR* Name)
{
    auto* Node = Call(Graph, AVTGLevelManagerBase::StaticClass(), Function);
    Node->FindPin(FString(Function) == TEXT("StoryCheckpoint") ? TEXT("InSubStage") : TEXT("CheckpointId"))->DefaultValue = Name;
    Link(After, TEXT("then"), Node, TEXT("execute"));
    return Node;
}

UK2Node_MacroInstance* DoOnce(UEdGraph* Graph)
{
    auto* Std = LoadObject<UBlueprint>(nullptr, TEXT("/Engine/EditorBlueprintResources/StandardMacros.StandardMacros"));
    check(Std);
    UEdGraph* Macro = nullptr;
    for (UEdGraph* G : Std->MacroGraphs)
        if (G->GetFName() == FName(TEXT("DoOnce"))) Macro = G;
    check(Macro);
    auto* Node = NewObject<UK2Node_MacroInstance>(Graph);
    Node->SetMacroGraph(Macro);   // before anything asks the node for its pins
    Graph->AddNode(Node, false, false);
    Node->CreateNewGuid();
    Node->AllocateDefaultPins();
    return Node;
}

int32 SelfTest()
{
    UBlueprint* BP = FKismetEditorUtilities::CreateBlueprint(
        AVTGLevelManagerBase::StaticClass(), GetTransientPackage(), TEXT("BPLM_LevelHealthProbe"), BPTYPE_Normal,
        UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
    check(BP);
    UEdGraph* G = BP->UbergraphPages[0];
    FEdGraphPinType ActorType;
    ActorType.PinCategory = UEdGraphSchema_K2::PC_Object;
    ActorType.PinSubCategoryObject = AActor::StaticClass();
    for (const TCHAR* Var : {TEXT("Crate"), TEXT("Lamp"), TEXT("Mirror")})
        check(FBlueprintEditorUtils::AddMemberVariable(BP, Var, ActorType));
    auto Read = [&](const TCHAR* Var) {
        auto* Get = Add<UK2Node_VariableGet>(G);
        Get->VariableReference.SetSelfMember(Var);
        Get->AllocateDefaultPins();
        return Get;
    };
    auto RemoveNoSave = [&](UEdGraphNode* After, const TCHAR* Var) {
        auto* Node = Call(G, UVTGLevelStatics::StaticClass(), TEXT("DestroyActorNoSave"));
        Link(Read(Var), Var, Node, TEXT("Actor"));
        Link(After, TEXT("then"), Node, TEXT("execute"));
        return Node;
    };

    // ---- Hard Initiate: hides self (so hiding self elsewhere is "mirrored"), and three switches --
    auto* Hard = Add<UK2Node_CustomEvent>(G);
    Hard->CustomFunctionName = TEXT("HardInitiate");
    Hard->AllocateDefaultPins();
    auto* KillMirror = Call(G, AActor::StaticClass(), TEXT("K2_DestroyActor"));   // redoes the event's no-save destroy
    Link(Read(TEXT("Mirror")), TEXT("Mirror"), KillMirror, TEXT("self"));
    Link(Hard, TEXT("then"), KillMirror, TEXT("execute"));
    auto* Hide = Call(G, AActor::StaticClass(), TEXT("SetActorHiddenInGame"));
    Link(KillMirror, TEXT("then"), Hide, TEXT("execute"));
    auto* SubSwitch = StageSwitch(G, Hide);                          // no Default       -> Must
    // A switch on the BPLM's own Stage variable: red inside Hard Initiate, ignored elsewhere,
    // where "only in stage X" with an empty Default is the normal way to filter.
    FEdGraphPinType NameType;
    NameType.PinCategory = UEdGraphSchema_K2::PC_Name;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("Stage"), NameType));
    for (bool bInHard : {true, false})
    {
        auto* OnStage = Add<UK2Node_SwitchName>(G);
        if (bInHard) OnStage->PinNames.Add(TEXT("Day1"));
        OnStage->AllocateDefaultPins();
        Link(Read(TEXT("Stage")), TEXT("Stage"), OnStage, TEXT("Selection"));
        if (!bInHard) continue;
        Link(SubSwitch, TEXT("L1.A"), OnStage, TEXT("execute"));   // in Hard Initiate -> Must
        // Under the Day1 case: a handled sub-stage switch, so the stage tree files Day1.Hall under Day1.
        auto* Nested = Add<UK2Node_SwitchName>(G);
        Nested->PinNames.Add(TEXT("Day1.Hall"));
        Nested->AllocateDefaultPins();
        Link(Call(G, AVTGLevelManagerBase::StaticClass(), TEXT("GetSubStage")), TEXT("ReturnValue"), Nested, TEXT("Selection"));
        Link(OnStage, TEXT("Day1"), Nested, TEXT("execute"));
        Link(Nested, TEXT("Default"), Call(G, UKismetSystemLibrary::StaticClass(), TEXT("PrintString")), TEXT("execute"));
    }
    auto* Handled = StageSwitch(G, nullptr);                         // Default printed  -> fine
    Link(Handled, TEXT("Default"), Call(G, UKismetSystemLibrary::StaticClass(), TEXT("PrintString")), TEXT("execute"));
    StageSwitch(G, nullptr)->NodeComment = TEXT("VTG:OK checked by hand");   // suppressed
    auto* NotStage = Add<UK2Node_SwitchName>(G);                     // not about stage  -> fine
    NotStage->AllocateDefaultPins();

    // ---- an ordinary story event --------------------------------------------------------------
    auto* Door = Add<UK2Node_CustomEvent>(G);
    Door->CustomFunctionName = TEXT("OnDoorUnlocked");
    Door->AllocateDefaultPins();
    auto* HideAgain = Call(G, AActor::StaticClass(), TEXT("SetActorHiddenInGame"));    // mirrored -> fine
    Link(Door, TEXT("then"), HideAgain, TEXT("execute"));
    auto* Collide = Call(G, AActor::StaticClass(), TEXT("SetActorEnableCollision"));   // not mirrored -> Look
    Link(HideAgain, TEXT("then"), Collide, TEXT("execute"));
    auto* Destroy = Call(G, AActor::StaticClass(), TEXT("K2_DestroyActor"));          // -> Look, unless tagged
    Link(Collide, TEXT("then"), Destroy, TEXT("execute"));
    Link(Read(TEXT("Crate")), TEXT("Crate"), Destroy, TEXT("self"));
    UEdGraphNode* Tail = Destroy;
    Tail = Checkpoint(G, Tail, TEXT("StoryCheckpoint"), TEXT("L1.A"));                 // three uses -> 3x Must
    Tail = Checkpoint(G, Tail, TEXT("StoryCheckpoint"), TEXT("L1.A"));
    Tail = Checkpoint(G, Tail, TEXT("SaveFlagCheckpoint"), TEXT("L1.A"));
    Tail = Checkpoint(G, Tail, TEXT("StoryCheckpoint"), TEXT("L1.B"));                 // unique -> fine
    Tail = Checkpoint(G, Tail, TEXT("StoryCheckpoint"), TEXT(""));                     // empty -> Must
    Tail = RemoveNoSave(Tail, TEXT("Lamp"));     // Hard Initiate never removes it  -> Look
    Tail = RemoveNoSave(Tail, TEXT("Mirror"));   // Hard Initiate removes it        -> fine
    DoOnce(G);                                                                         // -> Likely
    DoOnce(G)->NodeComment = TEXT("vtg:ok - resets on load on purpose");               // suppressed

    // An orphan is never run, so it is never reported.
    Call(G, AActor::StaticClass(), TEXT("SetActorEnableCollision"));

    FCompilerResultsLog Results;
    FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
    check(Results.NumErrors == 0);

    TArray<FIssue> Issues = Check(BP);
    Print(Issues);
    check(Count(Issues, ESeverity::Must) == 6);
    check(Count(Issues, ESeverity::Likely) == 1);
    check(Count(Issues, ESeverity::Look) == 3);
    for (int32 i = 1; i < Issues.Num(); ++i) check(Issues[i - 1].Severity <= Issues[i].Severity);   // red first

    // ---- with the placed instance: a crate tagged VTGNoSaveDestroy is already handled ----------
    const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(false)
                          .CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("LevelHealthWorld"), nullptr, true,
                                        ERHIFeatureLevel::Num, &Init);
    check(World);
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    AActor* Instance = World->SpawnActor<AActor>(BP->GeneratedClass, FTransform::Identity, Spawn);
    AActor* Box = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Spawn);
    check(Instance && Box);
    auto* Property = FindFProperty<FObjectPropertyBase>(BP->GeneratedClass, TEXT("Crate"));
    check(Property);
    Property->SetObjectPropertyValue_InContainer(Instance, Box);
    check(Count(Check(BP, Instance), ESeverity::Look) == 3);         // untagged: still reported
    Box->Tags.Add(UVTGSaveCoordinator::NoSaveDestroyTag);
    check(Count(Check(BP, Instance), ESeverity::Look) == 2);         // tagged: collision + Lamp left

    // ---- the stage tree (what the toolbar offers) and the sub-stage start checks ---------------
    const FStageTree Tree = GatherStages(World);
    check(Tree.Stages == TArray<FName>({TEXT("Day1")}));
    check(Tree.SubStages.FindRef(TEXT("Day1")) == TArray<FName>({TEXT("Day1.Hall")}));
    check(Tree.SubStages.FindRef(NAME_None) == TArray<FName>({TEXT("L1.A")}));   // not under any stage case
    check(Count(CheckStarts(World), ESeverity::Look) == 2);          // neither sub-stage has a start
    auto PlaceStart = [&](FName Name) {
        auto* Start = World->SpawnActor<AVTGSubStageStart>(AVTGSubStageStart::StaticClass(), FTransform::Identity, Spawn);
        Start->SubStage = Name;
        return Start;
    };
    AVTGSubStageStart* HallA = PlaceStart(TEXT("Day1.Hall"));
    PlaceStart(TEXT("L1.A"));
    check(CheckStarts(World).IsEmpty());
    AVTGSubStageStart* HallB = PlaceStart(TEXT("Day1.Hall"));
    check(Count(CheckStarts(World), ESeverity::Must) == 2);          // duplicate: both flagged red
    HallB->bEnabled = false;                                         // switched off = as if not placed
    check(CheckStarts(World).IsEmpty());
    check(AVTGSubStageStart::Find(World, TEXT("Day1.Hall")) == HallA);
    HallA->bEnabled = false;
    check(!AVTGSubStageStart::Find(World, TEXT("Day1.Hall")));
    check(Count(CheckStarts(World), ESeverity::Look) == 1);          // Day1.Hall lost its start
    HallA->bEnabled = true;
    PlaceStart(TEXT("Renamed.Away"));                                // matches nothing -> Look
    PlaceStart(NAME_None);                                           // none picked     -> Look
    check(Count(CheckStarts(World), ESeverity::Look) == 2 && Count(CheckStarts(World), ESeverity::Must) == 0);
    // A smart actor's Gone In Sub-Stages: a known name is fine, a misspelt one is Look.
    UBlueprint* SmartBP = FKismetEditorUtilities::CreateBlueprint(AActor::StaticClass(), GetTransientPackage(), TEXT("BPA_GoneInHealthProbe"),
                                                                  BPTYPE_Normal, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
    FEdGraphPinType NameList;
    NameList.PinCategory = UEdGraphSchema_K2::PC_Name;
    NameList.ContainerType = EPinContainerType::Array;
    check(FBlueprintEditorUtils::AddMemberVariable(SmartBP, AVTGSubStageStart::GoneInSubStagesProperty, NameList));
    FKismetEditorUtilities::CompileBlueprint(SmartBP, EBlueprintCompileOptions::SkipGarbageCollection);
    AActor* Smart = World->SpawnActor<AActor>(SmartBP->GeneratedClass, FTransform::Identity, Spawn);
    *FindFProperty<FArrayProperty>(SmartBP->GeneratedClass, AVTGSubStageStart::GoneInSubStagesProperty)->ContainerPtrToValuePtr<TArray<FName>>(Smart) =
        {TEXT("Day1.Hall"), TEXT("Day1.Hal")};
    check(Count(CheckStarts(World), ESeverity::Look) == 3);
    World->DestroyWorld(false);

    UE_LOG(LogTemp, Display, TEXT("SUB-STAGE START TESTS PASSED: stage cases and the sub-stage cases nested under them are gathered, loose ones under None; a duplicate enabled start is Must on both; a disabled one is ignored by Find and the checks; a sub-stage without a start, a start matching nothing, a start with no name, and a misspelt Gone In Sub-Stages entry are Look."));
    UE_LOG(LogTemp, Display, TEXT("LEVEL HEALTH TESTS PASSED: a sub-stage switch without Default, a stage switch without Default inside Hard Initiate (but not one filtering an ordinary event), and a repeated or empty checkpoint name are Must; Do Once is Likely; a destroy or visual change in an event that Hard Initiate does not redo is Look, and a destroy of a VTGNoSaveDestroy actor is not; a Destroy Actor (No Save) in an event is Look unless Hard Initiate destroys the same actor; VTG:OK silences a node; orphans and non-stage switches are ignored; red sorts first."));
    return 0;
}

TArray<FString> Packages(const FString& Root)
{
    TArray<FString> Files, Out;
    IFileManager::Get().FindFilesRecursive(Files, *(FPaths::ProjectContentDir() / Root), TEXT("BPLM*.uasset"), true, false);
    for (const FString& File : Files)
    {
        FString Package;
        if (FPackageName::TryConvertFilenameToLongPackageName(File, Package)) Out.Add(Package);
    }
    Out.Sort();
    return Out;
}
}

UVTGLevelHealthCommandlet::UVTGLevelHealthCommandlet()
{
    IsClient = false; IsServer = false; IsEditor = true; LogToConsole = true;
}

int32 UVTGLevelHealthCommandlet::Main(const FString& Params)
{
    using namespace LevelHealthCmd;
    if (FParse::Param(*Params, TEXT("SelfTest"))) return SelfTest();

    FString Only, Map, Root = TEXT("LevelNSequence/In_Level");
    FParse::Value(*Params, TEXT("Only="), Only);
    FParse::Value(*Params, TEXT("Map="), Map);
    FParse::Value(*Params, TEXT("Root="), Root);
    int32 Totals[3] = {0, 0, 0};
    auto Report = [&](const FString& Name, const TArray<FIssue>& Issues)
    {
        UE_LOG(LogTemp, Display, TEXT("%s: must=%d likely=%d look=%d"), *Name, Count(Issues, ESeverity::Must),
               Count(Issues, ESeverity::Likely), Count(Issues, ESeverity::Look));
        Print(Issues);
        for (const FIssue& I : Issues) ++Totals[int32(I.Severity)];
    };

    if (!Map.IsEmpty())
    {
        auto* World = LoadObject<UWorld>(nullptr, *Map);
        if (!World || !World->PersistentLevel) { UE_LOG(LogTemp, Error, TEXT("no map %s"), *Map); return 1; }
        TSet<UBlueprint*> Done;
        for (AActor* Actor : World->PersistentLevel->Actors)
            if (auto* Manager = Cast<AVTGLevelManagerBase>(Actor))
                for (UClass* Class = Manager->GetClass(); Class && !Class->IsNative(); Class = Class->GetSuperClass())
                    if (auto* BP = Cast<UBlueprint>(Class->ClassGeneratedBy); BP && !Done.Contains(BP))
                    {
                        Done.Add(BP);
                        Report(FString::Printf(TEXT("%s (%s)"), *BP->GetName(), *Manager->GetActorNameOrLabel()), Check(BP, Manager));
                    }
        // What the toolbar dropdowns would offer, and the sub-stage start checks.
        const FStageTree Tree = GatherStages(World);
        for (const auto& Pair : Tree.SubStages)
        {
            TArray<FString> Names;
            for (FName Name : Pair.Value) Names.Add(Name.ToString());
            UE_LOG(LogTemp, Display, TEXT("STAGE TREE %s: %s"), *Pair.Key.ToString(), *FString::Join(Names, TEXT(", ")));
        }
        UE_LOG(LogTemp, Display, TEXT("STAGE TREE stages=%d subStages=%d"), Tree.Stages.Num(), Tree.AllSubStages().Num());
        Report(TEXT("Sub-stage starts"), CheckStarts(World));
    }
    else
    {
        for (const FString& Path : Packages(Root))
        {
            if (!Only.IsEmpty() && !Path.Contains(Only)) continue;
            auto* BP = LoadObject<UBlueprint>(nullptr, *Path);
            if (!BP || BP->GetOutermost()->GetName() != Path) continue;   // not a Blueprint, or a redirector
            if (!BP->GeneratedClass || !BP->GeneratedClass->IsChildOf(AVTGLevelManagerBase::StaticClass())) continue;
            Report(BP->GetName(), Check(BP));
        }
    }
    UE_LOG(LogTemp, Display, TEXT("\nLEVEL HEALTH must=%d likely=%d look=%d"), Totals[0], Totals[1], Totals[2]);
    return 0;
}
