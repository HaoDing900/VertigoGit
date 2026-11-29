#include "Audio/VTGMusicStartup.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"

void UVTGMusicStartupSubsystem::Cancel(UAudioComponent* Audio)
{
 if(auto* Handle=Pending.Find(Audio)){GetWorld()->GetTimerManager().ClearTimer(*Handle);Pending.Remove(Audio);}
}
void UVTGMusicStartupSubsystem::Schedule(UAudioComponent* Audio,float Delay,bool Fade,float Duration)
{
 if(!IsValid(Audio))return;
 Cancel(Audio);
 if(!Audio->bAutoActivate || !Audio->Sound)return;
 Audio->Stop();
 const TWeakObjectPtr<UAudioComponent> WeakAudio=Audio;
 const TWeakObjectPtr<USoundBase> Sound=Audio->Sound;
 auto Start=[this,WeakAudio,Sound,Fade,Duration]()
 {
  Pending.Remove(WeakAudio);
  if(auto* Component=WeakAudio.Get())if(Component->Sound==Sound.Get() && !Component->IsPlaying())
   Component->FadeIn(Fade && FMath::IsFinite(Duration)?FMath::Max(0.f,Duration):0.f,1.f);
 };
 if(FMath::IsFinite(Delay) && Delay>0.f)
 {
  FTimerHandle Handle;GetWorld()->GetTimerManager().SetTimer(Handle,FTimerDelegate::CreateWeakLambda(this,Start),Delay,false);
  Pending.Add(Audio,Handle);
 }
 else Start();
}
void UVTGMusicStartupSubsystem::Deinitialize()
{
 for(auto& Pair:Pending)GetWorld()->GetTimerManager().ClearTimer(Pair.Value);
 Pending.Empty();Super::Deinitialize();
}
void UVTGMusicStartupLibrary::ScheduleStartupMusic(UAudioComponent* Audio,float Delay,bool FadeEnabled,float FadeDuration)
{
 if(IsValid(Audio) && Audio->GetWorld())Audio->GetWorld()->GetSubsystem<UVTGMusicStartupSubsystem>()->Schedule(Audio,Delay,FadeEnabled,FadeDuration);
}
void UVTGMusicStartupLibrary::CancelStartupMusic(UAudioComponent* Audio)
{
 if(IsValid(Audio) && Audio->GetWorld())Audio->GetWorld()->GetSubsystem<UVTGMusicStartupSubsystem>()->Cancel(Audio);
}
