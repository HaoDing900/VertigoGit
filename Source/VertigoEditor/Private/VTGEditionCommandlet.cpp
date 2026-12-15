#include "VTGEditionCommandlet.h"
#include "Dialogue.h"
#include "DialogueBlueprint.h"
#include "DialogueSM.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "HAL/FileManager.h"
#include "K2Node_CallFunction.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_Event.h"
#include "K2Node_IfThenElse.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "NarrativeCondition.h"
#include "NarrativeEvent.h"
#include "Story/VTGEdition.h"
#include "Story/VTGFreemoveDialogue.h"
#include "UObject/SavePackage.h"

UVTGEditionCommandlet::UVTGEditionCommandlet()
{
    IsClient = false;
    IsEditor = true;
    IsServer = false;
    LogToConsole = true;
}

/** Named, not anonymous: see the note in VTGStoryGateAuditCommandlet.cpp about unity builds. */
namespace VTGEditionTool
{
const TCHAR* const SmartBlueprints[] = {
    TEXT("/Game/Blueprints/BPA_0SmartTrigger"),       TEXT("/Game/Blueprints/BPA_SmartProp"),
    TEXT("/Game/Blueprints/BPA_StageBlockingVolume"), TEXT("/Game/Blueprints/BP_0CameraLockPoint"),
    TEXT("/Game/Blueprints/BP_0ISXInteractiveCollision"),
};
const TCHAR* const MarketBPLM = TEXT("/Game/LevelNSequence/In_Level/L4BlackMarket/BPLM_BlackMarket");
const TCHAR* const AlleyDialogue =
    TEXT("/Game/Narrative/Dialogues/Levels/L4BlackMarket/L4_BlackMarketInvestigation_Still_InterestingItemsOntheStreet");
const FText Category = FText::FromString(TEXT("Demo"));
// BPLM_BlackMarket's variable holding the mural's interaction actor.
const FName MuralVariable(TEXT("L4_ISXColo_AlleyBowerbird_0"));
const TCHAR* const GoneTip = TEXT("勾上：Demo 里这个 actor 不存在（进图就删，不进存档）。正式版照常。\n用来关掉 Demo 不开放的互动、trigger、剧情点。");
const TCHAR* const OnlyTip = TEXT("勾上：只有 Demo 里有这个 actor，正式版进图就删（不进存档）。\n用来放 Demo 专用的挡路 volume。");
// Left on every node this tool adds, so they can be found (and told apart from hand-made ones) later.
const TCHAR* const Marker = TEXT("[VTG Edition]");

void Backup(UObject* Object)
{
    const FString File = FPackageName::LongPackageNameToFilename(Object->GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension());
    const FString To = FPaths::ProjectDir() / TEXT("Scripts/Edition/Backup") / FPaths::GetCleanFilename(File);
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(To), true);
    if (!IFileManager::Get().FileExists(*To)) check(IFileManager::Get().Copy(*To, *File) == COPY_OK);
}

bool CompileAndSave(UBlueprint* Blueprint)
{
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FCompilerResultsLog Results;
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
    if (Results.NumErrors || Blueprint->Status == BS_Error)
    {
        UE_LOG(LogTemp, Error, TEXT("  %s: compile FAILED - not saved"), *Blueprint->GetName());
        return false;
    }
    UPackage* Package = Blueprint->GetOutermost();
    Package->FullyLoad();
    ResetLoaders(Package);
    Package->MarkPackageDirty();
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    Args.SaveFlags = SAVE_NoError;
    const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
    const bool bSaved = UPackage::SavePackage(Package, Blueprint, *File, Args);
    UE_LOG(LogTemp, Display, TEXT("  %s %s"), bSaved ? TEXT("saved") : TEXT("save FAILED"), *File);
    return bSaved;
}

// ---------------------------------------------------------------- smart actors

bool HasBool(UBlueprint* BP, FName Name)
{
    for (const FBPVariableDescription& Var : BP->NewVariables)
        if (Var.VarName == Name)
            return Var.VarType.PinCategory == UEdGraphSchema_K2::PC_Boolean && !(Var.PropertyFlags & CPF_DisableEditOnInstance) &&
                   BP->GeneratedClass && FindFProperty<FBoolProperty>(BP->GeneratedClass, Name);
    return false;
}

