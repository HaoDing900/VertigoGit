#include "VTGMainMenuFlowCommandlet.h"
#include "UI/VTGMenuSubPage.h"
#include "UI/VTGMainMenu.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/PanelWidget.h"
#include "Components/ScrollBox.h"
#include "Components/Border.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateNoResource.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/CanvasPanel.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"
#include "K2Node_ComponentBoundEvent.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "KismetCompiler.h"
#include "WidgetBlueprint.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "UI/VTGLocalizationSubsystem.h"
#include "Save/VTGSaveCoordinator.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "Framework/Application/SlateApplication.h"
#include "Interfaces/ISlateRHIRendererModule.h"
#include "Slate/WidgetRenderer.h"
#include "Engine/TextureRenderTarget2D.h"
#include "ImageUtils.h"
#include "RenderingThread.h"
#include "ShaderCompiler.h"
#include "Misc/FileHelper.h"
#include "Misc/ConfigCacheIni.h"
#include "UObject/UnrealType.h"
#include "VTGGameInstanceBase.h"
#include "UObject/MetaData.h"
#include "LevelSequence.h"
#include "LevelSequencePlayer.h"
#include "UI/VTGLanguageSettingsPage.h"
#include "UI/VTGExitConfirmPage.h"
#include "UI/VTGPauseMenu.h"

