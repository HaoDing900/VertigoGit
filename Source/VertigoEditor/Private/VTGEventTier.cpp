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

#define LOCTEXT_NAMESPACE "VTGEventTier"

namespace VTGEventTier
{
namespace
{
const FName Key(TEXT("VTGEventTier"));
const FName Owner(TEXT("VTGEventTier"));
const FLinearColor Gold(1.f, .74f, .12f);
const FLinearColor Silver(.72f, .78f, .86f);

const FSlateBrush* Dot(ETier Tier)
{
    // A filled circle with a dark rim, so it reads on both the title colour and the grid.
    static const FSlateRoundedBoxBrush Big(Gold, 8.f, FLinearColor(0, 0, 0, .85f), 2.f, FVector2D(16, 16));
    static const FSlateRoundedBoxBrush Medium(Silver, 6.f, FLinearColor(0, 0, 0, .85f), 1.5f, FVector2D(12, 12));
    return Tier == ETier::Big ? &Big : Tier == ETier::Medium ? &Medium : nullptr;
}

/** The stock event widget, plus the tier's dot and (for Big) a gold wash over the title bar. */
class SVTGTieredEvent : public SGraphNodeK2Event
{
  protected:
    virtual void SetDefaultTitleAreaWidget(TSharedRef<SOverlay> TitleArea) override
    {
        SGraphNodeK2Event::SetDefaultTitleAreaWidget(TitleArea);
        if (Tier() != ETier::Big) return;
        TitleArea->AddSlot()
        [
            SNew(SImage)
            .Visibility(EVisibility::HitTestInvisible)
            .Image(FAppStyle::GetBrush("Graph.Node.ColorSpill"))
            .ColorAndOpacity(FLinearColor(Gold.R, Gold.G, Gold.B, .55f))
        ];
    }

    virtual void GetOverlayBrushes(bool bSelected, const FVector2D WidgetSize, TArray<FOverlayBrushInfo>& Brushes) const override
    {
        SGraphNodeK2Event::GetOverlayBrushes(bSelected, WidgetSize, Brushes);
        if (const FSlateBrush* Brush = Dot(Tier()))
        {
            FOverlayBrushInfo Info(Brush);
            // Sitting on the top-right corner, half outside the node.
            Info.OverlayOffset = FVector2D(WidgetSize.X - Brush->ImageSize.X * .6f, -Brush->ImageSize.Y * .4f);
            Brushes.Add(Info);
        }
    }

  private:
    ETier Tier() const { return Get(Cast<UK2Node_CustomEvent>(GraphNode)); }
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
