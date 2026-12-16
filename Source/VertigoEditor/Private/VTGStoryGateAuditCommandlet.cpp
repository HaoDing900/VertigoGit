#include "VTGStoryGateAuditCommandlet.h"
#include "VTGDialogueRefs.h"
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
#include "K2Node_VariableSet.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "NarrativeEvent.h"
#include "NarrativeNodeBase.h"
#include "NarrativeCondition.h"
#include "Dialogue.h"
#include "DialogueBlueprint.h"
#include "DialogueSM.h"
#include "Story/VTGStoryChecklist.h"
#include "Story/VTGFreemoveDialogue.h"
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

/** Every node the exec wires can reach from Start, Start included. */
TArray<UEdGraphNode*> ExecDownstream(UEdGraphNode* Start)
{
    TArray<UEdGraphNode*> Order{Start};
    for (int32 I = 0; I < Order.Num(); ++I)
        for (UEdGraphPin* Pin : Order[I]->Pins)
            if (Pin->Direction == EGPD_Output && Pin->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec)
                for (UEdGraphPin* Linked : Pin->LinkedTo) Order.AddUnique(Linked->GetOwningNode());
    return Order;
}

UEdGraph* GraphWithEvent(UBlueprint* Blueprint, const TCHAR* Event)
{
    for (UEdGraph* Page : Blueprint->UbergraphPages)
        if (Page && FindEventNode(Page, Event)) return Page;
    return nullptr;
}

UK2Node_VariableSet* SetSelfBool(UEdGraph* Graph, const TCHAR* Name, bool bValue, int32 X, int32 Y)
{
    auto* Node = Place<UK2Node_VariableSet>(Graph, X, Y);
    Node->VariableReference.SetSelfMember(FName(Name));
    Node->AllocateDefaultPins();
    PinOf(Node, Name)->DefaultValue = bValue ? TEXT("true") : TEXT("false");
    return Node;
}

/** Splice an exec node in front of an input pin, keeping everything that used to arrive there. */
void InsertBefore(UEdGraphPin* TargetIn, UEdGraphNode* NewNode)
{
    const TArray<UEdGraphPin*> Sources = TargetIn->LinkedTo;
    check(!Sources.IsEmpty());
    TargetIn->BreakAllPinLinks();
    for (UEdGraphPin* Source : Sources) Connect(Source, PinOf(NewNode, TEXT("execute")));
    Connect(PinOf(NewNode, TEXT("then")), TargetIn);
}

void Note(UEdGraphNode* Node, const TCHAR* Text)
{
    Node->NodeComment = Text;
    Node->bCommentBubbleVisible = true;
}

const TCHAR* MarketBPLM = TEXT("/Game/LevelNSequence/In_Level/L4BlackMarket/BPLM_BlackMarket");
const TCHAR* BaseBPLM = TEXT("/Game/LevelNSequence/BPLM");

/**
 * L4_FinalConclusion is fired by a fixed 10 s delay after the last main conversation and started its
 * dialogue at priority 0 no matter what the player was doing by then - cutting straight into whatever
 * interest-point conversation they had opened in the meantime. Make it wait for that conversation to
 * end, and close the "only once" gate, which was being set to false.
 */