UVTGMainMenuFlowCommandlet::UVTGMainMenuFlowCommandlet(){IsClient=false;IsServer=false;IsEditor=true;LogToConsole=true;}
static bool PersistMenu(UWidgetBlueprint* BP)
{
 FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);FCompilerResultsLog Log;
 FKismetEditorUtilities::CompileBlueprint(BP,EBlueprintCompileOptions::None,&Log);if(Log.NumErrors)return false;
 FSavePackageArgs A;A.TopLevelFlags=RF_Public|RF_Standalone;A.SaveFlags=SAVE_NoError;
 return UPackage::SavePackage(BP->GetOutermost(),BP,*FPackageName::LongPackageNameToFilename(BP->GetOutermost()->GetName(),FPackageName::GetAssetPackageExtension()),A);
}
#include "VTGMainMenuPolish.inl"
int32 UVTGMainMenuFlowCommandlet::Main(const FString& Params)
{
 const bool Apply=FParse::Param(*Params,TEXT("Apply"));
 if(FParse::Param(*Params,TEXT("Polish")))return PolishMenuPages(Apply);
 const TCHAR* Names[]={TEXT("WBP_ChooseLanguage"),TEXT("WBP_UserAgreement"),TEXT("WBP_NewGameConfirm")};
 for(int32 I=0;I<3;++I)
 {
  FString Path=FString(TEXT("/Game/Widget/MainMenu/"))+Names[I];auto* BP=LoadObject<UWidgetBlueprint>(nullptr,*Path);
  if(!BP&&Apply)
  {
   auto* Package=CreatePackage(*Path);
   BP=CastChecked<UWidgetBlueprint>(FKismetEditorUtilities::CreateBlueprint(UVTGMenuSubPage::StaticClass(),Package,Names[I],BPTYPE_Normal,UWidgetBlueprint::StaticClass(),UWidgetBlueprintGeneratedClass::StaticClass()));
   UVTGMenuSubPage::BuildDefaultLayout(BP->WidgetTree);
   if(I==0){auto* Title=CastChecked<UTextBlock>(BP->WidgetTree->FindWidget(TEXT("PageTitle")));auto Font=Title->GetFont();Font.Size=32;Title->SetFont(Font);}
   BP->GetOutermost()->GetMetaData()->SetValue(BP,TEXT("VTG.MenuTypographyRevision"),TEXT("1"));
   FKismetEditorUtilities::CompileBlueprint(BP);
   auto* D=CastChecked<UVTGMenuSubPage>(BP->GeneratedClass->GetDefaultObject());
   D->bLanguageSelection=I==0;D->bShowCancel=I!=0;
   D->TitleEnglish=FText::FromString(I==0?TEXT("Choose Language"):I==1?TEXT("User Agreement"):TEXT("New Game"));
   D->TitleChinese=FText::FromString(I==0?TEXT("选择语言"):I==1?TEXT("用户协议"):TEXT("新游戏"));
   D->BodyEnglish=FText::FromString(I==0?TEXT("Choose your display language. You can change it later in Settings."):I==1?TEXT("USER AGREEMENT — PLACEHOLDER\n\nThe final user agreement will be added here. This placeholder is for development and is not the final agreement.\n\n1. About the game\n[Add agreement text here.]\n\n2. Use of the game\n[Add agreement text here.]\n\n3. Data and privacy\n[Add agreement text here.]\n\n4. Other terms\n[Add agreement text here.]\n\nSelect I Agree to continue."):TEXT("Start a new game? The autosave will be replaced as the new game progresses. Manual save slots are kept."));
   D->BodyChinese=FText::FromString(I==0?TEXT("请选择显示语言。之后可以在设置中更改。"):I==1?TEXT("用户协议 — 占位内容\n\n正式用户协议将在此补充。当前内容仅用于开发，不代表最终协议。\n\n一、关于游戏\n[在此填写协议正文。]\n\n二、游戏使用\n[在此填写协议正文。]\n\n三、数据与隐私\n[在此填写协议正文。]\n\n四、其他条款\n[在此填写协议正文。]\n\n同意后，选择“我同意”继续。 "):TEXT("确定开始新游戏吗？新游戏推进后会替换自动存档；手动存档将保留。"));
   D->AcceptEnglish=FText::FromString(I==0?TEXT("Continue"):I==1?TEXT("I Agree"):TEXT("New Game"));
   D->AcceptChinese=FText::FromString(I==0?TEXT("继续"):I==1?TEXT("我同意"):TEXT("新游戏"));
   if(!PersistMenu(BP))return 2;
  }
  if(Apply)
  {
   auto* Scroll=CastChecked<UScrollBox>(BP->WidgetTree->FindWidget(TEXT("BodyScroll")));
   auto Style=Scroll->GetWidgetStyle();Style.TopShadowBrush=FSlateNoResource();Style.BottomShadowBrush=FSlateNoResource();Style.LeftShadowBrush=FSlateNoResource();Style.RightShadowBrush=FSlateNoResource();Scroll->SetWidgetStyle(Style);
   if(!PersistMenu(BP))return 2;
  }
  if(Apply&&I==0)
  {
   auto* Scroll=CastChecked<UScrollBox>(BP->WidgetTree->FindWidget(TEXT("BodyScroll")));
   Scroll->SetAlwaysShowScrollbar(false);CastChecked<UCanvasPanelSlot>(Scroll->Slot)->SetSize(FVector2D(740,70));
   // Match the pause settings field while retaining editable Designer properties.
   auto* Combo=CastChecked<UComboBoxString>(BP->WidgetTree->FindWidget(TEXT("PageLanguage")));
   Combo->SetHasDownArrow(false);Combo->SetContentPadding(FMargin(16,12,60,12));
   Combo->ForegroundColor=FSlateColor(FLinearColor(.9f,.95f,.95f,1));
   auto Style=Combo->GetWidgetStyle();
   Style.ComboButtonStyle.ButtonStyle.SetNormal(FSlateColorBrush(FLinearColor(.35f,.7f,.74f,.08f)));
   Style.ComboButtonStyle.ButtonStyle.SetHovered(FSlateColorBrush(FLinearColor(.35f,.7f,.74f,.20f)));
   Style.ComboButtonStyle.ButtonStyle.SetPressed(FSlateColorBrush(FLinearColor(.35f,.7f,.74f,.30f)));
   Style.ComboButtonStyle.MenuBorderBrush=FSlateColorBrush(FLinearColor(.035f,.08f,.09f,1));
   Combo->SetWidgetStyle(Style);
   for(int32 StrokeIndex=0;StrokeIndex<2;++StrokeIndex)
   {
    FName StrokeName(*FString::Printf(TEXT("LanguageArrow%d"),StrokeIndex));
    if(!BP->WidgetTree->FindWidget(StrokeName))
    {
     auto* Stroke=BP->WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(),StrokeName);Stroke->SetBrushColor(FLinearColor(.75f,.9f,.9f,1));Stroke->SetVisibility(ESlateVisibility::HitTestInvisible);
     auto* Slot=CastChecked<UCanvasPanel>(Combo->GetParent())->AddChildToCanvas(Stroke);Slot->SetPosition(FVector2D(795+StrokeIndex*8,382));Slot->SetSize(FVector2D(13,2));Stroke->SetRenderTransformAngle(StrokeIndex==0?45.f:-45.f);
    }
   }
   Combo->Font=CastChecked<UTextBlock>(BP->WidgetTree->FindWidget(TEXT("AcceptLabel")))->GetFont();
   if(!PersistMenu(BP))return 2;
  }
  if(!BP||!BP->GeneratedClass->IsChildOf(UVTGMenuSubPage::StaticClass())||!BP->WidgetTree->FindWidget(TEXT("BodyScroll")))return 3;
  auto* Defaults=CastChecked<UVTGMenuSubPage>(BP->GeneratedClass->GetDefaultObject());
  if(Defaults->BodyEnglish.IsEmpty()||Defaults->BodyChinese.IsEmpty()||Defaults->bLanguageSelection!=(I==0))return 4;
 }
 auto* Menu=LoadObject<UWidgetBlueprint>(nullptr,TEXT("/Game/Widget/MainMenu/MainMenu/WBP_MainMenu"));if(!Menu)return 5;
 if(Apply)
 {
  FString File=FPackageName::LongPackageNameToFilename(Menu->GetOutermost()->GetName(),FPackageName::GetAssetPackageExtension());
  FString Backup=FPaths::ProjectDir()/TEXT("Scripts/MainMenuFlow/Backup/WBP_MainMenu.uasset");IFileManager::Get().MakeDirectory(*FPaths::GetPath(Backup),true);if(!IFileManager::Get().FileExists(*Backup))IFileManager::Get().Copy(*Backup,*File);
  for(UEdGraph* G:Menu->UbergraphPages)for(UEdGraphNode* N:G->Nodes)if(auto* E=Cast<UK2Node_ComponentBoundEvent>(N))if(E->ComponentPropertyName==TEXT("Button_86"))if(auto* Then=E->FindPin(TEXT("then")))GetDefault<UEdGraphSchema_K2>()->BreakPinLinks(*Then,true);
  auto* New=CastChecked<UButton>(Menu->WidgetTree->FindWidget(TEXT("Button_86")));auto* Continue=CastChecked<UButton>(Menu->WidgetTree->FindWidget(TEXT("Button")));
  CastChecked<UTextBlock>(New->GetContent())->SetText(FText::FromString(TEXT("新游戏")));
  // Preserve every authored slot property by swapping slot contents (same panel).
  auto* NS=Cast<UCanvasPanelSlot>(New->Slot);auto* CS=Cast<UCanvasPanelSlot>(Continue->Slot);
  if(NS&&CS){if(CS->GetPosition().Y>NS->GetPosition().Y){auto P=NS->GetPosition();NS->SetPosition(CS->GetPosition());CS->SetPosition(P);}}
  else if(auto* Parent=New->GetParent())
  {
   if(Parent!=Continue->GetParent())return 6;
   int32 NI=Parent->GetChildIndex(New),CI=Parent->GetChildIndex(Continue);
   if(CI>NI){auto* NSlot=New->Slot.Get();auto* CSlot=Continue->Slot.Get();NSlot->Content=Continue;CSlot->Content=New;New->Slot=CSlot;Continue->Slot=NSlot;}
  }
  auto* Defaults=CastChecked<UVTGMainMenu>(Menu->GeneratedClass->GetDefaultObject());
  Defaults->LanguagePageClass=LoadClass<UVTGMenuSubPage>(nullptr,TEXT("/Game/Widget/MainMenu/WBP_ChooseLanguage.WBP_ChooseLanguage_C"));
  Defaults->AgreementPageClass=LoadClass<UVTGMenuSubPage>(nullptr,TEXT("/Game/Widget/MainMenu/WBP_UserAgreement.WBP_UserAgreement_C"));
  Defaults->NewGamePageClass=LoadClass<UVTGMenuSubPage>(nullptr,TEXT("/Game/Widget/MainMenu/WBP_NewGameConfirm.WBP_NewGameConfirm_C"));
  if(!PersistMenu(Menu))return 7;
 }
 for(UEdGraph* G:Menu->UbergraphPages)for(UEdGraphNode* N:G->Nodes)if(auto* E=Cast<UK2Node_ComponentBoundEvent>(N))if(E->ComponentPropertyName==TEXT("Button_86"))if(auto* Then=E->FindPin(TEXT("then")))if(Then->LinkedTo.Num())return 8;
 auto* Defaults=CastChecked<UVTGMainMenu>(Menu->GeneratedClass->GetDefaultObject());
 check(Defaults->LanguagePageClass&&Defaults->AgreementPageClass&&Defaults->NewGamePageClass);
 check(Defaults->NewGameMap==TEXT("L2Bar")&&Defaults->NewGameStage==TEXT("Stage_Bar_Intro"));
 auto* C=Menu->WidgetTree->FindWidget(TEXT("Button"));auto* N=Menu->WidgetTree->FindWidget(TEXT("Button_86"));
 check(C->GetParent()==N->GetParent()&&C->GetParent()->GetChildIndex(C)<N->GetParent()->GetChildIndex(N));
 if(FParse::Param(*Params,TEXT("RuntimeTest")))
 {
  // Every settings write goes to a disposable QA ini; disk save slots remain read-only.
  TGuardValue<FString> SettingsGuard(GGameUserSettingsIni,FPaths::ProjectSavedDir()/TEXT("QA/MainMenuFlow/GameUserSettings.ini"));
  IFileManager::Get().MakeDirectory(*FPaths::GetPath(GGameUserSettingsIni),true);
  if(!FSlateApplication::IsInitialized())FSlateApplication::InitializeAsStandaloneApplication(FModuleManager::LoadModuleChecked<ISlateRHIRendererModule>(TEXT("SlateRHIRenderer")).CreateSlateRHIRenderer());
  auto Init=UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
  auto* W=UWorld::CreateWorld(EWorldType::Game,false,TEXT("MainMenuFlowQA"),nullptr,true,ERHIFeatureLevel::Num,&Init);
  auto* GI=NewObject<UVTGGameInstanceBase>(GEngine);GI->InitializeStandalone();auto* Dummy=GI->GetWorld();GI->GetWorldContext()->SetCurrentWorld(W);W->SetGameInstance(GI);Dummy->DestroyWorld(false);
  auto* PC=W->SpawnActor<APlayerController>();auto* Local=NewObject<ULocalPlayer>(GEngine);GI->AddLocalPlayer(Local,FPlatformUserId::CreateFromInternalId(0));PC->SetPlayer(Local);W->AddController(PC);
  auto* L=GI->GetSubsystem<UVTGLocalizationSubsystem>();check(L);
  auto* Instance=CreateWidget<UVTGMainMenu>(PC,Menu->GeneratedClass.Get());check(Instance);Instance->AddToRoot();
  auto* Save=GI->GetSubsystem<UVTGSaveCoordinator>();check(Save);
  auto* Count=FindFProperty<FIntProperty>(Save->GetClass(),TEXT("MaxSlots"));int32 Prior=Count->GetPropertyValue_InContainer(Save);Count->SetPropertyValue_InContainer(Save,0);
  Instance->RefreshContinue();check(Instance->GetWidgetFromName(TEXT("Button"))->GetVisibility()==ESlateVisibility::Collapsed);Count->SetPropertyValue_InContainer(Save,Prior);
  Instance->bOnboarding=true;Instance->NewGame();check(!Instance->bStarting);
  // Real generated page widget trees and delegates, both translations, no world ticking required.
  FString PreviewDir;bool Render=FParse::Value(*Params,TEXT("PreviewDir="),PreviewDir);
  if(Render)IFileManager::Get().MakeDirectory(*PreviewDir,true);
  const TCHAR* RuntimeNames[]={Names[0],Names[1],Names[2],TEXT("WBP_InternalTestNotice")};
  for(int32 I=0;I<4;++I)
  {
   const TCHAR* PageName=RuntimeNames[I];
   FString Path=FString(TEXT("/Game/Widget/MainMenu/"))+PageName+TEXT(".")+PageName+TEXT("_C");
   auto* Page=CreateWidget<UVTGMenuSubPage>(PC,LoadClass<UVTGMenuSubPage>(nullptr,*Path));check(Page);auto Slate=Page->TakeWidget();
   auto* Combo=CastChecked<UComboBoxString>(Page->GetWidgetFromName(TEXT("PageLanguage")));
   if(I==0)
   {
    check(Combo->OnGenerateWidgetEvent.IsBound());
    for(const FString Option:{FString(TEXT("English")),FString(TEXT("简体中文"))})
    {
     auto* Row=CastChecked<UTextBlock>(Combo->OnGenerateWidgetEvent.Execute(Option));
     check(Row->GetColorAndOpacity().GetSpecifiedColor()==FLinearColor::White);
     check(Row->GetFont()==Combo->GetFont());
    }
   }
   FString EnglishTitle;
   for(int32 Language=0;Language<(I==3?3:2);++Language)
   {
    check(L->SetLanguage(Language==0?TEXT("en-US"):Language==1?TEXT("zh-Hans"):TEXT("origin")));
    const FString ActualTitle=CastChecked<UTextBlock>(Page->GetWidgetFromName(TEXT("PageTitle")))->GetText().ToString();
    if(Language==0)EnglishTitle=ActualTitle;
    if(I==1){const FString ExpectedTitle=Language==0?TEXT("Disclaimer and User Agreement"):TEXT("免责声明与用户协议");checkf(ActualTitle==ExpectedTitle,TEXT("%s language=%d title=[%s] expected=[%s]"),Names[I],Language,*ActualTitle,*ExpectedTitle);}
    else check(!ActualTitle.IsEmpty() && (Language==0 || ActualTitle!=EnglishTitle));
    if(I==3)
    {
     const auto& Text=CastChecked<UTextBlock>(Page->GetWidgetFromName(TEXT("PageBody")))->GetText();const FString Body=Text.ToString();
     check(Body.Contains(Language==0?TEXT("internal testing only"):TEXT("仅用于内部测试")) && Body.Contains(TEXT("Scattle")));
     check(FTextInspector::GetSourceString(Text) && FTextInspector::GetSourceString(Text)->Contains(TEXT("仅用于内部测试")));
    }
    if(I==0){Combo->SetSelectedIndex(Language);check(L->GetLanguage()==(Language==0?TEXT("en-US"):TEXT("zh-Hans")));}
    if(Render)
    {
     if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
     FWidgetRenderer Renderer(true);auto* Target=Renderer.DrawWidget(Slate,FVector2D(1920,1080));FlushRenderingCommands();
     for(int32 Frame=0;Frame<3;++Frame){FSlateApplication::Get().Tick();Renderer.DrawWidget(Target,Slate,FVector2D(1920,1080),.016f);FlushRenderingCommands();}
     TArray<FColor> Pixels;check(Target->GameThread_GetRenderTargetResource()->ReadPixels(Pixels));TArray64<uint8> PNG;FImageUtils::PNGCompressImageArray(1920,1080,Pixels,PNG);check(FFileHelper::SaveArrayToFile(PNG,*(PreviewDir/FString::Printf(TEXT("%s-%d.png"),PageName,Language))));
     if(I==1)
     {
      auto* AgreementScroll=CastChecked<UScrollBox>(Page->GetWidgetFromName(TEXT("BodyScroll")));auto* Footer=Page->GetWidgetFromName(TEXT("AgreementAcknowledgement"));check(Footer);
      const FVector2D FooterPosition=Footer->GetCachedGeometry().GetAbsolutePosition();AgreementScroll->ScrollToEnd();
      for(int32 Frame=0;Frame<4;++Frame){FSlateApplication::Get().Tick();Renderer.DrawWidget(Target,Slate,FVector2D(1920,1080),.016f);FlushRenderingCommands();}
      check(Footer->GetCachedGeometry().GetAbsolutePosition().Equals(FooterPosition,.1f));
      check(Target->GameThread_GetRenderTargetResource()->ReadPixels(Pixels));PNG.Reset();FImageUtils::PNGCompressImageArray(1920,1080,Pixels,PNG);check(FFileHelper::SaveArrayToFile(PNG,*(PreviewDir/FString::Printf(TEXT("%s-%d-bottom.png"),Names[I],Language))));AgreementScroll->ScrollToStart();
     }
    }
   }
   check(Page->GetWidgetFromName(TEXT("PageCancel"))->GetVisibility()==(I==0?ESlateVisibility::Collapsed:ESlateVisibility::Visible));
   Page->RemoveFromParent();
  }
  Instance->bPreviewFirstRun=false;
  checkf(Instance->LanguagePageClass&&Instance->GetOwningPlayer(),TEXT("class=%s player=%s PC=%s localPC=%s"),*GetNameSafe(Instance->LanguagePageClass),*GetNameSafe(Instance->GetOwningPlayer()),*GetNameSafe(PC),*GetNameSafe(Local->PlayerController));
  Instance->ShowLanguage();check(Instance->ActivePage&&Instance->ActivePage->bLanguageSelection);
  auto Click=[&](const TCHAR* Name){CastChecked<UButton>(Instance->ActivePage->GetWidgetFromName(Name))->OnClicked.Broadcast();};
  Click(TEXT("PageAccept"));check(Instance->ActivePage->IsA(Instance->InternalTestPageClass) && Instance->bOnboarding);
  check(L->GetLanguage()==TEXT("en-US"));
  check(CastChecked<UTextBlock>(Instance->ActivePage->GetWidgetFromName(TEXT("PageBody")))->GetText().ToString().Contains(TEXT("internal testing only")));
  Click(TEXT("PageCancel"));check(Instance->ActivePage->bLanguageSelection && Instance->bOnboarding);
  Click(TEXT("PageAccept"));Click(TEXT("PageAccept"));check(Instance->ActivePage->bUserAgreement && Instance->bOnboarding);
  Click(TEXT("PageCancel"));check(Instance->ActivePage->bUserAgreement && Instance->bOnboarding && Instance->bAgreementExitRequested);
  Instance->bShowInternalTestNotice=false;Instance->ShowLanguage();Click(TEXT("PageAccept"));check(Instance->ActivePage->bUserAgreement && Instance->bOnboarding);
  Instance->bShowInternalTestNotice=true;
  Instance->ShowLanguage();
  Click(TEXT("PageAccept"));Click(TEXT("PageAccept"));Click(TEXT("PageAccept"));check(!Instance->bOnboarding&&!Instance->ActivePage&&Instance->GetIsEnabled());
  int32 Accepted=0;check(GConfig->GetInt(TEXT("Vertigo.FirstRun"),TEXT("AcceptedAgreementVersion"),Accepted,GGameUserSettingsIni)&&Accepted==Instance->AgreementVersion);
  if(FParse::Param(*Params,TEXT("FirstRunOnly")))
  {
   auto* Repeat=CreateWidget<UVTGMainMenu>(PC,Menu->GeneratedClass.Get());auto RepeatSlate=Repeat->TakeWidget();check(!Repeat->bOnboarding && !Repeat->ActivePage);
   GConfig->SetInt(TEXT("Vertigo.FirstRun"),TEXT("AcceptedAgreementVersion"),1,GGameUserSettingsIni);
   auto* Upgrade=CreateWidget<UVTGMainMenu>(PC,Menu->GeneratedClass.Get());auto UpgradeSlate=Upgrade->TakeWidget();check(Upgrade->bOnboarding && Upgrade->ActivePage && Upgrade->ActivePage->bLanguageSelection);Upgrade->ActivePage->RemoveFromParent();
   GConfig->SetInt(TEXT("Vertigo.FirstRun"),TEXT("AcceptedAgreementVersion"),Instance->AgreementVersion,GGameUserSettingsIni);GConfig->Flush(false,GGameUserSettingsIni);
   Instance->RemoveFromRoot();GI->Shutdown();W->DestroyWorld(false);
   UE_LOG(LogTemp,Display,TEXT("FIRST RUN RUNTIME PASS: language -> editable notice -> agreement; back and disable switch; Chinese Origin and bilingual real pages; main menu blocked until accept; EXIT does not accept; isolated ini persistence; repeat launch skips onboarding; old version reopens onboarding."));return 0;
  }
  // Both entry paths use the real stand-up asset, with a test-only virtual travel sink.
  for(int32 WithConfirmation=0;WithConfirmation<2;++WithConfirmation)
  {
   auto* TestMenu=CreateWidget<UVTGMenuFlowTestMenu>(PC);TestMenu->AddToRoot();
   if(WithConfirmation)
   {
    TestMenu->OpenPage(Instance->NewGamePageClass);
    TestMenu->ActivePage->OnAccepted.AddUniqueDynamic(TestMenu,&UVTGMainMenu::StartNewGame);
    CastChecked<UButton>(TestMenu->ActivePage->GetWidgetFromName(TEXT("PageAccept")))->OnClicked.Broadcast();
   }
   else TestMenu->StartNewGame();
   auto* Player=TestMenu->NewGameSequencePlayer.Get();check(Player&&Player->IsPlaying());
   check(TestMenu->TravelCount==0&&!TestMenu->ActivePage&&TestMenu->GetVisibility()==ESlateVisibility::Hidden);
   TestMenu->StartNewGame();check(TestMenu->NewGameSequencePlayer==Player&&TestMenu->TravelCount==0);
   Player->Update(.1f);check(TestMenu->TravelCount==0);
   // A real player completion event, rather than a manually broadcast callback or a fixed timer.
   Player->Update(Player->GetDuration().AsSeconds()+1.f);
   check(TestMenu->TravelCount==1&&TestMenu->bTravelRequested);
   TestMenu->FinishNewGameSequence();check(TestMenu->TravelCount==1);
   TestMenu->NativeDestruct();TestMenu->RemoveFromRoot();
  }
  // Pause pages are created natively: check their actual generated text, including popup rows.
  auto* PauseBP=LoadObject<UWidgetBlueprint>(nullptr,TEXT("/Game/Widget/WBP_PauseMenu"));check(PauseBP);
  auto* PauseDefaults=CastChecked<UVTGPauseMenu>(PauseBP->GeneratedClass->GetDefaultObject());check(PauseDefaults->LanguagePageClass&&PauseDefaults->ExitPageClass);
  auto* PauseLanguage=CreateWidget<UVTGLanguageSettingsPage>(PC,PauseDefaults->LanguagePageClass);PauseLanguage->Configure(L,nullptr);auto PauseSlate=PauseLanguage->TakeWidget();
  check(CastChecked<UTextBlock>(PauseLanguage->GetWidgetFromName(TEXT("LanguageHeading")))->GetFont().Size==34);
  auto* PauseCombo=CastChecked<UComboBoxString>(PauseLanguage->GetWidgetFromName(TEXT("LanguageSelection")));
  auto* PauseRow=PauseCombo->OnGenerateWidgetEvent.Execute(TEXT("en-US"));
  check(CastChecked<UTextBlock>(CastChecked<UBorder>(PauseRow)->GetContent())->GetFont().Size==22);
  auto* PauseExit=CreateWidget<UVTGExitConfirmPage>(PC,PauseDefaults->ExitPageClass);PauseExit->Configure(L,nullptr,TSoftObjectPtr<UWorld>());auto ExitSlate=PauseExit->TakeWidget();
  check(CastChecked<UTextBlock>(PauseExit->GetWidgetFromName(TEXT("ExitHeading")))->GetFont().Size==34);
  for(const FString Code:{FString(TEXT("zh-Hans")),FString(TEXT("en-US"))})
  {
   check(L->SetLanguage(Code));
   check(CastChecked<UTextBlock>(PauseLanguage->GetWidgetFromName(TEXT("LanguageHeading")))->GetText().ToString()==(Code==TEXT("zh-Hans")?TEXT("语言"):TEXT("Language")));
   check(CastChecked<UTextBlock>(PauseExit->GetWidgetFromName(TEXT("ExitToMainMenuLabel")))->GetText().ToString()==(Code==TEXT("zh-Hans")?TEXT("返回主菜单"):TEXT("Return to Main Menu")));
   if(Render)
   {
    auto RenderPage=[&](TSharedRef<SWidget> Slate,const FString& Name)
    {
     FWidgetRenderer Renderer(true);auto* Target=Renderer.DrawWidget(Slate,FVector2D(1920,1080));FlushRenderingCommands();
     for(int32 Frame=0;Frame<3;++Frame){FSlateApplication::Get().Tick();Renderer.DrawWidget(Target,Slate,FVector2D(1920,1080),.016f);FlushRenderingCommands();}
     TArray<FColor> Pixels;check(Target->GameThread_GetRenderTargetResource()->ReadPixels(Pixels));TArray64<uint8> PNG;FImageUtils::PNGCompressImageArray(1920,1080,Pixels,PNG);check(FFileHelper::SaveArrayToFile(PNG,*(PreviewDir/(Name+TEXT("-")+Code+TEXT(".png")))));
    };
    RenderPage(PauseSlate,TEXT("WBP_PauseLanguage"));RenderPage(ExitSlate,TEXT("WBP_PauseExitConfirm"));
    for(const FName Name:{FName(TEXT("ExitBreadcrumb")),FName(TEXT("ExitBackLabel")),FName(TEXT("ExitBackHint"))})
    {
     auto* Label=CastChecked<UTextBlock>(PauseExit->GetWidgetFromName(Name));
     UE_LOG(LogTemp,Display,TEXT("MENU PREVIEW %s text=%s visibility=%d opacity=%g size=%s parent=%s"),*Name.ToString(),*Label->GetText().ToString(),static_cast<int32>(Label->GetVisibility()),Label->GetRenderOpacity(),*Label->GetCachedGeometry().GetLocalSize().ToString(),*GetNameSafe(Label->GetParent()));
     check(!Label->GetText().IsEmpty()&&Label->GetRenderOpacity()>0);
    }
   }
   Instance->RefreshLabels(Code);
   check(CastChecked<UTextBlock>(CastChecked<UButton>(Instance->GetWidgetFromName(TEXT("Button_86")))->GetContent())->GetText().ToString()==(Code==TEXT("zh-Hans")?TEXT("新游戏"):TEXT("New Game")));
  }
  // Designer changes survive construction and language refresh: no C++ wording overwrites.
  auto* ExitWarning=CastChecked<UTextBlock>(PauseExit->GetWidgetFromName(TEXT("ExitWarning")));
  ExitWarning->SetText(FText::AsCultureInvariant(TEXT("QA designer override")));
  check(L->SetLanguage(TEXT("zh-Hans")));check(ExitWarning->GetText().ToString()==TEXT("QA designer override"));
  UE_LOG(LogTemp,Display,TEXT("EDITABLE MENU RUNTIME PASS: authored pause pages switch zh/en; authored main buttons switch zh/en; designer text survives language refresh"));
  UE_LOG(LogTemp,Display,TEXT("MENU POLISH RUNTIME PASS: white popup rows; pause headings 34; both new-game paths play once, defer travel until real sequence completion, and travel once"));
  Instance->RemoveFromRoot();
  GI->Shutdown();W->DestroyWorld(false);
  UE_LOG(LogTemp,Display,TEXT("MAIN MENU RUNTIME PASS: empty slots hidden, first-run blocks new game, bilingual real pages, language switch, agreement persisted to isolated QA ini"));
 }
 UE_LOG(LogTemp,Display,TEXT("MAIN MENU FLOW PASS: three editable pages, disconnected legacy new-game travel, compiled menu"));return 0;
}
