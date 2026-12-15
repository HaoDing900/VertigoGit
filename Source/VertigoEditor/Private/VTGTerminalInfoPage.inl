#include "UI/VTGTerminalInfoPage.h"
#include "UI/VTGTutorial.h"
#include "Components/ScrollBox.h"
#include "Components/Border.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ButtonSlot.h"
#include "Quest.h"
#include "UI/VTGActionHUD.h"
#include "UI/VTGInfoInGamePage.h"
#include "Slate/SObjectWidget.h"

/**
 * -run=VTGAlleyRepair -TerminalInfo [-VerifyOnly | -Runtime [-Preview]]
 * Turns the terminal's QUEST tab into INFO:
 *   1. WB_TabWidget_Quest derives from UVTGTerminalInfoPage and gets the left menu and three sections. The
 *      journal and its "No Quest." text are moved, not rebuilt, into SectionQuest.
 *   2. the tab label in WB_TabSwitcher reads INFO (widget index stays 1),
 *   3. BP_Player_Sa's plain TAB opens index 1 instead of Mail. New mail still goes straight to the mail.
 * Running it again keeps the layout as it is in the Designer. -Runtime drives the real terminal in a hand-built world;
 * -Preview also writes screenshots to Scripts/TerminalInfo.
 */
namespace TerminalInfo
{
const TCHAR* QuestPath = TEXT("/Game/Inventory/InventoryXBased/UMG/TabSwitcher/InTabWidget/WB_TabWidget_Quest");
const TCHAR* SwitcherPath = TEXT("/Game/Inventory/InventoryXBased/UMG/TabSwitcher/WB_TabSwitcher");
const TCHAR* PlayerPath = TEXT("/Game/ThirdPerson/Blueprints/BP_Player_Sa");
/** The Open Inventory call behind TAB when there is no unread mail. */
const TCHAR* OpenNode = TEXT("K2Node_CallFunction_122");

void Backup(UBlueprint* BP)
{
	const FString File = FPackageName::LongPackageNameToFilename(BP->GetOutermost()->GetName(), TEXT(".uasset"));
	const FString Copy = FPaths::ProjectSavedDir() / TEXT("QA/TerminalInfoBefore") / (BP->GetName() + TEXT(".uasset"));
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Copy), true);
	if (!IFileManager::Get().FileExists(*Copy))
	{
		check(IFileManager::Get().Copy(*Copy, *File) == COPY_OK);
	}
}

FText Keyed(const TCHAR* Key, const TCHAR* Source)
{
	return FText::ChangeKey(TEXT("VTG.WidgetLabels"), Key, FText::FromString(Source));
}

UTextBlock* Label(UWidgetTree* Tree, const TCHAR* Name, const TCHAR* Source, const TCHAR* Weight, int32 Size)
{
	auto* Text = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
	Text->SetText(Keyed(*(FString(TEXT("WB_TabWidget_Quest.")) + Name), Source));
	auto* Face = LoadObject<UFont>(nullptr, *(FString(TEXT("/Game/Fonts/Archivo/Archivo-")) + Weight + TEXT("_Font")));
	check(Face);
	Text->SetFont(FSlateFontInfo(Face, Size));
	Text->SetColorAndOpacity(FSlateColor(FLinearColor(.95f, .94f, .90f)));
	Text->bIsVariable = true;
	return Text;
}

