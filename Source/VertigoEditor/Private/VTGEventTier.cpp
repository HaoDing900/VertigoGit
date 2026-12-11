#include "VTGEventTier.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphUtilities.h"
#include "K2Node_CustomEvent.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "KismetNodes/SGraphNodeK2Event.h"
#include "ScopedTransaction.h"
#include "Styling/AppStyle.h"
#include "ToolMenus.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBorder.h"
#include "SGraphPanel.h"

#define LOCTEXT_NAMESPACE "VTGEventTier"

namespace VTGEventTier
{
namespace
{
const FName Key(TEXT("VTGEventTier"));
const FName Owner(TEXT("VTGEventTier"));
// Big: a hot pink-red title (the stock event red, turned up) and a pink dot. Medium: a pale dot.
const FLinearColor BigTitle = FLinearColor::FromSRGBColor(FColor(255, 70, 100));
const FLinearColor BigDot = FLinearColor::FromSRGBColor(FColor(255, 60, 150));
const FLinearColor MediumDot = FLinearColor::FromSRGBColor(FColor(205, 215, 230));

/** Dot diameter on screen at 100% zoom. */
float DotScreenSize(ETier Tier) { return Tier == ETier::Big ? 16.f : Tier == ETier::Medium ? 11.f : 0.f; }

/**
 * Like a comment bubble, the dot keeps (roughly) its size on screen instead of shrinking with the
 * graph - and grows a touch when zoomed far out, so big events stay findable from a distance.
 * Returns the on-screen size multiplier for a graph zoom.
 */
float DotZoomBoost(float Zoom)
{
    if (Zoom >= 1.f) return 1.f;
    return FMath::Min(FMath::Pow(1.f / FMath::Max(Zoom, .05f), .05f), 1.1f);   // 1.0 at 100%, 1.1 at 10%
}


/** First SBorder under Root, depth first: in the stock title area that is the coloured title bar. */
TSharedPtr<SBorder> FindTitleBar(const TSharedRef<SWidget>& Root)
{
    if (Root->GetType() == FName(TEXT("SBorder"))) return StaticCastSharedRef<SBorder>(Root);
    FChildren* Children = Root->GetChildren();
    for (int32 i = 0; Children && i < Children->Num(); ++i)
        if (TSharedPtr<SBorder> Found = FindTitleBar(Children->GetChildAt(i))) return Found;
    return nullptr;
}

/** The stock event widget, plus the tier's dot and (for Big) a brighter title bar. */
class SVTGTieredEvent : public SGraphNodeK2Event
{
  protected:
    virtual void SetDefaultTitleAreaWidget(TSharedRef<SOverlay> TitleArea) override
    {
        SGraphNodeK2Event::SetDefaultTitleAreaWidget(TitleArea);
        if (Tier() != ETier::Big) return;
        // Recolour the bar itself rather than laying a wash over it, so the title text stays crisp.
        if (TSharedPtr<SBorder> Bar = FindTitleBar(TitleArea))
            Bar->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateSP(this, &SVTGTieredEvent::BigTitleColor));
    }

    virtual void GetOverlayBrushes(bool bSelected, const FVector2D WidgetSize, TArray<FOverlayBrushInfo>& Brushes) const override
    {
        SGraphNodeK2Event::GetOverlayBrushes(bSelected, WidgetSize, Brushes);
        const ETier Current = Tier();
        if (Current == ETier::Small) return;
        // Overlay brushes are drawn in graph space, i.e. multiplied by the zoom. Divide it back out.
        const TSharedPtr<SGraphPanel> Panel = OwnerGraphPanelPtr.Pin();
        const float Zoom = Panel ? Panel->GetZoomAmount() : 1.f;
        const float Screen = DotScreenSize(Current) * DotZoomBoost(Zoom);
        const float Local = Screen / FMath::Max(Zoom, .05f);
        DotBrush = FSlateRoundedBoxBrush(Current == ETier::Big ? BigDot : MediumDot, Local * .5f,
                                         FLinearColor(0, 0, 0, .6f), 1.f / FMath::Max(Zoom, .05f), FVector2D(Local, Local));
        FOverlayBrushInfo Info(&DotBrush);
        // Sitting on the top-right corner, half outside the node.
        Info.OverlayOffset = FVector2D(WidgetSize.X - Local * .6f, -Local * .4f);
        Brushes.Add(Info);
    }

