#include "VTGDialogueRefs.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "BlueprintEditorContext.h"
#include "ContentBrowserModule.h"
#include "Dialogue.h"
#include "DialogueBlueprint.h"
#include "DialogueSM.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "Editor.h"
#include "Engine/Blueprint.h"
#include "Framework/Docking/TabManager.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "HAL/PlatformApplicationMisc.h"
#include "IContentBrowserSingleton.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_Event.h"
#include "VTGDialogueTestEditor.h"
#include "K2Node_FunctionEntry.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/Parse.h"
#include "Modules/ModuleManager.h"
#include "Styling/AppStyle.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "ToolMenus.h"
#include "VTGLevelManagerBase.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SHeaderRow.h"
#include "Widgets/Views/SListView.h"
#include "Widgets/Views/STableRow.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"

namespace VTGDialogueRefs
{
namespace
{
const FName TabId(TEXT("VTG.DialogueRefs"));
const FName Owner(TEXT("VTGDialogueRefs"));
const FName ColDialogue(TEXT("Dialogue")), ColStart(TEXT("Start")), ColLine(TEXT("Line")), ColEvent(TEXT("Event"));

FText T(const TCHAR* Text) { return FText::FromString(Text); }

/** Same reading of the pins as Narrative's own "Find Node by ID": split pin first, then the struct. */
FName StartIDOf(const UEdGraphNode* Node)
{
    for (const UEdGraphPin* Pin : Node->Pins)
        if (Pin && Pin->Direction == EGPD_Input && Pin->PinName.ToString().Contains(TEXT("StartFromID")))
            return Pin->LinkedTo.IsEmpty() && !Pin->DefaultValue.IsEmpty() ? FName(*Pin->DefaultValue) : NAME_None;
    if (const UEdGraphPin* Params = Node->FindPin(TEXT("PlayParams")))
    {
        FString Value;
        if (FParse::Value(*Params->DefaultValue, TEXT("StartFromID="), Value) && !Value.IsEmpty()) return FName(*Value);
    }
    return NAME_None;
}

/** Walk the exec wires backwards to whatever event or function entry can reach this node. */
FString OwnerOf(UEdGraphNode* Node)
{
    TArray<UEdGraphNode*> Queue{Node};
    TArray<FString> Names;
    for (int32 i = 0; i < Queue.Num() && i < 4000; ++i)
    {
        UEdGraphNode* At = Queue[i];
        if (At->IsA<UK2Node_Event>() || At->IsA<UK2Node_FunctionEntry>())
            Names.AddUnique(At->GetNodeTitle(ENodeTitleType::ListView).ToString().Replace(TEXT("\n"), TEXT(" ")));
        for (UEdGraphPin* Pin : At->Pins)
            if (Pin->Direction == EGPD_Input && Pin->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec)
                for (UEdGraphPin* Linked : Pin->LinkedTo) Queue.AddUnique(Linked->GetOwningNode());
    }
    if (Names.IsEmpty()) return FString::Printf(TEXT("（没接线）%s"), Node->GetGraph() ? *Node->GetGraph()->GetName() : TEXT(""));
    FString Out = Names[0];
    for (int32 i = 1; i < Names.Num() && i < 3; ++i) Out += TEXT(" / ") + Names[i];
    if (Names.Num() > 3) Out += FString::Printf(TEXT(" …共 %d 个"), Names.Num());
    return Out;
}

/** The events upstream of this node that can be called by name with nothing to pass: custom events and functions without pins. */
TArray<FName> CallableOwnersOf(const UBlueprint* Blueprint, UEdGraphNode* Node)
{
    TArray<UEdGraphNode*> Queue{Node};
    TArray<FName> Names;
    const UClass* Class = Blueprint->SkeletonGeneratedClass ? Blueprint->SkeletonGeneratedClass : Blueprint->GeneratedClass;
    auto Add = [&](FName Name) {
        const UFunction* Function = Class ? Class->FindFunctionByName(Name) : nullptr;
        if (Function && Function->NumParms == 0) Names.AddUnique(Name);
    };
    for (int32 i = 0; i < Queue.Num() && i < 4000; ++i)
    {
        UEdGraphNode* At = Queue[i];
        if (const auto* Custom = Cast<UK2Node_CustomEvent>(At)) Add(Custom->GetFunctionName());
        else if (At->IsA<UK2Node_FunctionEntry>() && At->GetGraph()) Add(At->GetGraph()->GetFName());
        for (UEdGraphPin* Pin : At->Pins)
            if (Pin->Direction == EGPD_Input && Pin->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec)
                for (UEdGraphPin* Linked : Pin->LinkedTo) Queue.AddUnique(Linked->GetOwningNode());
    }
    return Names;
}

/** "Speaker: text" of the start node - or, when that node only carries events, of the first line after it. */
FString FirstLineOf(const UDialogueBlueprint* Blueprint, FName ID, bool& bBroken)
{
    const UDialogue* Template = Blueprint ? Blueprint->DialogueTemplate : nullptr;
    if (!Template) return FString();
    const UDialogueNode* Node = nullptr;
    if (ID.IsNone()) Node = Template->RootDialogue;
    else
    {
        for (const UDialogueNode_NPC* Reply : Template->NPCReplies)
            if (Reply && Reply->GetID() == ID) Node = Reply;
        for (const UDialogueNode_Player* Reply : Template->PlayerReplies)
            if (Reply && Reply->GetID() == ID) Node = Reply;
    }
    if (!Node)
    {
        bBroken = true;
        return TEXT("⚠ 这个对白里已经没有这个 ID 了");
    }
    for (int32 Hop = 0; Hop < 8 && Node; ++Hop)
    {
        const FString Text = Node->Line.Text.ToString();
        if (!Text.IsEmpty())
        {
            const auto* NPC = Cast<UDialogueNode_NPC>(Node);
            return FString::Printf(TEXT("%s: %s"), NPC ? *NPC->GetSpeakerID().ToString() : TEXT("玩家选项"),
                                   *Text.Replace(TEXT("\r"), TEXT("")).Replace(TEXT("\n"), TEXT(" ")));
        }
        Node = !Node->NPCReplies.IsEmpty() ? static_cast<const UDialogueNode*>(Node->NPCReplies[0])
               : !Node->PlayerReplies.IsEmpty() ? static_cast<const UDialogueNode*>(Node->PlayerReplies[0]) : nullptr;
    }
    return TEXT("（没有台词，只挂了事件）");
}

struct FState
{
    TWeakObjectPtr<UBlueprint> Pending;
    TWeakPtr<class SRefs> Widget;
} State;

class SRefRow : public SMultiColumnTableRow<TSharedPtr<FRow>>
{
  public:
    SLATE_BEGIN_ARGS(SRefRow) {}
    SLATE_ARGUMENT(TSharedPtr<FRow>, Item)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args, const TSharedRef<STableViewBase>& Table)
    {
        Item = Args._Item;
        SMultiColumnTableRow<TSharedPtr<FRow>>::Construct(FSuperRowType::FArguments(), Table);
    }

