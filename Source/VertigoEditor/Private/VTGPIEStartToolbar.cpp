#include "VTGPIEStartToolbar.h"
#include "Editor.h"
#include "Engine/World.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "LevelEditorViewport.h"
#include "Styling/AppStyle.h"
#include "ToolMenus.h"
#include "VTGLevelHealth.h"
#include "VTGPIEStart.h"
#include "VTGSubStageStart.h"
#include "HAL/IConsoleManager.h"
#include "Story/VTGEdition.h"

#define LOCTEXT_NAMESPACE "VTGPIEStart"

namespace VTGPIEStartToolbar
{
namespace
{
const FName Owner(TEXT("VTGPIEStartToolbar"));
FDelegateHandle BeginHandle, EndHandle;

UWorld* EditorWorld() { return GEditor ? GEditor->GetEditorWorldContext().World() : nullptr; }
/** The UWorld object is named after the map, the same short name the PIE world reports. */
FString MapKey() { const UWorld* World = EditorWorld(); return World ? World->GetName() : FString(); }
UVTGPIEStartSettings* Settings() { return GetMutableDefault<UVTGPIEStartSettings>(); }

FName Read(const TMap<FString, FString>& Map)
{
    const FString* Value = Map.Find(MapKey());
    return Value ? FName(**Value) : NAME_None;
}
FName PickedStage() { return Read(Settings()->StageByMap); }
FName PickedSubStage() { return Read(Settings()->SubStageByMap); }

void Write(TMap<FString, FString>& Map, FName Value)
{
    if (Value.IsNone()) Map.Remove(MapKey());
    else Map.Add(MapKey(), Value.ToString());
    Settings()->SaveConfig();
}

/** The sub-stages worth offering for Stage: its own, plus any not filed under a stage. */
TArray<FName> SubStagesFor(const VTGLevelHealth::FStageTree& Tree, FName Stage)
{
    TArray<FName> Out;
    if (Stage.IsNone()) Out = Tree.AllSubStages();
    else
    {
        if (const TArray<FName>* Own = Tree.SubStages.Find(Stage)) Out = *Own;
        if (const TArray<FName>* Loose = Tree.SubStages.Find(NAME_None))
            for (FName Name : *Loose) Out.AddUnique(Name);
    }
    return Out;
}

void PickStage(FName Stage)
{
    Write(Settings()->StageByMap, Stage);
    // A sub-stage that belongs to another stage would silently fall to Default - drop it instead.
    if (!SubStagesFor(VTGLevelHealth::GatherStages(EditorWorld()), Stage).Contains(PickedSubStage()))
        Write(Settings()->SubStageByMap, NAME_None);
}

void AddRadio(FMenuBuilder& Menu, const FText& Label, const FText& Tip, TFunction<void()> Pick, TFunction<bool()> IsPicked)
{
    Menu.AddMenuEntry(Label, Tip, FSlateIcon(),
                      FUIAction(FExecuteAction::CreateLambda(MoveTemp(Pick)), FCanExecuteAction(),
                                FIsActionChecked::CreateLambda(MoveTemp(IsPicked))),
                      NAME_None, EUserInterfaceActionType::RadioButton);
}

TSharedRef<SWidget> StageMenu()
{
    const VTGLevelHealth::FStageTree Tree = VTGLevelHealth::GatherStages(EditorWorld());
    FMenuBuilder Menu(true, nullptr);
    Menu.BeginSection(NAME_None, LOCTEXT("StageSection", "下次 Play 从哪个 stage 开始"));
    AddRadio(Menu, LOCTEXT("StageDefault", "（关卡自己决定）"),
             LOCTEXT("StageDefaultTip", "不指定。和以前一样：BPLM 的 Test Stage，或者什么都没有"),
             [] { PickStage(NAME_None); }, [] { return PickedStage().IsNone(); });
    for (FName Stage : Tree.Stages)
        AddRadio(Menu, FText::FromName(Stage), FText::GetEmpty(), [Stage] { PickStage(Stage); },
                 [Stage] { return PickedStage() == Stage; });
    if (Tree.Stages.IsEmpty())
        Menu.AddMenuEntry(LOCTEXT("NoStages", "这张图的 Hard Initiate 里没有 stage switch"), FText::GetEmpty(), FSlateIcon(),
                          FUIAction(FExecuteAction(), FCanExecuteAction::CreateLambda([] { return false; })));
    Menu.EndSection();
    return Menu.MakeWidget();
}

TSharedRef<SWidget> SubStageMenu()
{
    const VTGLevelHealth::FStageTree Tree = VTGLevelHealth::GatherStages(EditorWorld());
    const TArray<FName> Options = SubStagesFor(Tree, PickedStage());
    FMenuBuilder Menu(true, nullptr);
    Menu.BeginSection(NAME_None, LOCTEXT("SubSection", "从哪个 sub-stage 开始（当成读了这个检查点的档）"));
    AddRadio(Menu, LOCTEXT("SubDefault", "Default（正常流程）"), LOCTEXT("SubDefaultTip", "不跳检查点，当成正常进图"),
             [] { Write(Settings()->SubStageByMap, NAME_None); }, [] { return PickedSubStage().IsNone(); });
    for (FName Sub : Options)
    {
        const bool bHasStart = AVTGSubStageStart::Find(EditorWorld(), Sub) != nullptr;
        AddRadio(Menu,
                 bHasStart ? FText::FromName(Sub) : FText::Format(LOCTEXT("SubNoStart", "{0}   （没有出生点）"), FText::FromName(Sub)),
                 bHasStart ? LOCTEXT("SubTip", "Sa 会被放到这个 sub-stage 的出生点")
                           : LOCTEXT("SubNoStartTip", "这个 sub-stage 没有 VTG Sub-Stage Start，Sa 会留在关卡里摆的位置"),
                 [Sub] { Write(Settings()->SubStageByMap, Sub); }, [Sub] { return PickedSubStage() == Sub; });
    }
    if (Options.IsEmpty())
        Menu.AddMenuEntry(LOCTEXT("NoSubs", "这个 stage 下面没有 sub-stage switch"), FText::GetEmpty(), FSlateIcon(),
                          FUIAction(FExecuteAction(), FCanExecuteAction::CreateLambda([] { return false; })));
    Menu.EndSection();
    Menu.BeginSection(NAME_None, LOCTEXT("WhereSection", "Sa 站在哪"));
    Menu.AddMenuEntry(LOCTEXT("Viewport", "从编辑器镜头位置出生"),
                      LOCTEXT("ViewportTip", "把 Sa 放到编辑器镜头正下方的地面上，朝向跟镜头一致。比出生点优先"),
                      FSlateIcon(),
                      FUIAction(FExecuteAction::CreateLambda([] {
                                    Settings()->bFromViewport = !Settings()->bFromViewport;
                                    Settings()->SaveConfig();
                                }),
                                FCanExecuteAction(), FIsActionChecked::CreateLambda([] { return Settings()->bFromViewport; })),
                      NAME_None, EUserInterfaceActionType::ToggleButton);
    Menu.EndSection();
    return Menu.MakeWidget();
}

/** The runtime reads the console variable, so the pick holds for Play, Simulate and travel alike. */
void ApplyEdition()
{
    if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("VTG.Demo")))
        Var->Set(Settings()->Edition, ECVF_SetByConsole);
}

