#include "Story/VTGEdition.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateNoResource.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Engine/Font.h"
#include "Engine/GameInstance.h"
#include "Engine/Level.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformProcess.h"
#include "Kismet/GameplayStatics.h"
#include "Loading/VTGMediaLoadingPageSystem.h"
#include "Misc/CommandLine.h"
#include "Sound/SoundBase.h"
#include "Story/VTGFreemoveDialogue.h"
#include "UI/VTGLocalizationSubsystem.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/UObjectIterator.h"
#include "UObject/UnrealType.h"
#include "VTGLevelStatics.h"
#include "VTGLevelManagerBase.h"
#include "EngineUtils.h"
#include "TimerManager.h"

namespace VTGEdition
{
TAutoConsoleVariable<int32> CVarDemo(TEXT("VTG.Demo"), -1,
                                     TEXT("Which edition this run is: -1 = the project setting, 0 = full game, 1 = demo."));

FSlateFontInfo Font(const TCHAR* Weight, int32 Size)
{
	return FSlateFontInfo(LoadObject<UFont>(nullptr, *(FString(TEXT("/Game/Fonts/Noto_Sans_SC/static/NotoSansSC-")) + Weight + TEXT("_Font"))), Size);
}

const FLinearColor Ink(.90f, .95f, .95f, 1.f);

bool Flagged(const AActor* Actor, FName Name)
{
	if (Actor->Tags.Contains(Name)) return true;
	const auto* Bool = FindFProperty<FBoolProperty>(Actor->GetClass(), Name);
	return Bool && Bool->GetPropertyValue_InContainer(Actor);
}
}

const FName UVTGEditionLibrary::GoneInDemoName(TEXT("GoneInDemo"));
const FName UVTGEditionLibrary::DemoOnlyName(TEXT("DemoOnly"));

bool UVTGEditionLibrary::IsDemo()
{
	static const int32 CommandLine = FParse::Param(FCommandLine::Get(), TEXT("VTGDemo")) ? 1 : FParse::Param(FCommandLine::Get(), TEXT("VTGFull")) ? 0 : -1;
	if (CommandLine >= 0) return CommandLine == 1;
	const int32 Console = VTGEdition::CVarDemo.GetValueOnAnyThread();
	if (Console >= 0) return Console != 0;
	return GetDefault<UVTGEditionSettings>()->bDemo;
}

int32 UVTGEditionLibrary::RemoveActorsNotInEdition(UWorld* World)
{
	if (!World) return 0;
	const bool bDemo = IsDemo();
	const FName Unwanted = bDemo ? GoneInDemoName : DemoOnlyName;
	TArray<AActor*> Doomed;
	for (const ULevel* Level : World->GetLevels())
		if (Level)
			for (AActor* Actor : Level->Actors)
				if (IsValid(Actor) && VTGEdition::Flagged(Actor, Unwanted)) Doomed.Add(Actor);
	for (AActor* Actor : Doomed)
	{
		UE_LOG(LogTemp, Display, TEXT("VTG EDITION %s: %s removed (%s), not saved"), bDemo ? TEXT("demo") : TEXT("full"), *Actor->GetName(),
		       *Unwanted.ToString());
		UVTGLevelStatics::DestroyActorNoSave(Actor);
	}
	return Doomed.Num();
}

void UVTGEditionLibrary::PlayDemoEnding(const UObject* WorldContextObject)
{
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::LogAndReturnNull) : nullptr;
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC || UVTGDemoEndingScreen::FindIn(World)) return;
	auto* Screen = CreateWidget<UVTGDemoEndingScreen>(PC, UVTGDemoEndingScreen::StaticClass());
	if (!Screen) return;
	UE_LOG(LogTemp, Display, TEXT("VTG EDITION demo ending: cut to black"));
	Screen->Begin();
}

bool UVTGIsDemoCondition::CheckCondition_Implementation(APawn*, APlayerController*, UNarrativeComponent*)
{
	return UVTGEditionLibrary::IsDemo();
}

FString UVTGIsDemoCondition::GetGraphDisplayText_Implementation()
{
	return bNot ? TEXT("Full game only") : TEXT("Demo only");
}

void UVTGDemoEndingEvent::ExecuteEvent_Implementation(APawn* Pawn, APlayerController* Controller, UNarrativeComponent*)
{
	if (bDemoOnly && !UVTGEditionLibrary::IsDemo()) return;
	UVTGEditionLibrary::PlayDemoEnding(Controller ? static_cast<const UObject*>(Controller) : Pawn);
}