    virtual TSharedRef<SWidget> GenerateWidgetForColumn(const FName& Column) override
    {
        const FString& Text = Column == ColDialogue ? Item->DialogueName
                              : Column == ColStart  ? Item->ShortID
                              : Column == ColLine   ? Item->FirstLine
                                                    : Item->Event;
        const FString Tip = Column == ColStart ? Item->StartID.ToString()
                            : Column == ColEvent ? Item->Event + TEXT("\n节点: ") + Item->NodeTitle : Text;
        return SNew(SBox).Padding(FMargin(6, 3))
            [SNew(STextBlock)
                 .Text(FText::FromString(Text))
                 .ToolTipText(FText::FromString(Tip))
                 .ColorAndOpacity(Item->bBroken ? FSlateColor(FLinearColor(1.f, .35f, .3f)) : FSlateColor::UseForeground())];
    }

  private:
    TSharedPtr<FRow> Item;
};

class SRefs : public SCompoundWidget
{
  public:
    SLATE_BEGIN_ARGS(SRefs) {}
    SLATE_END_ARGS()

    void Construct(const FArguments&)
    {
        ListChoices();
        ChildSlot
        [SNew(SVerticalBox)
         + SVerticalBox::Slot().AutoHeight().Padding(8, 8, 8, 4)
         [SNew(SHorizontalBox)
          + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)[SNew(STextBlock).Text(T(TEXT("BPLM")))]
          + SHorizontalBox::Slot().FillWidth(.4f)
          [SNew(SComboBox<TSharedPtr<FAssetData>>)
               .OptionsSource(&Choices)
               .OnGenerateWidget_Lambda([](TSharedPtr<FAssetData> Asset) { return SNew(STextBlock).Text(FText::FromName(Asset->AssetName)); })
               .OnSelectionChanged(this, &SRefs::Picked)
               [SNew(STextBlock).Text(this, &SRefs::CurrentName)]]
          + SHorizontalBox::Slot().AutoWidth().Padding(6, 0)
          [SNew(SButton)
               .Text(T(TEXT("刷新")))
               .ToolTipText(T(TEXT("重新扫描这个蓝图（改完图不用保存，点一下就行）")))
               .OnClicked_Lambda([this] { Rescan(); return FReply::Handled(); })]
          + SHorizontalBox::Slot().FillWidth(.6f)
          [SNew(SSearchBox)
               .HintText(T(TEXT("筛选：对白名 / ID / 台词 / 事件")))
               .OnTextChanged_Lambda([this](const FText& Text) { Filter = Text.ToString(); Apply(); })]]
         + SVerticalBox::Slot().AutoHeight().Padding(10, 0, 8, 6)
         [SNew(STextBlock).Text(this, &SRefs::Summary).ColorAndOpacity(FSlateColor::UseSubduedForeground())]
         + SVerticalBox::Slot().FillHeight(1)
         [SAssignNew(List, SListView<TSharedPtr<FRow>>)
              .ListItemsSource(&Visible)
              .SelectionMode(ESelectionMode::Single)
              .OnGenerateRow_Lambda([](TSharedPtr<FRow> Item, const TSharedRef<STableViewBase>& Table) {
                  return SNew(SRefRow, Table).Item(Item);
              })
              .OnMouseButtonDoubleClick_Lambda([](TSharedPtr<FRow> Item) { OpenDialogue(Item, true); })
              .OnContextMenuOpening(this, &SRefs::Menu)
              .HeaderRow(SNew(SHeaderRow)
                         + Column(ColDialogue, TEXT("对白资产"), .2f)
                         + Column(ColStart, TEXT("起始节点"), .16f)
                         + Column(ColLine, TEXT("第一句"), .42f)
                         + Column(ColEvent, TEXT("在哪个事件里"), .22f))]];
        SetBlueprint(State.Pending.Get());
    }

