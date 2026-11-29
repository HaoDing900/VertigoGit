#include "VTGStoryGateAuditCommandlet.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphNode_Comment.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "GameFramework/Actor.h"
#include "HAL/FileManager.h"
#include "K2Node_CallFunction.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_Event.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_VariableGet.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "NarrativeEvent.h"
#include "NarrativeNodeBase.h"
#include "UObject/SavePackage.h"
#include "UObject/UObjectIterator.h"

/** Named rather than anonymous: these helpers share their shape with the other graph commandlets, and
    a named file-local namespace is the one thing that keeps two of them from ever becoming the same
    symbol if this module ever goes back to a unity build. */
namespace VTGStoryGate
{
FString Describe(UEdGraphPin* Pin, int32 Depth = 1)
{
    if (!Pin) return TEXT("?");
    if (Pin->LinkedTo.IsEmpty())
        return Pin->DefaultValue.IsEmpty() ? TEXT("-") : FString::Printf(TEXT("[%s]"), *Pin->DefaultValue);
    UEdGraphNode* Source = Pin->LinkedTo[0]->GetOwningNode();
    FString Title = Source->GetNodeTitle(ENodeTitleType::ListView).ToString().Replace(TEXT("\n"), TEXT(" "));
    if (Depth > 0)
        for (UEdGraphPin* Up : Source->Pins)
            if (Up->Direction == EGPD_Input && Up->PinType.PinCategory != UEdGraphSchema_K2::PC_Exec &&
                !Up->LinkedTo.IsEmpty())
                Title += TEXT(" ") + Describe(Up, Depth - 1);
    return FString::Printf(TEXT("<%s>"), *Title);
}

void WalkExec(UEdGraphNode* Node, int32 Depth, TSet<UEdGraphNode*>& Seen, const FString& Prefix)
{
    if (!Node || Depth > 28) return;
    FString Line = Node->GetNodeTitle(ENodeTitleType::ListView).ToString().Replace(TEXT("\n"), TEXT(" "));
    for (UEdGraphPin* P : Node->Pins)
        if (P->Direction == EGPD_Input && P->PinType.PinCategory != UEdGraphSchema_K2::PC_Exec)
            Line += FString::Printf(TEXT(" %s=%s"), *P->PinName.ToString(), *Describe(P));
    UE_LOG(LogTemp, Display, TEXT("%s%s"), *Prefix, *Line);
    if (Seen.Contains(Node)) { UE_LOG(LogTemp, Display, TEXT("%s  (already shown)"), *Prefix); return; }
    Seen.Add(Node);
    for (UEdGraphPin* Pin : Node->Pins)
    {
        if (Pin->Direction != EGPD_Output || Pin->PinType.PinCategory != UEdGraphSchema_K2::PC_Exec) continue;
        for (UEdGraphPin* Linked : Pin->LinkedTo)
        {
            const FString Branch = Pin->PinName == FName("then")
                                       ? Prefix + TEXT("  ")
                                       : FString::Printf(TEXT("%s  [%s] "), *Prefix, *Pin->PinName.ToString());
            WalkExec(Linked->GetOwningNode(), Depth + 1, Seen, Branch);
        }
    }
}

/** Every graph a Blueprint owns, not just the ubergraph: a call can hide in a function or a macro. */
void DumpGraphs(UBlueprint* Blueprint)
{
    TArray<UEdGraph*> Pages;
    Pages.Append(Blueprint->UbergraphPages);
    Pages.Append(Blueprint->FunctionGraphs);
    Pages.Append(Blueprint->MacroGraphs);
    for (UEdGraph* Page : Pages)
    {
        if (!Page) continue;
        UE_LOG(LogTemp, Display, TEXT("  --- graph %s (%d nodes) ---"), *Page->GetName(), Page->Nodes.Num());
        TSet<UEdGraphNode*> Seen;
        for (UEdGraphNode* Node : Page->Nodes)
            if (Node->IsA<UK2Node_Event>() || Node->IsA<UK2Node_FunctionEntry>())
                WalkExec(Node, 0, Seen, TEXT("    "));
    }
}

/** A Narrative event is an instanced UObject on the node, not a graph node - the exec walk is blind to
    it, and it is where a dialogue's call into a BPLM actually lives. */
void DumpNarrativeNodes(UBlueprint* Blueprint)
{
    TArray<UNarrativeNodeBase*> Nodes;
    for (TObjectIterator<UNarrativeNodeBase> It; It; ++It)
        if (It->GetOutermost() == Blueprint->GetOutermost()) Nodes.Add(*It);
    if (Nodes.IsEmpty()) return;
    UE_LOG(LogTemp, Display, TEXT("  --- %d narrative nodes in this package ---"), Nodes.Num());
    for (UNarrativeNodeBase* Node : Nodes)
    {
        if (Node->Events.IsEmpty()) continue;
        UE_LOG(LogTemp, Display, TEXT("    node %s (id=%s)"), *Node->GetName(), *Node->GetID().ToString());
        for (UNarrativeEvent* Event : Node->Events)
        {
            if (!Event) { UE_LOG(LogTemp, Display, TEXT("      event (null)")); continue; }
            FString Line;
            for (TFieldIterator<FProperty> It(Event->GetClass()); It; ++It)
            {
                FString Value;
                It->ExportText_InContainer(0, Value, Event, Event, Event, PPF_None);
                Line += FString::Printf(TEXT(" %s=%s"), *It->GetName(), *Value);
            }
            UE_LOG(LogTemp, Display, TEXT("      event %s%s"), *Event->GetClass()->GetName(), *Line);
        }
    }
}

/**
 * What a save would actually take off this Blueprint's instances.
 *
 * Opt-in twice over: the actor has to implement VTGSaveable at all, and then only properties carrying
 * the SaveGame flag are serialised. Both halves are invisible from the event graph - a variable's
 * SaveGame tick lives in the details panel - which is why "is this one riding along?" is worth being
 * able to ask without opening the editor.
 */
void DumpSaveGameVars(UBlueprint* Blueprint)
{
    UClass* Generated = Blueprint->GeneratedClass;
    if (!Generated) return;
    bool bSaveable = false;
    for (const FImplementedInterface& Interface : Generated->Interfaces)
        if (Interface.Class && Interface.Class->GetName().Contains(TEXT("VTGSaveable"))) bSaveable = true;
    for (UClass* C = Generated->GetSuperClass(); C && !bSaveable; C = C->GetSuperClass())
        for (const FImplementedInterface& Interface : C->Interfaces)
            if (Interface.Class && Interface.Class->GetName().Contains(TEXT("VTGSaveable"))) bSaveable = true;

    TArray<FString> Saved, Transient;
    int32 Total = 0;
    for (TFieldIterator<FProperty> It(Generated); It; ++It)
    {
        const FProperty* P = *It;
        const UClass* Owner = P->GetOwnerClass();
        if (!Owner || !Owner->HasAnyClassFlags(CLASS_CompiledFromBlueprint)) continue;
        ++Total;
        const FString Entry = FString::Printf(TEXT("%s(%s on %s)"), *P->GetName(), *P->GetCPPType(),
                                              *Owner->GetName());
        if (P->HasAnyPropertyFlags(CPF_SaveGame)) Saved.Add(Entry);
        else if (P->HasAnyPropertyFlags(CPF_Transient)) Transient.Add(Entry);
    }
    UE_LOG(LogTemp, Display, TEXT("  implements VTGSaveable: %s  (no = its own variables are never written to a save)"),
           bSaveable ? TEXT("YES") : TEXT("no"));
    UE_LOG(LogTemp, Display, TEXT("  %d blueprint properties, %d ticked SaveGame:"), Total, Saved.Num());
    for (const FString& Entry : Saved) UE_LOG(LogTemp, Display, TEXT("    SAVED    %s"), *Entry);
    for (const FString& Entry : Transient) UE_LOG(LogTemp, Display, TEXT("    transient %s"), *Entry);
}

UEdGraphPin* PinOf(UEdGraphNode* Node, const TCHAR* Name)
{
    if (UEdGraphPin* Found = Node->FindPin(Name)) return Found;
    FString Have;
    for (UEdGraphPin* P : Node->Pins) Have += P->PinName.ToString() + TEXT(" ");
    UE_LOG(LogTemp, Error, TEXT("story gate: no pin %s on %s; it has: %s"), Name, *Node->GetName(), *Have);
    checkNoEntry();
    return nullptr;
}

template <typename TNode> TNode* Place(UEdGraph* Graph, int32 X, int32 Y)
{
    auto* Node = NewObject<TNode>(Graph);
    Graph->AddNode(Node, false, false);
    Node->CreateNewGuid();
    Node->PostPlacedNewNode();
    Node->NodePosX = X;
    Node->NodePosY = Y;
    return Node;
}

void Connect(UEdGraphPin* From, UEdGraphPin* To)
{
    check(GetDefault<UEdGraphSchema_K2>()->TryCreateConnection(From, To));
}

UK2Node_VariableGet* GetSelfVar(UEdGraph* Graph, UBlueprint* Blueprint, const TCHAR* Name, int32 X, int32 Y)
{
    // A name that no longer exists compiles to a broken pin and a silently dead branch, so refuse early.
    check(FBlueprintEditorUtils::FindMemberVariableGuidByName(Blueprint, FName(Name)).IsValid());
    auto* Node = Place<UK2Node_VariableGet>(Graph, X, Y);
    Node->VariableReference.SetSelfMember(FName(Name));
    Node->AllocateDefaultPins();
    return Node;
}

UK2Node_Event* FindEventNode(UEdGraph* Graph, const TCHAR* Name)
{
    for (UEdGraphNode* Node : Graph->Nodes)
    {
        if (auto* Custom = Cast<UK2Node_CustomEvent>(Node); Custom && Custom->CustomFunctionName == FName(Name))
            return Custom;
        if (auto* Event = Cast<UK2Node_Event>(Node); Event && Event->EventReference.GetMemberName() == FName(Name))
            return Event;
    }
    return nullptr;
}

void Backup(UObject* Object)
{
    const FString File = FPackageName::LongPackageNameToFilename(Object->GetOutermost()->GetName(),
                                                                FPackageName::GetAssetPackageExtension());
    const FString To = FPaths::ProjectDir() / TEXT("Scripts/StoryGateAudit/Backup") / FPaths::GetCleanFilename(File);
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(To), true);
    if (!IFileManager::Get().FileExists(*To)) check(IFileManager::Get().Copy(*To, *File) == COPY_OK);
}

