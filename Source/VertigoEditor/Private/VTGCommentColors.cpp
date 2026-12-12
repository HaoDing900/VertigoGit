#include "VTGCommentColors.h"
#include "BlueprintEditor.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphNode_Comment.h"
#include "ISettingsModule.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Modules/ModuleManager.h"
#include "ScopedTransaction.h"
#include "ToolMenus.h"

#define LOCTEXT_NAMESPACE "VTGCommentColors"

UVTGCommentColorSettings::UVTGCommentColorSettings()
{
    // Starting set; the team renames / recolours these in Project Settings. Written as the picker's
    // Hex sRGB so they are easy to compare; FLinearColor(FColor) converts sRGB to linear.
    const auto Hex = [](const TCHAR* Code) { return FLinearColor(FColor::FromHex(Code)); };
    Presets = {
        {TEXT("Stage / Hard Initiate（进图布置）"), Hex(TEXT("FFE100"))},
        {TEXT("Sub-stage 存档点"), Hex(TEXT("3FCF5A"))},
        {TEXT("对话 / 剧情演出"), Hex(TEXT("3A8DFF"))},
        {TEXT("临时 / 待修 / 调试"), Hex(TEXT("FF3B30"))},
    };
}

namespace VTGCommentColors
{
namespace
{
const FName Owner(TEXT("VTGCommentColors"));

/** The clicked comment plus every other comment selected with it (Blueprint editors only). */
TArray<TWeakObjectPtr<UEdGraphNode_Comment>> Targets(const UGraphNodeContextMenuContext* Context)
{
    TArray<TWeakObjectPtr<UEdGraphNode_Comment>> Out;
    auto* Clicked = Cast<UEdGraphNode_Comment>(const_cast<UEdGraphNode*>(Context->Node.Get()));
    if (Clicked) Out.Add(Clicked);
    if (const UBlueprint* Blueprint = Context->Blueprint.Get())
        if (TSharedPtr<IBlueprintEditor> Editor = FKismetEditorUtilities::GetIBlueprintEditorForObject(Blueprint, false))
            for (UObject* Selected : StaticCastSharedPtr<FBlueprintEditor>(Editor)->GetSelectedNodes())
                if (auto* Comment = Cast<UEdGraphNode_Comment>(Selected); Comment && Comment != Clicked) Out.Add(Comment);
    return Out;
}

void ExtendMenu()
{
    FToolMenuOwnerScoped Scope(Owner);
    // Registered per node class with the parent class as parent menu, so this also reaches the
    // comment subclasses other graph types use.
    UToolMenu* Menu = UToolMenus::Get()->ExtendMenu("GraphEditor.GraphNodeContextMenu.EdGraphNode_Comment");
    Menu->AddDynamicSection("VTGCommentColors", FNewToolMenuDelegate::CreateLambda([](UToolMenu* InMenu) {
        const auto* Context = InMenu->FindContext<UGraphNodeContextMenuContext>();
        if (!Context || !Cast<UEdGraphNode_Comment>(Context->Node.Get())) return;
        const TArray<TWeakObjectPtr<UEdGraphNode_Comment>> Nodes = Targets(Context);
        FToolMenuSection& Section = InMenu->AddSection("VTGCommentColors", LOCTEXT("Section", "颜色预设"));
        Section.AddSubMenu(
            "VTGCommentColorMenu", LOCTEXT("Menu", "Comment Color Preset（颜色预设）"),
            LOCTEXT("MenuTip", "一种颜色代表一种功能。选中多个框时一起改。预设在 Project Settings > Editor > VTG Comment Colors"),
            FNewToolMenuDelegate::CreateLambda([Nodes](UToolMenu* Sub) {
                FToolMenuSection& Choices = Sub->AddSection("Presets");
                const TArray<FVTGCommentColorPreset>& Presets = GetDefault<UVTGCommentColorSettings>()->Presets;
                for (int32 i = 0; i < Presets.Num(); ++i)
                {
                    const FLinearColor Color = Presets[i].Color;
                    const FText Label = FText::FromString(FString::Printf(TEXT("%d  %s  #%s"), i + 1, *Presets[i].Name, *Color.ToFColor(true).ToHex().Left(6)));
                    // A plain text entry on purpose: an entry with a custom swatch widget never ran its
                    // click in this menu, and this submenu does not draw icons, so the hex is the swatch.
                    Choices.AddMenuEntry(
                        FName(*FString::Printf(TEXT("Preset%d"), i)), Label, FText::GetEmpty(), FSlateIcon(),
                        FUIAction(FExecuteAction::CreateLambda([Nodes, Color] {
                            UE_LOG(LogTemp, Display, TEXT("VTG comment colour: applying %s to %d comment(s)"),
                                   *Color.ToString(), Nodes.Num());
                            const FScopedTransaction Transaction(LOCTEXT("Apply", "Comment Color Preset"));
                            for (const auto& Node : Nodes)
                                if (Node.IsValid()) Apply(Node.Get(), Color);
                        })));
                }
                FToolMenuSection& Edit = Sub->AddSection("Edit");
                Edit.AddMenuEntry("EditPresets", LOCTEXT("Edit", "改预设…"),
                                  LOCTEXT("EditTip", "打开 Project Settings > Editor > VTG Comment Colors"), FSlateIcon(),
                                  FUIAction(FExecuteAction::CreateLambda([] {
                                      FModuleManager::LoadModuleChecked<ISettingsModule>("Settings")
                                          .ShowViewer("Project", "Editor", "VTGCommentColorSettings");
                                  })));
            }));
    }));
}
}

FLinearColor Get(int32 Index)
{
    const TArray<FVTGCommentColorPreset>& Presets = GetDefault<UVTGCommentColorSettings>()->Presets;
    return Presets.IsValidIndex(Index) ? Presets[Index].Color : FLinearColor::White;
}

void Apply(UEdGraphNode_Comment* Comment, const FLinearColor& Color)
{
    if (!Comment) return;
    UE_LOG(LogTemp, Display, TEXT("VTG comment colour: %s %s -> %s"), *Comment->GetName(),
           *Comment->CommentColor.ToString(), *Color.ToString());
    Comment->Modify();
    Comment->CommentColor = Color;
    if (UBlueprint* Blueprint = FBlueprintEditorUtils::FindBlueprintForNode(Comment))
        FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
    else if (UEdGraph* Graph = Comment->GetGraph())
        Graph->MarkPackageDirty();
}

void Startup()
{
    if (IsRunningCommandlet()) return;
    UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateStatic(&ExtendMenu));
}

void Shutdown()
{
    if (UToolMenus* Menus = UToolMenus::TryGet()) Menus->UnregisterOwner(Owner);
}
}

#undef LOCTEXT_NAMESPACE