int32 FixFinalConclusion()
{
    auto* Blueprint = LoadObject<UBlueprint>(nullptr, MarketBPLM);
    check(Blueprint);
    UEdGraph* Graph = GraphWithEvent(Blueprint, TEXT("L4_FinalConclusion"));
    check(Graph);
    UK2Node_Event* Entry = FindEventNode(Graph, TEXT("L4_FinalConclusion"));

    UEdGraphPin* Then = PinOf(Entry, TEXT("then"));
    check(Then->LinkedTo.Num() == 1);
    auto* Once = Cast<UK2Node_IfThenElse>(Then->LinkedTo[0]->GetOwningNode());
    check(Once && Describe(PinOf(Once, TEXT("Condition"))).Contains(TEXT("L4_HaveTriggeredLeaveSuggest")));
    UEdGraphPin* NotYet = PinOf(Once, TEXT("else"));
    check(NotYet->LinkedTo.Num() == 1);
    auto* AllDone = Cast<UK2Node_IfThenElse>(NotYet->LinkedTo[0]->GetOwningNode());
    check(AllDone && Describe(PinOf(AllDone, TEXT("Condition")), 2).Contains(TEXT("L4_MainDlg1Done")));
    UEdGraphPin* Go = PinOf(AllDone, TEXT("then"));
    check(Go->LinkedTo.Num() == 1);

    UK2Node_VariableSet* Mark = nullptr;
    bool bHasGate = false;
    for (UEdGraphNode* Node : ExecDownstream(AllDone))
    {
        if (auto* Set = Cast<UK2Node_VariableSet>(Node);
            Set && Set->GetVarName() == FName("L4_HaveTriggeredLeaveSuggest"))
            Mark = Set;
        if (auto* Call = Cast<UK2Node_CallFunction>(Node);
            Call && Call->FunctionReference.GetMemberName() == FName("DeferEncounterUntilDialogueEnds"))
            bHasGate = true;
    }
    check(Mark);
    UEdGraphPin* MarkValue = PinOf(Mark, TEXT("L4_HaveTriggeredLeaveSuggest"));
    check(MarkValue->LinkedTo.IsEmpty());
    const bool bMarkRight = MarkValue->DefaultValue == TEXT("true");
    UE_LOG(LogTemp, Display, TEXT("  dialogue gate present=%d, once-flag set to %s"), bHasGate, *MarkValue->DefaultValue);
    if (bHasGate && bMarkRight)
    {
        UE_LOG(LogTemp, Display, TEXT("  already fixed - nothing to do"));
        return 0;
    }

    Backup(Blueprint);
    MarkValue->DefaultValue = TEXT("true");

    if (!bHasGate)
    {
        // Borrow the Narrative reference the Begin Dialogue below already uses, rather than guessing
        // where that variable is declared.
        UEdGraphPin* NarrativeOut = nullptr;
        for (UEdGraphNode* Node : ExecDownstream(AllDone))
            if (auto* Call = Cast<UK2Node_CallFunction>(Node);
                Call && Call->FunctionReference.GetMemberName() == FName("BeginDialogue"))
            {
                UEdGraphPin* Self = PinOf(Call, TEXT("self"));
                check(Self->LinkedTo.Num() == 1);
                NarrativeOut = Self->LinkedTo[0];
            }
        check(NarrativeOut);

        UFunction* Defer = Blueprint->ParentClass->FindFunctionByName(TEXT("DeferEncounterUntilDialogueEnds"));
        check(Defer);
        UEdGraphPin* OldTarget = Go->LinkedTo[0];
        const int32 X = AllDone->NodePosX, Y = AllDone->NodePosY - 260;
        auto* Wait = Place<UK2Node_CallFunction>(Graph, X + 120, Y);
        Wait->SetFromFunction(Defer);
        Wait->AllocateDefaultPins();
        PinOf(Wait, TEXT("ResumeEvent"))->DefaultValue = TEXT("L4_FinalConclusion");
        Note(Wait, TEXT("[2026-12-13] Wait for the current dialogue to end, then run L4_FinalConclusion again.\n"
                        "Cutting into a dialogue that holds a camera lock left the camera stuck."));
        auto* Busy = Place<UK2Node_IfThenElse>(Graph, X + 520, Y);
        Busy->AllocateDefaultPins();

        Go->BreakLinkTo(OldTarget);
        Connect(Go, PinOf(Wait, TEXT("execute")));
        Connect(NarrativeOut, PinOf(Wait, TEXT("Narrative")));
        Connect(PinOf(Wait, TEXT("then")), PinOf(Busy, TEXT("execute")));
        Connect(PinOf(Wait, TEXT("ReturnValue")), PinOf(Busy, TEXT("Condition")));
        Connect(PinOf(Busy, TEXT("else")), OldTarget);
    }
    return CompileAndSave(Blueprint) ? 1 : -1;
}

