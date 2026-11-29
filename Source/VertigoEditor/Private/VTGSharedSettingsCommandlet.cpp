#include "VTGSharedSettingsCommandlet.h"
#include "UI/VTGSettingsPage.h"
#include "UI/VTGMouseSettings.h"
#include "Audio/VTGAudioSettings.h"
#include "UI/VTGMenuSubPage.h"
#include "UI/VTGMainMenu.h"
#include "UI/VTGPauseMenu.h"
#include "UI/VTGLocalizationSubsystem.h"
#include "VTGManualLocalization.h"
#include "WidgetBlueprint.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/Slider.h"
#include "Components/ComboBoxString.h"
#include "InputMappingContext.h"
#include "InputAction.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "KismetCompiler.h"
#include "Misc/PackageName.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "UObject/SavePackage.h"
#include "UObject/UObjectHash.h"
#include "Internationalization/TextNamespaceUtil.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/GameViewportClient.h"
#include "Engine/UserInterfaceSettings.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/GameUserSettings.h"
#include "Framework/Application/SlateApplication.h"
#include "Interfaces/ISlateRHIRendererModule.h"
#include "Slate/WidgetRenderer.h"
#include "Engine/TextureRenderTarget2D.h"
#include "ImageUtils.h"
#include "RenderingThread.h"
#include "ShaderCompiler.h"
#include "Misc/ConfigCacheIni.h"
#include "Scalability.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SWindow.h"
#include "Widgets/Layout/SBorder.h"
#include "Styling/CoreStyle.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "VTGGameInstanceBase.h"

namespace SharedSettings
{
const TCHAR* SettingsPath=TEXT("/Game/Widget/Settings/WBP_Settings");
const TCHAR* MainPath=TEXT("/Game/Widget/MainMenu/MainMenu/WBP_MainMenu");
const TCHAR* MailPath=TEXT("/Game/Inventory/InventoryXBased/UMG/TabSwitcher/InTabWidget/WB_TabWidget_Mail");
FString BackupRoot;
void Backup(UObject* Object)
{
 const FString Source=FPackageName::LongPackageNameToFilename(Object->GetOutermost()->GetName(),FPackageName::GetAssetPackageExtension());
 if(!IFileManager::Get().FileExists(*Source))return;
 const FString Target=BackupRoot/Object->GetOutermost()->GetName().RightChop(1)+TEXT(".uasset");
 IFileManager::Get().MakeDirectory(*FPaths::GetPath(Target),true);check(IFileManager::Get().Copy(*Target,*Source)==COPY_OK);
}
void Save(UObject* Object)
{
 if(auto* BP=Cast<UWidgetBlueprint>(Object))
 {FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);FCompilerResultsLog Log;FKismetEditorUtilities::CompileBlueprint(BP,EBlueprintCompileOptions::SkipSave,&Log);checkf(!Log.NumErrors,TEXT("Blueprint compile failed: %s"),*BP->GetName());}
 const FString File=FPackageName::LongPackageNameToFilename(Object->GetOutermost()->GetName(),FPackageName::GetAssetPackageExtension());
 IFileManager::Get().MakeDirectory(*FPaths::GetPath(File),true);
 FSavePackageArgs Args;Args.TopLevelFlags=RF_Public|RF_Standalone;check(UPackage::SavePackage(Object->GetOutermost(),Object,*File,Args));
}
void Translate(const FText& Text,const FString& English,const FString& Chinese)
{
 FString Error;const FString NS=TextNamespaceUtil::StripPackageNamespace(FTextInspector::GetNamespace(Text).Get(FString()));
 const FString Key=FTextInspector::GetKey(Text).Get(FString());
 checkf(VTGManualLocalization::ApproveDisplayText(NS,Key,Error),TEXT("%s"),*Error);
 checkf(VTGManualLocalization::SetTranslation(NS,Key,TEXT("en-US"),English,Error),TEXT("%s"),*Error);
 checkf(VTGManualLocalization::SetTranslation(NS,Key,TEXT("zh-Hans"),Chinese,Error),TEXT("%s"),*Error);
}
void Gather(UObject* Asset){FString Error;checkf(VTGManualLocalization::GatherAssetAndSave(Asset,Error),TEXT("%s"),*Error);}
}

