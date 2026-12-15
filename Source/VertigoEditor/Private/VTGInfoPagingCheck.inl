#include "UI/VTGInfoInGamePage.h"
#include "UI/VTGTutorial.h"

/**
 * -run=VTGAlleyRepair -InfoPagingRuntime
 * Several-page cards and tutorials over a running dialogue, in a hand-built world (same harness as
 * DemoEndPage::Runtime). Nothing is saved: the three test rows live in memory only.
 */
namespace InfoPagingCheck
{
int32 Runtime()
{
	TGuardValue<bool> Scripts(GAllowActorScriptExecutionInEditor, true);
	if (!FSlateApplication::IsInitialized())
	{
		FSlateApplication::InitializeAsStandaloneApplication(FModuleManager::LoadModuleChecked<ISlateRHIRendererModule>(TEXT("SlateRHIRenderer")).CreateSlateRHIRenderer());
	}
	TGuardValue<FString> Config(GGameUserSettingsIni, FPaths::ProjectSavedDir() / TEXT("QA/InfoPaging/GameUserSettings.ini"));
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(GGameUserSettingsIni), true);
	TGuardValue<uint64> Frames(GFrameCounter, GFrameCounter);

	auto* PageSettings = GetMutableDefault<UVTGInfoPageSettings>();
	auto* TutorialSettings = GetMutableDefault<UVTGTutorialSettings>();
	TGuardValue<float> NoLock(PageSettings->ButtonLockSeconds, 0.f);
	TGuardValue<float> NoFade(PageSettings->CloseFadeSeconds, 0.f);
	TGuardValue<bool> Back(PageSettings->bAllowPageBack, true);
	TGuardValue<bool> Counter(PageSettings->bShowPageCounter, true);
	TGuardValue<EVTGInfoPageRestoreInput> Restore(PageSettings->RestoreInput, EVTGInfoPageRestoreInput::InDialogue);
	TGuardValue<bool> DuringDialogue(TutorialSettings->bAllowDuringDialogue, true);
	TGuardValue<float> Gap(TutorialSettings->MinSecondsBetweenCards, 20.f);

	auto* GI = NewObject<UVTGGameInstanceBase>(GEngine);
	GI->InitializeStandalone();
	auto* W = GI->GetWorld();
	auto* PC = W->SpawnActor<APlayerController>();
	auto* Local = NewObject<ULocalPlayer>(GEngine);
	GI->AddLocalPlayer(Local, FPlatformUserId::CreateFromInternalId(0));
	PC->SetPlayer(Local);
	W->AddController(PC);
	auto* TestViewport = NewObject<UGameViewportClient>(GEngine);
	TestViewport->Init(*GI->GetWorldContext(), GI, false);
	Local->ViewportClient = TestViewport;
	PC->SetInputMode(FInputModeGameOnly());
	PC->SetShowMouseCursor(false);
	auto* Pawn = W->SpawnActor<APawn>();
	PC->Possess(Pawn);
	auto* N = NewObject<UNarrativeComponent>(Pawn);
	Pawn->AddInstanceComponent(N);
	N->RegisterComponent();
	auto* D = NewObject<UDialogue>(N);
	auto* L = GI->GetSubsystem<UVTGLocalizationSubsystem>();
	check(L && L->SetLanguage(TEXT("en-US")));

	auto Step = [&]() { ++GFrameCounter; W->GetTimerManager().Tick(.016f); };
	auto Label = [](UVTGInfoInGamePage* Page, const TCHAR* Name) { return CastChecked<UTextBlock>(Page->GetWidgetFromName(Name))->GetText().ToString(); };
	auto Click = [](UVTGInfoInGamePage* Page, const TCHAR* Name) { CastChecked<UButton>(Page->GetWidgetFromName(Name))->OnClicked.Broadcast(); };
	// Cards the player has not closed yet.
	auto Open = [&]()
	{
		TArray<UVTGInfoInGamePage*> Result;
		for (TObjectIterator<UVTGInfoInGamePage> It; It; ++It)
		{
			if (IsValid(*It) && It->GetWorld() == W && !It->IsDismissed() && !It->HasAnyFlags(RF_ClassDefaultObject))
			{
				Result.Add(*It);
			}
		}
		return Result;
	};

	auto* PageTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/Widget/InfoPage/DT_InfoPages"));
	check(PageTable);
	const FName First(TEXT("Tutorial.Attack")), Second(TEXT("Combat"));
	const auto* SecondRow = PageTable->FindRow<FVTGInfoPageRow>(Second, TEXT("InfoPaging"));
	check(PageTable->FindRow<FVTGInfoPageRow>(First, TEXT("InfoPaging")) && SecondRow && !SecondRow->bReturnToMainMenu);

