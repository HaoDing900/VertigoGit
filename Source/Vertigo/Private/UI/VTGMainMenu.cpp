#include "UI/VTGMainMenu.h"
#include "UI/VTGSettingsPage.h"
#include "Save/VTGSaveCoordinator.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "UI/VTGLocalizationSubsystem.h"
#include "UI/VTGTerminalSavePage.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ComboBoxString.h"
#include "UI/VTGMenuSubPage.h"
#include "VTGLevelStatics.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "EngineUtils.h"
#include "Misc/ConfigCacheIni.h"
#include "UObject/ConstructorHelpers.h"

UVTGMainMenu::UVTGMainMenu(const FObjectInitializer& Initializer):Super(Initializer)
{
 static ConstructorHelpers::FClassFinder<UVTGMenuSubPage> Language(TEXT("/Game/Widget/MainMenu/WBP_ChooseLanguage"));
 static ConstructorHelpers::FClassFinder<UVTGMenuSubPage> Agreement(TEXT("/Game/Widget/MainMenu/WBP_UserAgreement"));
 static ConstructorHelpers::FClassFinder<UVTGMenuSubPage> Confirm(TEXT("/Game/Widget/MainMenu/WBP_NewGameConfirm"));
 static ConstructorHelpers::FObjectFinder<ULevelSequence> Stand(TEXT("/Game/LevelNSequence/In_Level/MainMenu/LS_MainMenu_SaSitToStand.LS_MainMenu_SaSitToStand"));
 NewGameSequence=Stand.Object;
 LanguagePageClass=Language.Class;AgreementPageClass=Agreement.Class;NewGamePageClass=Confirm.Class;
}