FString UVTGDemoEndingEvent::GetGraphDisplayText_Implementation()
{
	return bDemoOnly ? TEXT("Demo ending (demo only)") : TEXT("Demo ending");
}

void UVTGDemoFreemoveEvent::ExecuteEvent_Implementation(APawn* Pawn, APlayerController* Controller, UNarrativeComponent*)
{
	if ((bDemoOnly && !UVTGEditionLibrary::IsDemo()) || !Dialogue) return;
	const UObject* Context = Controller ? static_cast<const UObject*>(Controller) : Pawn;
	UVTGFreemoveDialogueSubsystem::PlayFreemoveDialogue(Context, Dialogue, StartFromID);

	UWorld* World = Context ? Context->GetWorld() : nullptr;
	if (!World || HoldBackActorVariable.IsNone()) return;
	AActor* Held = nullptr;
	for (TActorIterator<AVTGLevelManagerBase> It(World); It && !Held; ++It)
		if (const auto* Property = FindFProperty<FObjectPropertyBase>(It->GetClass(), HoldBackActorVariable))
			Held = Cast<AActor>(Property->GetObjectPropertyValue_InContainer(*It));
	if (!Held)
	{
		UE_LOG(LogTemp, Warning, TEXT("VTG EDITION hold back: no level manager has an actor in variable %s - nothing held"), *HoldBackActorVariable.ToString());
		return;
	}
	if (!UVTGFreemoveDialogueSubsystem::IsFreemoveDialoguePending(World) || !Held->GetActorEnableCollision()) return;
	// Actor-level collision is its own gate, separate from whatever the actor does with its components,
	// so switching it back on cannot enable an interaction the level had turned off for its own reasons.
	Held->SetActorEnableCollision(false);
	UE_LOG(LogTemp, Display, TEXT("VTG EDITION hold back: %s is out of reach until the freemove conversation is over"), *Held->GetName());
	const TSharedRef<FTimerHandle> Handle = MakeShared<FTimerHandle>();
	World->GetTimerManager().SetTimer(*Handle, FTimerDelegate::CreateWeakLambda(Held, [Held, Handle] {
		UWorld* HeldWorld = Held->GetWorld();
		// Pending covers playing, queued and waiting to resume; a conversation that was dropped is not pending.
		if (!HeldWorld || UVTGFreemoveDialogueSubsystem::IsFreemoveDialoguePending(HeldWorld)) return;
		Held->SetActorEnableCollision(true);
		HeldWorld->GetTimerManager().ClearTimer(*Handle);
		UE_LOG(LogTemp, Display, TEXT("VTG EDITION hold back: %s is in reach again"), *Held->GetName());
	}), 0.2f, true);
}

FString UVTGDemoFreemoveEvent::GetGraphDisplayText_Implementation()
{
	return FString::Printf(TEXT("%sFreemove: %s"), bDemoOnly ? TEXT("Demo only - ") : TEXT(""), *StartFromID.ToString());
}

UVTGDemoEndingScreen::UVTGDemoEndingScreen(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	static ConstructorHelpers::FObjectFinder<UFont> Medium(TEXT("/Game/Fonts/Noto_Sans_SC/static/NotoSansSC-Medium_Font"));
	static ConstructorHelpers::FObjectFinder<UFont> Semibold(TEXT("/Game/Fonts/Noto_Sans_SC/static/NotoSansSC-SemiBold_Font"));
	FontAssets = {Medium.Object, Semibold.Object};
	SetIsFocusable(true);
}

UVTGDemoEndingScreen* UVTGDemoEndingScreen::FindIn(const UWorld* World)
{
	for (TObjectIterator<UVTGDemoEndingScreen> It; It; ++It)
		if (It->GetWorld() == World && It->IsInViewport()) return *It;
	return nullptr;
}

