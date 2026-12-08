#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "UI/VTGHealthSource.h"
#include "VTGEnemyAudioComponent.generated.h"

class UAudioComponent;
class USoundBase;

/**
 * Sounds an enemy makes that no animation drives: its fight music and its death.
 * (Attacks and hit reactions are Play Sound notifies on their montages.)
 *
 * Reads health / combat state from a sibling component, by default the Boss AI Toolkit's
 * BPC_Boss_Behavior (Health / MaxHealth / InCombat), so the enemy needs no extra nodes:
 *  - Combat Music (optional, 2D) fades in when the fight starts, loops, and fades out a moment
 *    after the kill - or right away if the fight ends without one (the toolkit resets the boss).
 *  - Death Sound (optional) plays once at the enemy when its health reaches zero.
 *  - Idle Sound (optional) murmurs now and then while it has not noticed Sa yet (InCombat false).
 *    It is the one sound here that cannot be a notify: idle is the AnimBP's, not a montage.
 */
UCLASS(ClassGroup = (Vertigo), meta = (BlueprintSpawnableComponent))
class VERTIGO_API UVTGEnemyAudioComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UVTGEnemyAudioComponent();

	/**
	 * Row name in the shared combat-music table (Project Settings -> Vertigo -> VTG Combat Music).
	 * Set this and leave Combat Music empty: the source and the volume then live in that one table
	 * with every other fight's. Combat Music below still wins when it is filled in, so enemies set
	 * up before the table keep working.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Audio|Music")
	FName MusicTrackId;

	/** Set directly instead of MusicTrackId. Filled in from the table at BeginPlay when the id resolves. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Audio|Music")
	TObjectPtr<USoundBase> CombatMusic;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Audio|Music", meta = (ClampMin = "0"))
	float MusicVolume = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Audio|Music", meta = (ClampMin = "0"))
	float MusicFadeInTime = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Audio|Music", meta = (ClampMin = "0"))
	float MusicFadeOutTime = 3.f;

	/** Seconds the music keeps playing after the kill before it fades. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Audio|Music", meta = (ClampMin = "0"))
	float MusicHoldAfterDeath = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Audio|Death")
	TObjectPtr<USoundBase> DeathSound;

	/**
	 * A murmur now and then (a random gap between IdleGapMin and IdleGapMax) while it is alive and out of combat; once the fight is on,
	 * its montages' Play Sound notifies take over. Moves with it. Empty = quiet.
	 * The sound needs an attenuation (on the asset) or it is heard across the whole map.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Audio|Idle")
	TObjectPtr<USoundBase> IdleSound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Audio|Idle", meta = (ClampMin = "0"))
	float IdleVolume = 1.f;

	/** Random gap between two idle sounds, in seconds. The first comes somewhere inside one gap, so a group does not speak in chorus. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Audio|Idle", meta = (ClampMin = "0.5", ForceUnits = "s"))
	float IdleGapMin = 6.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Audio|Idle", meta = (ClampMin = "0.5", ForceUnits = "s"))
	float IdleGapMax = 12.f;

	/** Property names on the health source component (numeric, numeric, bool). */
	UPROPERTY(EditAnywhere, Category = "Enemy Audio|Source")
	FName HealthProperty = TEXT("Health");

	UPROPERTY(EditAnywhere, Category = "Enemy Audio|Source")
	FName MaxHealthProperty = TEXT("MaxHealth");

	UPROPERTY(EditAnywhere, Category = "Enemy Audio|Source")
	FName InCombatProperty = TEXT("InCombat");

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	void SetMusicPlaying(bool bPlay);
	void TickIdle(float DeltaTime, bool bDead, bool bInCombat);
	float RandomIdleGap() const;
	friend struct FVTGEnemyCuesTest;

	/** Music cues don't loop on their own; restart while the fight is still on. */
	UFUNCTION()
	void HandleMusicFinished();

	FVTGHealthSource Source;
	FBoolProperty* InCombatProp = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Music;

	bool bMusicWanted = false;
	bool bDied = false;
	float DeadFor = 0.f;
	/** Seconds to the next idle sound; below 0 = not counting yet. */
	float IdleLeft = -1.f;
	int32 IdlePlayed = 0;
};