	// ---- 1. A two-page card: Next, counter, Back, and only the last page closes.
	{
		auto* Page = UVTGInfoInGamePage::ShowInfoPages(PC, {First, Second}, 500);
		check(Page);
		auto Slate = Page->TakeWidget();
		check(Page->GetPageCount() == 2 && Page->GetPageIndex() == 0 && Page->InfoPageId == First);
		checkf(Label(Page, TEXT("TextBlock_135")) == TEXT("Next"), TEXT("page 1 button reads %s"), *Label(Page, TEXT("TextBlock_135")));
		check(Label(Page, TEXT("InfoPageCounter")) == TEXT("1 / 2"));
		auto* BackButton = CastChecked<UButton>(Page->GetWidgetFromName(TEXT("InfoBack")));
		check(BackButton->GetVisibility() == ESlateVisibility::Hidden);
		{
			// Locked: a click straight after opening or turning does nothing.
			TGuardValue<float> Locked(PageSettings->ButtonLockSeconds, 60.f);
			Page->GoToPage(0);
			Click(Page, TEXT("Button_151"));
			check(Page->GetPageIndex() == 0 && !Page->IsDismissed());
		}
		Page->GoToPage(0);
		Click(Page, TEXT("Button_151"));
		check(Page->GetPageIndex() == 1 && Page->InfoPageId == Second && !Page->IsDismissed());
		check(Label(Page, TEXT("TextBlock_135")) == SecondRow->DismissLabel.ToString());
		check(Label(Page, TEXT("InfoPageCounter")) == TEXT("2 / 2"));
		check(BackButton->GetVisibility() == ESlateVisibility::Visible);
		Click(Page, TEXT("InfoBack"));
		check(Page->GetPageIndex() == 0 && Page->InfoPageId == First);
		check(L->SetLanguage(TEXT("zh-Hans")));
		check(Label(Page, TEXT("TextBlock_135")) == TEXT("下一页"));
		check(L->SetLanguage(TEXT("en-US")));
		{
			TGuardValue<bool> NoBack(PageSettings->bAllowPageBack, false);
			Page->GoToPage(1);
			check(BackButton->GetVisibility() == ESlateVisibility::Hidden);
			Click(Page, TEXT("InfoBack"));
			check(Page->GetPageIndex() == 1);
		}
		{
			TGuardValue<bool> NoCounter(PageSettings->bShowPageCounter, false);
			Page->GoToPage(1);
			check(Page->GetWidgetFromName(TEXT("InfoPageCounter"))->GetVisibility() == ESlateVisibility::Collapsed);
		}
		Click(Page, TEXT("Button_151"));
		check(Page->IsDismissed() && !PC->ShouldShowMouseCursor());
		// With a fade the card stays up, deaf, until the fade is over.
		TGuardValue<float> Fade(PageSettings->CloseFadeSeconds, 30.f);
		auto* Fading = UVTGInfoInGamePage::ShowInfoPage(PC, Second, 500);
		auto FadingSlate = Fading->TakeWidget();
		Click(Fading, TEXT("Button_151"));
		check(!Fading->IsDismissed());
		PageSettings->CloseFadeSeconds = 0.f;
		Fading->RemoveFromParent();
		Fading->MarkAsGarbage();
		UE_LOG(LogTemp, Display, TEXT("INFO PAGING PASS 1: Next / counter / Back, button lock, Allow Page Back and Show Page Counter switches, last page closes, fade holds the card."));
	}
	{
		// A one-page card is what it always was: no Back, no counter, one click closes.
		auto* Page = UVTGInfoInGamePage::ShowInfoPage(PC, Second, 500);
		check(Page && Page->GetPageCount() == 1);
		auto Slate = Page->TakeWidget();
		const UWidget* BackButton = Page->GetWidgetFromName(TEXT("InfoBack"));
		check(!BackButton || BackButton->GetVisibility() == ESlateVisibility::Collapsed);
		check(Label(Page, TEXT("TextBlock_135")) == SecondRow->DismissLabel.ToString());
		Click(Page, TEXT("Button_151"));
		check(Page->IsDismissed());
	}