bool CompileAndSave(UBlueprint* Blueprint)
{
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FCompilerResultsLog Results;
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
    UE_LOG(LogTemp, Display, TEXT("  compile errors=%d warnings=%d"), Results.NumErrors, Results.NumWarnings);
    if (Results.NumErrors || Blueprint->Status == BS_Error)
    {
        UE_LOG(LogTemp, Error, TEXT("  compile FAILED - not saved"));
        return false;
    }
    UPackage* Package = Blueprint->GetOutermost();
    Package->FullyLoad();
    ResetLoaders(Package);
    Package->MarkPackageDirty();
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    Args.SaveFlags = SAVE_NoError;
    const FString File =
        FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
    if (!UPackage::SavePackage(Package, Blueprint, *File, Args))
    {
        UE_LOG(LogTemp, Error, TEXT("  save FAILED"));
        return false;
    }
    UE_LOG(LogTemp, Display, TEXT("  saved %s"), *File);
    return true;
}

const TCHAR* EntranceBPLM =
    TEXT("/Game/LevelNSequence/In_Level/L4BlackMarket/L4BlackMarketEntrance/BPLM_BlackMarketEntrance");

/**
 * The intro arrangement - projection in place, drone parked and hidden - is right for a fresh entry and
 * for a load from BEFORE the meet sequence. It is wrong for a load from after it: the sequence is what
 * reveals the drone, a load does not replay it, and the projection has been destroyed (and stays
 * destroyed, because the save records that), so the same chain also moves a null actor.
 *
 * Gate it on L4_MeetIPHASeqPlayed, the saved bool the sequence sets, and give the "already met" side an
 * explicit unhide plus the follow the final dialogue would have established.
 */