void UVTGDemoEndingScreen::Build()
{
	using namespace VTGEdition;
	const auto* Settings = GetDefault<UVTGEditionSettings>();
	const auto* GI = GetGameInstance();
	const auto* Languages = GI ? GI->GetSubsystem<UVTGLocalizationSubsystem>() : nullptr;
	const bool bChinese = Languages && Languages->GetLanguage() == TEXT("zh-Hans");

	auto* Root = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("DemoEndRoot"));
	WidgetTree->RootWidget = Root;
	auto Fill = [](UOverlaySlot* InSlot) { InSlot->SetHorizontalAlignment(HAlign_Fill); InSlot->SetVerticalAlignment(VAlign_Fill); };

	// Opaque and hit-testable: nothing under it is seen or clicked again.
	auto* Black = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("DemoEndBlack"));
	Black->SetBrushColor(FLinearColor::Black);
	Fill(Root->AddChildToOverlay(Black));

	auto* Scale = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("DemoEndScale"));
	Scale->SetStretch(EStretch::ScaleToFit);
	Fill(Root->AddChildToOverlay(Scale));
	auto* Size = WidgetTree->ConstructWidget<USizeBox>();
	Size->SetWidthOverride(1920);
	Size->SetHeightOverride(1080);
	Scale->SetContent(Size);
	auto* Panel = WidgetTree->ConstructWidget<UCanvasPanel>();
	Size->SetContent(Panel);
	auto PlaceCentred = [Panel](UWidget* Child, FVector2D Centre, FVector2D Dimensions, bool bAutoSize) {
		auto* ChildSlot = Panel->AddChildToCanvas(Child);
		ChildSlot->SetAlignment(FVector2D(.5f, .5f));
		ChildSlot->SetPosition(Centre);
		ChildSlot->SetSize(Dimensions);
		ChildSlot->SetAutoSize(bAutoSize);
	};

	LogoTexture = Settings->Logo.LoadSynchronous();
	if (LogoTexture)
	{
		auto* Image = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("DemoEndLogo"));
		Image->SetBrushFromTexture(LogoTexture);
		const float Aspect = LogoTexture->GetSizeX() > 0 ? float(LogoTexture->GetSizeY()) / LogoTexture->GetSizeX() : .25f;
		PlaceCentred(Image, FVector2D(960, 470), FVector2D(Settings->LogoWidth, Settings->LogoWidth * Aspect), false);
		LogoWidget = Image;
	}
	else
	{
		// Stand-in until the real logo is set in Project Settings.
		auto* Text = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("DemoEndLogo"));
		Text->SetText(FText::AsCultureInvariant(TEXT("VERTIGO")));
		FSlateFontInfo LogoFont = Font(TEXT("SemiBold"), 120);
		LogoFont.LetterSpacing = 400;
		Text->SetFont(LogoFont);
		Text->SetColorAndOpacity(FSlateColor(FLinearColor::White));
		Text->SetJustification(ETextJustify::Center);
		PlaceCentred(Text, FVector2D(960, 470), FVector2D(1600, 220), true);
		LogoWidget = Text;
	}
	LogoWidget->SetVisibility(ESlateVisibility::HitTestInvisible);
	LogoWidget->SetRenderOpacity(0.f);

	auto* Buttons = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("DemoEndButtons"));
	auto* ButtonsSlot = Panel->AddChildToCanvas(Buttons);
	ButtonsSlot->SetPosition(FVector2D::ZeroVector);
	ButtonsSlot->SetSize(FVector2D(1920, 1080));
	ButtonsPanel = Buttons;
	auto MakeButton = [&](const TCHAR* Name, const FString& Label, float Y, float Height, int32 FontSize, float Fill) {
		auto* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
		FButtonStyle Style;
		Style.SetNormal(FSlateColorBrush(FLinearColor(1.f, 1.f, 1.f, Fill)));
		Style.SetHovered(FSlateColorBrush(FLinearColor(1.f, 1.f, 1.f, Fill + .14f)));
		Style.SetPressed(FSlateColorBrush(FLinearColor(1.f, 1.f, 1.f, Fill + .22f)));
		Style.SetDisabled(FSlateNoResource());
		Button->SetStyle(Style);
		auto* Text = WidgetTree->ConstructWidget<UTextBlock>();
		Text->SetText(FText::AsCultureInvariant(Label));
		Text->SetFont(Font(TEXT("Medium"), FontSize));
		Text->SetColorAndOpacity(FSlateColor(Ink));
		Text->SetJustification(ETextJustify::Center);
		Button->SetContent(Text);
		auto* TextSlot = CastChecked<UButtonSlot>(Text->Slot);
		TextSlot->SetHorizontalAlignment(HAlign_Center);
		TextSlot->SetVerticalAlignment(VAlign_Center);
		auto* ChildSlot = Buttons->AddChildToCanvas(Button);
		ChildSlot->SetAlignment(FVector2D(.5f, .5f));
		ChildSlot->SetPosition(FVector2D(960, Y));
		ChildSlot->SetSize(FVector2D(560, Height));
		return Button;
	};
	WishlistButton = MakeButton(TEXT("DemoEndWishlist"), bChinese ? Settings->WishlistChinese : Settings->WishlistEnglish, 760, 76, 26, .12f);
	MainMenuButton = MakeButton(TEXT("DemoEndMainMenu"), bChinese ? Settings->MainMenuChinese : Settings->MainMenuEnglish, 856, 60, 20, 0.f);
	WishlistButton->OnClicked.AddUniqueDynamic(this, &ThisClass::OpenWishlist);
	MainMenuButton->OnClicked.AddUniqueDynamic(this, &ThisClass::ReturnToMainMenu);
	WishlistButton->SetNavigationRuleExplicit(EUINavigation::Down, MainMenuButton);
	WishlistButton->SetNavigationRuleExplicit(EUINavigation::Up, MainMenuButton);
	MainMenuButton->SetNavigationRuleExplicit(EUINavigation::Up, WishlistButton);
	MainMenuButton->SetNavigationRuleExplicit(EUINavigation::Down, WishlistButton);
	Buttons->SetVisibility(ESlateVisibility::Collapsed);
	Buttons->SetRenderOpacity(0.f);
}