	// ---- 2. Tutorials and a running dialogue.
	UDataTable* Tutorials = UVTGTutorialSubsystem::GetTable();
	check(Tutorials);
	const FName Plain(TEXT("ZZ_Check_Plain")), Dlg(TEXT("ZZ_Check_Dialogue")), Replies(TEXT("ZZ_Check_Replies"));
	{
		FVTGTutorialRow Row;
		Row.Style = EVTGTutorialStyle::Card;
		Row.CardPage = Second;
		Tutorials->AddRow(Plain, Row);
		Tutorials->AddRow(Replies, Row);
		Row.MorePages = {First};
		Row.bShowDuringDialogue = true;
		Row.bShowEveryTime = true;
		Tutorials->AddRow(Dlg, Row);
	}
	auto* Director = W->SpawnActor<AVTGTutorialDirector>();
	check(Director);
	Director->Open();
	auto Tick = [&]() { Director->TickActor(.1f, LEVELTICK_All, Director->PrimaryActorTick); };
	auto CloseAll = [&]()
	{
		for (UVTGInfoInGamePage* Page : Open())
		{
			// This world has no real viewport to build the page's Slate side (and so run Construct).
			auto Slate = Page->TakeWidget();
			for (int32 Clicks = 0; Clicks < Page->GetPageCount() && !Page->IsDismissed(); ++Clicks)
			{
				Click(Page, TEXT("Button_151"));
			}
			checkf(Page->IsDismissed(), TEXT("%s did not close after a click per page"), *Page->InfoPageId.ToString());
		}
	};
	Tick();

	N->CurrentDialogue = D;
	check(Director->IsPlayerInDialogue());
	// An ordinary tutorial waits the dialogue out, as before.
	check(Director->Request(Plain, false));
	Step(); Step(); Tick();
	checkf(Open().Num() == 0, TEXT("a tutorial without Show During Dialogue showed over the dialogue"));

	// The row's switch: shows over the dialogue, on the next frame, with both pages; the cursor the
	// dialogue had is given back when it closes.
	PC->SetShowMouseCursor(true);
	check(Director->Request(Dlg, false));
	check(Open().Num() == 0);
	Step(); Step();
	checkf(Open().Num() == 1 && Open()[0]->GetPageCount() == 2, TEXT("Show During Dialogue: %d cards"), Open().Num());
	CloseAll();
	checkf(PC->ShouldShowMouseCursor(), TEXT("the dialogue's cursor was not given back after the card"));

	// Show Every Time, and no card gap for a card over a dialogue: straight back up.
	check(UVTGTutorialSubsystem::HasSeenTutorial(W, Dlg));
	check(Director->Request(Dlg, false));
	Step(); Step();
	check(Open().Num() == 1);
	CloseAll();

	// The same card outside the dialogue rule set: the event can hold it back.
	check(Director->Request(Dlg, false, EVTGTutorialDialogueTiming::AfterDialogue));
	Step(); Step(); Tick();
	check(Open().Num() == 0);
	Director->HideHint(Dlg);

	// When Replies Appear: nothing until the dialogue offers the options.
	check(Director->Request(Replies, false, EVTGTutorialDialogueTiming::WhenRepliesAppear));
	Step(); Step(); Tick();
	check(Open().Num() == 0);
	N->OnDialogueRepliesAvailable.Broadcast(D, TArray<UDialogueNode_Player*>());
	check(Open().Num() == 0);
	Step(); Step();
	checkf(Open().Num() == 1 && Open()[0]->InfoPageId == Second, TEXT("When Replies Appear: %d cards"), Open().Num());
	CloseAll();

	// The master switch: nothing shows over a dialogue, whatever the row or the event says.
	{
		TGuardValue<bool> Off(TutorialSettings->bAllowDuringDialogue, false);
		check(Director->Request(Dlg, false, EVTGTutorialDialogueTiming::Now));
		Step(); Step(); Tick();
		checkf(Open().Num() == 0, TEXT("Allow Tutorials During Dialogue is off but a card showed"));
		Director->HideHint(Dlg);
	}

	// A plain-game card (no cursor before it) leaves no cursor behind.
	PC->SetShowMouseCursor(false);
	check(Director->Request(Dlg, false));
	Step(); Step();
	check(Open().Num() == 1);
	CloseAll();
	check(!PC->ShouldShowMouseCursor());

	// Dialogue over: the one that waited since the start shows now.
	N->CurrentDialogue = nullptr;
	Tick();
	checkf(Open().Num() == 1 && Open()[0]->GetPageCount() == 1, TEXT("after the dialogue: %d cards"), Open().Num());
	CloseAll();
	UE_LOG(LogTemp, Display, TEXT("INFO PAGING PASS 2: plain tutorial waits for the dialogue; Show During Dialogue shows next frame with all pages and gives the cursor back; Show Every Time; After Dialogue and When Replies Appear timings; master switch; queued card shows when the dialogue ends."));

	Director->Close();
	Tutorials->RemoveRow(Plain);
	Tutorials->RemoveRow(Dlg);
	Tutorials->RemoveRow(Replies);
	GI->RemoveLocalPlayer(Local);
	GI->Shutdown();
	W->DestroyWorld(false);
	GEngine->DestroyWorldContext(W);
	return 0;
}
}
