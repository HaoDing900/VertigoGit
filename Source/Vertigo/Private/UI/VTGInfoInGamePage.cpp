#include "UI/VTGInfoInGamePage.h"
#include "UI/VTGUIFont.h"

#include "Blueprint/WidgetTree.h"
#include "CommonInputBaseTypes.h"
#include "CommonInputSubsystem.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "NarrativeComponent.h"
#include "Widgets/SViewport.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/PanelWidget.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "Kismet/GameplayStatics.h"
#include "UI/VTGLocalizationSubsystem.h"
#include "Loading/VTGMediaLoadingPageSystem.h"
#if WITH_EDITOR
#include "TextureCompiler.h"
#endif

namespace VTGInfoPage
{
/** The pause menu's sub-page type, so the two read as one screen. */
FSlateFontInfo Font(const TCHAR* Weight, int32 Size)
{
	return FSlateFontInfo(VTGUIFont::Get(Weight), Size);
}
const FLinearColor Ink(.90f, .95f, .95f, 1.f);
const FLinearColor Accent(.55f, .73f, .76f, 1.f);
/** WBP_Action's hint metrics: a 45x45 glyph and an 18pt Medium label. */
constexpr float KeyIconSize = 45.f;
/** The largest text on any info page (the title). */
constexpr int32 MaxFontSize = 30;
constexpr int32 HintFontSize = 18;
/** PC_Game_VTG's own cursor switch (a Blueprint variable, read by name). */
const FName AllowCursorVariable(TEXT("AllowCursorOnScreen?"));
/** Back button and page counter, relative to the main button. */
constexpr float BackGap = 24.f;
constexpr float BackWidth = 180.f;
constexpr float CounterWidth = 200.f;
/** The text column's right edge on the 940-wide card. */
constexpr float ColumnRight = 840.f;

bool FindPage(FName PageId, FVTGInfoPageRow& OutRow)
{
	const auto* Settings = GetDefault<UVTGInfoPageSettings>();
	UDataTable* Table = Settings ? Settings->Pages.LoadSynchronous() : nullptr;
	if (!Table || PageId.IsNone())
	{
		return false;
	}
	if (const auto* Row = Table->FindRow<FVTGInfoPageRow>(PageId, TEXT("VTGInfoPage"), /*bWarnIfMissing=*/false))
	{
		OutRow = *Row;
		return true;
	}
	UE_LOG(LogTemp, Warning, TEXT("[VTGInfoPage] %s has no page row \"%s\"."), *Table->GetName(), *PageId.ToString());
	return false;
}

void CollectLines(FName PageId, TArray<FVTGInfoPageLineRow>& OutLines)
{
	const auto* Settings = GetDefault<UVTGInfoPageSettings>();
	UDataTable* Table = Settings ? Settings->Lines.LoadSynchronous() : nullptr;
	if (!Table)
	{
		return;
	}
	for (const auto& Pair : Table->GetRowMap())
	{
		const auto* Row = reinterpret_cast<const FVTGInfoPageLineRow*>(Pair.Value);
		if (Row && Row->Page == PageId)
		{
			OutLines.Add(*Row);
		}
	}
	OutLines.Sort([](const FVTGInfoPageLineRow& A, const FVTGInfoPageLineRow& B) { return A.Order < B.Order; });
}

/**
 * "Next" / "Back" on a several-page card. Not table text: every such card says the same two words, so they
 * follow the language the way the pause sub-pages do.
 */
FText PagingLabel(const UVTGLocalizationSubsystem* Languages, bool bNext)
{
	const bool bChinese = Languages && Languages->GetLanguage().StartsWith(TEXT("zh"));
	if (bChinese)
	{
		// 下一页 / 上一页
		return FText::AsCultureInvariant(bNext ? TEXT("下一页") : TEXT("上一页"));
	}
	return FText::AsCultureInvariant(bNext ? TEXT("Next") : TEXT("Back"));
}

/** The same short names WBP_Action prints, so a keyboard prompt reads alike on both. */
FText ShortKeyName(const FKey& Key)
{
	if (!Key.IsValid())
	{
		return FText::FromString(TEXT("-"));
	}
	if (Key == EKeys::LeftMouseButton) return FText::FromString(TEXT("LMB"));
	if (Key == EKeys::RightMouseButton) return FText::FromString(TEXT("RMB"));
	if (Key == EKeys::MiddleMouseButton) return FText::FromString(TEXT("MMB"));
	if (Key == EKeys::LeftControl || Key == EKeys::RightControl) return FText::FromString(TEXT("Ctrl"));
	if (Key == EKeys::LeftShift || Key == EKeys::RightShift) return FText::FromString(TEXT("Shift"));
	if (Key == EKeys::Gamepad_RightTrigger || Key == EKeys::Gamepad_RightTriggerAxis) return FText::FromString(TEXT("RT"));
	if (Key == EKeys::Gamepad_LeftTrigger || Key == EKeys::Gamepad_LeftTriggerAxis) return FText::FromString(TEXT("LT"));
	if (Key == EKeys::Gamepad_RightShoulder) return FText::FromString(TEXT("RB"));
	if (Key == EKeys::Gamepad_LeftShoulder) return FText::FromString(TEXT("LB"));
	return Key.GetDisplayName();
}
}