void BuildLayout(UWidgetBlueprint* BP)
{
	auto* Tree = BP->WidgetTree.Get();
	auto* Root = CastChecked<UOverlay>(Tree->FindWidget(TEXT("Overlay_1")));
	auto* Journal = Tree->FindWidget(TEXT("W_NarrativeMenu_QuestJournal"));
	auto* NoQuest = Tree->FindWidget(TEXT("TextBlock_364"));
	check(Journal && NoQuest);

	// The same screen rectangle Save / Load uses (380..1532, 200..881 of 1080p) less its 28 padding,
	// starting under the tab's own name.
	auto* Layout = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("InfoLayout"));
	Layout->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	auto* LayoutSlot = Root->AddChildToOverlay(Layout);
	LayoutSlot->SetHorizontalAlignment(HAlign_Fill);
	LayoutSlot->SetVerticalAlignment(VAlign_Fill);
	LayoutSlot->SetPadding(FMargin(408, 262, 410, 224));

	auto* MenuSize = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("InfoMenuSize"));
	MenuSize->SetWidthOverride(220);
	MenuSize->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	auto* Menu = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("InfoMenu"));
	Menu->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	MenuSize->AddChild(Menu);
	Layout->AddChildToHorizontalBox(MenuSize)->SetPadding(FMargin(0, 0, 28, 0));

	FButtonStyle Style;
	auto Brush = [](const FLinearColor& Color)
	{
		FSlateBrush B;
		B.DrawAs = ESlateBrushDrawType::RoundedBox;
		B.TintColor = FSlateColor(Color);
		B.OutlineSettings = FSlateBrushOutlineSettings(FVector4(4, 4, 4, 4), FSlateColor(FLinearColor(1, 1, 1, .28f)), 1.f);
		B.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		return B;
	};
	Style.Normal = Brush(FLinearColor(.018f, .014f, .010f, .55f));
	Style.Hovered = Brush(FLinearColor(.16f, .14f, .12f, .65f));
	Style.Pressed = Brush(FLinearColor(.01f, .01f, .01f, .75f));
	Style.Disabled = Brush(FLinearColor(.018f, .014f, .010f, .25f));
	Style.NormalPadding = FMargin(0);
	Style.PressedPadding = FMargin(0);

	const TCHAR* Entries[][3] = {
		{TEXT("MenuQuest"), TEXT("MenuQuestLabel"), TEXT("Quest")},
		{TEXT("MenuCharacter"), TEXT("MenuCharacterLabel"), TEXT("Character")},
		{TEXT("MenuTutorial"), TEXT("MenuTutorialLabel"), TEXT("Tutorial")}};
	for (const auto& Entry : Entries)
	{
		auto* Button = Tree->ConstructWidget<UButton>(UButton::StaticClass(), Entry[0]);
		Button->bIsVariable = true;
		PRAGMA_DISABLE_DEPRECATION_WARNINGS
		Button->IsFocusable = false;
		PRAGMA_ENABLE_DEPRECATION_WARNINGS
		Button->SetStyle(Style);
		auto* Text = Label(Tree, Entry[1], Entry[2], TEXT("Medium"), 18);
		Button->SetContent(Text);
		auto* TextSlot = CastChecked<UButtonSlot>(Text->Slot);
		TextSlot->SetPadding(FMargin(18, 14));
		TextSlot->SetHorizontalAlignment(HAlign_Left);
		TextSlot->SetVerticalAlignment(VAlign_Center);
		Menu->AddChildToVerticalBox(Button)->SetPadding(FMargin(0, 0, 0, 10));
	}

	auto* Content = Tree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("InfoContent"));
	Content->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	Layout->AddChildToHorizontalBox(Content)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	auto Section = [&](const TCHAR* Name, ESlateVisibility Visibility)
	{
		auto* Panel = Tree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), Name);
		Panel->bIsVariable = true;
		Panel->SetVisibility(Visibility);
		auto* PanelSlot = Content->AddChildToOverlay(Panel);
		PanelSlot->SetHorizontalAlignment(HAlign_Fill);
		PanelSlot->SetVerticalAlignment(VAlign_Fill);
		return Panel;
	};
	auto Centre = [](UOverlaySlot* Slot)
	{
		Slot->SetHorizontalAlignment(HAlign_Center);
		Slot->SetVerticalAlignment(VAlign_Center);
		Slot->SetPadding(FMargin(0));
	};

	// Quest: the original widgets, moved. The journal carries 100 of its own padding on each side (40+20+40),
	// which the narrower column cannot spare.
	auto* Quest = Section(TEXT("SectionQuest"), ESlateVisibility::SelfHitTestInvisible);
	Journal->RemoveFromParent();
	auto* JournalSlot = Quest->AddChildToOverlay(Journal);
	JournalSlot->SetHorizontalAlignment(HAlign_Fill);
	JournalSlot->SetVerticalAlignment(VAlign_Fill);
	JournalSlot->SetPadding(FMargin(-100, -100, -80, -80));
	NoQuest->RemoveFromParent();
	Centre(Quest->AddChildToOverlay(NoQuest));

	auto* Character = Section(TEXT("SectionCharacter"), ESlateVisibility::Collapsed);
	Centre(Character->AddChildToOverlay(Label(Tree, TEXT("CharacterEmpty"), TEXT("No Character."), TEXT("Medium"), 25)));

	auto* Tutorial = Section(TEXT("SectionTutorial"), ESlateVisibility::Collapsed);
	auto* Columns = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("TutorialColumns"));
	Columns->bIsVariable = true;
	Columns->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	auto* ColumnsSlot = Tutorial->AddChildToOverlay(Columns);
	ColumnsSlot->SetHorizontalAlignment(HAlign_Fill);
	ColumnsSlot->SetVerticalAlignment(VAlign_Fill);
	auto Scroll = [&](const TCHAR* Name)
	{
		auto* Box = Tree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), Name);
		Box->bIsVariable = true;
		// Right mouse closes the terminal; a scroll box would otherwise eat it to drag.
		Box->SetAllowRightClickDragScrolling(false);
		return Box;
	};
	auto* ListSize = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("TutorialListSize"));
	ListSize->SetWidthOverride(250);
	ListSize->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	ListSize->AddChild(Scroll(TEXT("TutorialList")));
	Columns->AddChildToHorizontalBox(ListSize)->SetPadding(FMargin(0, 0, 18, 0));
	auto* Panel = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("TutorialDetailPanel"));
	Panel->SetBrushColor(FLinearColor(.018f, .014f, .010f, .55f));
	Panel->SetPadding(FMargin(24));
	Panel->SetContent(Scroll(TEXT("TutorialDetail")));
	Columns->AddChildToHorizontalBox(Panel)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	Centre(Tutorial->AddChildToOverlay(Label(Tree, TEXT("TutorialEmpty"), TEXT("No Tutorial."), TEXT("Medium"), 25)));
}