    void SetBlueprint(UBlueprint* InBlueprint)
    {
        Blueprint = InBlueprint;
        Rescan();
    }

  private:
    SHeaderRow::FColumn::FArguments Column(const FName& Id, const TCHAR* Label, float Width)
    {
        return SHeaderRow::Column(Id)
            .DefaultLabel(T(Label))
            .FillWidth(Width)
            .SortMode_Lambda([this, Id] { return SortBy != Id ? EColumnSortMode::None : bAscending ? EColumnSortMode::Ascending : EColumnSortMode::Descending; })
            .OnSort_Lambda([this](EColumnSortPriority::Type, const FName& Clicked, EColumnSortMode::Type) {
                bAscending = SortBy == Clicked ? !bAscending : true;
                SortBy = Clicked;
                Apply();
            });
    }

    /** Every Blueprint whose native parent is the level manager - i.e. BPLM and all its children. */
    void ListChoices()
    {
        Choices.Reset();
        TArray<FAssetData> Assets;
        FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry")
            .Get().GetAssetsByClass(UBlueprint::StaticClass()->GetClassPathName(), Assets, false);
        for (const FAssetData& Asset : Assets)
            if (Asset.GetTagValueRef<FString>(FBlueprintTags::NativeParentClassPath).Contains(TEXT("VTGLevelManagerBase")))
                Choices.Add(MakeShared<FAssetData>(Asset));
        Choices.Sort([](const TSharedPtr<FAssetData>& A, const TSharedPtr<FAssetData>& B) { return A->AssetName.LexicalLess(B->AssetName); });
    }