bool UVTGInfoInGamePage::FindPageRow(FName PageId, FVTGInfoPageRow& OutRow)
{
	return VTGInfoPage::FindPage(PageId, OutRow);
}

void UVTGInfoInGamePage::CollectPageLines(FName PageId, TArray<FVTGInfoPageLineRow>& OutLines)
{
	VTGInfoPage::CollectLines(PageId, OutLines);
}

void UVTGInfoInGamePage::SetInfoPageId(FName PageId)
{
	if (InfoPageId == PageId)
	{
		return;
	}
	InfoPageId = PageId;
	Refresh();
}

UVTGInfoInGamePage* UVTGInfoInGamePage::ShowInfoPage(const UObject* WorldContextObject, FName PageId, int32 ZOrder)
{
	return ShowInfoPages(WorldContextObject, TArray<FName>{PageId}, ZOrder);
}

UVTGInfoInGamePage* UVTGInfoInGamePage::ShowInfoPages(const UObject* WorldContextObject, const TArray<FName>& PageIds, int32 ZOrder)
{
	APlayerController* PC = UGameplayStatics::GetPlayerController(WorldContextObject, 0);
	if (!PC || PageIds.Num() == 0)
	{
		return nullptr;
	}
	// One asset serves every page; the id is what differs, so a caller never names a widget class.
	UClass* PageClass = LoadClass<UVTGInfoInGamePage>(nullptr, TEXT("/Game/Widget/InfoPage/WBP_InfoInGame.WBP_InfoInGame_C"));
	if (!PageClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("[VTGInfoPage] WBP_InfoInGame is missing."));
		return nullptr;
	}
	auto* Page = CreateWidget<UVTGInfoInGamePage>(PC, PageClass);
	if (!Page)
	{
		return nullptr;
	}
	Page->Pages = PageIds;
	Page->PageIndex = 0;
	Page->InfoPageId = PageIds[0];
	// Before the page (and its graph's Construct) touches input: this is what a close may give back.
	Page->TakeInputSnapshot(PC);
	Page->AddToViewport(ZOrder);
	// NativeConstruct runs the legacy Blueprint input setup. Claim the modal input only after
	// the page is in the viewport, so the final dialogue/game cursor cannot retain capture/focus.
	UGameplayStatics::SetGamePaused(PC, true);
	PC->SetShowMouseCursor(true);
	FInputModeUIOnly Mode;
	auto* Button = Cast<UButton>(Page->GetWidgetFromName(TEXT("Button_151")));
	Mode.SetWidgetToFocus(Button ? Button->TakeWidget() : Page->TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PC->SetInputMode(Mode);
	if (Button) Button->SetUserFocus(PC);
	return Page;
}

void UVTGInfoInGamePage::NativePreConstruct()
{
	Super::NativePreConstruct();
	// Fills the designer preview too, so the page is laid out against its real wording.
	Refresh();
}

void UVTGInfoInGamePage::NativeConstruct()
{
	Super::NativeConstruct();
	bDismissing=false;
	bClosing = false;
	bDestructed = false;
	SetRenderOpacity(1.f);
	LockedUntil = FPlatformTime::Seconds() + GetDefault<UVTGInfoPageSettings>()->ButtonLockSeconds;
	if(auto* Button=Cast<UButton>(GetWidgetFromName(TEXT("Button_151"))))
	{
		// The widget graph's own On Clicked removes the page whatever page it is on, which a several-page
		// card cannot have. This class owns the click; the graph's Destruct still does its hand-back
		// (un-pause, cursor, input mode) when the page really goes.
		Button->OnClicked.Clear();
		Button->OnClicked.AddUniqueDynamic(this,&ThisClass::DismissPage);
	}
	if (auto* GameInstance = GetGameInstance())
	{
		Languages = GameInstance->GetSubsystem<UVTGLocalizationSubsystem>();
	}
	if (Languages)
	{
		Languages->OnLanguageChanged.AddUniqueDynamic(this, &ThisClass::HandleLanguageChanged);
	}
	Refresh();
}

