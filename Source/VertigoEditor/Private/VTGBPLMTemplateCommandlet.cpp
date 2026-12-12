#include "VTGBPLMTemplateCommandlet.h"
#include "VTGCommentColors.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphNode_Comment.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "HAL/FileManager.h"
#include "K2Node_CallFunction.h"
#include "K2Node_CallParentFunction.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_Event.h"
#include "K2Node_SwitchName.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/SavePackage.h"
#include "VTGLevelManagerBase.h"

namespace BPLMTemplate
{
const TCHAR* TemplatePath = TEXT("/Game/LevelNSequence/BPLM_Child.BPLM_Child");
const TCHAR* ReferencePath = TEXT("/Game/LevelNSequence/In_Level/L4BlackMarket/BPLM_BlackMarket.BPLM_BlackMarket");
const FName StageVar(TEXT("CurrentStage"));
const FName HardInitiate(TEXT("HardInitiate"));
const FName StageA(TEXT("Stage_A")), StageB(TEXT("Stage_B")), SubA1(TEXT("StageA.Sub1"));
const FName InitA(TEXT("Init_Stage_A")), InitA1(TEXT("Init_Stage_A_Sub1")), InitB(TEXT("Init_Stage_B"));
const FName ReachA1(TEXT("Reach_StageA_Sub1"));

const UEdGraphSchema_K2* Schema() { return GetDefault<UEdGraphSchema_K2>(); }

UEdGraphPin* Pin(UEdGraphNode* Node, FName Name)
{
    if (UEdGraphPin* Found = Node->FindPin(Name)) return Found;
    FString Have;
    for (UEdGraphPin* P : Node->Pins) Have += P->PinName.ToString() + TEXT(" ");
    UE_LOG(LogTemp, Error, TEXT("BPLM template: no pin '%s' on %s; it has: %s"), *Name.ToString(), *Node->GetName(), *Have);
    checkNoEntry();
    return nullptr;
}

void Link(UEdGraphNode* From, FName Out, UEdGraphNode* To, FName In)
{
    check(Schema()->TryCreateConnection(Pin(From, Out), Pin(To, In)));
}

template <typename TNode, typename TInit> TNode* Spawn(UEdGraph* Graph, int32 X, int32 Y, TInit&& Init)
{
    auto* Node = NewObject<TNode>(Graph);
    Init(Node);
    Graph->AddNode(Node, false, false);
    Node->CreateNewGuid();
    Node->PostPlacedNewNode();
    Node->AllocateDefaultPins();
    Node->NodePosX = X;
    Node->NodePosY = Y;
    return Node;
}

UK2Node_CustomEvent* Custom(UEdGraph* Graph, int32 X, int32 Y, FName Name, const TCHAR* Tier = nullptr)
{
    return Spawn<UK2Node_CustomEvent>(Graph, X, Y, [&](UK2Node_CustomEvent* N) {
        N->CustomFunctionName = Name;
        // Same metadata the Event Tier right-click menu writes.
        if (Tier) N->GetUserDefinedMetaData().SetMetaData(TEXT("VTGEventTier"), FString(Tier));
    });
}

UK2Node_CallFunction* Call(UEdGraph* Graph, int32 X, int32 Y, UClass* Class, FName Function)
{
    UFunction* Fn = Class->FindFunctionByName(Function);
    check(Fn);
    return Spawn<UK2Node_CallFunction>(Graph, X, Y, [&](UK2Node_CallFunction* N) { N->SetFromFunction(Fn); });
}

/** Call one of this Blueprint's own custom events (needs a skeleton compile after they exist). */
UK2Node_CallFunction* CallSelf(UEdGraph* Graph, int32 X, int32 Y, FName Event)
{
    return Spawn<UK2Node_CallFunction>(Graph, X, Y,
                                       [&](UK2Node_CallFunction* N) { N->FunctionReference.SetSelfMember(Event); });
}

UK2Node_CallFunction* Print(UEdGraph* Graph, int32 X, int32 Y, const FString& Text)
{
    auto* N = Call(Graph, X, Y, UKismetSystemLibrary::StaticClass(), TEXT("PrintString"));
    Pin(N, TEXT("InString"))->DefaultValue = Text;
    Pin(N, TEXT("Duration"))->DefaultValue = TEXT("8.000000");
    return N;
}

UK2Node_VariableGet* GetStage(UEdGraph* Graph, int32 X, int32 Y)
{
    return Spawn<UK2Node_VariableGet>(Graph, X, Y,
                                      [](UK2Node_VariableGet* N) { N->VariableReference.SetSelfMember(StageVar); });
}

UK2Node_SwitchName* Switch(UEdGraph* Graph, int32 X, int32 Y, TArray<FName> Cases)
{
    return Spawn<UK2Node_SwitchName>(Graph, X, Y, [&](UK2Node_SwitchName* N) {
        N->PinNames = MoveTemp(Cases);
        N->bHasDefaultPin = true;
    });
}

void Box(UEdGraph* Graph, int32 X, int32 Y, int32 W, int32 H, int32 Preset, const FString& Text)
{
    auto* C = NewObject<UEdGraphNode_Comment>(Graph);
    Graph->AddNode(C, false, false);
    C->CreateNewGuid();
    C->PostPlacedNewNode();
    C->NodePosX = X;
    C->NodePosY = Y;
    C->NodeWidth = W;
    C->NodeHeight = H;
    C->NodeComment = Text;
    C->FontSize = 18;
    C->CommentColor = Preset >= 0 ? VTGCommentColors::Get(Preset) : FLinearColor::White;
}

void Backup(UObject* Object)
{
    const FString File = FPackageName::LongPackageNameToFilename(Object->GetOutermost()->GetName(),
                                                                 FPackageName::GetAssetPackageExtension());
    const FString To = FPaths::ProjectDir() / TEXT("Scripts/BPLMTemplate/Backup") / FPaths::GetCleanFilename(File);
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(To), true);
    if (!IFileManager::Get().FileExists(*To)) check(IFileManager::Get().Copy(*To, *File) == COPY_OK);
}