void UVTGMainMenu::NativeConstruct()
{
 Super::NativeConstruct();
 if(auto* Languages=GetGameInstance()?GetGameInstance()->GetSubsystem<UVTGLocalizationSubsystem>():nullptr)
 {
  auto* Combo=Cast<UComboBoxString>(GetWidgetFromName(TEXT("TextLanguageSelector")));
  if(SettingsPageClass && Combo)Combo->SetVisibility(ESlateVisibility::Collapsed);
  if(!Combo && !SettingsPageClass)if(auto* Canvas=Cast<UCanvasPanel>(WidgetTree->RootWidget))
  {
   Combo=WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(),TEXT("TextLanguageSelector"));
   auto* LanguageSlot=Canvas->AddChildToCanvas(Combo);LanguageSlot->SetAnchors(FAnchors(1,1));LanguageSlot->SetAlignment(FVector2D(1,1));LanguageSlot->SetPosition(FVector2D(-40,-40));LanguageSlot->SetSize(FVector2D(220,40));LanguageSlot->SetZOrder(20);
  }
  if(Combo)Combo->OnSelectionChanged.AddUniqueDynamic(this,&UVTGMainMenu::LanguageSelected);
 }
 if (auto* Button=Cast<UButton>(GetWidgetFromName(TEXT("Button"))))
  Button->OnClicked.AddUniqueDynamic(this,&UVTGMainMenu::ContinueGame);
 if(auto* New=Cast<UButton>(GetWidgetFromName(TEXT("Button_86"))))New->OnClicked.AddUniqueDynamic(this,&ThisClass::NewGame);
 if(auto* Settings=Cast<UButton>(GetWidgetFromName(TEXT("Button_1"))))Settings->OnClicked.AddUniqueDynamic(this,&ThisClass::ShowSettings);
 if(auto* L=GetGameInstance()->GetSubsystem<UVTGLocalizationSubsystem>()){L->OnLanguageChanged.AddUniqueDynamic(this,&ThisClass::RefreshLabels);RefreshLabels(L->GetLanguage());}
 if(auto* C=GetWidgetFromName(TEXT("Button")))if(auto* N=GetWidgetFromName(TEXT("Button_86"))){C->SetNavigationRuleExplicit(EUINavigation::Down,N);N->SetNavigationRuleExplicit(EUINavigation::Up,C);}
 RefreshContinue();
 int32 Accepted=0;GConfig->GetInt(TEXT("Vertigo.FirstRun"),TEXT("AcceptedAgreementVersion"),Accepted,GGameUserSettingsIni);
 bOnboarding=bPreviewFirstRun||Accepted<AgreementVersion;
 if(bOnboarding)ShowLanguage();else ClosePage();
}
void UVTGMainMenu::LanguageSelected(FString,ESelectInfo::Type Type)
{
 if(bUpdatingLanguageSelector||Type==ESelectInfo::OnNavigation)return;
 if(auto* Languages=GetGameInstance()?GetGameInstance()->GetSubsystem<UVTGLocalizationSubsystem>():nullptr)
  if(auto* Combo=Cast<UComboBoxString>(GetWidgetFromName(TEXT("TextLanguageSelector"))))
  {
   const auto Codes=Languages->GetLanguages();const int32 Index=Combo->GetSelectedIndex();
   if(Codes.IsValidIndex(Index))Languages->SetLanguage(Codes[Index]);
  }
}
void UVTGMainMenu::RefreshContinue()
{
 auto* Save=GetGameInstance()?GetGameInstance()->GetSubsystem<UVTGSaveCoordinator>():nullptr;
 const int32 LatestSlot=Save?Save->GetLatestValidSlot():INDEX_NONE;
 const bool Available=LatestSlot!=INDEX_NONE;
 UE_LOG(LogTemp,Display,TEXT("MainMenu Continue: latest valid slot=%d, enabled=%d"),LatestSlot,Available);
 if (auto* Button=Cast<UButton>(GetWidgetFromName(TEXT("Button"))))
 {
  Button->SetIsEnabled(Available);
  Button->SetVisibility(Available?ESlateVisibility::Visible:ESlateVisibility::Collapsed);
 }
}
void UVTGMainMenu::ContinueGame()
{
 auto* Save=GetGameInstance()?GetGameInstance()->GetSubsystem<UVTGSaveCoordinator>():nullptr;
 if(bOnboarding||ActivePage||SettingsPage||bStarting)return;
 if(!Save||Save->GetLatestValidSlot()==INDEX_NONE){RefreshContinue();return;}

 if(!SavePage)SavePage=CreateWidget<UVTGTerminalSavePage>(GetOwningPlayer(),UVTGTerminalSavePage::StaticClass(),TEXT("MainMenuSavePage"));
 if(!SavePage)
 {
  // Page could not be built: fall back to the old behaviour rather than dead-ending the button.
  if(!Save->ContinueLatestSave()){RefreshContinue();return;}
  SetIsEnabled(false);
  UGameplayStatics::SetGamePaused(this,false);
  if(auto* PC=GetOwningPlayer()){PC->SetInputMode(FInputModeGameOnly());PC->bShowMouseCursor=false;}
  return;
 }

 if(!SavePage->IsInViewport())SavePage->AddToViewport(50);
 SavePage->OpenForMainMenu(this);
 // The page is its own viewport widget; hand it the screen and let its CLOSE give it back.
 SetVisibility(ESlateVisibility::Collapsed);
 UGameplayStatics::SetGamePaused(this,false);
 if(auto* PC=GetOwningPlayer()){PC->SetInputMode(FInputModeUIOnly());PC->bShowMouseCursor=true;}
}