bool UVTGInfoInGamePage::IsButtonLocked() const
{
	return FPlatformTime::Seconds() < LockedUntil;
}

void UVTGInfoInGamePage::GoToPage(int32 Index)
{
	if (Pages.Num() == 0 || bClosing || bDismissing)
	{
		return;
	}
	PageIndex = FMath::Clamp(Index, 0, Pages.Num() - 1);
	InfoPageId = Pages[PageIndex];
	LockedUntil = FPlatformTime::Seconds() + GetDefault<UVTGInfoPageSettings>()->ButtonLockSeconds;
	Refresh();
	// A click on Back (not focusable) can leave nothing focused; Enter / A must keep meaning "next".
	if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("Button_151"))))
	{
		if (APlayerController* PC = GetOwningPlayer())
		{
			Button->SetUserFocus(PC);
		}
	}
}

void UVTGInfoInGamePage::DismissPage()
{
	if (bDismissing || bClosing || IsButtonLocked())
	{
		return;
	}
	if (PageIndex < GetPageCount() - 1)
	{
		GoToPage(PageIndex + 1);
		return;
	}
	FVTGInfoPageRow Row;VTGInfoPage::FindPage(InfoPageId,Row);
	// An ending page leaves the level: nothing behind it to protect, so it goes at once.
	const float Fade = Row.bReturnToMainMenu ? 0.f : GetDefault<UVTGInfoPageSettings>()->CloseFadeSeconds;
	if (Fade <= 0.f)
	{
		FinishClose();
		return;
	}
	bClosing = true;
	ClosingSince = FPlatformTime::Seconds();
}

void UVTGInfoInGamePage::HandleBackClicked()
{
	if (GetDefault<UVTGInfoPageSettings>()->bAllowPageBack && PageIndex > 0)
	{
		GoToPage(PageIndex - 1);
	}
}

void UVTGInfoInGamePage::FinishClose()
{
	if(bDismissing)return;
	bDismissing=true;
	bClosing = false;
	FVTGInfoPageRow Row;VTGInfoPage::FindPage(InfoPageId,Row);
	auto* PC=GetOwningPlayer();
	if (Row.bReturnToMainMenu)
	{
		Before.bValid = false; // leaving the level: nothing to give back
	}
	RemoveFromParent();
	if (!PC)
	{
		return;
	}
	if(Row.bReturnToMainMenu)
	{
		UGameplayStatics::SetGamePaused(PC,false);
		PC->SetInputMode(FInputModeGameOnly());PC->SetShowMouseCursor(false);
		UVTGMediaLoadingPageSystem::OpenLevelWithLoadingScreenByName(PC,TEXT("M_MainMenu"));
		return;
	}
	UGameplayStatics::SetGamePaused(PC, false);
	if (!bDestructed)
	{
		// Something still holds the Slate widget, so Destruct (where the widget graph hands input back)
		// has not run yet. Do not leave the player on a UI-only mode pointing at a removed page meanwhile.
		PC->SetShowMouseCursor(false);
		PC->SetInputMode(FInputModeGameOnly());
		if (ShouldRestoreInput())
		{
			RestoreInputSnapshot(PC);
		}
	}
}

void UVTGInfoInGamePage::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	if (!bClosing)
	{
		return;
	}
	// Real time: the card has the game paused.
	const float Fade = FMath::Max(GetDefault<UVTGInfoPageSettings>()->CloseFadeSeconds, KINDA_SMALL_NUMBER);
	const float Alpha = float(FPlatformTime::Seconds() - ClosingSince) / Fade;
	SetRenderOpacity(FMath::Clamp(1.f - Alpha, 0.f, 1.f));
	if (Alpha >= 1.f)
	{
		FinishClose();
	}
}