/**
 * ReleaseCameraLock hands the view back at once but only clears bCameraLocked 0.2 s later. A lock taken
 * inside that window (one dialogue replacing another) saw "already locked", only moved the view, and
 * then had its bookkeeping wiped by the first release's tail - so its own release did nothing and the
 * camera stayed on the shot for good.
 *
 * bCameraReleasePending marks the tail as still wanted; a re-lock clears it, which cancels the tail and
 * leaves the lock (and the input lock it already holds) intact for the next release.
 */
int32 FixCameraRelock()
{
    auto* Blueprint = LoadObject<UBlueprint>(nullptr, BaseBPLM);
    check(Blueprint);
    const TCHAR* Pending = TEXT("bCameraReleasePending");
    if (FBlueprintEditorUtils::FindMemberVariableGuidByName(Blueprint, FName(Pending)).IsValid())
    {
        UE_LOG(LogTemp, Display, TEXT("  %s already exists - nothing to do"), Pending);
        return 0;
    }
    UEdGraph* Graph = GraphWithEvent(Blueprint, TEXT("ReleaseCameraLock"));
    check(Graph && FindEventNode(Graph, TEXT("LockCameraPoint")));

    // Find everything first, so a graph that no longer has this shape is refused before it is touched.
    TArray<UK2Node_CallFunction*> Delays;
    for (UEdGraphNode* Node : ExecDownstream(FindEventNode(Graph, TEXT("ReleaseCameraLock"))))
        if (auto* Call = Cast<UK2Node_CallFunction>(Node);
            Call && Call->FunctionReference.GetMemberName() == FName("Delay"))
            Delays.Add(Call);
    UE_LOG(LogTemp, Display, TEXT("  ReleaseCameraLock reaches %d Delay node(s)"), Delays.Num());
    check(Delays.Num() == 1);
    UK2Node_CallFunction* Tail = Delays[0];
    UEdGraphPin* TailIn = PinOf(Tail, TEXT("execute"));
    UEdGraphPin* TailOut = PinOf(Tail, TEXT("then"));
    check(TailOut->LinkedTo.Num() == 1);

    UK2Node_IfThenElse* Locked = nullptr;
    for (UEdGraphNode* Node : ExecDownstream(FindEventNode(Graph, TEXT("LockCameraPoint"))))
        if (auto* Branch = Cast<UK2Node_IfThenElse>(Node);
            Branch && !Locked && Describe(PinOf(Branch, TEXT("Condition"))).Contains(TEXT("bCameraLocked")))
            Locked = Branch;
    check(Locked);
    UEdGraphPin* Relock = PinOf(Locked, TEXT("then"));
    check(Relock->LinkedTo.Num() == 1);

    Backup(Blueprint);
    FEdGraphPinType Bool;
    Bool.PinCategory = UEdGraphSchema_K2::PC_Boolean;
    check(FBlueprintEditorUtils::AddMemberVariable(Blueprint, FName(Pending), Bool, TEXT("false")));
    FBlueprintEditorUtils::SetBlueprintVariableCategory(Blueprint, FName(Pending), nullptr,
                                                        FText::FromString(TEXT("CameraLock")));

    // Release: mark the tail as wanted before the delay...
    auto* Arm = SetSelfBool(Graph, Pending, true, Tail->NodePosX - 260, Tail->NodePosY - 170);
    Note(Arm, TEXT("[2026-12-13] The 0.2 s tail below is still wanted"));
    InsertBefore(TailIn, Arm);

    // ...and only finish it if no lock was taken in the meantime.
    UEdGraphPin* OldTail = TailOut->LinkedTo[0];
    auto* Still = Place<UK2Node_IfThenElse>(Graph, Tail->NodePosX + 260, Tail->NodePosY - 170);
    Still->AllocateDefaultPins();
    Note(Still, TEXT("[2026-12-13] A lock taken during the 0.2 s cancels this release\n"
                     "(False = leave bCameraLocked alone, the new shot still owns the camera)"));
    auto* Read = GetSelfVar(Graph, Blueprint, Pending, Tail->NodePosX + 60, Tail->NodePosY - 60);
    auto* Disarm = SetSelfBool(Graph, Pending, false, Tail->NodePosX + 520, Tail->NodePosY - 170);
    TailOut->BreakLinkTo(OldTail);
    Connect(TailOut, PinOf(Still, TEXT("execute")));
    Connect(PinOf(Read, Pending), PinOf(Still, TEXT("Condition")));
    Connect(PinOf(Still, TEXT("then")), PinOf(Disarm, TEXT("execute")));
    Connect(PinOf(Disarm, TEXT("then")), OldTail);

    // Lock while "already locked": this shot now owns the camera, so drop any release still in flight.
    auto* Cancel = SetSelfBool(Graph, Pending, false, Locked->NodePosX + 220, Locked->NodePosY - 170);
    Note(Cancel, TEXT("[2026-12-13] Re-lock: cancel a release that is still in its 0.2 s tail"));
    InsertBefore(Relock->LinkedTo[0], Cancel);

    return CompileAndSave(Blueprint) ? 1 : -1;
}