    void Picked(TSharedPtr<FAssetData> Asset, ESelectInfo::Type)
    {
        if (Asset.IsValid()) SetBlueprint(Cast<UBlueprint>(Asset->GetAsset()));
    }

    FText CurrentName() const
    {
        return Blueprint.IsValid() ? FText::FromString(Blueprint->GetName()) : T(TEXT("选一个 BPLM…"));
    }

    FText Summary() const
    {
        if (!Blueprint.IsValid()) return T(TEXT("从上面选一个 BPLM，或者在 BPLM 的蓝图编辑器工具栏点「对白清点」。"));
        TSet<FString> Assets;
        int32 Broken = 0;
        for (const auto& Row : All) { Assets.Add(Row->DialogueName); Broken += Row->bBroken; }
        FString Out = FString::Printf(TEXT("%d 处调用 · %d 个对白资产"), All.Num(), Assets.Num());
        if (Visible.Num() != All.Num()) Out += FString::Printf(TEXT(" · 筛选后 %d"), Visible.Num());
        if (Broken) Out += FString::Printf(TEXT(" · ⚠ %d 处 ID 已失效（红字）"), Broken);
        return FText::FromString(Out + TEXT("　　双击 = 打开对白并跳到起始节点，右键 = 更多"));
    }

    void Rescan()
    {
        All = Collect(Blueprint.Get());
        Apply();
    }

    const FString& Key(const FRow& Row) const
    {
        return SortBy == ColStart ? Row.ShortID : SortBy == ColLine ? Row.FirstLine : SortBy == ColEvent ? Row.Event : Row.DialogueName;
    }

    void Apply()
    {
        Visible.Reset();
        for (const auto& Row : All)
            if (Filter.IsEmpty() || Row->DialogueName.Contains(Filter) || Row->StartID.ToString().Contains(Filter) ||
                Row->FirstLine.Contains(Filter) || Row->Event.Contains(Filter))
                Visible.Add(Row);
        Visible.StableSort([this](const TSharedPtr<FRow>& A, const TSharedPtr<FRow>& B) {
            int32 Order = Key(*A).Compare(Key(*B), ESearchCase::IgnoreCase);
            if (Order == 0) Order = A->ShortID.Compare(B->ShortID, ESearchCase::IgnoreCase);
            return bAscending ? Order < 0 : Order > 0;
        });
        if (List.IsValid()) List->RequestListRefresh();
    }

    static void OpenDialogue(TSharedPtr<FRow> Row, bool bJump)
    {
        if (Row.IsValid() && Row->Dialogue.IsValid())
            NarrativeDialogueJump::OpenDialogueAtNode(Row->Dialogue.Get(), bJump ? Row->StartID : NAME_None);
    }