/** How BPLM_BlackMarket receives Smart Trigger calls - copied, so the template binds the same way. */
UK2Node_Event* SmartTriggerReference()
{
    UBlueprint* Reference = LoadObject<UBlueprint>(nullptr, ReferencePath);
    if (!Reference) return nullptr;
    TArray<UK2Node_Event*> Events;
    FBlueprintEditorUtils::GetAllNodesOfClass(Reference, Events);
    for (UK2Node_Event* E : Events)
        if (E->GetNodeTitle(ENodeTitleType::ListView).ToString().Contains(TEXT("Receive Smart Trigger Call")))
            return E;
    return nullptr;
}

UEdGraphPin* FirstNameOutput(UEdGraphNode* Node)
{
    for (UEdGraphPin* P : Node->Pins)
        if (P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Name) return P;
    return nullptr;
}
}

UVTGBPLMTemplateCommandlet::UVTGBPLMTemplateCommandlet()
{
    IsClient = false; IsServer = false; IsEditor = true; LogToConsole = true;
}

int32 UVTGBPLMTemplateCommandlet::Main(const FString& Params)
{
    using namespace BPLMTemplate;
    const bool bForce = Params.Contains(TEXT("-Force"));

    UBlueprint* BP = LoadObject<UBlueprint>(nullptr, TemplatePath);
    if (!BP) { UE_LOG(LogTemp, Error, TEXT("BPLM template: cannot load %s"), TemplatePath); return 1; }
    UEdGraph* Graph = FBlueprintEditorUtils::FindEventGraph(BP);
    check(Graph);

    TArray<UK2Node_CustomEvent*> Existing;
    FBlueprintEditorUtils::GetAllNodesOfClass(BP, Existing);
    for (UK2Node_CustomEvent* E : Existing)
        if (E->CustomFunctionName == HardInitiate && !bForce)
        {
            UE_LOG(LogTemp, Error, TEXT("BPLM template: BPLM_Child already has HardInitiate. Pass -Force to rebuild."));
            return 1;
        }
    Backup(BP);

    // Keep only the stock BeginPlay -> Parent: BeginPlay; everything else is rebuilt.
    for (UEdGraphNode* Node : TArray<UEdGraphNode*>(Graph->Nodes))
    {
        const auto* Event = Cast<UK2Node_Event>(Node);
        const bool bKeep = Cast<UK2Node_CallParentFunction>(Node) ||
                           (Event && !Cast<UK2Node_CustomEvent>(Node) &&
                            Event->EventReference.GetMemberName() == FName(TEXT("ReceiveBeginPlay")));
        if (!bKeep) FBlueprintEditorUtils::RemoveNode(BP, Node, true);
    }

    // The BPLM's own copy of the stage. Blueprint variables on a BPLM ride in the save on their own.
    if (FBlueprintEditorUtils::FindNewVariableIndex(BP, StageVar) == INDEX_NONE)
    {
        FEdGraphPinType Type;
        Type.PinCategory = UEdGraphSchema_K2::PC_Name;
        check(FBlueprintEditorUtils::AddMemberVariable(BP, StageVar, Type));
        FBlueprintEditorUtils::SetBlueprintVariableCategory(BP, StageVar, nullptr, FText::FromString(TEXT("Stage")));
        FBlueprintEditorUtils::SetBlueprintVariableMetaData(
            BP, StageVar, nullptr, TEXT("tooltip"),
            TEXT("这张图这次进来是哪个 stage。On Stage Begin 写，Hard Initiate 读。会进存档。"));
    }

    // ---- custom events first, so the skeleton has them before anything calls them -------------
    const int32 Y0 = 400;
    auto* Hard = Custom(Graph, 0, Y0 + 200, HardInitiate, TEXT("Big"));
    auto* EvInitA = Custom(Graph, 0, Y0 + 900, InitA, TEXT("Medium"));
    auto* EvInitA1 = Custom(Graph, 0, Y0 + 1050, InitA1, TEXT("Medium"));
    auto* EvInitB = Custom(Graph, 0, Y0 + 1200, InitB, TEXT("Medium"));
    auto* EvReach = Custom(Graph, 0, Y0 + 1600, ReachA1, TEXT("Medium"));
    (void)EvInitA; (void)EvInitA1; (void)EvInitB;
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);

    // ---- ① On Stage Begin -> Set CurrentStage --------------------------------------------------
    auto* StageBegin = Spawn<UK2Node_Event>(Graph, 0, Y0 - 250, [](UK2Node_Event* N) {
        N->EventReference.SetExternalMember(TEXT("OnStageBegin"), AVTGLevelManagerBase::StaticClass());
        N->bOverrideFunction = true;
    });
    auto* SetStage = Spawn<UK2Node_VariableSet>(Graph, 380, Y0 - 250,
                                                [](UK2Node_VariableSet* N) { N->VariableReference.SetSelfMember(StageVar); });
    Link(StageBegin, UEdGraphSchema_K2::PN_Then, SetStage, UEdGraphSchema_K2::PN_Execute);
    Link(StageBegin, TEXT("Stage"), SetStage, StageVar);

    // ---- ② Hard Initiate: stage switch, sub-stage switch nested inside Stage_A -----------------
    auto* StageGet = GetStage(Graph, 120, Y0 + 330);
    auto* StageSwitch = Switch(Graph, 380, Y0 + 200, {StageA, StageB});
    Link(Hard, UEdGraphSchema_K2::PN_Then, StageSwitch, UEdGraphSchema_K2::PN_Execute);
    check(Schema()->TryCreateConnection(Pin(StageGet, StageVar), Pin(StageSwitch, TEXT("Selection"))));

    auto* SubGet = Call(Graph, 560, Y0 + 120, AVTGLevelManagerBase::StaticClass(), TEXT("GetSubStage"));
    auto* SubSwitch = Switch(Graph, 820, Y0 + 100, {SubA1});
    Link(StageSwitch, StageA, SubSwitch, UEdGraphSchema_K2::PN_Execute);
    Link(SubGet, UEdGraphSchema_K2::PN_ReturnValue, SubSwitch, TEXT("Selection"));

    auto* CallInitA = CallSelf(Graph, 1180, Y0 + 60, InitA);
    auto* CallInitA1 = CallSelf(Graph, 1180, Y0 + 190, InitA1);
    auto* CallInitB = CallSelf(Graph, 1180, Y0 + 330, InitB);
    Link(SubSwitch, TEXT("Default"), CallInitA, UEdGraphSchema_K2::PN_Execute);
    Link(SubSwitch, SubA1, CallInitA1, UEdGraphSchema_K2::PN_Execute);
    Link(StageSwitch, StageB, CallInitB, UEdGraphSchema_K2::PN_Execute);
    auto* Warn = Print(Graph, 820, Y0 + 480,
                       TEXT("BPLM Hard Initiate: 这个 stage 没有分支，关卡没布置。检查 Switch 上的名字和 Open Level with Stage 填的是否一样"));
    Link(StageSwitch, TEXT("Default"), Warn, UEdGraphSchema_K2::PN_Execute);

    // ---- ④ Story Checkpoint -------------------------------------------------------------------
    auto* Checkpoint = Call(Graph, 380, Y0 + 1600, AVTGLevelManagerBase::StaticClass(), TEXT("StoryCheckpoint"));
    Pin(Checkpoint, TEXT("InSubStage"))->DefaultValue = SubA1.ToString();
    Link(EvReach, UEdGraphSchema_K2::PN_Then, Checkpoint, UEdGraphSchema_K2::PN_Execute);

    // ---- ⑤ Smart Trigger switch, bound exactly like BPLM_BlackMarket --------------------------
    bool bSmart = false;
    if (UK2Node_Event* Ref = SmartTriggerReference())
    {
        UK2Node_Event* Smart = nullptr;
        if (auto* RefCustom = Cast<UK2Node_CustomEvent>(Ref))
        {
            Smart = Spawn<UK2Node_CustomEvent>(Graph, 0, Y0 + 1950, [&](UK2Node_CustomEvent* N) {
                N->CustomFunctionName = RefCustom->CustomFunctionName;
                for (const TSharedPtr<FUserPinInfo>& Info : RefCustom->UserDefinedPins)
                    N->UserDefinedPins.Add(MakeShared<FUserPinInfo>(*Info));
            });
        }
        else
        {
            Smart = Spawn<UK2Node_Event>(Graph, 0, Y0 + 1950, [&](UK2Node_Event* N) {
                N->EventReference = Ref->EventReference;
                N->bOverrideFunction = Ref->bOverrideFunction;
                N->CustomFunctionName = Ref->CustomFunctionName;
            });
        }
        UE_LOG(LogTemp, Display, TEXT("BPLM template: smart trigger event %s (%s, member %s)"), *Smart->GetName(),
               *Ref->GetClass()->GetName(), *Ref->EventReference.GetMemberName().ToString());
        if (UEdGraphPin* NameOut = FirstNameOutput(Smart))
        {
            auto* SmartSwitch = Switch(Graph, 420, Y0 + 1950, {TEXT("Example_Trigger")});
            Link(Smart, UEdGraphSchema_K2::PN_Then, SmartSwitch, UEdGraphSchema_K2::PN_Execute);
            check(Schema()->TryCreateConnection(NameOut, Pin(SmartSwitch, TEXT("Selection"))));
            auto* SmartWarn = Print(Graph, 800, Y0 + 2050, TEXT("BPLM: Smart Trigger 发来的名字没有分支"));
            Link(SmartSwitch, TEXT("Default"), SmartWarn, UEdGraphSchema_K2::PN_Execute);
            bSmart = true;
        }
    }
    if (!bSmart) UE_LOG(LogTemp, Warning, TEXT("BPLM template: no Smart Trigger event copied"));

    // ---- comment boxes (colours from VTG Comment Colors) ---------------------------------------
    Box(Graph, -80, Y0 - 650, 1500, 250, -1,
        TEXT("BPLM 模板：复制 → 改名 → 把 Stage_A / Stage_B 改成真名 → 拖进关卡\n"
             "Stage 是上一张图用 Open Level with Stage 带过来的。PIE 直接进图用 Play 旁边的 Stage 下拉。"));
    Box(Graph, -80, Y0 - 340, 760, 230, 0,
        TEXT("① 进图：记下这次的 stage\n只放这一个 Set。别往后接东西 —— 读战斗检查点时这里整段不跑。"));
    Box(Graph, -80, Y0 - 40, 1560, 680, 0,
        TEXT("② Hard Initiate：按 stage 布置场景（每次进图都跑，读档后也跑）\n"
             "Switch 上的名字 = stage 名，右键 Switch → Add pin 加 stage。不要自己调 Run Hard Initiate。\n"
             "sub-stage 的 Switch 必须放在 stage 分支里面（Default = 正常进图）。"));
    Box(Graph, -80, Y0 + 780, 760, 560, 0,
        TEXT("③ 每个 stage / sub-stage 的布置，往这些事件后面接\n一次性剧情前面加 Branch(Did Enter From Load)"));
    Box(Graph, -80, Y0 + 1460, 760, 330, 1,
        TEXT("④ Sub-stage 存档点：玩家走到这里时调它\n记下 sub-stage + 自动存一次档。名字 = ② 里 sub-stage 的分支名，图内不能重复"));
    if (bSmart)
        Box(Graph, -80, Y0 + 1830, 1160, 380, 2,
            TEXT("⑤ Smart Trigger 发来的名字\n分支名 = Trigger 上填的名字，右键 Switch → Add pin"));

    // ---- compile + save ------------------------------------------------------------------------
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
    FCompilerResultsLog Results;
    FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
    UE_LOG(LogTemp, Display, TEXT("BPLM template: compile errors=%d warnings=%d"), Results.NumErrors, Results.NumWarnings);
    for (const TSharedRef<FTokenizedMessage>& M : Results.Messages)
        UE_LOG(LogTemp, Display, TEXT("  %s"), *M->ToText().ToString());
    if (Results.NumErrors || BP->Status == BS_Error)
    {
        UE_LOG(LogTemp, Error, TEXT("BPLM template: compile FAILED - not saved"));
        return 1;
    }
    const auto* Defaults = Cast<AVTGLevelManagerBase>(BP->GeneratedClass->GetDefaultObject());
    UE_LOG(LogTemp, Display, TEXT("BPLM template: Hard Initiate Event field = '%s'"), *Defaults->HardInitiateEvent.ToString());
    if (Defaults->HardInitiateEvent != HardInitiate)
        UE_LOG(LogTemp, Warning, TEXT("BPLM template: the inherited Hard Initiate Event is not 'HardInitiate'"));

    UPackage* Package = BP->GetOutermost();
    Package->FullyLoad();
    ResetLoaders(Package);
    Package->MarkPackageDirty();
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    Args.SaveFlags = SAVE_NoError;
    if (!UPackage::SavePackage(Package, BP,
                               *FPackageName::LongPackageNameToFilename(Package->GetName(),
                                                                        FPackageName::GetAssetPackageExtension()),
                               Args))
    {
        UE_LOG(LogTemp, Error, TEXT("BPLM template: save FAILED"));
        return 1;
    }
    UE_LOG(LogTemp, Display, TEXT("BPLM template: saved %s"), TemplatePath);
    return 0;
}