/** Add a VTG Check Story Item event to one dialogue node. Returns true if the asset changed. */
bool TickOnNode(UDialogueBlueprint* Blueprint, const TCHAR* NodeSuffix, const TCHAR* Item)
{
    UDialogueNode* Node = nullptr;
    for (UDialogueNode* Candidate : Blueprint->DialogueTemplate->GetNodes())
        if (Candidate && Candidate->GetID().ToString().EndsWith(NodeSuffix)) { check(!Node); Node = Candidate; }
    checkf(Node, TEXT("%s has no node ending in %s"), *Blueprint->GetName(), NodeSuffix);
    for (UNarrativeEvent* Existing : Node->Events)
        if (auto* Tick = Cast<UVTGCheckStoryItemEvent>(Existing); Tick && Tick->ItemId == FName(Item))
        {
            UE_LOG(LogTemp, Display, TEXT("  %s already ticks %s"), *Node->GetName(), Item);
            return false;
        }
    Backup(Blueprint);
    auto* Tick = NewObject<UVTGCheckStoryItemEvent>(Node, NAME_None, RF_Transactional);
    Tick->ItemId = FName(Item);
    Tick->EventRuntime = EEventRuntime::Start;
    Node->Events.Add(Tick);
    UE_LOG(LogTemp, Display, TEXT("  %s now ticks %s"), *Node->GetName(), Item);
    return true;
}

/**
 * Move L4's "three conversations, then the conclusion" onto the story checklist: the three nodes that
 * used to raise L4_MainDlgNDone now also tick a checklist item, and the 10 s timer that started the
 * conclusion is disconnected - the VTG Story Checklist actor in BlackMarketStreet plays it instead, at
 * the end of the conversation that completes the set. The old bools are left alone: UndergroundLeave
 * still reads them, and they ride along in the level's own save.
 */