    TSharedPtr<SWidget> Menu()
    {
        const TArray<TSharedPtr<FRow>> Selected = List->GetSelectedItems();
        if (Selected.IsEmpty()) return nullptr;
        const TSharedPtr<FRow> Row = Selected[0];
        const bool bHasAsset = Row->Dialogue.IsValid();
        FMenuBuilder Builder(true, nullptr);
        // 试玩: start the game (or use the running one) and play this call without walking up to it.
        Builder.BeginSection(NAME_None, T(TEXT("试玩")));
        const FString Label = Row->DialogueName + TEXT(" · ") + Row->ShortID;
        for (FName Event : Row->Events)
            Builder.AddMenuEntry(FText::FromString(FString::Printf(TEXT("试玩：运行事件「%s」"), *Event.ToString())),
                                 T(TEXT("调用 BPLM 的这个事件，所以对白前后的流程也会真的跑。\n游戏没开就按当前的 Stage / Sub 启动；开着就直接在里面跑。")),
                                 FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Play"),
                                 FUIAction(FExecuteAction::CreateLambda([Row, Event, Label] {
                                               if (Row->Dialogue.IsValid())
                                                   VTGDialogueTestEditor::Start(Row->Dialogue->GeneratedClass, Row->StartID, Event, Row->StartID, Row->StartID,
                                                                                Label + TEXT(" ← ") + Event.ToString());
                                           }),
                                           FCanExecuteAction::CreateLambda([bHasAsset] { return bHasAsset; })));
        Builder.AddMenuEntry(T(TEXT("试玩：只播这段对白")),
                             T(TEXT("直接从起始节点播对白。节点上的事件会跑，对白结束后 BPLM 接着做的事不会跑。")),
                             FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Play"),
                             FUIAction(FExecuteAction::CreateLambda([Row, Label] {
                                           if (Row->Dialogue.IsValid())
                                               VTGDialogueTestEditor::Start(Row->Dialogue->GeneratedClass, Row->StartID, NAME_None, NAME_None, Row->StartID, Label);
                                       }),
                                       FCanExecuteAction::CreateLambda([bHasAsset, Row] { return bHasAsset && !Row->bBroken; })));
        Builder.EndSection();
        Builder.AddSeparator();
        Builder.AddMenuEntry(T(TEXT("打开对白，跳到起始节点")), T(TEXT("和双击一样")), FSlateIcon(),
                             FUIAction(FExecuteAction::CreateLambda([Row] { OpenDialogue(Row, true); }),
                                       FCanExecuteAction::CreateLambda([bHasAsset] { return bHasAsset; })));
        Builder.AddMenuEntry(T(TEXT("只打开对白资产")), FText::GetEmpty(), FSlateIcon(),
                             FUIAction(FExecuteAction::CreateLambda([Row] { OpenDialogue(Row, false); }),
                                       FCanExecuteAction::CreateLambda([bHasAsset] { return bHasAsset; })));
        Builder.AddMenuEntry(T(TEXT("在 BPLM 里定位这个节点")), T(TEXT("打开蓝图并把视图移到调用这段对白的节点")), FSlateIcon(),
                             FUIAction(FExecuteAction::CreateLambda([Row] {
                                 if (Row->Node.IsValid()) FKismetEditorUtilities::BringKismetToFocusAttentionOnObject(Row->Node.Get());
                             })));
        Builder.AddSeparator();
        Builder.AddMenuEntry(T(TEXT("在内容浏览器里显示对白")), FText::GetEmpty(), FSlateIcon(),
                             FUIAction(FExecuteAction::CreateLambda([Row] {
                                 if (!Row->Dialogue.IsValid()) return;
                                 TArray<UObject*> Objects{Row->Dialogue.Get()};
                                 FModuleManager::LoadModuleChecked<FContentBrowserModule>("ContentBrowser").Get().SyncBrowserToAssets(Objects);
                             }),
                                       FCanExecuteAction::CreateLambda([bHasAsset] { return bHasAsset; })));
        Builder.AddMenuEntry(T(TEXT("复制起始 ID")), FText::GetEmpty(), FSlateIcon(),
                             FUIAction(FExecuteAction::CreateLambda([Row] { FPlatformApplicationMisc::ClipboardCopy(*Row->StartID.ToString()); })));
        return Builder.MakeWidget();
    }

    TWeakObjectPtr<UBlueprint> Blueprint;
    TArray<TSharedPtr<FAssetData>> Choices;
    TArray<TSharedPtr<FRow>> All, Visible;
    TSharedPtr<SListView<TSharedPtr<FRow>>> List;
    FString Filter;
    FName SortBy = ColDialogue;
    bool bAscending = true;
};

TSharedRef<SDockTab> Spawn(const FSpawnTabArgs&)
{
    TSharedRef<SRefs> Widget = SNew(SRefs);
    State.Widget = Widget;
    return SNew(SDockTab).TabRole(ETabRole::NomadTab)[Widget];
}

void Show(UBlueprint* Blueprint)
{
    State.Pending = Blueprint;
    FGlobalTabmanager::Get()->TryInvokeTab(TabId);
    if (TSharedPtr<SRefs> Widget = State.Widget.Pin()) Widget->SetBlueprint(Blueprint);
}

