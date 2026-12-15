#include "VTGDialogueTestEditor.h"
#include "Dialogue.h"
#include "DialogueBlueprint.h"
#include "DialogueSM.h"
#include "EdGraph/EdGraphNode.h"
#include "Editor.h"
#include "Engine/Blueprint.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Notifications/NotificationManager.h"
#include "GraphEditorModule.h"
#include "IAssetViewport.h"
#include "LevelEditor.h"
#include "Modules/ModuleManager.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Styling/AppStyle.h"
#include "ToolMenus.h"
#include "Engine/Engine.h"
#include "UObject/Script.h"
#include "UObject/Stack.h"
#include "NarrativeCondition.h"
#include "Quests/VTGDialogueStartCondition.h"
#include "TimerManager.h"
#include "VTGDialogueRefs.h"
#include "VTGLevelManagerBase.h"
#include "VTGPIEStart.h"
#include "Widgets/Notifications/SNotificationList.h"

namespace VTGDialogueTestEditor
{
namespace
{
const FName Owner(TEXT("VTGDialogueTestEditor"));
FDelegateHandle PreBeginHandle, StartedHandle, EndHandle, MapHandle, ScriptErrorHandle;
int32 ScriptErrorsShown = 0;

/** A Blueprint error while a test is running is usually the answer to "why did it stop": put it on screen. */
void ShowScriptError(const UObject* Object, const FFrame&, const FBlueprintExceptionInfo& Info)
{
    const FVTGDialogueTest& Test = FVTGDialogueTest::Get();
    if (!Test.bArmed || !Test.bRanThisSession || !GEngine || !Object || !Object->GetWorld() || Object->GetWorld()->WorldType != EWorldType::PIE) return;
    if (Info.GetType() != EBlueprintExceptionType::AccessViolation && Info.GetType() != EBlueprintExceptionType::FatalError && Info.GetType() != EBlueprintExceptionType::NonFatalError) return;
    if (++ScriptErrorsShown > 4) return;   // the first few say it all
    GEngine->AddOnScreenDebugMessage(-1, 12.f, FColor::Red,
        FString::Printf(TEXT("试玩对白期间蓝图报错（多半是前面的流程没走，东西还不存在）:\n   %s: %s"), *Object->GetClass()->GetName(), *Info.GetDescription().ToString()));
}

FText T(const FString& Text) { return FText::FromString(Text); }

UWorld* EditorWorld() { return GEditor ? GEditor->GetEditorWorldContext().World() : nullptr; }

void Notify(const FString& Text, bool bGood)
{
    FNotificationInfo Info(T(Text));
    Info.ExpireDuration = bGood ? 3.f : 7.f;
    if (auto Item = FSlateNotificationManager::Get().AddNotification(Info))
        Item->SetCompletionState(bGood ? SNotificationItem::CS_Success : SNotificationItem::CS_Fail);
}

/** Play the way Play was last pressed: in the level viewport, or in its own window. */
void PressPlay()
{
    FRequestPlaySessionParams Params;
    if (GetDefault<ULevelEditorPlaySettings>()->LastExecutedPlayModeType != PlayMode_InEditorFloating)
        if (auto* LevelEditor = FModuleManager::GetModulePtr<FLevelEditorModule>("LevelEditor"))
            if (TSharedPtr<IAssetViewport> Viewport = LevelEditor->GetFirstActiveViewport())
                Params.DestinationSlateViewport = Viewport;
    GEditor->RequestPlaySession(Params);
}

/** The Blueprint of the level manager placed in the map that is open in the editor. */
UBlueprint* CurrentLevelManagerBlueprint()
{
    if (UWorld* World = EditorWorld())
        for (TActorIterator<AVTGLevelManagerBase> It(World); It; ++It)
            if (auto* Blueprint = Cast<UBlueprint>(It->GetClass()->ClassGeneratedBy)) return Blueprint;
    return nullptr;
}

const UDialogueNode* FindNode(const UDialogue* Template, FName ID)
{
    if (!Template) return nullptr;
    if (ID.IsNone()) return Template->RootDialogue;
    for (const UDialogueNode_NPC* Node : Template->NPCReplies)
        if (Node && Node->GetID() == ID) return Node;
    for (const UDialogueNode_Player* Node : Template->PlayerReplies)
        if (Node && Node->GetID() == ID) return Node;
    return nullptr;
}

/** How many nodes a dialogue started at From walks before it gets to To by itself; -1 = it never does. */
int32 Distance(const UDialogue* Template, FName From, FName To)
{
    if (From == To) return 0;
    if (To.IsNone()) return -1;
    TArray<const UDialogueNode*> Queue;
    TArray<int32> Depth;
    if (const UDialogueNode* Start = FindNode(Template, From))
    {
        Queue.Add(Start);
        Depth.Add(0);
    }
    for (int32 i = 0; i < Queue.Num() && i < 20000; ++i)
    {
        const UDialogueNode* At = Queue[i];
        if (At->GetID() == To) return Depth[i];
        auto Push = [&Queue, &Depth, i](const UDialogueNode* Next) {
            if (Next && !Queue.Contains(Next))
            {
                Queue.Add(Next);
                Depth.Add(Depth[i] + 1);
            }
        };
        for (const UDialogueNode_NPC* Next : At->NPCReplies) Push(Next);
        for (const UDialogueNode_Player* Next : At->PlayerReplies) Push(Next);
    }
    return -1;
}

/**
 * The entry the game would have used to get to ID: the nearest upstream node that either a
 * "Dialogue Started From ID" condition names or the open map's BPLM starts this dialogue from.
 * Those conditions are then answered with it, so starting mid-way does not fail every one of them.
 */
FName EntryFor(const UDialogueBlueprint* Asset, FName ID, const TArray<TSharedPtr<VTGDialogueRefs::FRow>>& Rows)
{
    const UDialogue* Template = Asset->DialogueTemplate;
    if (!Template) return ID;
    TArray<FName> Candidates;
    auto Scan = [&Candidates](const UDialogueNode* Node) {
        if (Node)
            for (const UNarrativeCondition* Condition : Node->Conditions)
                if (const auto* Start = Cast<UVTGDialogueStartCondition>(Condition)) Candidates.AddUnique(Start->StartFromID);
    };
    for (const UDialogueNode_NPC* Node : Template->NPCReplies) Scan(Node);
    for (const UDialogueNode_Player* Node : Template->PlayerReplies) Scan(Node);
    for (const auto& Row : Rows)
        if (Row->Dialogue == Asset && !Row->bBroken) Candidates.AddUnique(Row->StartID);
    FName Best = ID;
    int32 BestDistance = MAX_int32;
    for (FName Candidate : Candidates)
        if (const int32 Hops = Distance(Template, Candidate, ID); Hops >= 0 && Hops < BestDistance)
        {
            Best = Candidate;
            BestDistance = Hops;
        }
    return Best;
}

FString Shorten(FString Text, int32 Max)
{
    Text = Text.Replace(TEXT("\r"), TEXT("")).Replace(TEXT("\n"), TEXT(" "));
    return Text.Len() > Max ? Text.Left(Max) + TEXT("…") : Text;
}

void NodeMenu(UToolMenu* Menu)
{
    const auto* Context = Menu->FindContext<UGraphNodeContextMenuContext>();
    const UEdGraphNode* GraphNode = Context ? Context->Node.Get() : nullptr;
    if (!GraphNode) return;
    UDialogueBlueprint* Asset = GraphNode->GetTypedOuter<UDialogueBlueprint>();
    if (!Asset || !Asset->GeneratedClass) return;
    // The graph node classes are private to the plugin; the runtime node they point at is not.
    const FObjectProperty* Property = FindFProperty<FObjectProperty>(GraphNode->GetClass(), TEXT("DialogueNode"));
    const UDialogueNode* Node = Property ? Cast<UDialogueNode>(Property->GetObjectPropertyValue_InContainer(GraphNode)) : nullptr;
    const bool bRoot = GraphNode->GetClass()->GetName() == TEXT("DialogueGraphNode_Root");
    const FName ID = bRoot || !Node ? FName() : Node->GetID();
    if (!bRoot && ID.IsNone()) return;

    FToolMenuSection& Section = Menu->AddSection("VTGDialogueTest", T(TEXT("试玩")));
    if (Node && Node->IsA<UDialogueNode_Player>())
    {
        // Narrative can only start a dialogue at an NPC node.
        Section.AddMenuEntry("VTGDialogueTestDirect", T(TEXT("试玩：玩家选项不能当起点")),
                             T(TEXT("Narrative 只能从 NPC 节点开始播。请右键它前面那句 NPC 台词，或者它后面接的那句。")), FSlateIcon(),
                             FUIAction(FExecuteAction(), FCanExecuteAction::CreateLambda([] { return false; })));
        return;
    }

    const TWeakObjectPtr<UDialogueBlueprint> WeakAsset = Asset;
    const FString Line = Node ? Shorten(Node->Line.Text.ToString(), 22) : FString();
    const FString Label = Asset->GetName() + (bRoot ? TEXT("（从头）") : Line.IsEmpty() ? TEXT(" · ") + ID.ToString() : TEXT(" · ") + Line);
    UBlueprint* Manager = CurrentLevelManagerBlueprint();
    const TArray<TSharedPtr<VTGDialogueRefs::FRow>> Rows = Manager ? VTGDialogueRefs::Collect(Manager) : TArray<TSharedPtr<VTGDialogueRefs::FRow>>();
    const FName Entry = EntryFor(Asset, ID, Rows);
    const FString EntryNote = Entry == ID ? FString()
        : FString::Printf(TEXT("\n「Dialogue Started From ID」条件会当成从 %s 进来的。"), Entry.IsNone() ? TEXT("头") : *Entry.ToString());

    Section.AddMenuEntry(
        "VTGDialogueTestDirect", T(TEXT("从这句开始试玩（只播对白）")),
        T(FString::Printf(TEXT("游戏没开就按当前的 Stage / Sub 启动，关卡准备好 %.0f 秒后从这句开始播；游戏开着就直接播。\n"
                               "节点上挂的事件会跑，对白结束后 BPLM 接着做的事不会跑。\n"
                               "之后每次 Play 都会再播，直到点掉 Play 旁边的「试玩中」。"), FVTGDialogueTest::StartDelay) + EntryNote),
        FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Play"),
        FUIAction(FExecuteAction::CreateLambda([WeakAsset, ID, Entry, Label] {
            if (WeakAsset.IsValid()) Start(WeakAsset->GeneratedClass, ID, NAME_None, NAME_None, Entry, Label);
        })));

    // The BPLM events of the open map that start this dialogue somewhere upstream of this node.
    TArray<TPair<FName, FName>> Seen;
    for (const TSharedPtr<VTGDialogueRefs::FRow>& Row : Rows)
    {
        if (Row->Dialogue != Asset || Row->bBroken || Distance(Asset->DialogueTemplate, Row->StartID, ID) < 0) continue;
        for (FName Event : Row->Events)
        {
            if (Seen.Contains(TPair<FName, FName>(Event, Row->StartID)) || Seen.Num() >= 8) continue;
            Seen.Emplace(Event, Row->StartID);
            const FName EventStart = Row->StartID;
            Section.AddMenuEntry(
                NAME_None, T(FString::Printf(TEXT("从这句开始试玩 · 走 %s 的事件「%s」"), *Manager->GetName(), *Event.ToString())),
                T(FString::Printf(TEXT("调用 BPLM 的这个事件，所以对白结束后的后续流程也会跑。\n"
                                       "它原本从 %s 开始播，这次改成从这句开始（条件仍然当成从原来的入口进来）。"),
                                  EventStart.IsNone() ? TEXT("头") : *EventStart.ToString())),
                FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Play"),
                FUIAction(FExecuteAction::CreateLambda([WeakAsset, ID, Event, EventStart, Label] {
                    if (WeakAsset.IsValid())
                        Start(WeakAsset->GeneratedClass, ID, Event, EventStart, EventStart, Label + TEXT(" ← ") + Event.ToString());
                })));
        }
    }
}

bool IsArmedHere()
{
    FVTGDialogueTest& Test = FVTGDialogueTest::Get();
    if (!Test.bArmed) return false;
    // Belt and braces for a map change that did not announce itself.
    const UWorld* World = EditorWorld();
    if (!World || World->GetFName() != Test.Map) Clear();
    return Test.bArmed;
}

void RegisterMenus()
{
    FToolMenuOwnerScoped Scope(Owner);
    for (const TCHAR* Class : {TEXT("DialogueGraphNode_NPC"), TEXT("DialogueGraphNode_Player"), TEXT("DialogueGraphNode_Root")})
        UToolMenus::Get()
            ->ExtendMenu(FName(*(FString(TEXT("GraphEditor.GraphNodeContextMenu.")) + Class)))
            ->AddDynamicSection("VTGDialogueTestDynamic", FNewToolMenuDelegate::CreateStatic(&NodeMenu));

    // Only there while a test is set, so a forgotten one is always in sight right next to Play.
    FToolMenuSection& Section = UToolMenus::Get()->ExtendMenu("LevelEditor.LevelEditorToolBar.PlayToolBar")->FindOrAddSection("Play");
    FToolMenuEntry Entry = FToolMenuEntry::InitToolBarButton(
        "VTGDialogueTestArmed",
        FUIAction(FExecuteAction::CreateStatic(&Clear), FCanExecuteAction(), FGetActionCheckState(),
                  FIsActionButtonVisible::CreateStatic(&IsArmedHere)),
        TAttribute<FText>::CreateLambda([] { return T(TEXT("试玩中: ") + Shorten(FVTGDialogueTest::Get().Label, 28) + TEXT("  ✕")); }),
        TAttribute<FText>::CreateLambda([] {
            const FVTGDialogueTest& Test = FVTGDialogueTest::Get();
            return T(FString::Printf(TEXT("下次 Play 会在关卡准备好后自动试玩：\n%s\n起始节点: %s\n%s\n\n点一下取消。换地图、关编辑器也会自动取消。"),
                                     *Test.Label, Test.StartFromID.IsNone() ? TEXT("（从头）") : *Test.StartFromID.ToString(),
                                     Test.Event.IsNone() ? TEXT("方式: 只播对白") : *(TEXT("方式: 调用 BPLM 事件 ") + Test.Event.ToString())));
        }),
        FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Comment"));
    Entry.StyleNameOverride = "CalloutToolbar";
    Section.AddEntry(Entry);
}
}

void Start(UClass* DialogueClass, FName StartFromID, FName Event, FName EventStartID, FName EntryID, const FString& Label)
{
    UWorld* World = EditorWorld();
    if (!DialogueClass || !World || !GEditor) return;
    const bool bPlaying = GEditor->PlayWorld != nullptr;
    if (!Event.IsNone() && !bPlaying)
    {
        bool bFound = false;
        for (TActorIterator<AVTGLevelManagerBase> It(World); It && !bFound; ++It)
            if (const UFunction* Function = It->FindFunction(Event)) bFound = Function->NumParms == 0;
        if (!bFound)
        {
            Notify(FString::Printf(TEXT("现在打开的地图里，BPLM 没有不带参数的事件「%s」。先打开用这个 BPLM 的地图（蓝图改过要先编译）。"), *Event.ToString()), false);
            return;
        }
    }

    FVTGDialogueTest& Test = FVTGDialogueTest::Get();
    Test = FVTGDialogueTest();
    Test.bArmed = true;
    Test.Map = World->GetFName();
    Test.DialogueClassPath = DialogueClass->GetPathName();
    Test.StartFromID = StartFromID;
    Test.Event = Event;
    Test.EventStartID = EventStartID;
    Test.EntryID = EntryID;
    Test.Label = Label;
    UE_LOG(LogTemp, Display, TEXT("VTG DIALOGUE TEST armed: map=%s dialogue=%s start=%s event=%s (its start=%s)"), *Test.Map.ToString(),
           *Test.DialogueClassPath, *StartFromID.ToString(), *Event.ToString(), *EventStartID.ToString());

    if (bPlaying)
    {
        Test.bRanThisSession = true;
        FVTGDialogueTest::Run(GEditor->PlayWorld);
    }
    else PressPlay();
}

void Clear() { FVTGDialogueTest::Get() = FVTGDialogueTest(); }

void Startup()
{
    if (IsRunningCommandlet()) return;
    UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateStatic(&RegisterMenus));
    auto Reset = [](bool) {
        FVTGDialogueTest::Get().bRanThisSession = false;
        FVTGDialogueTest::Get().bRedirectPending = false;
        ScriptErrorsShown = 0;
    };
    PreBeginHandle = FEditorDelegates::PreBeginPIE.AddLambda(Reset);
    EndHandle = FEditorDelegates::EndPIE.AddLambda(Reset);
    // A map with no level manager has nobody to say "the level is ready": run it once the game is up.
    StartedHandle = FEditorDelegates::PostPIEStarted.AddLambda([](bool) {
        UWorld* World = GEditor ? GEditor->PlayWorld.Get() : nullptr;
        if (!World || TActorIterator<AVTGLevelManagerBase>(World)) return;
        FTimerHandle Handle;
        World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(World, [World] { FVTGDialogueTest::RunAtLevelReady(World); }),
                                          FVTGDialogueTest::StartDelay, false);
    });
    MapHandle = FEditorDelegates::OnMapOpened.AddLambda([](const FString&, bool) { Clear(); });
    ScriptErrorHandle = FBlueprintCoreDelegates::OnScriptException.AddStatic(&ShowScriptError);
}

void Shutdown()
{
    FEditorDelegates::PreBeginPIE.Remove(PreBeginHandle);
    FEditorDelegates::EndPIE.Remove(EndHandle);
    FEditorDelegates::PostPIEStarted.Remove(StartedHandle);
    FEditorDelegates::OnMapOpened.Remove(MapHandle);
    FBlueprintCoreDelegates::OnScriptException.Remove(ScriptErrorHandle);
    Clear();
    if (UToolMenus* Menus = UToolMenus::TryGet()) Menus->UnregisterOwner(Owner);
}
}
