#include "Audio/VTGEnemyAudioComponent.h"

#include "Audio/VTGCombatMusic.h"
#include "Components/AudioComponent.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

UVTGEnemyAudioComponent::UVTGEnemyAudioComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.1f; // fight state changes slowly; no need to poll every frame
}

void UVTGEnemyAudioComponent::BeginPlay()
{
	Super::BeginPlay();

	// A track id pulls the source and the volume from the shared table, so this enemy's music is
	// edited in the same place as every other fight's. An explicit CombatMusic asset stays as-is.
	if (!CombatMusic && !MusicTrackId.IsNone())
	{
		FVTGCombatMusicRow Row;
		if (UVTGCombatMusicSubsystem::FindRow(this, MusicTrackId, Row))
		{
			CombatMusic = Row.Music.LoadSynchronous();
			MusicVolume = Row.Volume;
			MusicFadeInTime = Row.FadeIn;
			MusicFadeOutTime = Row.FadeOut;
		}
		if (!CombatMusic)
		{
			UE_LOG(LogTemp, Warning, TEXT("[VTGEnemyAudio] %s: combat music track \"%s\" did not resolve - no fight music."),
				*GetNameSafe(GetOwner()), *MusicTrackId.ToString());
		}
	}

	InCombatProp = Source.Find(GetOwner(), HealthProperty, MaxHealthProperty)
		? FindFProperty<FBoolProperty>(Source.Get()->GetClass(), InCombatProperty)
		: nullptr;
	if (!Source.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("[VTGEnemyAudio] %s: no component exposes %s / %s - no music or death sound."),
			*GetNameSafe(GetOwner()), *HealthProperty.ToString(), *MaxHealthProperty.ToString());
		SetComponentTickEnabled(false);
	}
}

void UVTGEnemyAudioComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Music)
	{
		Music->Stop();
		Music = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

void UVTGEnemyAudioComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Source.IsValid())
	{
		return;
	}

	const bool bDead = Source.GetHealth() <= 0.f;
	if (bDead && !bDied && DeathSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, DeathSound, GetOwner()->GetActorLocation());
	}
	bDied = bDead;
	DeadFor = bDead ? DeadFor + DeltaTime : 0.f;

	const bool bInCombat = InCombatProp && InCombatProp->GetPropertyValue_InContainer(Source.Get());
	if (CombatMusic)
	{
		// Death also clears InCombat, so check health first: a kill keeps the music up a moment.
		SetMusicPlaying(bDead ? DeadFor < MusicHoldAfterDeath : bInCombat);
	}
	TickIdle(DeltaTime, bDead, bInCombat);
}

float UVTGEnemyAudioComponent::RandomIdleGap() const
{
	const float Low = FMath::Max(.5f, IdleGapMin);
	return FMath::FRandRange(Low, FMath::Max(Low, IdleGapMax));
}

void UVTGEnemyAudioComponent::TickIdle(float DeltaTime, bool bDead, bool bInCombat)
{
	if (!IdleSound || bDead || bInCombat)
	{
		// Starts over after a fight: a full gap of quiet, not a murmur the moment it calms down.
		IdleLeft = -1.f;
		return;
	}
	if (IdleLeft < 0.f)
	{
		// The very first one lands anywhere inside a gap, so several of them placed together do not speak in chorus.
		IdleLeft = IdlePlayed == 0 ? FMath::FRandRange(0.f, 1.f) * RandomIdleGap() : RandomIdleGap();
		return;
	}
	IdleLeft -= DeltaTime;
	if (IdleLeft > 0.f)
		return;
	UGameplayStatics::SpawnSoundAttached(IdleSound, GetOwner()->GetRootComponent(), NAME_None, FVector::ZeroVector,
		EAttachLocation::KeepRelativeOffset, true, IdleVolume);
	++IdlePlayed;
	IdleLeft = RandomIdleGap();
}

void UVTGEnemyAudioComponent::SetMusicPlaying(bool bPlay)
{
	if (bPlay == bMusicWanted)
	{
		return;
	}
	bMusicWanted = bPlay;

	if (bPlay)
	{
		if (!Music)
		{
			Music = UGameplayStatics::CreateSound2D(this, CombatMusic, MusicVolume, 1.f, 0.f, nullptr, false, /*bAutoDestroy=*/false);
			if (!Music)
			{
				return;
			}
			Music->OnAudioFinished.AddDynamic(this, &UVTGEnemyAudioComponent::HandleMusicFinished);
		}
		Music->FadeIn(MusicFadeInTime, MusicVolume);
	}
	else if (Music)
	{
		Music->FadeOut(MusicFadeOutTime, 0.f);
	}
}

void UVTGEnemyAudioComponent::HandleMusicFinished()
{
	if (bMusicWanted && Music)
	{
		Music->Play();
	}
}