int32 FixEntranceDrone()
{
    auto* Blueprint = LoadObject<UBlueprint>(nullptr, EntranceBPLM);
    check(Blueprint);
    check(Blueprint->UbergraphPages.Num() == 1);
    UEdGraph* Graph = Blueprint->UbergraphPages[0];

    UK2Node_Event* Entry = FindEventNode(Graph, TEXT("L4EntranceCharacterLocationAtStart"));
    check(Entry);
    UEdGraphPin* Then = PinOf(Entry, TEXT("then"));
    check(Then->LinkedTo.Num() == 1);
    UEdGraphPin* OldTarget = Then->LinkedTo[0];

    auto* Branch = Cast<UK2Node_IfThenElse>(OldTarget->GetOwningNode());
    check(Branch);
    const FString Condition = Describe(PinOf(Branch, TEXT("Condition")));
    // Already done: the event leads to our gate rather than straight to the load branch.
    if (Condition.Contains(TEXT("L4_MeetIPHASeqPlayed")))
    {
        UE_LOG(LogTemp, Display, TEXT("  already gated on L4_MeetIPHASeqPlayed - nothing to do"));
        return 0;
    }
    // Refuse to "fix" a graph that is no longer the one this was written against.
    UE_LOG(LogTemp, Display, TEXT("  first branch after the event is on %s"), *Condition);
    check(Condition.Contains(TEXT("Did Enter from Load")));

    Backup(Blueprint);

    const int32 X = Entry->NodePosX, Y = Entry->NodePosY;
    auto* Played = GetSelfVar(Graph, Blueprint, TEXT("L4_MeetIPHASeqPlayed"), X + 170, Y + 170);
    auto* Gate = Place<UK2Node_IfThenElse>(Graph, X + 360, Y);
    Gate->AllocateDefaultPins();
    auto* Drone = GetSelfVar(Graph, Blueprint, TEXT("Philip Drone"), X + 540, Y - 150);
    UFunction* Unhide = AActor::StaticClass()->FindFunctionByName(TEXT("SetActorHiddenInGame"));
    check(Unhide);
    auto* Reveal = Place<UK2Node_CallFunction>(Graph, X + 740, Y - 250);
    Reveal->SetFromFunction(Unhide);
    Reveal->AllocateDefaultPins();
    PinOf(Reveal, TEXT("bNewHidden"))->DefaultValue = TEXT("false");
    UFunction* Follows = Blueprint->GeneratedClass->FindFunctionByName(TEXT("L4_PhilipFollows"));
    check(Follows);
    auto* Follow = Place<UK2Node_CallFunction>(Graph, X + 1010, Y - 250);
    Follow->SetFromFunction(Follows);
    Follow->AllocateDefaultPins();

    Then->BreakLinkTo(OldTarget);
    Connect(Then, PinOf(Gate, TEXT("execute")));
    Connect(PinOf(Played, TEXT("L4_MeetIPHASeqPlayed")), PinOf(Gate, TEXT("Condition")));
    Connect(PinOf(Gate, TEXT("else")), OldTarget);
    Connect(PinOf(Gate, TEXT("then")), PinOf(Reveal, TEXT("execute")));
    Connect(PinOf(Drone, TEXT("Philip Drone")), PinOf(Reveal, TEXT("self")));
    Connect(PinOf(Reveal, TEXT("then")), PinOf(Follow, TEXT("execute")));

    auto* Note = Place<UEdGraphNode_Comment>(Graph, X - 70, Y - 440);
    Note->NodeWidth = 1280;
    Note->NodeHeight = 800;
    Note->CommentColor = FLinearColor(1.f, .62f, .2f, .35f);
    Note->FontSize = 20;
    Note->NodeComment =
        TEXT("[2026-11-24] Load after the meet sequence must not lay out the intro again\n"
             "Did Enter from Load = true used to run Set Philip Drone location + Set Hidden = true anyway.\n"
             "The drone is revealed inside LS_L4_Entrance_MeetIPHAP and a load never replays a sequence,\n"
             "so Philip came back invisible; PhilipProjection is destroyed by then (the save records that),\n"
             "so moving it was a call on a null actor.\n\n"
             "Now it forks on L4_MeetIPHASeqPlayed first:\n"
             "  True  = already met -> only reveal the drone and restore the follow, never the intro poses\n"
             "  False = not met yet (fresh entry, or a save from before the sequence) -> the old chain");

    return CompileAndSave(Blueprint) ? 1 : -1;
}
} // namespace VTGStoryGate

