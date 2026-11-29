// Explicit isolated-process checks. Never run during ordinary play or Shipping builds.
#if !UE_BUILD_SHIPPING
#include "Loading/VTGMediaLoadingPageSystem.h"
#include "UI/VTGSubtitleSubsystem.h"
#include "UI/VTGSubtitleTrack.h"
#include "VTGLevelStatics.h"
#include "Save/VTGSaveCoordinator.h"
#include "Save/VTGSaveTypes.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "HAL/IConsoleManager.h"
#include "Containers/Ticker.h"
#include "UObject/StrongObjectPtr.h"
#include "UnrealClient.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "MediaPlayer.h"
#include "MediaSource.h"
#include "MediaTexture.h"

static FAutoConsoleCommandWithWorldAndArgs GVTGPackagedPlaytestProbe(
 TEXT("VTG.VerifyPackagedPlaytest"),TEXT("Isolated opt-in checks: Subtitles, Sewer or Media."),
 FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args,UWorld* World)
 {
  FString UserDir;
  if(!FParse::Param(FCommandLine::Get(),TEXT("VTGPackagedPlaytestProbe")) ||
     !FParse::Value(FCommandLine::Get(),TEXT("UserDir="),UserDir) || UserDir.IsEmpty() ||
     !World || !World->GetGameInstance() || Args.Num()!=1)return;
  struct FState
  {
   TWeakObjectPtr<UGameInstance> GI;
   TStrongObjectPtr<UVTGSubtitleWidget> Widget;
   TStrongObjectPtr<UMediaPlayer> MediaPlayer;
   TStrongObjectPtr<UMediaSource> MediaSource;
   TStrongObjectPtr<UMediaTexture> MediaTexture;
   int32 MediaIndex=0;
   double MediaOpenedAt=0;
   FString Mode;
   FDateTime StartedUtc=FDateTime::UtcNow();
   double Started=FPlatformTime::Seconds(),ShownAt=0;
   bool Travelled=false,Checked=false;
  };
  auto State=MakeShared<FState>();State->GI=World->GetGameInstance();State->Mode=Args[0];
  FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([State](float)
  {
   auto Fail=[](const TCHAR* Reason){UE_LOG(LogTemp,Error,TEXT("PACKAGED_PLAYTEST_PROBE FAIL: %s"),Reason);FPlatformMisc::RequestExitWithStatus(false,1);return false;};
   auto* GI=State->GI.Get();auto* W=GI?GI->GetWorld():nullptr;
   if(!W || FPlatformTime::Seconds()-State->Started>(State->Mode==TEXT("Media")?180:90))return Fail(TEXT("world unavailable or check timed out"));
   auto* Loading=GI->GetSubsystem<UVTGMediaLoadingPageSystem>();
   if(State->Mode==TEXT("Media"))
   {
    if(Loading && Loading->IsLoadingPageVisible())return true;
    static const TCHAR* Sources[]={
     TEXT("/Game/VFX/BarAquarium/IMS_BarAqua2.IMS_BarAqua2"),
     TEXT("/Game/Movie/TunnelMovie/mediaFormat/IMS_DoubleLightTunnel.IMS_DoubleLightTunnel"),
     TEXT("/Game/Movie/TunnelMovie/mediaFormat/IMS_DoubleLightTunnel_Reversed.IMS_DoubleLightTunnel_Reversed"),
     TEXT("/Game/Movie/Flashback/SeparatedFragments/Explosion1/IMS_ExplosionAbstract.IMS_ExplosionAbstract"),
     TEXT("/Game/Movie/UnderDarkSeaSurface/1/IMS_UnderDarkSeaSurface1.IMS_UnderDarkSeaSurface1"),
     TEXT("/Game/Movie/Flashback/SeparatedFragments/BurningWarehouse/IMS_BurningWarehouse1.IMS_BurningWarehouse1"),
     TEXT("/Game/Movie/Flashback/SeparatedFragments/WinkToBurningTunnel/WinkToTunnel/IMS_WinkToTunnel.IMS_WinkToTunnel"),
     TEXT("/Game/Movie/Flashback/SeparatedFragments/WinkToBurningTunnel/TunnelToBurningTunnel/IMS_TunnelToBurningTunnel.IMS_TunnelToBurningTunnel")};
    if(State->MediaIndex==UE_ARRAY_COUNT(Sources))
    {UE_LOG(LogTemp,Display,TEXT("PACKAGED_PLAYTEST_PROBE PASS: all %d packaged ImgMedia sources decoded video frames and advanced playback."),int32(UE_ARRAY_COUNT(Sources)));FPlatformMisc::RequestExitWithStatus(false,0);return false;}
    if(!State->MediaPlayer.IsValid())
    {
     State->MediaSource.Reset(LoadObject<UMediaSource>(nullptr,Sources[State->MediaIndex]));
     if(!State->MediaSource.IsValid() || !State->MediaSource->Validate())return Fail(TEXT("packaged media source is missing or invalid"));
     FString MediaPath=State->MediaSource->GetUrl().Mid(6);FPaths::NormalizeFilename(MediaPath);
     FString ProjectPath=FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());FPaths::NormalizeFilename(ProjectPath);
     if(!MediaPath.StartsWith(ProjectPath))return Fail(TEXT("media URL points outside the packaged project"));
     State->MediaPlayer.Reset(NewObject<UMediaPlayer>());State->MediaPlayer->PlayOnOpen=true;State->MediaPlayer->SetLooping(true);
     State->MediaTexture.Reset(NewObject<UMediaTexture>());State->MediaTexture->SetMediaPlayer(State->MediaPlayer.Get());State->MediaTexture->UpdateResource();
     State->MediaOpenedAt=FPlatformTime::Seconds();
     if(!State->MediaPlayer->OpenSource(State->MediaSource.Get()))return Fail(TEXT("packaged ImgMedia OpenSource failed"));
     return true;
    }
    if(State->MediaPlayer->HasError())return Fail(TEXT("ImgMedia reader reported an error"));
    if(FPlatformTime::Seconds()-State->MediaOpenedAt>20)return Fail(TEXT("media did not decode and advance within 20 seconds"));
    if(State->MediaPlayer->IsReady() && !State->MediaPlayer->IsPlaying())State->MediaPlayer->Play();
    if(State->MediaPlayer->GetTime().GetTotalSeconds()>.2 && State->MediaTexture->GetWidth()>16 && State->MediaTexture->GetHeight()>16)
    {
     UE_LOG(LogTemp,Display,TEXT("PACKAGED_MEDIA PASS source=%s size=%dx%d playback=%.3fs url=%s"),Sources[State->MediaIndex],State->MediaTexture->GetWidth(),State->MediaTexture->GetHeight(),State->MediaPlayer->GetTime().GetTotalSeconds(),*State->MediaSource->GetUrl());
     State->MediaPlayer->Close();State->MediaTexture->SetMediaPlayer(nullptr);
     State->MediaTexture.Reset();State->MediaPlayer.Reset();State->MediaSource.Reset();++State->MediaIndex;
    }
    return true;
   }
   if(State->Mode==TEXT("Sewer"))
   {
    if(!State->Travelled)
    {
     if(Loading && Loading->IsLoadingPageVisible())return true;
     State->Travelled=true;
     UVTGLevelStatics::OpenLevelWithStage(W,TEXT("L_SewerUnderApartment"),TEXT("L3Sewer"),true,TEXT(""));
     return true;
    }
    if(UGameplayStatics::GetCurrentLevelName(W,true)!=TEXT("L_SewerUnderApartment"))return true;
    if(!State->Checked && W->HasBegunPlay())
    {
     auto* Manifest=Cast<UVTGSlotManifest>(UGameplayStatics::LoadGameFromSlot(TEXT("VTG_Manifest_10"),0));
     if(!Manifest || Manifest->Meta.LevelName!=TEXT("L_SewerUnderApartment") || Manifest->Meta.Stage!=TEXT("L3Sewer") || Manifest->Meta.SaveTimeUtc<State->StartedUtc)
      return Fail(TEXT("Sewer did not write a fresh entrance autosave before its first destination tick"));
     auto* Pawn=UGameplayStatics::GetPlayerPawn(W,0);
     if(!Pawn || FVector::Dist(Pawn->GetActorLocation(),FVector(753.750308,6633.399518,21.502550))>100.f)
      return Fail(TEXT("Sewer entrance save was not taken at the authored safe entrance"));
     State->Checked=true;
     UE_LOG(LogTemp,Display,TEXT("PACKAGED_PLAYTEST_PROBE PASS: Sewer slot 10 exists on first destination tick at the safe entrance, before loading cover is removed."));
    }
    if(State->Checked && (!Loading || !Loading->IsLoadingPageVisible())){FPlatformMisc::RequestExitWithStatus(false,0);return false;}
    return true;
   }
   if(State->Mode!=TEXT("Subtitles"))return Fail(TEXT("unknown check"));
   if(Loading && Loading->IsLoadingPageVisible())return true;
   if(!State->Widget.IsValid())
   {
    auto* Class=LoadClass<UVTGSubtitleWidget>(nullptr,TEXT("/Game/Widget/Subtitles/WBP_SequenceSubtitles.WBP_SequenceSubtitles_C"));
    auto* PC=UGameplayStatics::GetPlayerController(W,0);
    if(!Class || !PC)return Fail(TEXT("cooked subtitle class or player controller is missing"));
    State->Widget.Reset(CreateWidget<UVTGSubtitleWidget>(PC,Class));
    if(!State->Widget.IsValid())return Fail(TEXT("cooked subtitle widget could not be created"));
    auto* Track=NewObject<UMovieSceneVTGSubtitleTrack>();
    auto* Line=NewObject<UMovieSceneVTGSubtitleSection>(Track);
    Line->Text=FText::FromString(TEXT("English subtitles are visible. 中文字幕正常显示。"));
    State->Widget->SetLine(Line);State->Widget->AddToViewport(20000);
    State->ShownAt=FPlatformTime::Seconds();
    return true;
   }
   if(!State->Checked && FPlatformTime::Seconds()-State->ShownAt>1)
   {
    FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir()/TEXT("Packaged_Subtitles.png"),true,false);State->Checked=true;
   }
   if(State->Checked && FPlatformTime::Seconds()-State->ShownAt>3)
   {
    if(!IFileManager::Get().FileExists(*(FPaths::ScreenShotDir()/TEXT("Packaged_Subtitles.png"))))return Fail(TEXT("subtitle screenshot was not captured"));
    UE_LOG(LogTemp,Display,TEXT("PACKAGED_PLAYTEST_PROBE PASS: cooked subtitle class loaded; bilingual UI screenshot saved."));
    FPlatformMisc::RequestExitWithStatus(false,0);return false;
   }
   return true;
  }),.1f);
 }));
#endif