FReply UVTGInfoInGamePage::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent)
{
	if (bClosing)
	{
		// The press that closed the card (and its repeats) stops here, not on whatever is behind it.
		return FReply::Handled();
	}
	const auto* Settings = GetDefault<UVTGInfoPageSettings>();
	if (GetPageCount() > 1 && Settings->bPageWithKeys)
	{
		const FKey Key = KeyEvent.GetKey();
		if (Key == EKeys::Right || Key == EKeys::D || Key == EKeys::Gamepad_DPad_Right || Key == EKeys::Gamepad_RightShoulder
			|| Key == EKeys::Gamepad_LeftStick_Right)
		{
			// Never past the last page: closing takes the button.
			if (PageIndex < GetPageCount() - 1 && !IsButtonLocked())
			{
				GoToPage(PageIndex + 1);
			}
			return FReply::Handled();
		}
		if (Key == EKeys::Left || Key == EKeys::A || Key == EKeys::Gamepad_DPad_Left || Key == EKeys::Gamepad_LeftShoulder
			|| Key == EKeys::Gamepad_LeftStick_Left)
		{
			HandleBackClicked();
			return FReply::Handled();
		}
	}
	return Super::NativeOnKeyDown(Geometry, KeyEvent);
}

void UVTGInfoInGamePage::NativeDestruct()
{
	if (Languages)
	{
		Languages->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
	}
	// The widget graph's Destruct runs in here: un-pause, cursor off, gameplay input.
	Super::NativeDestruct();
	bDestructed = true;
	// Only when the player closed it. A page torn down with its level has nothing to go back to.
	if (bDismissing && ShouldRestoreInput())
	{
		if (APlayerController* PC = GetOwningPlayer())
		{
			RestoreInputSnapshot(PC);
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Input before / after

void UVTGInfoInGamePage::TakeInputSnapshot(APlayerController* PC)
{
	Before = FInputSnapshot();
	UWorld* World = PC ? PC->GetWorld() : nullptr;
	if (!World)
	{
		return;
	}
	Before.bValid = true;
	Before.bShowCursor = PC->ShouldShowMouseCursor();
	// PC_Game_VTG keeps its own cursor switch, which the widget graph clears on close.
	if (const FBoolProperty* Allow = FindFProperty<FBoolProperty>(PC->GetClass(), VTGInfoPage::AllowCursorVariable))
	{
		Before.bHasAllowCursor = true;
		Before.bAllowCursor = Allow->GetPropertyValue_InContainer(PC);
	}
	UGameViewportClient* Viewport = World->GetGameViewport();
	if (Viewport)
	{
		Before.bIgnoreInput = Viewport->IgnoreInput();
		Before.Capture = Viewport->GetMouseCaptureMode();
		Before.Lock = Viewport->GetMouseLockMode();
		Before.bHideCursorDuringCapture = Viewport->HideCursorDuringCapture();
	}
	TSharedPtr<SWidget> Focused;
	if (const ULocalPlayer* Local = PC->GetLocalPlayer())
	{
		if (const TSharedPtr<const FSlateUser> User = Local->GetSlateUser())
		{
			Focused = User->GetFocusedWidget();
		}
	}
	Before.Focus = Focused;
	const TSharedPtr<SWidget> GameWidget = Viewport ? StaticCastSharedPtr<SWidget>(Viewport->GetGameViewportWidget()) : nullptr;
	Before.bPlainGame = !Before.bShowCursor && !Before.bIgnoreInput && (!Focused.IsValid() || Focused == GameWidget);
	auto InDialogue = [](AActor* Actor)
	{
		auto* Narrative = Actor ? Actor->FindComponentByClass<UNarrativeComponent>() : nullptr;
		return Narrative && Narrative->IsInDialogue();
	};
	Before.bInDialogue = InDialogue(PC) || InDialogue(PC->GetPawn());
}

bool UVTGInfoInGamePage::ShouldRestoreInput() const
{
	if (!Before.bValid || Before.bPlainGame)
	{
		return false;
	}
	switch (GetDefault<UVTGInfoPageSettings>()->RestoreInput)
	{
	case EVTGInfoPageRestoreInput::Always: return true;
	case EVTGInfoPageRestoreInput::InDialogue: return Before.bInDialogue;
	default: return false;
	}
}

void UVTGInfoInGamePage::RestoreInputSnapshot(APlayerController* PC) const
{
	UWorld* World = PC ? PC->GetWorld() : nullptr;
	if (!World)
	{
		return;
	}
	// The same four viewport values an input mode sets, put back as they were, rather than guessing which
	// mode the dialogue UI had asked for.
	if (UGameViewportClient* Viewport = World->GetGameViewport())
	{
		Viewport->SetIgnoreInput(Before.bIgnoreInput);
		Viewport->SetMouseCaptureMode(Before.Capture);
		Viewport->SetMouseLockMode(Before.Lock);
		Viewport->SetHideCursorDuringCapture(Before.bHideCursorDuringCapture);
	}
	if (Before.bHasAllowCursor)
	{
		if (const FBoolProperty* Allow = FindFProperty<FBoolProperty>(PC->GetClass(), VTGInfoPage::AllowCursorVariable))
		{
			Allow->SetPropertyValue_InContainer(PC, Before.bAllowCursor);
		}
	}
	PC->SetShowMouseCursor(Before.bShowCursor);
	const TSharedPtr<SWidget> Focus = Before.Focus.Pin();
	if (Focus.IsValid() && FSlateApplication::IsInitialized())
	{
		if (const ULocalPlayer* Local = PC->GetLocalPlayer())
		{
			if (const TSharedPtr<const FSlateUser> User = Local->GetSlateUser())
			{
				FSlateApplication::Get().SetUserFocus(User->GetUserIndex(), Focus, EFocusCause::SetDirectly);
			}
		}
	}
	UE_LOG(LogTemp, Log, TEXT("[VTGInfoPage] Input handed back after %s: cursor=%d focus=%s."), *InfoPageId.ToString(),
		Before.bShowCursor, Focus.IsValid() ? *Focus->GetTypeAsString() : TEXT("(gone)"));
}

void UVTGInfoInGamePage::HandleLanguageChanged(const FString& Language)
{
	Refresh();
}

void UVTGInfoInGamePage::Refresh()
{
	FVTGInfoPageRow Page;
	const bool bFound = VTGInfoPage::FindPage(InfoPageId, Page);

	auto Fill = [this](const TCHAR* Name, const FText& Value, bool bHideWhenEmpty)
	{
		auto* Label = Cast<UTextBlock>(GetWidgetFromName(Name));
		if (!Label)
		{
			return;
		}
		Label->SetText(Value);
		if (bHideWhenEmpty)
		{
			Label->SetVisibility(Value.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
		}
	};
	Fill(TEXT("InfoBreadcrumb"), Page.Breadcrumb, /*bHideWhenEmpty=*/true);
	Fill(TEXT("TutorialName"), Page.Title, /*bHideWhenEmpty=*/true);
	Fill(TEXT("TextBlock_115"), Page.Body, /*bHideWhenEmpty=*/true);
	// Until the last page the button turns the page; only there is it this page's own closing label.
	const bool bLastPage = PageIndex >= GetPageCount() - 1;
	Fill(TEXT("TextBlock_135"), bLastPage ? Page.DismissLabel : VTGInfoPage::PagingLabel(Languages, /*bNext=*/true), /*bHideWhenEmpty=*/false);
	ApplyPicture(Page);
	RefreshPaging();
	// No text on an info page above MaxFontSize, whatever the widget asset says (its title was 40-odd).
	if (WidgetTree)
	{
		WidgetTree->ForEachWidget([](UWidget* Widget)
		{
			if (auto* Text = Cast<UTextBlock>(Widget))
			{
				FSlateFontInfo Font = Text->GetFont();
				if (Font.Size > VTGInfoPage::MaxFontSize)
				{
					Font.Size = VTGInfoPage::MaxFontSize;
					Text->SetFont(Font);
				}
			}
		});
	}
	if (!bFound)
	{
		// The frame and the close button stay up: a missing row must not trap the player behind a
		// page with nothing to press.
		UE_LOG(LogTemp, Warning, TEXT("[VTGInfoPage] %s showing unknown page \"%s\"."), *GetName(), *InfoPageId.ToString());
	}
	BuildLines();
}

void UVTGInfoInGamePage::RefreshPaging()
{
	const auto* Settings = GetDefault<UVTGInfoPageSettings>();
	auto* Back = Cast<UButton>(GetWidgetFromName(TEXT("InfoBack")));
	auto* Counter = Cast<UTextBlock>(GetWidgetFromName(TEXT("InfoPageCounter")));
	if (GetPageCount() <= 1)
	{
		if (Back)
		{
			Back->SetVisibility(ESlateVisibility::Collapsed);
		}
		if (Counter)
		{
			Counter->SetVisibility(ESlateVisibility::Collapsed);
		}
		return;
	}
	auto* Main = Cast<UButton>(GetWidgetFromName(TEXT("Button_151")));
	auto* Panel = Cast<UCanvasPanel>(GetWidgetFromName(TEXT("InfoPanel")));
	if (!Main || !Panel || !WidgetTree)
	{
		return;
	}
	// Laid out from where the main button actually is, so moving it in the widget asset moves these too.
	const auto* MainSlot = Cast<UCanvasPanelSlot>(Main->Slot);
	const FVector2D MainAt = MainSlot ? MainSlot->GetPosition() : FVector2D(100.f, 626.f);
	const FVector2D MainSize = MainSlot ? MainSlot->GetSize() : FVector2D(240.f, 62.f);
	const auto* MainLabel = Cast<UTextBlock>(GetWidgetFromName(TEXT("TextBlock_135")));

	if (!Back)
	{
		Back = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("InfoBack"));
		Back->SetStyle(Main->GetStyle());
		// Focus stays on the main button, so Enter / A always means "next".
		PRAGMA_DISABLE_DEPRECATION_WARNINGS
		Back->IsFocusable = false;
		PRAGMA_ENABLE_DEPRECATION_WARNINGS
		auto* Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("InfoBackLabel"));
		Label->SetFont(MainLabel ? MainLabel->GetFont() : VTGInfoPage::Font(TEXT("Medium"), 22));
		Label->SetColorAndOpacity(FSlateColor(VTGInfoPage::Ink));
		Label->SetJustification(ETextJustify::Center);
		Back->SetContent(Label);
		if (auto* LabelSlot = Cast<UButtonSlot>(Label->Slot))
		{
			LabelSlot->SetPadding(FMargin(16, 12));
		}
		Panel->AddChildToCanvas(Back);
		Back->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleBackClicked);
	}
	if (auto* BackSlot = Cast<UCanvasPanelSlot>(Back->Slot))
	{
		BackSlot->SetAnchors(FAnchors(0.f, 0.f));
		BackSlot->SetPosition(FVector2D(MainAt.X + MainSize.X + VTGInfoPage::BackGap, MainAt.Y));
		BackSlot->SetSize(FVector2D(VTGInfoPage::BackWidth, MainSize.Y));
	}
	if (auto* Label = Cast<UTextBlock>(GetWidgetFromName(TEXT("InfoBackLabel"))))
	{
		Label->SetText(VTGInfoPage::PagingLabel(Languages, /*bNext=*/false));
	}
	// Hidden, not collapsed, on page one: nothing else moves when it appears.
	Back->SetVisibility(Settings->bAllowPageBack && PageIndex > 0 ? ESlateVisibility::Visible : ESlateVisibility::Hidden);

	if (!Counter)
	{
		Counter = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("InfoPageCounter"));
		Counter->SetFont(VTGInfoPage::Font(TEXT("Medium"), VTGInfoPage::HintFontSize));
		Counter->SetColorAndOpacity(FSlateColor(VTGInfoPage::Accent));
		Counter->SetJustification(ETextJustify::Right);
		Panel->AddChildToCanvas(Counter);
	}
	if (auto* CounterSlot = Cast<UCanvasPanelSlot>(Counter->Slot))
	{
		constexpr float LineHeight = 28.f;
		CounterSlot->SetAnchors(FAnchors(0.f, 0.f));
		CounterSlot->SetPosition(FVector2D(VTGInfoPage::ColumnRight - VTGInfoPage::CounterWidth, MainAt.Y + (MainSize.Y - LineHeight) * .5f));
		CounterSlot->SetSize(FVector2D(VTGInfoPage::CounterWidth, LineHeight));
	}
	Counter->SetText(FText::AsCultureInvariant(FString::Printf(TEXT("%d / %d"), PageIndex + 1, GetPageCount())));
	Counter->SetVisibility(Settings->bShowPageCounter ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

UTexture2D* UVTGInfoInGamePage::LoadPicture(const TSoftObjectPtr<UTexture2D>& Picture)
{
	UTexture2D* Texture = Picture.LoadSynchronous();
#if WITH_EDITOR
	if (Texture)
	{
		UTexture* Building = Texture;
		FTextureCompilingManager::Get().FinishCompilation(MakeArrayView(&Building, 1));
	}
#endif
	return Texture;
}

void UVTGInfoInGamePage::ApplyPicture(const FVTGInfoPageRow& Page)
{
	// The text column (body + key lines) is VerticalBox_25: 740 wide at x100, y272, 330 tall. With a picture
	// it gives up its right side; the picture stands in that space, top-aligned with the body.
	constexpr float ColumnLeft = 100.f, ColumnTop = 272.f, ColumnWidth = 740.f, ColumnHeight = 330.f, Gap = 40.f;
	auto* Column = Cast<UCanvasPanelSlot>(GetWidgetFromName(TEXT("VerticalBox_25")) ? GetWidgetFromName(TEXT("VerticalBox_25"))->Slot : nullptr);
	auto* Panel = Cast<UCanvasPanel>(GetWidgetFromName(TEXT("InfoPanel")));
	UTexture2D* Texture = LoadPicture(Page.Picture);
	auto* Picture = Cast<UImage>(GetWidgetFromName(TEXT("InfoPicture")));
	if (!Texture || !Column || !Panel || !WidgetTree)
	{
		if (Column)
		{
			Column->SetSize(FVector2D(ColumnWidth, ColumnHeight));
		}
		if (Picture)
		{
			Picture->SetVisibility(ESlateVisibility::Collapsed);
		}
		return;
	}
	if (!Picture)
	{
		Picture = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("InfoPicture"));
		Panel->AddChildToCanvas(Picture);
	}
	const float Width = FMath::Clamp(Page.PictureWidth, 80.f, 460.f);
	const float Aspect = Texture->GetSizeX() > 0 ? float(Texture->GetSizeY()) / Texture->GetSizeX() : 1.f;
	const FVector2D Size = Width * Aspect > ColumnHeight ? FVector2D(ColumnHeight / Aspect, ColumnHeight) : FVector2D(Width, Width * Aspect);
	Picture->SetBrushFromTexture(Texture, /*bMatchSize=*/false);
	Picture->SetDesiredSizeOverride(Size);
	Picture->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (auto* PictureSlot = Cast<UCanvasPanelSlot>(Picture->Slot))
	{
		PictureSlot->SetAnchors(FAnchors(0.f, 0.f));
		PictureSlot->SetPosition(FVector2D(ColumnLeft + ColumnWidth - Size.X, ColumnTop));
		PictureSlot->SetSize(Size);
	}
	Column->SetSize(FVector2D(ColumnWidth - Size.X - Gap, ColumnHeight));
}

void UVTGInfoInGamePage::BuildLines()
{
	LineBox = Cast<UPanelWidget>(GetWidgetFromName(TEXT("InfoHints")));
	if (!LineBox || !WidgetTree)
	{
		return;
	}
	LineBox->ClearChildren();

	TArray<FVTGInfoPageLineRow> Lines;
	VTGInfoPage::CollectLines(InfoPageId, Lines);
	LineBox->SetVisibility(Lines.Num() > 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);

	for (int32 Index = 0; Index < Lines.Num(); ++Index)
	{
		const FVTGInfoPageLineRow& Line = Lines[Index];
		auto* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(),
			*FString::Printf(TEXT("InfoHintRow_%d"), Index));

		// A fixed box for the glyph keeps every label on one left edge, whether the prompt came back
		// as a picture or as text.
		auto* KeySize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(),
			*FString::Printf(TEXT("InfoHintKeyBox_%d"), Index));
		// At least one glyph wide so labels line up; a wide key (Space) takes what it needs instead of being squeezed.
		KeySize->SetMinDesiredWidth(VTGInfoPage::KeyIconSize);
		KeySize->SetHeightOverride(VTGInfoPage::KeyIconSize);
		auto* KeyStack = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(),
			*FString::Printf(TEXT("InfoHintKeyStack_%d"), Index));
		auto* Icon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(),
			*FString::Printf(TEXT("InfoHintKeyIcon_%d"), Index));
		auto* KeyText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(),
			*FString::Printf(TEXT("InfoHintKeyText_%d"), Index));
		KeyText->SetFont(VTGInfoPage::Font(TEXT("Medium"), VTGInfoPage::HintFontSize));
		KeyText->SetColorAndOpacity(FSlateColor(VTGInfoPage::Accent));
		KeyText->SetJustification(ETextJustify::Center);
		ApplyKeyPrompt(Icon, KeyText, Line);
		// The glyph at its own proportions, KeyIconSize tall. Filling the box used to stretch it to a square,
		// which flattened the mouse.
		FSlateBrush Glyph = Icon->GetBrush();
		if (Glyph.ImageSize.Y > 0.f)
		{
			Glyph.ImageSize *= VTGInfoPage::KeyIconSize / Glyph.ImageSize.Y;
			Icon->SetBrush(Glyph);
		}
		if (auto* IconSlot = Cast<UHorizontalBoxSlot>(KeyStack->AddChild(Icon)))
		{
			IconSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
			IconSlot->SetHorizontalAlignment(HAlign_Left);
			IconSlot->SetVerticalAlignment(VAlign_Center);
		}
		if (auto* TextSlot = Cast<UHorizontalBoxSlot>(KeyStack->AddChild(KeyText)))
		{
			TextSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			TextSlot->SetVerticalAlignment(VAlign_Center);
		}
		KeySize->AddChild(KeyStack);

		auto* Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(),
			*FString::Printf(TEXT("InfoHintLabel_%d"), Index));
		Label->SetText(Line.Label);
		Label->SetFont(VTGInfoPage::Font(TEXT("Medium"), VTGInfoPage::HintFontSize));
		Label->SetColorAndOpacity(FSlateColor(VTGInfoPage::Ink));
		Label->SetAutoWrapText(true);

		if (auto* KeySlot = Cast<UHorizontalBoxSlot>(Row->AddChild(KeySize)))
		{
			KeySlot->SetVerticalAlignment(VAlign_Center);
		}
		if (auto* LabelSlot = Cast<UHorizontalBoxSlot>(Row->AddChild(Label)))
		{
			LabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			LabelSlot->SetVerticalAlignment(VAlign_Center);
			LabelSlot->SetPadding(FMargin(16, 0, 0, 0));
		}
		if (auto* RowSlot = Cast<UVerticalBoxSlot>(LineBox->AddChild(Row)))
		{
			RowSlot->SetPadding(FMargin(0, Index == 0 ? 0.f : 14.f, 0, 0));
		}
	}
}