UVTGStoryGateAuditCommandlet::UVTGStoryGateAuditCommandlet()
{
    IsClient = false; IsServer = false; IsEditor = true; LogToConsole = true;
}

int32 UVTGStoryGateAuditCommandlet::Main(const FString& Params)
{
    using namespace VTGStoryGate;
    FString Package;
    if (FParse::Value(*Params, TEXT("Graph="), Package))
    {
        auto* Blueprint = LoadObject<UBlueprint>(nullptr, *Package);
        if (!Blueprint)
        {
            UE_LOG(LogTemp, Error, TEXT("story gate: %s is not a Blueprint"), *Package);
            return 2;
        }
        UE_LOG(LogTemp, Display, TEXT("================ %s ================"), *Package);
        FString Vars;
        for (const FBPVariableDescription& Var : Blueprint->NewVariables)
            Vars += FString::Printf(TEXT("%s(%s) "), *Var.VarName.ToString(), *Var.VarType.PinCategory.ToString());
        UE_LOG(LogTemp, Display, TEXT("  vars: %s"), *Vars);
        DumpSaveGameVars(Blueprint);
        if (!FParse::Param(*Params, TEXT("VarsOnly")))
        {
            DumpNarrativeNodes(Blueprint);
            DumpGraphs(Blueprint);
        }
    }

    if (FParse::Param(*Params, TEXT("FixEntranceDrone")))
    {
        UE_LOG(LogTemp, Display, TEXT("================ fix entrance drone ================"));
        if (FixEntranceDrone() < 0) return 3;
    }
    return 0;
}
