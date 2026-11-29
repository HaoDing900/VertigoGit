#include "Misc/AutomationTest.h"
#include "Engine/Blueprint.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Components/AudioComponent.h"
#include "PropertyEditorModule.h"
#include "IDetailsView.h"
#include "PropertyPath.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SWindow.h"
#include "Audio/VTGMusicStartup.h"
#include "Audio/VTGAudioSettings.h"
#include "AudioDevice.h"
#include "AudioDeviceManager.h"
#include "AudioThread.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Sound/SoundWave.h"
#include "TimerManager.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTGMusicStartupTimingTest,"Vertigo.Audio.MusicStartupTiming",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FVTGMusicStartupTimingTest::RunTest(const FString&)
{
 const auto Init=UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
 auto* W=UWorld::CreateWorld(EWorldType::Game,false,TEXT("MusicStartupTiming"),nullptr,true,ERHIFeatureLevel::Num,&Init);
 auto* Actor=W->SpawnActor<AActor>();auto* Audio=NewObject<UAudioComponent>(Actor);Audio->bAutoActivate=false;Audio->RegisterComponent();
 Audio->SetSound(NewObject<USoundWave>(W));Audio->bAutoActivate=true;
 auto* System=W->GetSubsystem<UVTGMusicStartupSubsystem>();check(System);
 TGuardValue<uint64> FrameGuard(GFrameCounter,GFrameCounter);
 ++GFrameCounter;W->GetTimerManager().Tick(.01f);
 System->Schedule(Audio,1.5f,true,1.f);
 TestTrue(TEXT("Startup has a pending timer instead of playing immediately"),System->Pending.Contains(Audio));
 ++GFrameCounter;W->GetTimerManager().Tick(1.f);
 TestTrue(TEXT("Music still waits after one second"),System->Pending.Contains(Audio));
 ++GFrameCounter;W->GetTimerManager().Tick(.6f);
 TestFalse(TEXT("Startup executes after 1.5 seconds"),System->Pending.Contains(Audio));
 System->Schedule(Audio,1.5f,false,1.f);System->Cancel(Audio);
 TestFalse(TEXT("Manual stop cancels delayed startup"),System->Pending.Contains(Audio));
 Audio->bAutoActivate=false;System->Schedule(Audio,1.5f,true,1.f);
 TestFalse(TEXT("Auto Activate off never schedules playback"),System->Pending.Contains(Audio));
 W->DestroyWorld(false);return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTGMasterVolumeDeviceTest,"Vertigo.Audio.MasterVolumeDevice",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FVTGMasterVolumeDeviceTest::RunTest(const FString&)
{
 const float Original=GetDefault<UVTGAudioSettings>()->MasterVolume;
 const auto Init=UWorld::InitializationValues().AllowAudioPlayback(true).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
 auto* W=UWorld::CreateWorld(EWorldType::Game,false,TEXT("MasterVolumeDevice"),nullptr,true,ERHIFeatureLevel::Num,&Init);
 FAudioDeviceParams Params;Params.AssociatedWorld=W;Params.Scope=EAudioDeviceScope::Unique;Params.bIsNonRealtime=true;
 auto Device=FAudioDeviceManager::Get()->RequestAudioDevice(Params);
 if(!TestTrue(TEXT("A real audio device exists for gain verification"),Device.IsValid())){W->DestroyWorld(false);return false;}
 W->SetAudioDevice(Device);
 TestEqual(TEXT("Existing unity gain displays at 80 percent"),UVTGAudioSettings::VolumeToSlider(1.f),.8f);
 TestEqual(TEXT("80 percent keeps the existing unity gain"),UVTGAudioSettings::SliderToVolume(.8f),1.f);
 TestEqual(TEXT("100 percent provides 25 percent gain headroom"),UVTGAudioSettings::SliderToVolume(1.f),1.25f);
 TestEqual(TEXT("Zero remains fully muted"),UVTGAudioSettings::SliderToVolume(0.f),0.f);
 for(float Volume:{.37f,0.f,1.f,1.25f})
 {
  GetMutableDefault<UVTGAudioSettings>()->MasterVolume=Volume;W->GetSubsystem<UVTGAudioSettingsSubsystem>()->Apply();
  float Actual=-1;
  FAudioThread::RunCommandOnAudioThread([Device,&Actual](){Actual=Device->GetTransientPrimaryVolume();});
  FAudioCommandFence Fence;Fence.BeginFence();Fence.Wait();
  TestEqual(TEXT("Master gain reaches the actual audio device"),Actual,Volume);
  TestTrue(TEXT("Slider round trip preserves existing saved gain"),FMath::IsNearlyEqual(UVTGAudioSettings::SliderToVolume(UVTGAudioSettings::VolumeToSlider(Volume)),Volume));
 }
 GetMutableDefault<UVTGAudioSettings>()->MasterVolume=Original;W->GetSubsystem<UVTGAudioSettingsSubsystem>()->Apply();W->DestroyWorld(false);return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTGMusicStartupDetailsTest,"Vertigo.Audio.MusicStartupDetails",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FVTGMusicStartupDetailsTest::RunTest(const FString&)
{
    auto* B=LoadObject<UBlueprint>(nullptr,TEXT("/Game/LevelNSequence/LevelAudio/BP_VTG_AudioManager"));
    if(!TestNotNull(TEXT("Installed Audio Manager loads"),B))return false;
    auto& Module=FModuleManager::LoadModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"));
    FDetailsViewArgs Args;Args.bAllowSearch=true;Args.bUpdatesFromSelection=false;
    for(auto* Node:B->SimpleConstructionScript->GetAllNodes())
    {
        auto* Audio=Cast<UAudioComponent>(Node->ComponentTemplate);if(!Audio)continue;
        auto View=Module.CreateDetailView(Args);View->SetObject(Audio);
        bool Enabled=false,Duration=false,Delay=false;
        for(const auto& Path:View->GetPropertiesInOrderDisplayed())if(Path.IsValid())
            if(auto* Property=Path.GetLeafMostProperty().Property.Get())
            {
                Enabled|=Property->GetFName()==TEXT("MusicFadeInEnabled");
                Duration|=Property->GetFName()==TEXT("MusicFadeInDuration");
                Delay|=Property->GetFName()==TEXT("MusicStartDelay");
            }
        const bool Music=Node->GetVariableName()==TEXT("AC_Music");
        TestEqual(TEXT("Music component Details actually displays startup fade toggle"),Enabled,Music);
        TestEqual(TEXT("Music component Details actually displays duration"),Duration,Music);
        TestEqual(TEXT("Music component Details actually displays startup delay"),Delay,Music);
        if(Music && FParse::Param(FCommandLine::Get(),TEXT("MusicFadePreview")))
        {
            auto Window=SNew(SWindow).Title(FText::FromString(TEXT("Audio Manager · AC_Music 开场淡入"))).ClientSize(FVector2D(760,850));
            Window->SetContent(View);FSlateApplication::Get().AddWindow(Window);
        }
    }
    return true;
}
#endif