FProperty* TerminalPatchField(UStruct* Struct, const TCHAR* Prefix)
{
	for (TFieldIterator<FProperty> P(Struct); P; ++P)
	{
		if (P->GetName().StartsWith(Prefix))
		{
			return *P;
		}
	}
	return nullptr;
}

/** The menu is the top of the page's three text steps: caps and ExtraBold, over the Medium list and the smaller card text. */
void StyleMenu(UWidgetTree* Tree)
{
	auto* Face = LoadObject<UFont>(nullptr, TEXT("/Game/Fonts/Archivo/Archivo-ExtraBold_Font"));
	check(Face);
	for (const TCHAR* Name : {TEXT("MenuQuestLabel"), TEXT("MenuCharacterLabel"), TEXT("MenuTutorialLabel")})
	{
		auto* Text = CastChecked<UTextBlock>(Tree->FindWidget(Name));
		// Once only: after this the Designer owns it.
		if (Text->GetTextTransformPolicy() == ETextTransformPolicy::None)
		{
			Text->SetTextTransformPolicy(ETextTransformPolicy::ToUpper);
			Text->SetFont(FSlateFontInfo(Face, 19));
		}
	}
}

/** The INFO tab's label on the menu instance inside WB_TabSwitcher. */
FText* TabLabel(UWidgetBlueprint* BP)
{
	auto* Menu = BP->WidgetTree->FindWidget(TEXT("WB_TabSwitcher"));
	auto* Property = FindFProperty<FArrayProperty>(Menu->GetClass(), TEXT("Tabs"));
	auto* Entry = CastFieldChecked<FStructProperty>(Property->Inner);
	auto* Index = CastFieldChecked<FByteProperty>(TerminalPatchField(Entry->Struct, TEXT("WidgetIndex_")));
	auto* Text = CastFieldChecked<FTextProperty>(TerminalPatchField(Entry->Struct, TEXT("Text_")));
	FScriptArrayHelper Tabs(Property, Property->ContainerPtrToValuePtr<void>(Menu));
	for (int32 I = 0; I < Tabs.Num(); ++I)
	{
		if (Index->GetPropertyValue_InContainer(Tabs.GetRawPtr(I)) == 1)
		{
			return Text->ContainerPtrToValuePtr<FText>(Tabs.GetRawPtr(I));
		}
	}
	return nullptr;
}