void AddBool(UBlueprint* BP, FName Name, const TCHAR* Friendly, const TCHAR* Tooltip)
{
    bool bExists = false;
    for (const FBPVariableDescription& Var : BP->NewVariables) bExists |= Var.VarName == Name;
    if (!bExists)
    {
        FEdGraphPinType Type;
        Type.PinCategory = UEdGraphSchema_K2::PC_Boolean;
        check(FBlueprintEditorUtils::AddMemberVariable(BP, Name, Type, TEXT("false")));
    }
    FBlueprintEditorUtils::SetBlueprintOnlyEditableFlag(BP, Name, false);
    FBlueprintEditorUtils::SetBlueprintVariableCategory(BP, Name, nullptr, Category, true);
    FBlueprintEditorUtils::SetBlueprintVariableMetaData(BP, Name, nullptr, TEXT("tooltip"), Tooltip);
    for (FBPVariableDescription& Var : BP->NewVariables)
        if (Var.VarName == Name) Var.FriendlyName = Friendly;
}

int32 SmartActors(bool bApply)
{
    int32 Bad = 0;
    for (const TCHAR* Path : SmartBlueprints)
    {
        auto* BP = LoadObject<UBlueprint>(nullptr, Path);
        if (!BP) { UE_LOG(LogTemp, Error, TEXT("EDITION %s: not found"), Path); ++Bad; continue; }
        const auto Ok = [BP] { return HasBool(BP, UVTGEditionLibrary::GoneInDemoName) && HasBool(BP, UVTGEditionLibrary::DemoOnlyName); };
        if (bApply && !Ok())
        {
            Backup(BP);
            AddBool(BP, UVTGEditionLibrary::GoneInDemoName, TEXT("Gone In Demo"), GoneTip);
            AddBool(BP, UVTGEditionLibrary::DemoOnlyName, TEXT("Demo Only"), OnlyTip);
            if (!CompileAndSave(BP)) { ++Bad; continue; }
        }
        UE_LOG(LogTemp, Display, TEXT("EDITION %s: Gone In Demo / Demo Only %s"), Path, Ok() ? TEXT("ok") : TEXT("MISSING"));
        if (!Ok()) ++Bad;
    }
    return Bad;
}

// ---------------------------------------------------------------- alley dialogue

UDialogueNode* NodeEnding(UDialogueBlueprint* Blueprint, const TCHAR* Suffix)
{
    UDialogueNode* Node = nullptr;
    for (UDialogueNode* Candidate : Blueprint->DialogueTemplate->GetNodes())
        if (Candidate && Candidate->GetID().ToString().EndsWith(Suffix)) { check(!Node); Node = Candidate; }
    return Node;
}