namespace VTGInfoPage
{
/** The player's binding for Action on the current device; Override when there is none (or no action). */
FKey ResolveKeyFor(const ULocalPlayer* Local, const UInputAction* Action, const FKey& Override)
{
	auto* Input = Local ? Local->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	auto* Device = Local ? Local->GetSubsystem<UCommonInputSubsystem>() : nullptr;
	const bool bGamepad = Device && Device->GetCurrentInputType() == ECommonInputType::Gamepad;
	if (Action && Input)
	{
		for (const FKey& Key : Input->QueryKeysMappedToAction(Action))
		{
			if (Key.IsGamepadKey() == bGamepad)
			{
				return Key;
			}
		}
	}
	// In the designer there is no mapping to query, so the override is the authored fallback.
	return Override;
}
}

FKey UVTGInfoInGamePage::ResolveKey(const FVTGInfoPageLineRow& Line) const
{
	return VTGInfoPage::ResolveKeyFor(GetOwningLocalPlayer(), Line.Action.LoadSynchronous(), Line.KeyOverride);
}

void UVTGInfoInGamePage::ApplyKeyPrompt(UImage* Icon, UTextBlock* Text, const FVTGInfoPageLineRow& Line) const
{
	ApplyKeyPromptFor(GetOwningLocalPlayer(), Icon, Text, Line.Action.LoadSynchronous(), Line.KeyOverride);
}