int32 Run(bool bVerify)
{
	auto* Quest = LoadObject<UWidgetBlueprint>(nullptr, QuestPath);
	auto* Switcher = LoadObject<UWidgetBlueprint>(nullptr, SwitcherPath);
	auto* Player = LoadObject<UBlueprint>(nullptr, PlayerPath);
	check(Quest && Switcher && Player);
	auto* Open = AlleyFix::Node(Player->UbergraphPages[0], OpenNode);
	check(Open);
	auto* OpenIndex = Open->FindPinChecked(TEXT("ActiveTabIndex"));
	if (!bVerify)
	{
		Backup(Quest);
		Backup(Switcher);
		Backup(Player);
		Quest->ParentClass = UVTGTerminalInfoPage::StaticClass();
		if (!Quest->WidgetTree->FindWidget(TEXT("InfoLayout")))
		{
			BuildLayout(Quest);
		}
		StyleMenu(Quest->WidgetTree);
		FBlueprintEditorUtils::RefreshAllNodes(Quest);
		check(AlleyFix::Save(Quest));

		*TabLabel(Switcher) = Keyed(TEXT("WB_TabSwitcher.Tabs.Info"), TEXT("INFO"));
		check(AlleyFix::Save(Switcher));

		GetDefault<UEdGraphSchema_K2>()->TrySetDefaultValue(*OpenIndex, TEXT("1"));
		check(AlleyFix::Save(Player));
	}
	check(Quest->GeneratedClass->IsChildOf(UVTGTerminalInfoPage::StaticClass()));
	for (const TCHAR* Name : {TEXT("MenuQuest"), TEXT("MenuCharacter"), TEXT("MenuTutorial"), TEXT("SectionQuest"), TEXT("SectionCharacter"),
		TEXT("SectionTutorial"), TEXT("TutorialColumns"), TEXT("TutorialList"), TEXT("TutorialDetail"), TEXT("TutorialEmpty")})
	{
		checkf(Quest->WidgetTree->FindWidget(Name), TEXT("WB_TabWidget_Quest has no %s"), Name);
	}
	// "No Quest." is bound to the journal's visibility, so the two have to hide together.
	for (const TCHAR* Name : {TEXT("W_NarrativeMenu_QuestJournal"), TEXT("TextBlock_364")})
	{
		check(Quest->WidgetTree->FindWidget(Name)->GetParent() == Quest->WidgetTree->FindWidget(TEXT("SectionQuest")));
	}
	check(Quest->Bindings.Num() == 1 && Quest->Bindings[0].ObjectName == TEXT("TextBlock_364"));
	check(TabLabel(Switcher)->ToString() == TEXT("INFO"));
	checkf(OpenIndex->DefaultValue == TEXT("1"), TEXT("TAB opens index %s"), *OpenIndex->DefaultValue);
	UE_LOG(LogTemp, Display, TEXT("TERMINAL_INFO_PASS: Info page, label and default tab are in place"));
	return 0;
}