int32 Dialogue(bool bApply, UClass* OldCaseDialogue, FName OldCaseStart)
{
    auto* Blueprint = LoadObject<UDialogueBlueprint>(nullptr, AlleyDialogue);
    if (!Blueprint || !Blueprint->DialogueTemplate) { UE_LOG(LogTemp, Error, TEXT("EDITION alley dialogue: not found")); return 1; }
    auto* Ask = Cast<UDialogueNode_NPC>(NodeEnding(Blueprint, TEXT("_DialogueNode_NPC_77")));
    auto* DontLook = Cast<UDialogueNode_Player>(NodeEnding(Blueprint, TEXT("_BP_DialogueNode_Player_VTG_C_6")));
    auto* Hole = Cast<UDialogueNode_NPC>(NodeEnding(Blueprint, TEXT("_DialogueNode_NPC_81")));
    // Where both ways through the conflict (fight, or backing down) come back together.
    auto* ConflictEnd = Cast<UDialogueNode_NPC>(NodeEnding(Blueprint, TEXT("_DialogueNode_NPC_208")));
    if (!Ask || !DontLook || !Hole || !ConflictEnd)
    {
        UE_LOG(LogTemp, Error, TEXT("EDITION alley dialogue: NPC_77 / Player_6 / NPC_81 / NPC_208 not all present"));
        return 1;
    }

    // Shape the edit relies on. If the writers have moved things, stop rather than gate the wrong node.
    const bool bTwoReplies = Ask->PlayerReplies.Num() == 2 && Ask->PlayerReplies.Contains(DontLook);
    bool bHoleSequence = false;
    for (UNarrativeEvent* Event : Hole->Events)
        if (Event)
            for (TFieldIterator<FObjectPropertyBase> It(Event->GetClass()); It; ++It)
                bHoleSequence |= GetNameSafe(It->GetObjectPropertyValue_InContainer(Event)) == TEXT("NLS_L4Hole");
    UE_LOG(LogTemp, Display, TEXT("EDITION alley dialogue: NPC_77 \"%s\" has %d replies; Player_6 = \"%s\"; NPC_81 plays NLS_L4Hole: %s"),
           *Ask->Line.Text.ToString(), Ask->PlayerReplies.Num(), *DontLook->Line.Text.ToString(), bHoleSequence ? TEXT("yes") : TEXT("NO"));
    const bool bConflictEndIsLast = ConflictEnd->NPCReplies.IsEmpty() && ConflictEnd->PlayerReplies.IsEmpty();
    UE_LOG(LogTemp, Display, TEXT("EDITION alley dialogue: NPC_208 \"%s\" is the last line of the conflict: %s; old case = %s from %s"),
           *ConflictEnd->Line.Text.ToString(), bConflictEndIsLast ? TEXT("yes") : TEXT("NO"), *GetNameSafe(OldCaseDialogue), *OldCaseStart.ToString());
    if (!bTwoReplies || !bHoleSequence || !bConflictEndIsLast || !OldCaseDialogue || OldCaseStart.IsNone())
    {
        UE_LOG(LogTemp, Error, TEXT("EDITION alley dialogue: not the shape this tool knows - nothing changed"));
        return 1;
    }

    const auto FullOnly = [DontLook] {
        for (UNarrativeCondition* Condition : DontLook->Conditions)
            if (auto* Demo = Cast<UVTGIsDemoCondition>(Condition); Demo && Demo->bNot) return true;
        return false;
    };
    const auto EndsDemo = [Hole] {
        for (UNarrativeEvent* Event : Hole->Events)
            if (auto* End = Cast<UVTGDemoEndingEvent>(Event); End && End->bDemoOnly && End->EventRuntime == EEventRuntime::End) return true;
        return false;
    };
    const auto OldCaseEarly = [&] {
        for (UNarrativeEvent* Event : ConflictEnd->Events)
            if (auto* Play = Cast<UVTGDemoFreemoveEvent>(Event);
                Play && Play->bDemoOnly && Play->EventRuntime == EEventRuntime::Start && Play->Dialogue == OldCaseDialogue &&
                Play->StartFromID == OldCaseStart && Play->HoldBackActorVariable == MuralVariable)
                return true;
        return false;
    };
    if (bApply && (!FullOnly() || !EndsDemo() || !OldCaseEarly()))
    {
        Backup(Blueprint);
        if (!OldCaseEarly())
        {
            UVTGDemoFreemoveEvent* Play = nullptr;
            for (UNarrativeEvent* Event : ConflictEnd->Events)
                if (auto* Existing = Cast<UVTGDemoFreemoveEvent>(Event)) Play = Existing;
            if (!Play)
            {
                Play = NewObject<UVTGDemoFreemoveEvent>(ConflictEnd, NAME_None, RF_Transactional);
                ConflictEnd->Events.Add(Play);
            }
            // The mural is the ending: it stays out of reach until this conversation has been heard.
            Play->HoldBackActorVariable = MuralVariable;
            Play->Dialogue = OldCaseDialogue;
            Play->StartFromID = OldCaseStart;
            Play->bDemoOnly = true;
            Play->EventRuntime = EEventRuntime::Start;
        }
        if (!FullOnly())
        {
            auto* Condition = NewObject<UVTGIsDemoCondition>(DontLook, NAME_None, RF_Transactional);
            Condition->bNot = true;
            DontLook->Conditions.Add(Condition);
        }
        if (!EndsDemo())
        {
            auto* End = NewObject<UVTGDemoEndingEvent>(Hole, NAME_None, RF_Transactional);
            End->bDemoOnly = true;
            End->EventRuntime = EEventRuntime::End;
            Hole->Events.Add(End);
        }
        if (!CompileAndSave(Blueprint)) return 1;
    }
    UE_LOG(LogTemp, Display, TEXT("EDITION alley dialogue: \"don't look\" full-game only %s; hole line ends the demo %s; demo asks about the old case after the conflict, mural held back meanwhile %s"),
           FullOnly() ? TEXT("ok") : TEXT("MISSING"), EndsDemo() ? TEXT("ok") : TEXT("MISSING"), OldCaseEarly() ? TEXT("ok") : TEXT("MISSING"));
    return (FullOnly() ? 0 : 1) + (EndsDemo() ? 0 : 1) + (OldCaseEarly() ? 0 : 1);
}