int32 InstallL4Checklist()
{
    const TCHAR* Folder = TEXT("/Game/Narrative/Dialogues/Levels/L4BlackMarket/");
    auto* Main = LoadObject<UDialogueBlueprint>(nullptr, *(FString(Folder) + TEXT("L4_BlackMarketInvestigation_Still_MainInvestigation")));
    auto* Street = LoadObject<UDialogueBlueprint>(nullptr, *(FString(Folder) + TEXT("L4_BlackMarketInvestigation_Still_InterestingItemsOntheStreet")));
    check(Main && Street);
    bool bMain = TickOnNode(Main, TEXT("_DialogueNode_NPC_202"), TEXT("L4.MainDlg1"));
    bMain |= TickOnNode(Main, TEXT("_DialogueNode_NPC_325"), TEXT("L4.MainDlg3"));
    const bool bStreet = TickOnNode(Street, TEXT("_DialogueNode_NPC_89"), TEXT("L4.MainDlg2"));
    if (bMain && !CompileAndSave(Main)) return -1;
    if (bStreet && !CompileAndSave(Street)) return -1;

    auto* Manager = LoadObject<UBlueprint>(nullptr, MarketBPLM);
    check(Manager);
    UEdGraph* Graph = GraphWithEvent(Manager, TEXT("ExamineIfAllL4MainDlgDone"));
    check(Graph);
    UK2Node_Event* Examine = FindEventNode(Graph, TEXT("ExamineIfAllL4MainDlgDone"));
    UEdGraphPin* Then = PinOf(Examine, TEXT("then"));
    if (Then->LinkedTo.IsEmpty())
    {
        UE_LOG(LogTemp, Display, TEXT("  ExamineIfAllL4MainDlgDone already leads nowhere"));
        return 0;
    }
    check(Then->LinkedTo.Num() == 1);
    auto* Timer = Cast<UK2Node_CallFunction>(Then->LinkedTo[0]->GetOwningNode());
    check(Timer && Timer->FunctionReference.GetMemberName() == FName("Delay"));
    Backup(Manager);
    Then->BreakAllPinLinks();
    Note(Examine, TEXT("[2026-12-13] Disconnected on purpose.\n"
                       "The conclusion is now started by the VTG Story Checklist actor in the level\n"
                       "(L4.MainInvestigation), at the end of the conversation that completes the set."));
    UE_LOG(LogTemp, Display, TEXT("  ExamineIfAllL4MainDlgDone disconnected from its 10 s Delay"));
    return CompileAndSave(Manager) ? 1 : -1;
}

void MoveLinks(UEdGraphPin* From, UEdGraphPin* To)
{
    const TArray<UEdGraphPin*> Links = From->LinkedTo;
    From->BreakAllPinLinks();
    for (UEdGraphPin* Other : Links) Connect(Other->Direction == EGPD_Output ? Other : To, Other->Direction == EGPD_Output ? To : Other);
}

/**
 * Swap every Begin Dialogue that plays a *Freemove* dialogue asset for Play Freemove Dialogue, keeping
 * the asset, the start node, the priority and all the wiring. Other Begin Dialogue nodes are listed
 * and left alone.
 */
int32 UseFreemoveNode(const FString& Package)
{
    auto* Blueprint = LoadObject<UBlueprint>(nullptr, *Package);
    check(Blueprint);
    UFunction* Play = UVTGFreemoveDialogueSubsystem::StaticClass()->FindFunctionByName(TEXT("PlayFreemoveDialogue"));
    check(Play);
    int32 Swapped = 0, Already = 0;
    for (UEdGraph* Graph : Blueprint->UbergraphPages)
    {
        TArray<UK2Node_CallFunction*> Calls;
        for (UEdGraphNode* Node : Graph->Nodes)
            if (auto* Call = Cast<UK2Node_CallFunction>(Node))
            {
                if (Call->FunctionReference.GetMemberName() == FName("BeginDialogue")) Calls.Add(Call);
                if (Call->FunctionReference.GetMemberName() == FName("PlayFreemoveDialogue")) ++Already;
            }
        for (UK2Node_CallFunction* Old : Calls)
        {
            UEdGraphPin* Asset = PinOf(Old, TEXT("Dialogue"));
            UEdGraphPin* Start = Old->FindPin(TEXT("PlayParams_StartFromID"));
            UEdGraphPin* Priority = Old->FindPin(TEXT("PlayParams_Priority"));
            const FString Path = GetPathNameSafe(Asset->DefaultObject);
            const bool bFreemove = Path.Contains(TEXT("Freemove"), ESearchCase::IgnoreCase);
            UE_LOG(LogTemp, Display, TEXT("  %s  %s  start=%s priority=%s"), bFreemove ? TEXT("SWAP") : TEXT("keep"), *Path,
                   Start ? *Start->DefaultValue : TEXT("?"), Priority ? *Priority->DefaultValue : TEXT("?"));
            if (!bFreemove) continue;
            // Only the plain shape is converted: asset and start node typed into the node itself.
            check(Start && Priority && Asset->LinkedTo.IsEmpty() && Start->LinkedTo.IsEmpty() && Priority->LinkedTo.IsEmpty());
            if (!Swapped) Backup(Blueprint);

            auto* New = Place<UK2Node_CallFunction>(Graph, Old->NodePosX, Old->NodePosY);
            New->SetFromFunction(Play);
            New->AllocateDefaultPins();
            PinOf(New, TEXT("Dialogue"))->DefaultObject = Asset->DefaultObject;
            PinOf(New, TEXT("StartFromID"))->DefaultValue = Start->DefaultValue;
            PinOf(New, TEXT("Priority"))->DefaultValue = Priority->DefaultValue;
            New->NodeComment = Old->NodeComment;
            New->bCommentBubbleVisible = Old->bCommentBubbleVisible;
            MoveLinks(PinOf(Old, TEXT("execute")), PinOf(New, TEXT("execute")));
            MoveLinks(PinOf(Old, TEXT("then")), PinOf(New, TEXT("then")));
            MoveLinks(PinOf(Old, TEXT("ReturnValue")), PinOf(New, TEXT("ReturnValue")));
            Old->BreakAllNodeLinks();
            Graph->RemoveNode(Old);
            ++Swapped;
        }
    }
    UE_LOG(LogTemp, Display, TEXT("  swapped %d, already on the freemove node %d"), Swapped, Already);
    if (!Swapped) return 0;
    return CompileAndSave(Blueprint) ? 1 : -1;
}