int32 Runtime(bool bRender)
{
	FEditorScriptExecutionGuard Guard;
	if (!FSlateApplication::IsInitialized())
	{
		FSlateApplication::InitializeAsStandaloneApplication(FModuleManager::LoadModuleChecked<ISlateRHIRendererModule>(TEXT("SlateRHIRenderer")).CreateSlateRHIRenderer());
	}
	TGuardValue<FString> Config(GGameUserSettingsIni, FPaths::ProjectSavedDir() / TEXT("QA/TerminalInfo/GameUserSettings.ini"));
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(GGameUserSettingsIni), true);
	TArray<FAssetData> Textures;
	FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get().GetAssetsByPath(TEXT("/Game/Inventory/InventoryXBased/UMG/Textures/Tabs"), Textures, true);
	for (const auto& Texture : Textures)
	{
		Texture.GetAsset();
	}

	auto* Settings = GetMutableDefault<UVTGTutorialSettings>();
	TGuardValue<bool> SeenOnly(Settings->bListUnseenInManual, false);
	auto* GI = NewObject<UVTGGameInstanceBase>(GEngine);
	GI->InitializeStandalone();
	auto* W = GI->GetWorld();
	check(W->SetGameMode(FURL(nullptr, TEXT("/Engine/Maps/Entry?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute)));
	auto* PC = W->SpawnActor<APlayerController>();
	auto* Local = NewObject<ULocalPlayer>(GEngine);
	GI->AddLocalPlayer(Local, FPlatformUserId::CreateFromInternalId(0));
	PC->SetPlayer(Local);
	W->AddController(PC);
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Pawn = W->SpawnActor<ACharacter>(LoadClass<ACharacter>(nullptr, *(FString(PlayerPath) + TEXT(".BP_Player_Sa_C"))), FTransform::Identity, Spawn);
	PC->Possess(Pawn);
	auto* Narrative = NewObject<UNarrativeComponent>(PC);
	PC->AddInstanceComponent(Narrative);
	Narrative->RegisterComponent();
	auto* Tutorials = GI->GetSubsystem<UVTGTutorialSubsystem>();
	auto* Languages = GI->GetSubsystem<UVTGLocalizationSubsystem>();
	check(Tutorials && Languages && Languages->SetLanguage(TEXT("en-US")));

	auto* Terminal = CreateWidget<UVTGTerminalWidget>(PC, LoadClass<UVTGTerminalWidget>(nullptr, *(FString(SwitcherPath) + TEXT(".WB_TabSwitcher_C"))));
	check(Terminal);
	Terminal->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	auto Slate = StaticCastSharedRef<SObjectWidget>(Terminal->TakeWidget());
	auto* Menu = CastChecked<UUserWidget>(Terminal->GetWidgetFromName(TEXT("WB_TabSwitcher")));
	auto* Pages = CastChecked<UWidgetSwitcher>(Terminal->GetWidgetFromName(TEXT("WidgetSwitcher_132")));

	TSharedRef<SWidget> Screen = Slate;
	auto Draw = [&](const TCHAR* Name)
	{
		if (!bRender)
		{
			return;
		}
		FWidgetRenderer Renderer(true);
		auto* Target = FWidgetRenderer::CreateTargetFor(FVector2D(1920, 1080), TF_Bilinear, true);
		for (int32 Frame = 0; Frame < 45; ++Frame)
		{
			++GFrameCounter;
			FlushAsyncLoading();
			FTSTicker::GetCoreTicker().Tick(1.f / 30);
			W->GetTimerManager().Tick(1.f / 30);
			W->GetLatentActionManager().BeginFrame();
			W->GetLatentActionManager().ProcessLatentActions(nullptr, 1.f / 30);
			Renderer.DrawWidget(Target, Screen, FVector2D(1920, 1080), 1.f / 30);
			FlushRenderingCommands();
		}
		FReadSurfaceDataFlags Flags(RCM_UNorm);
		Flags.SetLinearToGamma(false);
		TArray<FColor> Pixels;
		check(Target->GameThread_GetRenderTargetResource()->ReadPixels(Pixels, Flags));
		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(1920, 1080, Pixels, Png);
		check(FFileHelper::SaveArrayToFile(Png, *(FPaths::ProjectDir() / TEXT("Scripts/TerminalInfo") / (FString(Name) + TEXT(".png")))));
	};
	auto Press = [&](const FKey& Key)
	{
		return Slate->OnPreviewKeyDown(FGeometry(), FKeyEvent(Key, FModifierKeysState(), 0, false, 0, 0)).IsEventHandled();
	};
	auto CallWithIndex = [](UObject* Object, const TCHAR* Function, const TCHAR* Parameter, uint8 Value)
	{
		auto* F = Object->FindFunctionChecked(Function);
		FStructOnScope Args(F);
		FindFProperty<FByteProperty>(F, Parameter)->SetPropertyValue_InContainer(Args.GetStructMemory(), Value);
		Object->ProcessEvent(F, Args.GetStructMemory());
	};

	// Opens on Info > Quest, whatever section was left open last time.
	CallWithIndex(Terminal, TEXT("SetActiveTab"), TEXT("Index"), 1);
	CallWithIndex(Menu, TEXT("Set Active Button on Open"), TEXT("TabIndex"), 1);
	auto* Info = CastChecked<UVTGTerminalInfoPage>(Pages->GetActiveWidget());
	Info->SelectSection(EVTGTerminalInfoSection::Character);
	Terminal->SynchronizeInput(PC);
	check(Info->GetSection() == EVTGTerminalInfoSection::Quest);
	auto Shown = [&](const TCHAR* Name) { return Info->GetWidgetFromName(Name)->GetVisibility() != ESlateVisibility::Collapsed; };
	check(Shown(TEXT("SectionQuest")) && !Shown(TEXT("SectionCharacter")) && !Shown(TEXT("SectionTutorial")));
	Draw(TEXT("quest-empty"));

	// Keys go through the terminal's own preview handler, as in play. Q / E stay the tab switch.
	check(!Press(EKeys::Q) && !Press(EKeys::E));
	check(Press(EKeys::S) && Info->GetSection() == EVTGTerminalInfoSection::Character && !Shown(TEXT("SectionQuest")));
	Draw(TEXT("character"));
	check(Press(EKeys::Down) && Info->GetSection() == EVTGTerminalInfoSection::Tutorial);
	check(Info->GetListedTutorials().IsEmpty() && Shown(TEXT("TutorialEmpty")) && !Shown(TEXT("TutorialColumns")));
	Draw(TEXT("tutorial-empty"));

	// Seen and ticked shows; a seen hint does not.
	for (const TCHAR* Id : {TEXT("Attack"), TEXT("LeashOrRaw"), TEXT("Punch")})
	{
		Tutorials->MarkSeen(Id);
	}
	CastChecked<UButton>(Info->GetWidgetFromName(TEXT("MenuTutorial")))->OnClicked.Broadcast();
	check(Info->GetListedTutorials() == TArray<FName>({TEXT("Attack"), TEXT("LeashOrRaw")}) && Info->GetSelectedTutorial() == 0);
	check(!Shown(TEXT("TutorialEmpty")) && Shown(TEXT("TutorialColumns")));
	Draw(TEXT("tutorial"));
	check(Press(EKeys::D) && Press(EKeys::S) && Info->GetSelectedTutorial() == 1);
	Draw(TEXT("tutorial-two-pages"));
	check(Press(EKeys::S) && Info->GetSelectedTutorial() == 1 && Press(EKeys::A) && Press(EKeys::W) && Info->GetSection() == EVTGTerminalInfoSection::Character);
	Settings->bListUnseenInManual = true;
	check(UVTGTutorialSubsystem::GetManualTutorials(PC).Num() == 4);
	Settings->bListUnseenInManual = false;

	// Other tabs do not see the menu keys, and coming back keeps the section.
	CallWithIndex(Terminal, TEXT("SetActiveTab"), TEXT("Index"), 2);
	check(!Press(EKeys::S) && Info->GetSection() == EVTGTerminalInfoSection::Character);
	CallWithIndex(Terminal, TEXT("SetActiveTab"), TEXT("Index"), 1);

	// A quest that starts while another section is open: the journal fills in behind it and nothing leaks out.
	auto* QuestClass = LoadClass<UQuest>(nullptr, TEXT("/Game/Narrative/Quest/L1/Q_L1_May_StartLevel.Q_L1_May_StartLevel_C"));
	check(QuestClass && Narrative->BeginQuest(QuestClass));
	check(!Shown(TEXT("SectionQuest")));
	Info->SelectSection(EVTGTerminalInfoSection::Quest);
	check(Shown(TEXT("SectionQuest")));
	Draw(TEXT("quest"));
	if (Languages->SetLanguage(TEXT("zh-Hans")))
	{
		Draw(TEXT("quest-zh"));
		Info->SelectSection(EVTGTerminalInfoSection::Tutorial);
		Draw(TEXT("tutorial-zh"));
		Languages->SetLanguage(TEXT("en-US"));
	}
	if (bRender)
	{
		auto* Card = UVTGInfoInGamePage::ShowInfoPages(PC, {TEXT("Tutorial.Attack")}, 500);
		check(Card);
		Screen = Card->TakeWidget();
		Draw(TEXT("card"));
		// Chinese falls through to Noto inside the same font.
		if (Languages->SetLanguage(TEXT("zh-Hans")))
		{
			auto* Chinese = UVTGInfoInGamePage::ShowInfoPages(PC, {TEXT("Combat")}, 500);
			check(Chinese);
			Screen = Chinese->TakeWidget();
			Draw(TEXT("card-zh"));
			Languages->SetLanguage(TEXT("en-US"));
		}
		auto* Hud = CreateWidget<UVTGActionHUD>(PC, LoadClass<UVTGActionHUD>(nullptr, TEXT("/Game/Blueprints/Widget/WBP_Action.WBP_Action_C")));
		check(Hud);
		Screen = Hud->TakeWidget();
		Hud->RefreshHints();
		Draw(TEXT("hud"));
	}
	UE_LOG(LogTemp, Display, TEXT("TERMINAL_INFO_RUNTIME_PASS: opens on Quest, three sections, seen cards only, two-page card, W/S A/D, Q/E untouched"));
	Terminal->SetVisibility(ESlateVisibility::Collapsed);
	return 0;
}
}