// ---------------------------------------------------------------- level manager

UK2Node_Event* FindEvent(UBlueprint* Blueprint, const TCHAR* Name, UEdGraph*& OutGraph)
{
    for (UEdGraph* Page : Blueprint->UbergraphPages)
        for (UEdGraphNode* Node : Page->Nodes)
            if (auto* Custom = Cast<UK2Node_CustomEvent>(Node); Custom && Custom->CustomFunctionName == FName(Name))
            {
                OutGraph = Page;
                return Custom;
            }
    return nullptr;
}

TArray<UEdGraphNode*> Downstream(UEdGraphNode* Start)
{
    TArray<UEdGraphNode*> Order{Start};
    for (int32 I = 0; I < Order.Num(); ++I)
        for (UEdGraphPin* Pin : Order[I]->Pins)
            if (Pin->Direction == EGPD_Output && Pin->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec)
                for (UEdGraphPin* Linked : Pin->LinkedTo) Order.AddUnique(Linked->GetOwningNode());
    return Order;
}

UK2Node_CallFunction* FindCall(const TArray<UEdGraphNode*>& Nodes, FName Function)
{
    for (UEdGraphNode* Node : Nodes)
        if (auto* Call = Cast<UK2Node_CallFunction>(Node); Call && Call->FunctionReference.GetMemberName() == Function) return Call;
    return nullptr;
}