/** Freemove lines no longer cap the player's speed: every "Set Unused_NoRunning!SlowDownWalk = true" becomes false. */
int32 FreemoveNoSlowdown(const FString& Package)
{
    auto* Blueprint = LoadObject<UBlueprint>(nullptr, *Package);
    check(Blueprint);
    const TCHAR* Flag = TEXT("Unused_NoRunning!SlowDownWalk");
    int32 Changed = 0, Total = 0;
    TArray<UEdGraph*> Pages;
    Pages.Append(Blueprint->UbergraphPages);
    Pages.Append(Blueprint->FunctionGraphs);
    for (UEdGraph* Graph : Pages)
        for (UEdGraphNode* Node : Graph->Nodes)
            if (auto* Set = Cast<UK2Node_VariableSet>(Node); Set && Set->GetVarName() == FName(Flag))
            {
                UEdGraphPin* Value = PinOf(Set, Flag);
                ++Total;
                if (!Value->LinkedTo.IsEmpty() || Value->DefaultValue != TEXT("true")) continue;
                if (!Changed) Backup(Blueprint);
                Value->DefaultValue = TEXT("false");
                // Parked, not deleted: the marker is how to find the ones to tick again.
                Note(Set, TEXT("[2026-12-14] Slowdown parked: this was TRUE.\nTick it again to bring the walk-only pace back."));
                ++Changed;
            }
    UE_LOG(LogTemp, Display, TEXT("  %d Set %s node(s), %d switched from true to false"), Total, Flag, Changed);
    if (!Changed) return 0;
    return CompileAndSave(Blueprint) ? 1 : -1;
}