void ExtendToolbar()
{
    FToolMenuOwnerScoped Scope(Owner);
    UToolMenu* Bar = UToolMenus::Get()->ExtendMenu("AssetEditor.BlueprintEditor.ToolBar");
    Bar->AddDynamicSection("VTGDialogueRefs", FNewToolMenuDelegate::CreateLambda([](UToolMenu* Menu) {
        const auto* Context = Menu->FindContext<UBlueprintEditorToolMenuContext>();
        UBlueprint* Blueprint = Context ? Context->GetBlueprintObj() : nullptr;
        // Level managers only: every other Blueprint editor keeps its toolbar as it was.
        if (!Blueprint || !Blueprint->GeneratedClass || !Blueprint->GeneratedClass->IsChildOf(AVTGLevelManagerBase::StaticClass())) return;
        const TWeakObjectPtr<UBlueprint> Weak = Blueprint;
        Menu->AddSection("VTGDialogueRefs")
            .AddEntry(FToolMenuEntry::InitToolBarButton(
                "VTGDialogueRefs", FUIAction(FExecuteAction::CreateLambda([Weak] { Show(Weak.Get()); })),
                T(TEXT("对白清点")), T(TEXT("列出这个 BPLM 调用的所有 Narrative 对白；双击打开，右键更多")),
                FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Comment")));
    }));
}
}

TArray<TSharedPtr<FRow>> Collect(UBlueprint* Blueprint)
{
    TArray<TSharedPtr<FRow>> Rows;
    if (!Blueprint) return Rows;
    TArray<UEdGraph*> Graphs;
    Blueprint->GetAllGraphs(Graphs);
    for (UEdGraph* Graph : Graphs)
    {
        if (!Graph) continue;
        for (UEdGraphNode* Node : Graph->Nodes)
        {
            if (!Node) continue;
            for (UEdGraphPin* Pin : Node->Pins)
            {
                // Any pin that names a dialogue class counts, so new "play a dialogue" nodes show up too.
                UClass* Class = Pin && Pin->Direction == EGPD_Input ? Cast<UClass>(Pin->DefaultObject) : nullptr;
                if (!Class || !Class->IsChildOf(UDialogue::StaticClass())) continue;
                auto Row = MakeShared<FRow>();
                auto* Asset = Cast<UDialogueBlueprint>(Class->ClassGeneratedBy);
                Row->Dialogue = Asset;
                Row->Node = Node;
                Row->DialogueName = Asset ? Asset->GetName() : Class->GetName();
                Row->StartID = StartIDOf(Node);
                Row->ShortID = Row->StartID.IsNone() ? TEXT("（从头）") : Row->StartID.ToString();
                Row->ShortID.RemoveFromStart(Row->DialogueName + TEXT("_"));
                Row->FirstLine = FirstLineOf(Asset, Row->StartID, Row->bBroken);
                Row->Event = OwnerOf(Node);
                Row->Events = CallableOwnersOf(Blueprint, Node);
                Row->NodeTitle = Node->GetNodeTitle(ENodeTitleType::ListView).ToString().Replace(TEXT("\n"), TEXT(" "));
                Rows.Add(Row);
            }
        }
    }
    return Rows;
}

void Startup()
{
    if (IsRunningCommandlet()) return;
    FGlobalTabmanager::Get()
        ->RegisterNomadTabSpawner(TabId, FOnSpawnTab::CreateStatic(&Spawn))
        .SetGroup(WorkspaceMenu::GetMenuStructure().GetLevelEditorCategory())
        .SetDisplayName(T(TEXT("BPLM 对白清点")))
        .SetTooltipText(T(TEXT("列出一个 BPLM 调用的所有 Narrative 对白，双击打开。")));
    UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateStatic(&ExtendToolbar));
}

void Shutdown()
{
    if (UToolMenus* Menus = UToolMenus::TryGet()) Menus->UnregisterOwner(Owner);
    if (!IsRunningCommandlet())
    {
        if (auto Tab = FGlobalTabmanager::Get()->FindExistingLiveTab(TabId)) Tab->RequestCloseTab();
        FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(TabId);
    }
    State = FState();
}
}