UVTGSharedSettingsCommandlet::UVTGSharedSettingsCommandlet(){IsEditor=true;IsClient=false;IsServer=false;LogToConsole=true;}
int32 UVTGSharedSettingsCommandlet::Main(const FString& Params)
{
 using namespace SharedSettings;
 FEditorScriptExecutionGuard Guard;
 const bool Apply=FParse::Param(*Params,TEXT("Apply"));
 const bool DisplayOnly=FParse::Param(*Params,TEXT("DisplayModeLayout"));
 const bool ScreenOnly=FParse::Param(*Params,TEXT("ScreenLayout"));
 const bool AudioOnly=FParse::Param(*Params,TEXT("AudioLayout"));
 auto* Main=LoadObject<UWidgetBlueprint>(nullptr,MainPath);auto* Pause=LoadObject<UWidgetBlueprint>(nullptr,TEXT("/Game/Widget/WBP_PauseMenu"));
 auto* Mail=LoadObject<UWidgetBlueprint>(nullptr,MailPath);auto* Language=LoadObject<UWidgetBlueprint>(nullptr,TEXT("/Game/Widget/MainMenu/WBP_ChooseLanguage"));
 auto* Settings=LoadObject<UWidgetBlueprint>(nullptr,SettingsPath,nullptr,LOAD_NoWarn);
 check(Main && Pause && Mail && Language);
 if(Apply && ScreenOnly)
 {
  check(Settings);BackupRoot=FPaths::ProjectSavedDir()/TEXT("Backups/ScreenSettings")/FGuid::NewGuid().ToString();Backup(Settings);
  IFileManager::Get().MakeDirectory(*BackupRoot,true);check(IFileManager::Get().Copy(*(BackupRoot/TEXT("ManualTranslations.json")),*(FPaths::ProjectDir()/TEXT("Localization/ManualTranslations.json")))==COPY_OK);
  UVTGSettingsPage::AddScreenLayout(Settings->WidgetTree);
  auto* Defaults=CastChecked<UVTGSettingsPage>(Settings->GeneratedClass->GetDefaultObject());
  struct FPreset{const TCHAR* Key;const TCHAR* Chinese;};
  const TArray<FPreset> Presets={{TEXT("Low"),TEXT("低")},{TEXT("Mid"),TEXT("中")},{TEXT("High"),TEXT("高")},{TEXT("Epic"),TEXT("史诗")},{TEXT("Cinematic"),TEXT("电影级")},{TEXT("Custom"),TEXT("自定义")}};
  for(const auto& Preset:Presets)Defaults->QualityNames.FindOrAdd(Preset.Key)=FText::ChangeKey(TEXT("VTG.Settings"),Preset.Key,FText::FromString(Preset.Key));
  Save(Settings);Gather(Settings);
  Translate(CastChecked<UTextBlock>(Settings->WidgetTree->FindWidget(TEXT("SettingsScreenLabel")))->GetText(),TEXT("Screen"),TEXT("显示"));
  Translate(CastChecked<UTextBlock>(Settings->WidgetTree->FindWidget(TEXT("QualityLabel")))->GetText(),TEXT("Graphics Quality"),TEXT("画质"));
  Defaults=CastChecked<UVTGSettingsPage>(Settings->GeneratedClass->GetDefaultObject());
  for(const auto& Preset:Presets)Translate(Defaults->QualityNames.FindChecked(Preset.Key),Preset.Key,Preset.Chinese);
  FString Error;checkf(VTGManualLocalization::Compile(Error),TEXT("%s"),*Error);
  UE_LOG(LogTemp,Display,TEXT("SCREEN_SETTINGS_LAYOUT_PASS backup=%s"),*BackupRoot);
 }
 if(Apply && AudioOnly)
 {
  check(Settings);BackupRoot=FPaths::ProjectSavedDir()/TEXT("Backups/AudioSettings")/FGuid::NewGuid().ToString();Backup(Settings);Backup(Language);
  UVTGSettingsPage::AddAudioLayout(Settings->WidgetTree);UVTGMenuSubPage::RemoveBackdrop(Language->WidgetTree);
  Save(Settings);Save(Language);Gather(Settings);
  Translate(CastChecked<UTextBlock>(Settings->WidgetTree->FindWidget(TEXT("MasterVolumeLabel")))->GetText(),TEXT("Master Volume"),TEXT("总音量"));
  FString Error;checkf(VTGManualLocalization::Compile(Error),TEXT("%s"),*Error);
  UE_LOG(LogTemp,Display,TEXT("AUDIO_SETTINGS_LAYOUT_PASS backup=%s"),*BackupRoot);
 }
 if(Apply && DisplayOnly)
 {
  check(Settings);BackupRoot=FPaths::ProjectSavedDir()/TEXT("Backups/DisplayModeSettings")/FGuid::NewGuid().ToString();Backup(Settings);
  const FString Catalog=FPaths::ProjectDir()/TEXT("Localization/ManualTranslations.json");IFileManager::Get().MakeDirectory(*BackupRoot,true);check(IFileManager::Get().Copy(*(BackupRoot/TEXT("ManualTranslations.json")),*Catalog)==COPY_OK);
  UVTGSettingsPage::AddDisplayModeLayout(Settings->WidgetTree);
  auto* Defaults=CastChecked<UVTGSettingsPage>(Settings->GeneratedClass->GetDefaultObject());
  struct FMode{const TCHAR* Key;const TCHAR* English;const TCHAR* Chinese;};
  const TArray<FMode> Modes={{TEXT("Fullscreen"),TEXT("Fullscreen"),TEXT("全屏")},{TEXT("Windowed"),TEXT("Windowed"),TEXT("窗口化")},{TEXT("Borderless"),TEXT("Borderless Windowed"),TEXT("无边框窗口")}};
  for(const auto& Mode:Modes)if(!Defaults->DisplayModeNames.Contains(Mode.Key))Defaults->DisplayModeNames.Add(Mode.Key,FText::ChangeKey(TEXT("VTG.Settings"),Mode.Key,FText::FromString(Mode.English)));
  Save(Settings);Gather(Settings);
  Translate(CastChecked<UTextBlock>(Settings->WidgetTree->FindWidget(TEXT("DisplayModeLabel")))->GetText(),TEXT("Display Mode"),TEXT("显示模式"));
  Defaults=CastChecked<UVTGSettingsPage>(Settings->GeneratedClass->GetDefaultObject());
  for(const auto& Mode:Modes)Translate(Defaults->DisplayModeNames.FindChecked(Mode.Key),Mode.English,Mode.Chinese);
  FString Error;checkf(VTGManualLocalization::Compile(Error),TEXT("%s"),*Error);
  UE_LOG(LogTemp,Display,TEXT("DISPLAY_MODE_LAYOUT_PASS backup=%s"),*BackupRoot);
 }
 if(Apply && !DisplayOnly && !AudioOnly && !ScreenOnly)
 {
  BackupRoot=FPaths::ProjectSavedDir()/TEXT("Backups/SharedSettings")/FGuid::NewGuid().ToString();
  for(auto* BP:{Main,Pause,Mail})Backup(BP);
  const FString Catalog=FPaths::ProjectDir()/TEXT("Localization/ManualTranslations.json");
  IFileManager::Get().MakeDirectory(*BackupRoot,true);check(IFileManager::Get().Copy(*(BackupRoot/TEXT("ManualTranslations.json")),*Catalog)==COPY_OK);
  if(!Settings)
  {
   auto* Package=CreatePackage(SettingsPath);
   Settings=CastChecked<UWidgetBlueprint>(FKismetEditorUtilities::CreateBlueprint(UVTGSettingsPage::StaticClass(),Package,TEXT("WBP_Settings"),BPTYPE_Normal,UWidgetBlueprint::StaticClass(),UWidgetBlueprintGeneratedClass::StaticClass()));
   UVTGSettingsPage::BuildDefaultLayout(Settings->WidgetTree);
  }
  else Backup(Settings);
  for(const TCHAR* Name:{TEXT("SettingsLanguageLabel"),TEXT("CancelLabel")})CastChecked<UTextBlock>(Settings->WidgetTree->FindWidget(Name))->SetAutoWrapText(false);
  Save(Settings);
  CastChecked<UVTGSettingsPage>(Settings->GeneratedClass->GetDefaultObject())->LanguagePageClass=Language->GeneratedClass;
  Save(Settings);
  CastChecked<UVTGMainMenu>(Main->GeneratedClass->GetDefaultObject())->SettingsPageClass=Settings->GeneratedClass;
  CastChecked<UVTGPauseMenu>(Pause->GeneratedClass->GetDefaultObject())->SettingsPageClass=Settings->GeneratedClass;
  const FText SettingsText=FText::ChangeKey(TEXT("VTG.Settings"),TEXT("Title"),FText::FromString(TEXT("Settings")));
  CastChecked<UTextBlock>(CastChecked<UButton>(Main->WidgetTree->FindWidget(TEXT("Button_1")))->GetContent())->SetText(SettingsText);
  auto* PauseButton=Cast<UButton>(Pause->WidgetTree->FindWidget(TEXT("B_Language")));
  check(PauseButton);CastChecked<UTextBlock>(PauseButton->GetContent())->SetText(SettingsText);
  Save(Main);Save(Pause);
  // Existing mail FText identities and wording remain authored in Designer.
  for(const TCHAR* Name:{TEXT("TextBlock"),TEXT("NoMessage")})
  {
   auto* Text=CastChecked<UTextBlock>(Mail->WidgetTree->FindWidget(Name));
   const FText Value=Text->GetText();
   if(Value.IsCultureInvariant() || !FTextInspector::GetKey(Value).IsSet())
    Text->SetText(FText::ChangeKey(TEXT("VTG.Mail.UI"),Name,FText::FromString(Value.ToString())));
  }
  Save(Mail);
  auto& Registry=FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();Registry.SearchAllAssets(true);
  TArray<FAssetData> Assets;Registry.GetAssetsByPath(TEXT("/Game/ThirdPerson"),Assets,true);
  int32 MouseMappings=0;
  for(const auto& Asset:Assets)if(Asset.AssetClassPath.GetAssetName()==TEXT("InputMappingContext"))
  {
   auto* Context=CastChecked<UInputMappingContext>(Asset.GetAsset());bool Changed=false;
   for(int32 Index=0;Index<Context->GetMappings().Num();++Index)
   {
    auto& Mapping=Context->GetMapping(Index);
    if(!Mapping.Action || !Mapping.Action->GetName().Contains(TEXT("Look")))continue;
    if(Mapping.Key!=EKeys::Mouse2D && Mapping.Key!=EKeys::MouseX && Mapping.Key!=EKeys::MouseY)continue;
    ++MouseMappings;
    if(!Mapping.Modifiers.ContainsByPredicate([](const auto& Modifier){return Cast<UVTGMouseSensitivityModifier>(Modifier)!=nullptr;}))
    {if(!Changed)Backup(Context);Mapping.Modifiers.Add(NewObject<UVTGMouseSensitivityModifier>(Context));Changed=true;}
    UE_LOG(LogTemp,Display,TEXT("SHARED_SETTINGS_MOUSE %s key=%s action=%s"),*Context->GetPathName(),*Mapping.Key.ToString(),*Mapping.Action->GetName());
   }
   if(Changed)Save(Context);
  }
  check(MouseMappings>0);
  for(auto* BP:{Settings,Main,Pause,Mail})Gather(BP);
  struct FSeed{const TCHAR* Name;const TCHAR* English;const TCHAR* Chinese;};
  for(const auto& Seed:TArray<FSeed>{{TEXT("PageTitle"),TEXT("Settings"),TEXT("设置")},{TEXT("Breadcrumb"),TEXT("SETTINGS"),TEXT("设置")},{TEXT("SettingsLanguageLabel"),TEXT("Language"),TEXT("语言")},{TEXT("MouseSensitivityLabel"),TEXT("Mouse Sensitivity"),TEXT("鼠标灵敏度")},{TEXT("SettingsHelp"),TEXT("Changes apply immediately and are saved automatically."),TEXT("修改后立即生效并自动保存。")},{TEXT("CancelLabel"),TEXT("Back"),TEXT("返回")}})
   Translate(CastChecked<UTextBlock>(Settings->WidgetTree->FindWidget(Seed.Name))->GetText(),Seed.English,Seed.Chinese);
  for(const auto& Seed:TArray<FSeed>{{TEXT("TextBlock"),TEXT("Incoming New message from"),TEXT("收到新消息，发件人：")},{TEXT("NoMessage"),TEXT("No Message."),TEXT("暂无消息。")}})
   Translate(CastChecked<UTextBlock>(Mail->WidgetTree->FindWidget(Seed.Name))->GetText(),Seed.English,Seed.Chinese);
  FString Error;checkf(VTGManualLocalization::Compile(Error),TEXT("%s"),*Error);
  UE_LOG(LogTemp,Display,TEXT("SHARED_SETTINGS_APPLY_PASS backup=%s mouseMappings=%d"),*BackupRoot,MouseMappings);
 }
 check(Settings);
 check(CastChecked<UVTGMainMenu>(Main->GeneratedClass->GetDefaultObject())->SettingsPageClass==Settings->GeneratedClass);
 check(CastChecked<UVTGPauseMenu>(Pause->GeneratedClass->GetDefaultObject())->SettingsPageClass==Settings->GeneratedClass);
 check(CastChecked<UVTGSettingsPage>(Settings->GeneratedClass->GetDefaultObject())->LanguagePageClass==Language->GeneratedClass);
 if(!FParse::Param(*Params,TEXT("Verify")))return 0;
 // Exercise the real authored assets with isolated user preferences and no story saves.
 const FString PreviousIni=GGameUserSettingsIni;
 GGameUserSettingsIni=FConfigCacheIni::NormalizeConfigIniPath(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("QA/SharedSettings/GameUserSettings.ini")));
 TGuardValue<FString> EditorIniGuard(GEditorSettingsIni,GGameUserSettingsIni);
 const auto PreviousQuality=UGameUserSettings::GetGameUserSettings()->ScalabilityQuality;
 const auto PreviousAppliedQuality=Scalability::GetQualityLevels();
 // Commandlets run before the normal engine initialization flag is raised.
 // Exercise the same ApplyNonResolutionSettings path as an initialized game.
 TGuardValue<bool> InitializedGuard(GEngine->bIsInitialized,true);
 const FString DefaultQualityIni=FConfigCacheIni::NormalizeConfigIniPath(FPaths::ConvertRelativePathToFull(FPaths::ProjectConfigDir()/TEXT("DefaultGameUserSettings.ini")));
 Scalability::LoadState(DefaultQualityIni);check(Scalability::GetQualityLevels().GetSingleQualityLevel()==2);
 UGameUserSettings::GetGameUserSettings()->ScalabilityQuality=Scalability::GetQualityLevels();
 IFileManager::Get().MakeDirectory(*FPaths::GetPath(GGameUserSettingsIni),true);
 GConfig->SetInt(TEXT("Vertigo.FirstRun"),TEXT("AcceptedAgreementVersion"),999,GGameUserSettingsIni);
 GConfig->SetString(TEXT("Vertigo.Localization"),TEXT("TextLanguage"),TEXT("en-US"),GGameUserSettingsIni);
 const float PreviousSensitivity=GetDefault<UVTGMouseSettings>()->Sensitivity;
 const float PreviousVolume=GetDefault<UVTGAudioSettings>()->MasterVolume;
 GetMutableDefault<UVTGMouseSettings>()->Sensitivity=1.f;
 if(!FSlateApplication::IsInitialized())FSlateApplication::InitializeAsStandaloneApplication(FModuleManager::LoadModuleChecked<ISlateRHIRendererModule>(TEXT("SlateRHIRenderer")).CreateSlateRHIRenderer());
 auto Init=UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
 auto* World=UWorld::CreateWorld(EWorldType::Game,false,TEXT("SharedSettingsTest"),nullptr,true,ERHIFeatureLevel::Num,&Init);
 auto* GI=NewObject<UVTGGameInstanceBase>(GEngine);GI->InitializeStandalone();auto* Dummy=GI->GetWorld();GI->GetWorldContext()->SetCurrentWorld(World);World->SetGameInstance(GI);Dummy->DestroyWorld(false);
 auto* Viewport=NewObject<UGameViewportClient>(GEngine);GI->GetWorldContext()->GameViewport=Viewport;
 auto* UISettings=GetMutableDefault<UUserInterfaceSettings>();const auto Cursors=UISettings->HardwareCursors;UISettings->HardwareCursors.Empty();
 Viewport->Init(*GI->GetWorldContext(),GI,false);UISettings->HardwareCursors=Cursors;
 auto ViewportOverlay=SNew(SOverlay);Viewport->SetViewportOverlayWidget(nullptr,ViewportOverlay);
 auto* PC=World->SpawnActor<APlayerController>();auto* Local=NewObject<ULocalPlayer>(GEngine);GI->AddLocalPlayer(Local,FPlatformUserId::CreateFromInternalId(0));PC->SetPlayer(Local);Local->PlayerController=PC;
 auto* Languages=GI->GetSubsystem<UVTGLocalizationSubsystem>();check(Languages);check(Languages->SetLanguage(TEXT("en-US")));
 auto FindSettings=[](UUserWidget* Owner){UVTGSettingsPage* Result=nullptr;Owner->WidgetTree->ForEachWidget([&](UWidget* Widget){if(auto* Page=Cast<UVTGSettingsPage>(Widget))Result=Page;});return Result;};
 auto CheckPage=[&](UVTGSettingsPage* Page)
 {
  check(Page);auto PageSlate=Page->TakeWidget();auto* Slider=CastChecked<USlider>(Page->GetWidgetFromName(TEXT("MouseSensitivitySlider")));
  auto CheckBackdrop=[](UUserWidget* Widget){auto* Root=CastChecked<UCanvasPanel>(Widget->WidgetTree->RootWidget);for(auto* Child:Root->GetAllChildren())if(auto* Border=Cast<UBorder>(Child))if(auto* Slot=Cast<UCanvasPanelSlot>(Border->Slot))if(Slot->GetAnchors().Minimum==FVector2D::ZeroVector && Slot->GetAnchors().Maximum==FVector2D(1,1))check(Border->GetVisibility()==ESlateVisibility::Collapsed);};
  CheckBackdrop(Page);
  Slider->OnValueChanged.Broadcast(1.75f);check(FMath::IsNearlyEqual(UVTGMouseSettings::GetSensitivity(),1.75f));
  auto* Volume=CastChecked<USlider>(Page->GetWidgetFromName(TEXT("MasterVolumeSlider")));
  check(FMath::IsNearlyEqual(Volume->GetValue(),UVTGAudioSettings::VolumeToSlider(UVTGAudioSettings::GetVolume())));
  Volume->OnValueChanged.Broadcast(.8f);check(FMath::IsNearlyEqual(UVTGAudioSettings::GetVolume(),1.f));
  Volume->OnValueChanged.Broadcast(1.f);check(FMath::IsNearlyEqual(UVTGAudioSettings::GetVolume(),1.25f));
  Volume->OnValueChanged.Broadcast(.37f);check(FMath::IsNearlyEqual(UVTGAudioSettings::GetVolume(),.37f/.8f));
  float PersistedVolume=0;check(GConfig->GetFloat(TEXT("/Script/Vertigo.VTGAudioSettings"),TEXT("MasterVolume"),PersistedVolume,GGameUserSettingsIni) && FMath::IsNearlyEqual(PersistedVolume,.37f/.8f));
  check(CastChecked<UTextBlock>(Page->GetWidgetFromName(TEXT("MasterVolumeValue")))->GetText().ToString()==TEXT("37%"));
  float Persisted=0;check(GConfig->GetFloat(TEXT("/Script/Vertigo.VTGMouseSettings"),TEXT("Sensitivity"),Persisted,GGameUserSettingsIni) && FMath::IsNearlyEqual(Persisted,1.75f));
  auto* Modifier=NewObject<UVTGMouseSensitivityModifier>();const auto Input=FInputActionValue(FVector2D(2,-4));
  const auto Output=Modifier->ModifyRaw(nullptr,Input,.016f).Get<FVector2D>();check(Output.Equals(FVector2D(3.5,-7)));
  CastChecked<UButton>(Page->GetWidgetFromName(TEXT("SettingsLanguage")))->OnClicked.Broadcast();
  UVTGMenuSubPage* Child=nullptr;Page->WidgetTree->ForEachWidget([&](UWidget* Widget){if(auto* P=Cast<UVTGMenuSubPage>(Widget))Child=P;});checkf(Child && Child->GetClass()==Language->GeneratedClass,TEXT("Language navigation failed for %s class=%s child=%s"),*Page->GetPathName(),*GetNameSafe(Page->LanguagePageClass),*GetNameSafe(Child));
  check(!Slider->GetIsEnabled());
  CheckBackdrop(Child);check(Page->GetWidgetFromName(TEXT("SettingsLanguage"))->GetVisibility()==ESlateVisibility::Collapsed);check(Page->GetWidgetFromName(TEXT("PageFrame"))->IsVisible());
  auto* Combo=CastChecked<UComboBoxString>(Child->GetWidgetFromName(TEXT("PageLanguage")));
  Combo->SetSelectedOption(TEXT("zh-Hans"));check(Languages->GetLanguage()==TEXT("zh-Hans"));
  Page->HandleBack();check(Slider->GetIsEnabled());
  check(CastChecked<UTextBlock>(Page->GetWidgetFromName(TEXT("MouseSensitivityLabel")))->GetText().ToString()==TEXT("鼠标灵敏度"));
  check(CastChecked<UTextBlock>(Page->GetWidgetFromName(TEXT("MouseSensitivityValue")))->GetText().ToString()==TEXT("1.75x"));
  check(Page->GetWidgetFromName(TEXT("ScreenContent"))->GetVisibility()==ESlateVisibility::Collapsed);
  check(CastChecked<UTextBlock>(Page->GetWidgetFromName(TEXT("SettingsScreenLabel")))->GetText().ToString()==TEXT("显示"));
  CastChecked<UButton>(Page->GetWidgetFromName(TEXT("SettingsScreen")))->OnClicked.Broadcast();
  check(Page->GetWidgetFromName(TEXT("ScreenContent"))->IsVisible());check(!Slider->IsVisible());
  check(CastChecked<UTextBlock>(Page->GetWidgetFromName(TEXT("ScreenTitle")))->GetText().ToString()==TEXT("显示"));
  auto* Quality=CastChecked<UComboBoxString>(Page->GetWidgetFromName(TEXT("QualitySelection")));
  auto* QualitySettings=UGameUserSettings::GetGameUserSettings();const int32 BeforeQuality=QualitySettings->GetOverallScalabilityLevel();
  Quality->OnSelectionChanged.Broadcast(TEXT("Low"),ESelectInfo::OnNavigation);check(QualitySettings->GetOverallScalabilityLevel()==BeforeQuality);
  Quality->OnSelectionChanged.Broadcast(TEXT("Low"),ESelectInfo::Direct);check(QualitySettings->GetOverallScalabilityLevel()==BeforeQuality);
  for(int32 Level=0;Level<5;++Level)
  {
   Quality->OnSelectionChanged.Broadcast(Quality->GetOptionAtIndex(Level),ESelectInfo::OnMouseClick);check(QualitySettings->GetOverallScalabilityLevel()==Level);
   int32 PersistedQuality=-1;check(GConfig->GetInt(TEXT("ScalabilityGroups"),TEXT("sg.ShadowQuality"),PersistedQuality,GGameUserSettingsIni) && PersistedQuality==Level);
  }
  Quality->OnSelectionChanged.Broadcast(TEXT("High"),ESelectInfo::OnMouseClick);
  Page->HandleBack();check(Slider->IsVisible());check(Page->GetWidgetFromName(TEXT("ScreenContent"))->GetVisibility()==ESlateVisibility::Collapsed);
  auto* Display=CastChecked<UComboBoxString>(Page->GetWidgetFromName(TEXT("DisplayModeSelection")));
  check(Display->GetOptionCount()==3);
  check(Page->DisplayModeNames.FindChecked(TEXT("Borderless")).ToString()==TEXT("无边框窗口"));
  auto* UserSettings=UGameUserSettings::GetGameUserSettings();const auto PreviousMode=UserSettings->GetFullscreenMode();
  // Arrow-key browsing and programmatic synchronization never apply or persist a mode.
  Display->OnSelectionChanged.Broadcast(TEXT("Windowed"),ESelectInfo::OnNavigation);check(UserSettings->GetFullscreenMode()==PreviousMode);
  World->WorldType=EWorldType::PIE;
  for(const TCHAR* Mode:{TEXT("Fullscreen"),TEXT("Windowed"),TEXT("Borderless")})Display->OnSelectionChanged.Broadcast(Mode,ESelectInfo::OnMouseClick);
  check(UserSettings->GetFullscreenMode()==PreviousMode);World->WorldType=EWorldType::Game;
 };
 auto* PauseMenu=CreateWidget<UVTGPauseMenu>(PC,Pause->GeneratedClass.Get());auto PauseSlate=PauseMenu->TakeWidget();
 CastChecked<UButton>(PauseMenu->GetWidgetFromName(TEXT("B_Language")))->OnClicked.Broadcast();auto* PauseSettings=FindSettings(PauseMenu);CheckPage(PauseSettings);
 check(PauseMenu->HandleSettingsBack());check(!PauseSettings->IsVisible());check(PauseMenu->GetWidgetFromName(TEXT("VerticalBox_137"))->GetIsEnabled());check(!PauseMenu->HandleSettingsBack());
 auto* MainMenu=CreateWidget<UVTGMainMenu>(PC,Main->GeneratedClass.Get());auto MainSlate=MainMenu->TakeWidget();
 CastChecked<UButton>(MainMenu->GetWidgetFromName(TEXT("Button_1")))->OnClicked.Broadcast();check(!MainMenu->GetIsEnabled());
 UVTGSettingsPage* MainSettings=nullptr;TArray<UObject*> Objects;GetObjectsWithOuter(MainMenu,Objects,true);for(auto* Object:Objects)if(auto* Page=Cast<UVTGSettingsPage>(Object))MainSettings=Page;
 CheckPage(MainSettings);MainSettings->HandleBack();check(MainMenu->GetIsEnabled());
 auto* Reopened=CreateWidget<UVTGSettingsPage>(PC,Settings->GeneratedClass.Get());auto ReopenedSlate=Reopened->TakeWidget();check(FMath::IsNearlyEqual(CastChecked<USlider>(Reopened->GetWidgetFromName(TEXT("MouseSensitivitySlider")))->GetValue(),1.75f));
 check(FMath::IsNearlyEqual(CastChecked<USlider>(Reopened->GetWidgetFromName(TEXT("MasterVolumeSlider")))->GetValue(),.37f));
 check(CastChecked<UComboBoxString>(Reopened->GetWidgetFromName(TEXT("QualitySelection")))->GetSelectedOption()==TEXT("High"));
 auto* MailWidget=CreateWidget<UUserWidget>(PC,Mail->GeneratedClass.Get());
 check(CastChecked<UTextBlock>(MailWidget->GetWidgetFromName(TEXT("NoMessage")))->GetText().ToString()==TEXT("暂无消息。"));
 check(CastChecked<UTextBlock>(MailWidget->GetWidgetFromName(TEXT("TextBlock")))->GetText().ToString()==TEXT("收到新消息，发件人："));
 FString OutputDir;FParse::Value(*Params,TEXT("Output="),OutputDir);
 if(!OutputDir.IsEmpty())
 {
  IFileManager::Get().MakeDirectory(*OutputDir,true);
  FWidgetRenderer Renderer(false);
  auto Render=[&](const TCHAR* Filename,FVector2D Size,bool LanguagePreview=false,bool ScreenPreview=false)
  {
   auto* Preview=CreateWidget<UVTGSettingsPage>(PC,Settings->GeneratedClass.Get());auto PreviewSlate=Preview->TakeWidget();
   if(ScreenPreview)CastChecked<UButton>(Preview->GetWidgetFromName(TEXT("SettingsScreen")))->OnClicked.Broadcast();
   if(LanguagePreview)CastChecked<UButton>(Preview->GetWidgetFromName(TEXT("SettingsLanguage")))->OnClicked.Broadcast();
   auto Root=SNew(SOverlay)
    +SOverlay::Slot()[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"))).BorderBackgroundColor(FLinearColor(.12f,.17f,.19f,1.f))]
    +SOverlay::Slot()[PreviewSlate];
   auto Window=SNew(SWindow).ClientSize(Size).SizingRule(ESizingRule::FixedSize)[Root];FSlateApplication::Get().AddWindow(Window,false);
   Preview->ForceLayoutPrepass();FSlateApplication::Get().Tick(ESlateTickType::Time);
   if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
   auto* Target=Renderer.DrawWidget(Root,Size);FlushRenderingCommands();
   for(int I=0;I<3;++I){Preview->InvalidateLayoutAndVolatility();Renderer.DrawWidget(Target,Root,Size,.016f);FlushRenderingCommands();}
   TArray<FColor> Pixels;FReadSurfaceDataFlags Flags(RCM_UNorm);Flags.SetLinearToGamma(false);check(Target->GameThread_GetRenderTargetResource()->ReadPixels(Pixels,Flags));
   TArray64<uint8> PNG;FImageUtils::PNGCompressImageArray(Size.X,Size.Y,Pixels,PNG);check(FFileHelper::SaveArrayToFile(PNG,*(OutputDir/Filename)));
   FSlateApplication::Get().RequestDestroyWindow(Window);Preview->ReleaseSlateResources(true);
  };
  Render(TEXT("screen-zh.png"),{1920,1080},false,true);Render(TEXT("screen-zh-small.png"),{1024,576},false,true);
  Render(TEXT("settings-zh.png"),{1920,1080});Render(TEXT("settings-zh-small.png"),{1280,720});
  Render(TEXT("settings-zh-compact.png"),{1024,576});
  check(Languages->SetLanguage(TEXT("en-US")));Render(TEXT("settings-en.png"),{1920,1080});Render(TEXT("screen-en.png"),{1920,1080},false,true);Render(TEXT("language-en.png"),{1920,1080},true);
  check(Languages->SetLanguage(TEXT("zh-Hans")));Render(TEXT("language-zh.png"),{1920,1080},true);
 }
 MainMenu->ReleaseSlateResources(true);PauseMenu->ReleaseSlateResources(true);Reopened->ReleaseSlateResources(true);
 GI->RemoveLocalPlayer(Local);Viewport->DetachViewportClient();GI->GetWorldContext()->GameViewport=nullptr;GI->Shutdown();World->DestroyWorld(false);GEngine->DestroyWorldContext(World);
 UGameUserSettings::GetGameUserSettings()->ScalabilityQuality=PreviousQuality;Scalability::SetQualityLevels(PreviousAppliedQuality);
 GGameUserSettingsIni=PreviousIni;GetMutableDefault<UVTGMouseSettings>()->Sensitivity=PreviousSensitivity;
 GetMutableDefault<UVTGAudioSettings>()->MasterVolume=PreviousVolume;
 UE_LOG(LogTemp,Display,TEXT("SHARED_SETTINGS_VERIFY_PASS: both entry buttons, shared authored page/language asset, nested return, sensitivity modifier and reopen, Chinese mail text"));
 return 0;
}

