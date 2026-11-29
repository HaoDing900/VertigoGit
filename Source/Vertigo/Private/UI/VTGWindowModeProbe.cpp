#if WITH_EDITOR
#include "UI/VTGSettingsPage.h"
#include "Components/ComboBoxString.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Containers/Ticker.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SWindow.h"

// Opt-in standalone verification. Use a disposable -UserDir so player preferences stay isolated.
static FAutoConsoleCommandWithWorld GVTGWindowModeProbe(
 TEXT("VTG.Settings.VerifyWindowModes"),TEXT("Verify the settings dropdown against a real standalone game window, then exit."),
 FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
 {
  if(!World || World->WorldType==EWorldType::PIE || !GEngine->GameViewport)return;
  auto* Class=LoadClass<UVTGSettingsPage>(nullptr,TEXT("/Game/Widget/Settings/WBP_Settings.WBP_Settings_C"));
  auto* Page=Class?CreateWidget<UVTGSettingsPage>(World->GetFirstPlayerController(),Class):nullptr;
  if(!Page){UE_LOG(LogTemp,Error,TEXT("WINDOW_MODE_PROBE_FAIL page unavailable"));FPlatformMisc::RequestExit(false);return;}
  struct FState
  {
   TStrongObjectPtr<UVTGSettingsPage> Page;
   TSharedPtr<SWidget> Slate;
   int32 Step=0;
  };
  auto State=MakeShared<FState>();State->Page.Reset(Page);State->Slate=Page->TakeWidget();
  FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([State](float)
  {
   auto* Settings=UGameUserSettings::GetGameUserSettings();auto Window=GEngine->GameViewport->GetWindow();
   const EWindowMode::Type Expected[]={EWindowMode::Fullscreen,EWindowMode::Windowed,EWindowMode::WindowedFullscreen,EWindowMode::Fullscreen};
   if(!Window || Settings->GetFullscreenMode()!=Expected[State->Step] || Window->GetWindowMode()!=Expected[State->Step])
   {UE_LOG(LogTemp,Error,TEXT("WINDOW_MODE_PROBE_FAIL step=%d expected=%d settings=%d actual=%d"),State->Step,int32(Expected[State->Step]),int32(Settings->GetFullscreenMode()),Window?int32(Window->GetWindowMode()):-1);FPlatformMisc::RequestExit(false);return false;}
   UE_LOG(LogTemp,Display,TEXT("WINDOW_MODE_PROBE step=%d settings=%d actual=%d"),State->Step,int32(Settings->GetFullscreenMode()),int32(Window->GetWindowMode()));
   if(State->Step==3)
   {
    Settings->LoadSettings(true);
    if(Settings->GetFullscreenMode()!=EWindowMode::Fullscreen){UE_LOG(LogTemp,Error,TEXT("WINDOW_MODE_PROBE_FAIL persisted mode"));FPlatformMisc::RequestExit(false);return false;}
    UE_LOG(LogTemp,Display,TEXT("WINDOW_MODE_PROBE_PASS default fullscreen, real windowed/borderless/fullscreen transitions, persisted fullscreen"));FPlatformMisc::RequestExit(false);return false;
   }
   const TCHAR* Next[]={TEXT("Windowed"),TEXT("Borderless"),TEXT("Fullscreen")};
   auto* Combo=CastChecked<UComboBoxString>(State->Page->GetWidgetFromName(TEXT("DisplayModeSelection")));
   Combo->SetSelectedOption(Next[State->Step]);Combo->OnSelectionChanged.Broadcast(Next[State->Step],ESelectInfo::OnMouseClick);++State->Step;return true;
  }),2.f);
 }));
#endif