void UVTGMainMenu::NativeDestruct()
{
 if(NewGameSequencePlayer){NewGameSequencePlayer->OnFinished.RemoveDynamic(this,&ThisClass::FinishNewGameSequence);NewGameSequencePlayer->Stop();NewGameSequencePlayer=nullptr;}
 if(ActivePage){ActivePage->RemoveFromParent();ActivePage=nullptr;}
 if(SettingsPage){SettingsPage->RemoveFromParent();SettingsPage=nullptr;}
 if(auto* L=GetGameInstance()->GetSubsystem<UVTGLocalizationSubsystem>())L->OnLanguageChanged.RemoveDynamic(this,&ThisClass::RefreshLabels);
 Super::NativeDestruct();
}
void UVTGMainMenu::RefreshLabels(const FString& Language)
{
 TGuardValue<bool> Guard(bUpdatingLanguageSelector,true);
 if(auto* Combo=Cast<UComboBoxString>(GetWidgetFromName(TEXT("TextLanguageSelector"))))
 {
  Combo->ClearOptions();const auto Codes=UVTGLocalizationSubsystem::GetLanguages();
  for(const auto& Code:Codes)Combo->AddOption(LanguageNames.Contains(Code)?LanguageNames[Code].ToString():Code);
  Combo->SetSelectedIndex(Codes.IndexOfByKey(Language));
 }
}
void UVTGMainMenu::OpenPage(TSubclassOf<UVTGMenuSubPage> PageClass)
{
 if(ActivePage){ActivePage->RemoveFromParent();ActivePage=nullptr;}
 SetIsEnabled(false);
 ActivePage=CreateWidget<UVTGMenuSubPage>(this,PageClass);
 if(!ActivePage){UE_LOG(LogTemp,Error,TEXT("Could not create main menu page: class=%s player=%s"),*GetNameSafe(PageClass),*GetNameSafe(GetOwningPlayer()));return;}
 ActivePage->AddToViewport(100);
 if(auto* PC=GetOwningPlayer()){FInputModeUIOnly Mode;Mode.SetWidgetToFocus(ActivePage->TakeWidget());PC->SetInputMode(Mode);PC->bShowMouseCursor=true;}
 ActivePage->FocusPage();
}
void UVTGMainMenu::ShowLanguage(){OpenPage(LanguagePageClass);if(ActivePage)ActivePage->OnAccepted.AddUniqueDynamic(this,&ThisClass::ShowInternalTestNotice);}
void UVTGMainMenu::ShowInternalTestNotice()
{
 if(!bShowInternalTestNotice){ShowAgreement();return;}
 if(!ensureMsgf(InternalTestPageClass,TEXT("Internal Test Page Class must be assigned when the notice is enabled.")))return;
 OpenPage(InternalTestPageClass);
 if(ActivePage){ActivePage->OnAccepted.AddUniqueDynamic(this,&ThisClass::ShowAgreement);ActivePage->OnCancelled.AddUniqueDynamic(this,&ThisClass::ShowLanguage);}
}
void UVTGMainMenu::ShowSettings()
{
 if(bOnboarding||ActivePage||SettingsPage||bStarting||!SettingsPageClass)return;
 SettingsPage=CreateWidget<UVTGSettingsPage>(this,SettingsPageClass);
 if(!SettingsPage)return;
 SettingsPage->OnBackRequested.AddUniqueDynamic(this,&ThisClass::CloseSettings);
 SetIsEnabled(false);SettingsPage->AddToViewport(100);
 if(auto* PC=GetOwningPlayer()){FInputModeUIOnly Mode;Mode.SetWidgetToFocus(SettingsPage->TakeWidget());PC->SetInputMode(Mode);PC->bShowMouseCursor=true;}
 SettingsPage->FocusPage();
}
void UVTGMainMenu::CloseSettings()
{
 if(SettingsPage){SettingsPage->RemoveFromParent();SettingsPage=nullptr;}
 SetIsEnabled(true);
 if(auto* Button=GetWidgetFromName(TEXT("Button_1")))
 {if(auto* PC=GetOwningPlayer()){FInputModeUIOnly Mode;Mode.SetWidgetToFocus(Button->TakeWidget());PC->SetInputMode(Mode);PC->bShowMouseCursor=true;}Button->SetKeyboardFocus();}
}
void UVTGMainMenu::ShowAgreement(){OpenPage(AgreementPageClass);if(ActivePage){ActivePage->OnAccepted.AddUniqueDynamic(this,&ThisClass::AcceptAgreement);ActivePage->OnCancelled.AddUniqueDynamic(this,&ThisClass::ExitAgreement);}}
void UVTGMainMenu::ExitAgreement()
{
 bAgreementExitRequested=true;
 if(!IsRunningCommandlet())UKismetSystemLibrary::QuitGame(this,GetOwningPlayer(),EQuitPreference::Quit,false);
}
void UVTGMainMenu::AcceptAgreement()
{
 if(!bPreviewFirstRun){GConfig->SetInt(TEXT("Vertigo.FirstRun"),TEXT("AcceptedAgreementVersion"),AgreementVersion,GGameUserSettingsIni);GConfig->Flush(false,GGameUserSettingsIni);}
 bOnboarding=false;ClosePage();
}
void UVTGMainMenu::ClosePage()
{
 if(ActivePage){ActivePage->RemoveFromParent();ActivePage=nullptr;}
 SetIsEnabled(true);RefreshContinue();
 auto* B=GetWidgetFromName(TEXT("Button"));if(B->GetVisibility()==ESlateVisibility::Collapsed)B=GetWidgetFromName(TEXT("Button_86"));
 if(auto* PC=GetOwningPlayer()){FInputModeUIOnly Mode;Mode.SetWidgetToFocus(B->TakeWidget());PC->SetInputMode(Mode);PC->bShowMouseCursor=true;}B->SetKeyboardFocus();
}
void UVTGMainMenu::NewGame()
{
 if(bOnboarding||ActivePage||SettingsPage||bStarting)return;
 auto* Save=GetGameInstance()->GetSubsystem<UVTGSaveCoordinator>();
 if(Save&&Save->GetLatestValidSlot()!=INDEX_NONE){OpenPage(NewGamePageClass);if(ActivePage){ActivePage->OnAccepted.AddUniqueDynamic(this,&ThisClass::StartNewGame);ActivePage->OnCancelled.AddUniqueDynamic(this,&ThisClass::ClosePage);}}
 else StartNewGame();
}
void UVTGMainMenu::StartNewGame()
{
 if(bStarting||bOnboarding)return;bStarting=true;
 if(auto* Save=GetGameInstance()->GetSubsystem<UVTGSaveCoordinator>())Save->BeginNewGame();
 if(ActivePage){ActivePage->RemoveFromParent();ActivePage=nullptr;}
 SetIsEnabled(false);UGameplayStatics::SetGamePaused(this,false);
 if(auto* PC=GetOwningPlayer()){PC->SetInputMode(FInputModeGameOnly());PC->bShowMouseCursor=false;}
 // Remove the modal and the menu artwork before the character moves. Retain this widget as owner
 // until travel so the completion delegate cannot be lost through NativeDestruct.
 SetVisibility(ESlateVisibility::Hidden);
 for(TActorIterator<ALevelSequenceActor> It(GetWorld());It;++It)
  if(auto* Sequence=It->GetSequence())
   if(Sequence->GetName().StartsWith(TEXT("LS_MainMenu")))
    if(auto* Player=It->GetSequencePlayer())Player->Stop();
 FMovieSceneSequencePlaybackSettings Settings;
 Settings.LoopCount.Value=0;Settings.bAutoPlay=false;Settings.bPauseAtEnd=false;
 ALevelSequenceActor* Actor=nullptr;
 NewGameSequencePlayer=NewGameSequence?ULevelSequencePlayer::CreateLevelSequencePlayer(this,NewGameSequence,Settings,Actor):nullptr;
 if(!NewGameSequencePlayer)
 {
  UE_LOG(LogTemp,Error,TEXT("New game sequence unavailable; returning to menu without travelling"));
  bStarting=false;SetVisibility(ESlateVisibility::Visible);ClosePage();return;
 }
 NewGameSequencePlayer->OnFinished.AddUniqueDynamic(this,&ThisClass::FinishNewGameSequence);
 UE_LOG(LogTemp,Display,TEXT("MAIN MENU: playing new-game sequence once: %s"),*NewGameSequence->GetName());
 NewGameSequencePlayer->Play();
}
void UVTGMainMenu::FinishNewGameSequence()
{
 if(!bStarting||bTravelRequested)return;
 bTravelRequested=true;
 if(NewGameSequencePlayer)NewGameSequencePlayer->OnFinished.RemoveDynamic(this,&ThisClass::FinishNewGameSequence);
 UE_LOG(LogTemp,Display,TEXT("MAIN MENU: stand-up sequence finished; entering loading screen"));
 TravelToNewGame();
}
void UVTGMainMenu::TravelToNewGame()
{
 UVTGLevelStatics::OpenLevelWithStage(this,NewGameMap,NewGameStage);
}