void UVTGDemoEndingScreen::Begin()
{
	const auto* Settings = GetDefault<UVTGEditionSettings>();
	if (!WidgetTree->RootWidget) Build();
	AddToViewport(10000);
	StartSeconds = FPlatformTime::Seconds();
	if (APlayerController* PC = GetOwningPlayer())
	{
		// The player can do nothing until the buttons arrive: no pause menu, no skipping.
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(TakeWidget());
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
		PC->SetShowMouseCursor(false);
	}
	if (Settings->bPauseOnCut) UGameplayStatics::SetGamePaused(this, true);
	// PlaySound2D defaults to a UI sound, which keeps playing while the game is paused.
	if (USoundBase* Sound = Settings->CutSound.LoadSynchronous()) UGameplayStatics::PlaySound2D(this, Sound);
}

void UVTGDemoEndingScreen::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	// Wall clock: the game is paused underneath, so game time stands still.
	const auto* Settings = GetDefault<UVTGEditionSettings>();
	const float Elapsed = float(FPlatformTime::Seconds() - StartSeconds);
	const float SinceLogo = Elapsed - Settings->LogoDelay;
	if (SinceLogo < 0.f || !LogoWidget) return;
	if (!bLogoShown)
	{
		bLogoShown = true;
		if (USoundBase* Sound = Settings->LogoSound.LoadSynchronous()) UGameplayStatics::PlaySound2D(this, Sound);
	}
	LogoWidget->SetRenderOpacity(Settings->LogoFade > 0.f ? FMath::Clamp(SinceLogo / Settings->LogoFade, 0.f, 1.f) : 1.f);

	const float SinceButtons = SinceLogo - Settings->ButtonsDelay;
	if (SinceButtons < 0.f || !ButtonsPanel) return;
	if (!bButtonsShown)
	{
		bButtonsShown = true;
		ButtonsPanel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		if (APlayerController* PC = GetOwningPlayer()) PC->SetShowMouseCursor(true);
		if (WishlistButton) WishlistButton->SetKeyboardFocus();
	}
	ButtonsPanel->SetRenderOpacity(Settings->ButtonsFade > 0.f ? FMath::Clamp(SinceButtons / Settings->ButtonsFade, 0.f, 1.f) : 1.f);
}

void UVTGDemoEndingScreen::OpenWishlist()
{
	const FString& URL = GetDefault<UVTGEditionSettings>()->WishlistURL;
	if (URL.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("VTG EDITION demo ending: Wishlist URL is empty (Project Settings > Game > VTG Edition)"));
		return;
	}
	FPlatformProcess::LaunchURL(*URL, nullptr, nullptr);
}

void UVTGDemoEndingScreen::ReturnToMainMenu()
{
	if (bLeaving) return;
	bLeaving = true;
	APlayerController* PC = GetOwningPlayer();
	UGameplayStatics::SetGamePaused(this, false);
	if (PC)
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->SetShowMouseCursor(false);
	}
	// The screen stays up: the loading page takes over from black, never from the level behind it.
	UVTGMediaLoadingPageSystem::OpenLevelWithLoadingScreenByName(PC ? static_cast<const UObject*>(PC) : this, GetDefault<UVTGEditionSettings>()->MainMenuMap);
}
