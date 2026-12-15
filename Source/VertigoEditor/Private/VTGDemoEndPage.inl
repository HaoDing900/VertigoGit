#include "UI/VTGInfoInGamePage.h"
#include "UI/VTGShowInfoPageEvent.h"
#include "UI/VTGLocalizationSubsystem.h"
#include "VTGGameInstanceBase.h"
#include "Engine/LocalPlayer.h"
#include "EngineUtils.h"
#include "UObject/UObjectIterator.h"
#include "Misc/ConfigCacheIni.h"
#include "ShaderCompiler.h"
#include "Widgets/SVirtualWindow.h"
#include "Input/HittestGrid.h"
#include "Engine/GameViewportClient.h"

namespace DemoEndPage
{
const TCHAR* DialoguePath=TEXT("/Game/Narrative/Dialogues/Levels/L6Factory/L6Tunnel_ClinicToFactory/L6Tunnel_ClinicToFactory");
int32 Install(bool Verify)
{
 auto* Table=LoadObject<UDataTable>(nullptr,TEXT("/Game/Widget/InfoPage/DT_InfoPages"));check(Table && Table->GetRowStruct()==FVTGInfoPageRow::StaticStruct());
 auto* Row=Table->FindRow<FVTGInfoPageRow>(TEXT("DemoEnd"),TEXT("DemoEnd"),false);bool Created=false;
 if(!Row)
 {
  check(!Verify);PlaytestExtra::Backup(Table);FVTGInfoPageRow New;
  auto Text=[](const TCHAR* Key,const TCHAR* Source){return FText::ChangeKey(TEXT("VTG.InfoPage"),Key,FText::FromString(Source));};
  New.Title=Text(TEXT("DemoEnd.Title"),TEXT("VERTIGO Demo"));
  New.Body=Text(TEXT("DemoEnd.Body"),TEXT("This is the content of VERTIGO Demo. Thanks for playing."));
  New.DismissLabel=Text(TEXT("DemoEnd.DismissLabel"),TEXT("Main Menu"));New.bReturnToMainMenu=true;
  Table->AddRow(TEXT("DemoEnd"),New);PlaytestFollowup::Save(Table);Created=true;Row=Table->FindRow<FVTGInfoPageRow>(TEXT("DemoEnd"),TEXT("DemoEnd"));
 }
 check(Row && Row->bReturnToMainMenu);
 auto* Combat=Table->FindRow<FVTGInfoPageRow>(TEXT("Combat"),TEXT("DemoEnd"));check(Combat && !Combat->bReturnToMainMenu);
 auto* BP=LoadObject<UDialogueBlueprint>(nullptr,DialoguePath);check(BP);
 auto* Node=PlaytestFollowup::Node(BP->DialogueTemplate,TEXT("NPC_41"));check(Node);
 UVTGShowInfoPageEvent* Event=nullptr;for(auto* Item:Node->Events)if(auto* Match=Cast<UVTGShowInfoPageEvent>(Item))if(Match->PageId==TEXT("DemoEnd"))Event=Match;
 if(!Event){check(!Verify);PlaytestExtra::Backup(BP);Event=NewObject<UVTGShowInfoPageEvent>(Node,NAME_None,RF_Transactional);Event->PageId=TEXT("DemoEnd");Event->EventRuntime=EEventRuntime::Start;Node->Events.Add(Event);check(AlleyFix::Save(BP));}
 check(Event && Event->EventRuntime==EEventRuntime::Start);
 if(Created)
 {
  FString Error;check(VTGManualLocalization::GatherAssetAndSave(Table,Error));
  struct FTranslation{const TCHAR* Key;const TCHAR* Source;const TCHAR* Chinese;};
  for(const auto& T:TArray<FTranslation>{{TEXT("DemoEnd.Title"),TEXT("VERTIGO Demo"),TEXT("VERTIGO Demo")},{TEXT("DemoEnd.Body"),TEXT("This is the content of VERTIGO Demo. Thanks for playing."),TEXT("以上就是 VERTIGO Demo 的内容。感谢游玩。")},{TEXT("DemoEnd.DismissLabel"),TEXT("Main Menu"),TEXT("回到主菜单")}})
  {
   checkf(VTGManualLocalization::SetReviewedTranslation(TEXT("VTG.InfoPage"),T.Key,T.Source,TEXT("en-US"),T.Source,Error),TEXT("%s"),*Error);
   checkf(VTGManualLocalization::SetReviewedTranslation(TEXT("VTG.InfoPage"),T.Key,T.Source,TEXT("zh-Hans"),T.Chinese,Error),TEXT("%s"),*Error);
  }
  checkf(VTGManualLocalization::Compile(Error),TEXT("%s"),*Error);
 }
 UE_LOG(LogTemp,Display,TEXT("DEMO END PAGE PASS: editable/localizable DemoEnd row, Main Menu action, unchanged Combat dismissal, L6 final NPC_41 queues page after dialogue teardown."));return 0;
}
int32 Runtime()
{
 TGuardValue<bool> Scripts(GAllowActorScriptExecutionInEditor,true);
 if(!FSlateApplication::IsInitialized())FSlateApplication::InitializeAsStandaloneApplication(FModuleManager::LoadModuleChecked<ISlateRHIRendererModule>(TEXT("SlateRHIRenderer")).CreateSlateRHIRenderer());
 TGuardValue<FString> Config(GGameUserSettingsIni,FPaths::ProjectSavedDir()/TEXT("QA/DemoEnd/GameUserSettings.ini"));IFileManager::Get().MakeDirectory(*FPaths::GetPath(GGameUserSettingsIni),true);
 TGuardValue<uint64> Frames(GFrameCounter,GFrameCounter);
 // The click below comes straight after the page opens; the anti-mash button lock would swallow it.
 TGuardValue<float> NoButtonLock(GetMutableDefault<UVTGInfoPageSettings>()->ButtonLockSeconds,0.f);
 auto* GI=NewObject<UVTGGameInstanceBase>(GEngine);GI->InitializeStandalone();auto* W=GI->GetWorld();
 auto* PC=W->SpawnActor<APlayerController>();auto* Local=NewObject<ULocalPlayer>(GEngine);GI->AddLocalPlayer(Local,FPlatformUserId::CreateFromInternalId(0));PC->SetPlayer(Local);W->AddController(PC);
 // CommonUI's focus observer resolves the local player's GameInstance through its viewport.
 // Provide that ownership even though this commandlet has no OS game viewport.
 auto* TestViewport=NewObject<UGameViewportClient>(GEngine);TestViewport->Init(*GI->GetWorldContext(),GI,false);Local->ViewportClient=TestViewport;
 PC->SetInputMode(FInputModeGameOnly());PC->SetShowMouseCursor(false);
 auto* Pawn=W->SpawnActor<APawn>();PC->Possess(Pawn);auto* N=NewObject<UNarrativeComponent>(Pawn);Pawn->AddInstanceComponent(N);N->RegisterComponent();
 auto* D=NewObject<UDialogue>(N);N->CurrentDialogue=D;
 auto* Event=NewObject<UVTGShowInfoPageEvent>(D);Event->ExecuteEvent(Pawn,PC,N);
 auto Count=[&](){int32 Result=0;for(TObjectIterator<UVTGInfoInGamePage> It;It;++It)if(It->GetWorld()==W && It->InfoPageId==TEXT("DemoEnd"))++Result;return Result;};
 auto Step=[&](){++GFrameCounter;W->GetTimerManager().Tick(.016f);};
 const int32 Before=Count();Step();check(Count()==Before);
 N->OnDialogueFinished.Broadcast(NewObject<UDialogue>(N),false);Step();check(Count()==Before);
 N->CurrentDialogue=nullptr;N->OnDialogueFinished.Broadcast(D,false);Step();Step();check(Count()==Before+1);
 UVTGInfoInGamePage* Page=nullptr;for(TObjectIterator<UVTGInfoInGamePage> It;It;++It)if(It->GetWorld()==W && It->InfoPageId==TEXT("DemoEnd"))Page=*It;check(Page);auto Slate=Page->TakeWidget();Page->StopAllAnimations();if(auto* Canvas=Page->GetWidgetFromName(TEXT("CanvasPanel_25")))Canvas->SetRenderOpacity(1);
 // This isolated world has no GameMode to grant a pause, but must still acquire UI input.
 check(PC->ShouldShowMouseCursor());
 auto* L=GI->GetSubsystem<UVTGLocalizationSubsystem>();check(L);FString PreviewDir;FParse::Value(FCommandLine::Get(),TEXT("DemoPreviewDir="),PreviewDir,false);
 if(!PreviewDir.IsEmpty())IFileManager::Get().MakeDirectory(*PreviewDir,true);
 for(const FString Language:{FString(TEXT("en-US")),FString(TEXT("zh-Hans"))})
 {
  check(L->SetLanguage(Language));
  check(CastChecked<UTextBlock>(Page->GetWidgetFromName(TEXT("TextBlock_115")))->GetText().ToString()==(Language==TEXT("en-US")?TEXT("This is the content of VERTIGO Demo. Thanks for playing."):TEXT("以上就是 VERTIGO Demo 的内容。感谢游玩。")));
  check(CastChecked<UTextBlock>(Page->GetWidgetFromName(TEXT("TextBlock_135")))->GetText().ToString()==(Language==TEXT("en-US")?TEXT("Main Menu"):TEXT("回到主菜单")));
  if(!PreviewDir.IsEmpty())
  {
   if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();FWidgetRenderer Renderer(true);auto* Target=Renderer.DrawWidget(Slate,FVector2D(1920,1080));FlushRenderingCommands();for(int I=0;I<3;++I){Renderer.DrawWidget(Target,Slate,FVector2D(1920,1080),.016f);FlushRenderingCommands();}TArray<FColor> Pixels;check(Target->GameThread_GetRenderTargetResource()->ReadPixels(Pixels));TArray64<uint8> PNG;FImageUtils::PNGCompressImageArray(1920,1080,Pixels,PNG);check(FFileHelper::SaveArrayToFile(PNG,*(PreviewDir/(TEXT("DemoEnd-")+Language+TEXT(".png")))));
  }
 }
 // No engine tick is run: OpenLevel's real travel request is inspected then cleared.
 auto& Context=GEngine->GetWorldContextFromWorldChecked(W);Context.TravelURL.Empty();
 if(FParse::Param(FCommandLine::Get(),TEXT("DemoPointerTest")))
 {
  // Paint the actual page and use its hit-test grid, rather than broadcasting OnClicked.
  if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
  auto& App=FSlateApplication::Get();auto* Button=CastChecked<UButton>(Page->GetWidgetFromName(TEXT("Button_151")));
  const TArray<FVector2D> Sizes={{1280,720},{1280,1024},{1920,1080}};
  for(int32 I=0;I<Sizes.Num();++I)
  {
   const FVector2D Size=Sizes[I];auto Window=SNew(SVirtualWindow).Size(Size);Window->SetContent(Slate);App.RegisterVirtualWindow(Window);
   FWidgetRenderer Renderer(true);auto* Target=FWidgetRenderer::CreateTargetFor(Size,TF_Bilinear,true);
   for(int32 Frame=0;Frame<4;++Frame){Renderer.DrawWindow(Target,Window->GetHittestGrid(),Window,1.f,Size,.016f);FlushRenderingCommands();}
   const auto& Geometry=Button->GetCachedGeometry();check(Geometry.GetLocalSize().X>0 && Geometry.GetLocalSize().Y>0);
   const FVector2D Position=Geometry.LocalToAbsolute(Geometry.GetLocalSize()*.5);
   auto Bubble=Window->GetHittestGrid().GetBubblePath(Position,0,false);FWidgetPath HitPath(Bubble);
   checkf(HitPath.ContainsWidget(Button->GetCachedWidget().Get()),TEXT("Demo end button is not under its rendered center at %s"),*Size.ToString());
   App.SetUserFocus(0,Button->TakeWidget(),EFocusCause::SetDirectly);check(Button->HasUserFocus(PC));
   if(I==Sizes.Num()-1)
   {
    const TSet<FKey> Pressed{EKeys::LeftMouseButton},Released;
    const FPointerEvent Move(FSlateApplication::CursorPointerIndex,Position,Position,Released,EKeys::Invalid,0,FModifierKeysState());
    App.RoutePointerMoveEvent(HitPath,Move,false);check(Button->IsHovered());
    const FPointerEvent Down(FSlateApplication::CursorPointerIndex,Position,Position,Pressed,EKeys::LeftMouseButton,0,FModifierKeysState());
    const FPointerEvent Up(FSlateApplication::CursorPointerIndex,Position,Position,Released,EKeys::LeftMouseButton,0,FModifierKeysState());
    check(App.RoutePointerDownEvent(HitPath,Down).IsEventHandled());check(App.RoutePointerUpEvent(HitPath,Up).IsEventHandled());
   }
   App.UnregisterVirtualWindow(Window);Window->SetContent(SNullWidget::NullWidget);
   UE_LOG(LogTemp,Display,TEXT("DEMO POINTER PASS: rendered button center hit and focus at %s"),*Size.ToString());
  }
 }
 else CastChecked<UButton>(Page->GetWidgetFromName(TEXT("Button_151")))->OnClicked.Broadcast();
 checkf(Context.TravelURL.Contains(TEXT("M_MainMenu")) && !PC->ShouldShowMouseCursor() && !UGameplayStatics::IsGamePaused(W),TEXT("Travel=%s cursor=%d paused=%d"),*Context.TravelURL,PC->ShouldShowMouseCursor(),UGameplayStatics::IsGamePaused(W));Context.TravelURL.Empty();
 UE_LOG(LogTemp,Display,TEXT("DEMO END RUNTIME PASS: waits for matching dialogue; displays next tick; cursor explicitly released to modal UI; bilingual exact text and Main Menu label; button releases pause/input and requests M_MainMenu."));
 GI->RemoveLocalPlayer(Local);GI->Shutdown();W->DestroyWorld(false);GEngine->DestroyWorldContext(W);return 0;
}
}