  private:
    ETier Tier() const { return Get(Cast<UK2Node_CustomEvent>(GraphNode)); }
    FSlateColor BigTitleColor() const
    {
        // Same dimming the stock title gets when the node is disabled.
        return GraphNode && !GraphNode->IsNodeEnabled() ? BigTitle * FLinearColor(.5f, .5f, .5f, .4f) : BigTitle;
    }
    mutable FSlateRoundedBoxBrush DotBrush{FLinearColor::White, 0.f};
};

struct FFactory : FGraphPanelNodeFactory
{
    virtual TSharedPtr<SGraphNode> CreateNode(UEdGraphNode* Node) const override
    {
        // Small events keep the engine's own widget untouched.
        if (auto* Event = Cast<UK2Node_CustomEvent>(Node); Event && Get(Event) != ETier::Small)
            return SNew(SVTGTieredEvent, Event);
        return nullptr;
    }
};
TSharedPtr<FFactory> Factory;

void ExtendMenu()
{
    FToolMenuOwnerScoped Scope(Owner);
    UToolMenu* Menu = UToolMenus::Get()->ExtendMenu("GraphEditor.GraphNodeContextMenu.K2Node_CustomEvent");
    Menu->AddDynamicSection("VTGEventTier", FNewToolMenuDelegate::CreateLambda([](UToolMenu* InMenu) {
        const auto* Context = InMenu->FindContext<UGraphNodeContextMenuContext>();
        auto* Node = Context ? Cast<UK2Node_CustomEvent>(const_cast<UEdGraphNode*>(Context->Node.Get())) : nullptr;
        if (!Node) return;
        TWeakObjectPtr<UK2Node_CustomEvent> Weak(Node);
        FToolMenuSection& Section = InMenu->AddSection("VTGEventTier", LOCTEXT("Section", "事件分档"));
        Section.AddSubMenu(
            "VTGEventTierMenu", LOCTEXT("Menu", "Event Tier（大 / 中 / 小）"),
            LOCTEXT("MenuTip", "只改它在图里的样子：大 = 金色标题 + 金点，中 = 银点，小 = 不变"),
            FNewToolMenuDelegate::CreateLambda([Weak](UToolMenu* Sub) {
                FToolMenuSection& Choices = Sub->AddSection("Tiers");
                const TPair<ETier, FText> Tiers[] = {{ETier::Big, LOCTEXT("Big", "大：把一串事情串起来的、重要的")},
                                                     {ETier::Medium, LOCTEXT("Medium", "中")},
                                                     {ETier::Small, LOCTEXT("Small", "小：细节变化（默认）")}};
                for (const auto& Pair : Tiers)
                {
                    const ETier Tier = Pair.Key;
                    Choices.AddMenuEntry(
                        NAME_None, Pair.Value, FText::GetEmpty(), FSlateIcon(),
                        FUIAction(FExecuteAction::CreateLambda([Weak, Tier] { if (Weak.IsValid()) Set(Weak.Get(), Tier); }),
                                  FCanExecuteAction(),
                                  FIsActionChecked::CreateLambda([Weak, Tier] { return Weak.IsValid() && Get(Weak.Get()) == Tier; })),
                        EUserInterfaceActionType::RadioButton);
                }
            }));
    }));
}
}

ETier Get(const UK2Node_CustomEvent* Node)
{
    if (!Node) return ETier::Small;
    auto& Meta = const_cast<UK2Node_CustomEvent*>(Node)->GetUserDefinedMetaData();
    if (!Meta.HasMetaData(Key)) return ETier::Small;
    const FString& Value = Meta.GetMetaData(Key);
    return Value == TEXT("Big") ? ETier::Big : Value == TEXT("Medium") ? ETier::Medium : ETier::Small;
}

void Set(UK2Node_CustomEvent* Node, ETier Tier)
{
    if (!Node || Get(Node) == Tier) return;
    const FScopedTransaction Transaction(LOCTEXT("SetTier", "Set Event Tier"));
    Node->Modify();
    auto& Meta = Node->GetUserDefinedMetaData();
    if (Tier == ETier::Small) Meta.RemoveMetaData(Key);
    else Meta.SetMetaData(Key, FString(Tier == ETier::Big ? TEXT("Big") : TEXT("Medium")));
    if (UBlueprint* Blueprint = FBlueprintEditorUtils::FindBlueprintForNode(Node))
        FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
    // Widgets are built by the factory; rebuilding the graph view is what swaps the look.
    if (UEdGraph* Graph = Node->GetGraph()) Graph->NotifyGraphChanged();
}

void Startup()
{
    if (IsRunningCommandlet()) return;
    Factory = MakeShared<FFactory>();
    FEdGraphUtilities::RegisterVisualNodeFactory(Factory);
    UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateStatic(&ExtendMenu));
}

void Shutdown()
{
    if (Factory) FEdGraphUtilities::UnregisterVisualNodeFactory(Factory);
    Factory.Reset();
    if (UToolMenus* Menus = UToolMenus::TryGet()) Menus->UnregisterOwner(Owner);
}
}

#undef LOCTEXT_NAMESPACE