/** Read-only: every dialogue's Free Movement tick against the styles its own graph sets by hand. */
int32 StyleAudit(const FString& Root)
{
    auto& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
    Registry.SearchAllAssets(true);
    TArray<FAssetData> Assets;
    Registry.GetAssetsByPath(FName(*Root), Assets, true);
    const FName Style(TEXT("DialogueStyle Story or Action or Cine"));
    int32 Dialogues = 0, Odd = 0;
    for (const FAssetData& Asset : Assets)
    {
        if (Asset.AssetClassPath.GetAssetName() != TEXT("DialogueBlueprint")) continue;
        auto* Blueprint = Cast<UBlueprint>(Asset.GetAsset());
        const UDialogue* Defaults = Blueprint && Blueprint->GeneratedClass ? Cast<UDialogue>(Blueprint->GeneratedClass->GetDefaultObject()) : nullptr;
        if (!Defaults) continue;
        ++Dialogues;
        TMap<FString, int32> Sets;
        TArray<UEdGraph*> Pages;
        Pages.Append(Blueprint->UbergraphPages);
        Pages.Append(Blueprint->FunctionGraphs);
        for (UEdGraph* Graph : Pages)
            for (UEdGraphNode* Node : Graph->Nodes)
                if (auto* Set = Cast<UK2Node_VariableSet>(Node); Set && Set->GetVarName() == Style)
                    if (const UEdGraphPin* Value = Set->FindPin(Style))
                        ++Sets.FindOrAdd(Value->LinkedTo.IsEmpty() ? Value->DefaultValue : TEXT("(wired)"));
        const int32 Action = Sets.FindRef(TEXT("Action")), Story = Sets.FindRef(TEXT("Story")), Cine = Sets.FindRef(TEXT("Cine"));
        const TCHAR* Verdict = TEXT("ok");
        if (Defaults->bFreeMovement && Story > 0 && Action == 0) Verdict = TEXT("ODD: Free Movement ticked, but it only ever sets Story");
        else if (!Defaults->bFreeMovement && Action > 0) Verdict = TEXT("ODD: Free Movement NOT ticked, but it sets Action");
        if (Verdict[0] == 'O') ++Odd;
        UE_LOG(LogTemp, Display, TEXT("STYLE free=%d Action=%d Story=%d Cine=%d other=%d  %s  %s"), Defaults->bFreeMovement, Action, Story, Cine,
            Sets.FindRef(TEXT("(wired)")), *Asset.PackageName.ToString(), Verdict);
    }
    UE_LOG(LogTemp, Display, TEXT("STYLE %d dialogues under %s, %d odd"), Dialogues, *Root, Odd);
    return 0;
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
    // -Dialogue=<dialogue blueprint> [-From=<node ID>] [-Depth=N]: what each node says, waits for, fires and
    // is gated by, walking forward from one node. For "why does 试玩 stop / hang at this line".
    if (FParse::Value(*Params, TEXT("Dialogue="), Package))
    {
        auto* Asset = LoadObject<UDialogueBlueprint>(nullptr, *Package);
        const UDialogue* Template = Asset ? Asset->DialogueTemplate : nullptr;
        if (!Template)
        {
            UE_LOG(LogTemp, Error, TEXT("story gate: %s is not a dialogue"), *Package);
            return 2;
        }
        FString FromText;
        FParse::Value(*Params, TEXT("From="), FromText);
        int32 MaxDepth = 6;
        FParse::Value(*Params, TEXT("Depth="), MaxDepth);
        TArray<const UDialogueNode*> Queue;
        TArray<int32> Depth;
        if (FromText.IsEmpty()) Queue.Add(Template->RootDialogue);
        else
        {
            for (const UDialogueNode_NPC* Node : Template->NPCReplies)
                if (Node && Node->GetID() == FName(*FromText)) Queue.Add(Node);
            for (const UDialogueNode_Player* Node : Template->PlayerReplies)
                if (Node && Node->GetID() == FName(*FromText)) Queue.Add(Node);
        }
        Depth.Init(0, Queue.Num());
        UE_LOG(LogTemp, Display, TEXT("================ %s from %s ================"), *Package, FromText.IsEmpty() ? TEXT("(root)") : *FromText);
        for (int32 i = 0; i < Queue.Num() && i < 400; ++i)
        {
            const UDialogueNode* Node = Queue[i];
            if (!Node) continue;
            FString Extra;
            for (UNarrativeCondition* Condition : Node->Conditions)
                if (Condition) Extra += TEXT(" | IF ") + Condition->GetGraphDisplayText();
            for (const UNarrativeEvent* Event : Node->Events)
                if (Event) Extra += TEXT(" | EVENT ") + Event->GetClass()->GetName();
            if (Node->HasBoundNodeEvent())
                Extra += FString::Printf(TEXT(" | BOUND %s(%s)"), *Node->OnPlayNodeFuncName.ToString(), Node->bCallBoundEventOnFinish ? TEXT("finish") : TEXT("start"));
            FString Next;
            for (const UDialogueNode_NPC* Reply : Node->NPCReplies)
                if (Reply) Next += TEXT(" ") + Reply->GetID().ToString();
            for (const UDialogueNode_Player* Reply : Node->PlayerReplies)
                if (Reply) Next += TEXT(" [player]") + Reply->GetID().ToString();
            UE_LOG(LogTemp, Display, TEXT("  %*s%s %s \"%s\" dur=%s%s skippable=%d%s -> %s"), Depth[i] * 2, TEXT(""),
                   Node->IsA<UDialogueNode_Player>() ? TEXT("PLAYER") : TEXT("NPC"), *Node->GetID().ToString(),
                   *Node->Line.Text.ToString().Left(30).Replace(TEXT("\n"), TEXT(" ")),
                   *StaticEnum<ELineDuration>()->GetNameStringByValue(static_cast<int64>(Node->Line.Duration)),
                   Node->Line.Duration == ELineDuration::LD_AfterDuration ? *FString::Printf(TEXT("(%.1fs)"), Node->Line.DurationSecondsOverride) : TEXT(""),
                   Node->bIsSkippable, *Extra, Next.IsEmpty() ? TEXT("(end)") : *Next);
            if (Depth[i] >= MaxDepth) continue;
            auto Push = [&Queue, &Depth, i](const UDialogueNode* Reply) {
                if (Reply && !Queue.Contains(Reply))
                {
                    Queue.Add(Reply);
                    Depth.Add(Depth[i] + 1);
                }
            };
            for (const UDialogueNode_NPC* Reply : Node->NPCReplies) Push(Reply);
            for (const UDialogueNode_Player* Reply : Node->PlayerReplies) Push(Reply);
        }
        return 0;
    }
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
        if (FParse::Param(*Params, TEXT("Dialogues")))
        {
            // Same scan the "对白清点" window shows, for checking it without opening the editor.
            const auto Rows = VTGDialogueRefs::Collect(Blueprint);
            UE_LOG(LogTemp, Display, TEXT("  %d dialogue call(s):"), Rows.Num());
            int32 Testable = 0;
            for (const auto& Row : Rows)
            {
                // "试玩" can call these by name; a row with none can still be played directly.
                FString Events;
                for (FName Event : Row->Events) Events += (Events.IsEmpty() ? TEXT("") : TEXT(", ")) + Event.ToString();
                Testable += !Row->Events.IsEmpty();
                UE_LOG(LogTemp, Display, TEXT("    %s | %s | %s | %s%s | test via: %s"), *Row->DialogueName, *Row->ShortID, *Row->Event,
                       *Row->FirstLine.Left(40), Row->bBroken ? TEXT(" | BROKEN") : TEXT(""), Events.IsEmpty() ? TEXT("(direct only)") : *Events);
            }
            UE_LOG(LogTemp, Display, TEXT("  DIALOGUE TEST: %d of %d call(s) can be run through a BPLM event"), Testable, Rows.Num());
            return 0;
        }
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
    if (FParse::Param(*Params, TEXT("FixCameraRelock")))
    {
        UE_LOG(LogTemp, Display, TEXT("================ fix camera re-lock ================"));
        if (FixCameraRelock() < 0) return 4;
    }
    if (FParse::Param(*Params, TEXT("FixFinalConclusion")))
    {
        UE_LOG(LogTemp, Display, TEXT("================ fix L4 final conclusion ================"));
        if (FixFinalConclusion() < 0) return 5;
    }
    if (FParse::Param(*Params, TEXT("InstallL4Checklist")))
    {
        UE_LOG(LogTemp, Display, TEXT("================ install L4 story checklist ================"));
        if (InstallL4Checklist() < 0) return 6;
    }
    if (FParse::Value(*Params, TEXT("UseFreemoveNode="), Package))
    {
        UE_LOG(LogTemp, Display, TEXT("================ freemove node: %s ================"), *Package);
        if (UseFreemoveNode(Package) < 0) return 7;
    }
    if (FParse::Value(*Params, TEXT("FreemoveNoSlowdown="), Package))
    {
        UE_LOG(LogTemp, Display, TEXT("================ freemove no slowdown: %s ================"), *Package);
        if (FreemoveNoSlowdown(Package) < 0) return 8;
    }
    if (FParse::Value(*Params, TEXT("StyleAudit="), Package)) StyleAudit(Package);
    return 0;
}