UK2Node_IfThenElse* MarkedBranch(const TArray<UEdGraphNode*>& Nodes)
{
    for (UEdGraphNode* Node : Nodes)
        if (auto* Branch = Cast<UK2Node_IfThenElse>(Node); Branch && Branch->NodeComment.StartsWith(Marker)) return Branch;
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

void Connect(UEdGraphPin* From, UEdGraphPin* To) { check(From && To && GetDefault<UEdGraphSchema_K2>()->TryCreateConnection(From, To)); }

/** Branch on Is Demo, with a note saying why it is there. */
UK2Node_IfThenElse* DemoBranch(UEdGraph* Graph, int32 X, int32 Y, const TCHAR* Why)
{
    auto* IsDemo = Place<UK2Node_CallFunction>(Graph, X, Y + 110);
    IsDemo->SetFromFunction(UVTGEditionLibrary::StaticClass()->FindFunctionByName(GET_FUNCTION_NAME_CHECKED(UVTGEditionLibrary, IsDemo)));
    IsDemo->AllocateDefaultPins();
    auto* Branch = Place<UK2Node_IfThenElse>(Graph, X, Y);
    Branch->AllocateDefaultPins();
    Connect(IsDemo->GetReturnValuePin(), Branch->GetConditionPin());
    Branch->NodeComment = FString(Marker) + TEXT(" ") + Why;
    Branch->bCommentBubbleVisible = true;
    return Branch;
}

int32 LevelManager(bool bApply, UClass*& OutOldCaseDialogue, FName& OutOldCaseStart)
{
    auto* Blueprint = LoadObject<UBlueprint>(nullptr, MarketBPLM);
    if (!Blueprint) { UE_LOG(LogTemp, Error, TEXT("EDITION BPLM_BlackMarket: not found")); return 1; }
    UEdGraph* Graph = nullptr;
    UK2Node_Event* AfterFight = FindEvent(Blueprint, TEXT("AfterAlleyFightComplete"), Graph);
    UEdGraph* MuralGraph = nullptr;
    UK2Node_Event* Mural = FindEvent(Blueprint, TEXT("L4_AlleyBowerbirdISXVer"), MuralGraph);
    UEdGraph* FreeGraph = nullptr;
    UK2Node_Event* FreeConv = FindEvent(Blueprint, TEXT("L4AfterAlleyFreeConv"), FreeGraph);
    if (!AfterFight || !Mural || !FreeConv)
    {
        UE_LOG(LogTemp, Error, TEXT("EDITION BPLM_BlackMarket: AfterAlleyFightComplete / L4_AlleyBowerbirdISXVer / L4AfterAlleyFreeConv not all present"));
        return 1;
    }
    // The old-case conversation, exactly as the full game's exit trigger plays it.
    UK2Node_CallFunction* FullGamePlay = FindCall(Downstream(FreeConv), TEXT("PlayFreemoveDialogue"));
    UK2Node_CallFunction* Ready = FindCall(Downstream(Mural), TEXT("ReadyToLeaveThe Alley"));
    if (!FullGamePlay || !Ready)
    {
        UE_LOG(LogTemp, Error, TEXT("EDITION BPLM_BlackMarket: old-case Play Freemove Dialogue %s, Ready to Leave the Alley call %s"),
               FullGamePlay ? TEXT("found") : TEXT("NOT FOUND"), Ready ? TEXT("found") : TEXT("NOT FOUND"));
        return 1;
    }

    if (!FBlueprintEditorUtils::FindMemberVariableGuidByName(Blueprint, MuralVariable).IsValid())
    {
        UE_LOG(LogTemp, Error, TEXT("EDITION BPLM_BlackMarket: variable %s is gone - the mural hold would silently do nothing"), *MuralVariable.ToString());
        return 1;
    }
    OutOldCaseDialogue = Cast<UClass>(FullGamePlay->FindPinChecked(TEXT("Dialogue"))->DefaultObject);
    OutOldCaseStart = FName(*FullGamePlay->FindPinChecked(TEXT("StartFromID"))->DefaultValue);

    const auto ExitGated = [&] {
        UK2Node_IfThenElse* Branch = MarkedBranch(Downstream(Mural));
        return Branch && Branch->GetElsePin()->LinkedTo.Num() == 1 && Branch->GetElsePin()->LinkedTo[0]->GetOwningNode() == Ready &&
               Branch->GetThenPin()->LinkedTo.IsEmpty();
    };

    if (bApply && !ExitGated())
    {
        Backup(Blueprint);
        if (!ExitGated())
        {
            auto* Branch = DemoBranch(MuralGraph, Ready->NodePosX - 60, Ready->NodePosY - 260,
                                      TEXT("Demo: the mural is the ending, so the alley exit never opens and no\nReadyToLeaveAlley checkpoint is taken (Continue goes back to ConflictEnded).\nFull game: False -> as before."));
            UEdGraphPin* ReadyIn = Ready->GetExecPin();
            const TArray<UEdGraphPin*> Sources = ReadyIn->LinkedTo;
            check(!Sources.IsEmpty());
            ReadyIn->BreakAllPinLinks();
            for (UEdGraphPin* Source : Sources) Connect(Source, Branch->GetExecPin());
            Connect(Branch->GetElsePin(), ReadyIn);
        }
        if (!CompileAndSave(Blueprint)) return 1;
    }
    UE_LOG(LogTemp, Display, TEXT("EDITION BPLM_BlackMarket: demo keeps the alley exit shut %s"), ExitGated() ? TEXT("ok") : TEXT("MISSING"));
    return ExitGated() ? 0 : 1;
}
}

int32 UVTGEditionCommandlet::Main(const FString& Params)
{
    using namespace VTGEditionTool;
    const bool bApply = FParse::Param(*Params, TEXT("Apply"));
    UClass* OldCaseDialogue = nullptr;
    FName OldCaseStart;
    int32 Bad = SmartActors(bApply) + LevelManager(bApply, OldCaseDialogue, OldCaseStart);
    Bad += Dialogue(bApply, OldCaseDialogue, OldCaseStart);
    UE_LOG(LogTemp, Display, TEXT("EDITION %s"), Bad ? TEXT("FAILED") : TEXT("PASS: smart actors, alley dialogue and BPLM_BlackMarket all carry the demo wiring"));
    return Bad ? 1 : 0;
}