void PickEdition(int32 Edition)
{
    Settings()->Edition = Edition;
    Settings()->SaveConfig();
    ApplyEdition();
}

TSharedRef<SWidget> EditionMenu()
{
    FMenuBuilder Menu(true, nullptr);
    Menu.BeginSection(NAME_None, LOCTEXT("EditionSection", "下次 Play 当成哪个版本"));
    AddRadio(Menu,
             FText::Format(LOCTEXT("EditionSetting", "跟工程设置（现在是{0}）"),
                           GetDefault<UVTGEditionSettings>()->bDemo ? LOCTEXT("EditionDemoWord", " Demo") : LOCTEXT("EditionFullWord", "正式版")),
             LOCTEXT("EditionSettingTip", "Project Settings > Game > VTG Edition 里的勾。打包用的就是它"), [] { PickEdition(-1); },
             [] { return Settings()->Edition < 0; });
    AddRadio(Menu, LOCTEXT("EditionDemo", "Demo"), LOCTEXT("EditionDemoTip", "Is Demo = true。只影响这台机器的编辑器，不改工程设置"),
             [] { PickEdition(1); }, [] { return Settings()->Edition == 1; });
    AddRadio(Menu, LOCTEXT("EditionFull", "正式版"), LOCTEXT("EditionFullTip", "Is Demo = false。只影响这台机器的编辑器，不改工程设置"),
             [] { PickEdition(0); }, [] { return Settings()->Edition == 0; });
    Menu.EndSection();
    return Menu.MakeWidget();
}

FText EditionLabel()
{
    return UVTGEditionLibrary::IsDemo() ? LOCTEXT("EditionLabelDemo", "版本: Demo") : LOCTEXT("EditionLabelFull", "版本: 正式版");
}

FText StageLabel()
{
    const FName Stage = PickedStage();
    return Stage.IsNone() ? LOCTEXT("StageLabelNone", "Stage: 默认") : FText::Format(LOCTEXT("StageLabel", "Stage: {0}"), FText::FromName(Stage));
}