void UVTGInfoInGamePage::FixKeyBrushSize(FSlateBrush& Brush, float Height)
{
	if (Brush.ImageSize.X > 0.f && Brush.ImageSize.Y > 0.f)
	{
		return;
	}
	float Aspect = 1.f;
	if (const auto* Texture = Cast<UTexture2D>(Brush.GetResourceObject()))
	{
		if (Texture->GetSizeY() > 0)
		{
			Aspect = float(Texture->GetSizeX()) / float(Texture->GetSizeY());
		}
	}
	const float H = Brush.ImageSize.Y > 0.f ? Brush.ImageSize.Y : Height;
	Brush.ImageSize = FVector2D(H * Aspect, H);
}

void UVTGInfoInGamePage::ApplyKeyPromptFor(const ULocalPlayer* Local, UImage* Icon, UTextBlock* Text, const UInputAction* Action, const FKey& Override)
{
	const FKey Key = VTGInfoPage::ResolveKeyFor(Local, Action, Override);
	auto* Device = Local ? Local->GetSubsystem<UCommonInputSubsystem>() : nullptr;
	FSlateBrush Brush;
	const bool bHasIcon = Key.IsValid() && UCommonInputPlatformSettings::Get()->TryGetInputBrush(Brush, Key,
		Device ? Device->GetCurrentInputType() : ECommonInputType::MouseAndKeyboard,
		Device ? Device->GetCurrentGamepadName() : NAME_None);
	if (Icon)
	{
		if (bHasIcon)
		{
			FixKeyBrushSize(Brush);
			Icon->SetBrush(Brush);
		}
		Icon->SetVisibility(bHasIcon ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (Text)
	{
		Text->SetText(VTGInfoPage::ShortKeyName(Key));
		Text->SetVisibility(bHasIcon ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
}