FText SubLabel()
{
    const FName Sub = PickedSubStage();
    FText Text = Sub.IsNone() ? LOCTEXT("SubLabelNone", "Sub: Default") : FText::Format(LOCTEXT("SubLabel", "Sub: {0}"), FText::FromName(Sub));
    return Settings()->bFromViewport ? FText::Format(LOCTEXT("SubLabelCam", "{0} · 镜头"), Text) : Text;
}

void RegisterMenus()
{
    FToolMenuOwnerScoped Scope(Owner);
    UToolMenu* Toolbar = UToolMenus::Get()->ExtendMenu("LevelEditor.LevelEditorToolBar.PlayToolBar");
    FToolMenuSection& Section = Toolbar->FindOrAddSection("Play");
    FToolMenuEntry Stage = FToolMenuEntry::InitComboButton(
        "VTGPIEStage", FUIAction(), FOnGetContent::CreateStatic(&StageMenu), TAttribute<FText>::CreateStatic(&StageLabel),
        LOCTEXT("StageTip", "下次 Play 从哪个 stage 开始。名单是从这张图 BPLM 的 Hard Initiate 里读的"),
        FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Flag"));
    Stage.StyleNameOverride = "CalloutToolbar";
    Section.AddEntry(Stage);
    FToolMenuEntry Sub = FToolMenuEntry::InitComboButton(
        "VTGPIESubStage", FUIAction(), FOnGetContent::CreateStatic(&SubStageMenu), TAttribute<FText>::CreateStatic(&SubLabel),
        LOCTEXT("SubTipBar", "下次 Play 从哪个 sub-stage 开始（当成读了那个检查点的档），以及 Sa 站在哪"),
        FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Pin"));
    Sub.StyleNameOverride = "CalloutToolbar";
    Section.AddEntry(Sub);
    FToolMenuEntry Edition = FToolMenuEntry::InitComboButton(
        "VTGPIEEdition", FUIAction(), FOnGetContent::CreateStatic(&EditionMenu), TAttribute<FText>::CreateStatic(&EditionLabel),
        LOCTEXT("EditionTip", "下次 Play 当成 Demo 还是正式版（蓝图节点 Is Demo 读的就是这个）"),
        FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Package"));
    Edition.StyleNameOverride = "CalloutToolbar";
    Section.AddEntry(Edition);
}
}

void Startup()
{
    if (IsRunningCommandlet()) return;
    UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateStatic(&RegisterMenus));
    ApplyEdition();

    // Hand the pick to the runtime right before the PIE world is built; take it back afterwards so
    // nothing leaks into a later Simulate or a Standalone launch.
    BeginHandle = FEditorDelegates::PreBeginPIE.AddLambda([](bool) {
        FVTGPIEStart& Pick = FVTGPIEStart::Get();
        Pick = FVTGPIEStart();
        Pick.Map = FName(*MapKey());
        Pick.Stage = PickedStage();
        Pick.SubStage = PickedSubStage();
        Pick.bFromViewport = Settings()->bFromViewport && GCurrentLevelEditingViewportClient;
        if (Pick.bFromViewport)
            Pick.Viewport = FTransform(GCurrentLevelEditingViewportClient->GetViewRotation(),
                                       GCurrentLevelEditingViewportClient->GetViewLocation());
        Pick.bActive = !Pick.Stage.IsNone() || !Pick.SubStage.IsNone() || Pick.bFromViewport;
        if (Pick.bActive)
            UE_LOG(LogTemp, Display, TEXT("VTG LEVEL toolbar start: map=%s stage=%s subStage=%s fromCamera=%d"), *Pick.Map.ToString(),
                   *Pick.Stage.ToString(), *Pick.SubStage.ToString(), Pick.bFromViewport);
    });
    EndHandle = FEditorDelegates::EndPIE.AddLambda([](bool) { FVTGPIEStart::Get() = FVTGPIEStart(); });

    AVTGSubStageStart::SubStageOptionsProvider = [](const UWorld* World) {
        TArray<FString> Out;
        for (FName Name : VTGLevelHealth::GatherStages(World).AllSubStages()) Out.Add(Name.ToString());
        Out.Sort();
        return Out;
    };
}

void Shutdown()
{
    FEditorDelegates::PreBeginPIE.Remove(BeginHandle);
    FEditorDelegates::EndPIE.Remove(EndHandle);
    AVTGSubStageStart::SubStageOptionsProvider = nullptr;
    if (UToolMenus* Menus = UToolMenus::TryGet()) Menus->UnregisterOwner(Owner);
}
}

#undef LOCTEXT_NAMESPACE
