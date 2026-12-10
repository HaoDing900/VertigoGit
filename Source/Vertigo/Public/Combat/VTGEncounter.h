#pragma once
#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GameFramework/Actor.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Subsystems/WorldSubsystem.h"
#include "VTGEncounter.generated.h"

class UBillboardComponent;
class UBoxComponent;
class UCameraShakeBase;
class UMaterialInterface;
class UNiagaraComponent;
class UNiagaraSystem;
class UPostProcessComponent;
class USoundBase;
class UUserWidget;

/**
 * One row of DT_EncounterClear: what plays when the last enemy of an encounter dies.
 * Rows "Light" and "Heavy" ship with the project; add more and pick them on the encounter.
 * All times are REAL seconds, whatever the world's speed is doing at that moment.
 */
USTRUCT(BlueprintType)
struct VERTIGO_API FVTGEncounterClearRow : public FTableRowBase
{
    GENERATED_BODY()

    /** World speed while held. 0.05 = nearly frozen, 1 = no slow motion at all. Everyone slows, Sa included. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Time", meta = (ClampMin = "0.01", ClampMax = "1"))
    float TimeDilation = .05f;

    /** Real seconds held at TimeDilation. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Time", meta = (ClampMin = "0"))
    float HoldSeconds = .9f;

    /** Real seconds to ease back to full speed after the hold. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Time", meta = (ClampMin = "0"))
    float EaseOutSeconds = .35f;

    /** Played at the kill, on the line from the camera to the last enemy. Empty = no blur. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zoom Blur")
    TSoftObjectPtr<UNiagaraSystem> ZoomBlur;

    /**
     * How big the blur looks, in the effect's own User.Size units as seen at the enemy's distance.
     * It is really placed right in front of the camera (so walls and Sa never cover it) and scaled to match.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zoom Blur", meta = (ClampMin = "0"))
    float ZoomBlurSize = 30.f;

    /** Real seconds the blur lasts. 0 = the whole hold plus the ease-out. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zoom Blur", meta = (ClampMin = "0"))
    float ZoomBlurSeconds = 0.f;

    /** Started at the kill. Empty = no shake. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera Shake")
    TSoftClassPtr<UCameraShakeBase> CameraShake;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera Shake", meta = (ClampMin = "0"))
    float CameraShakeScale = 1.f;

    /**
     * Start the shake when time comes back instead of at the kill. A shake started at the kill plays
     * in slow motion with everything else (a frozen jolt); one started on release snaps at full speed.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera Shake")
    bool bShakeOnRelease = false;

    /** 0 = normal colour, 1 = black and white. Held with the slow motion, fades out with the ease-out. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Post Process", meta = (ClampMin = "0", ClampMax = "1"))
    float Desaturate = 0.f;

    /** Vignette strength while held (replaces the camera's own, blended by the effect weight). 0 = leave it alone. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Post Process", meta = (ClampMin = "0", ClampMax = "1"))
    float Vignette = 0.f;

    /** Chromatic aberration (scene fringe) intensity. 0 = none. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Post Process", meta = (ClampMin = "0", ClampMax = "5"))
    float ChromaticAberration = 0.f;

    /** Optional post-process material, blended in with the same weight. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Post Process")
    TSoftObjectPtr<UMaterialInterface> PostProcessMaterial;

    /** Played once at the kill, 2D. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound")
    TSoftObjectPtr<USoundBase> Sound;

    /** Optional widget (a "CLEAR" banner) added when time comes back and removed BannerSeconds later. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Banner")
    TSoftClassPtr<UUserWidget> Banner;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Banner", meta = (ClampMin = "0"))
    float BannerSeconds = 2.f;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FVTGEncounterCleared, AActor*, LastEnemy);

/**
 * A fight, as the level designer means it: this list of enemies. When the last one of them dies,
 * the encounter is cleared, OnCleared fires and the picked ClearEffect plays.
 *
 * No detection range on purpose. Only listed enemies count - a training dummy never does, and an
 * enemy in the next room is a different encounter. Use "Gather Enemies In Area" to fill the list from
 * the box, then edit it by hand.
 *
 * Waves: list every wave's enemies here. Hidden or not yet active ones are still alive, so the fight
 * is not over until they die too. Enemies spawned at runtime: AddEnemy, and set HoldOpen while the
 * spawner still has more to send.
 *
 * Save/load: nothing is saved. The effect only plays when an enemy is SEEN dying, so after loading a
 * game where the fight was already won (the enemies are gone) it is silently cleared and never replays.
 */
UCLASS(ClassGroup = (Vertigo), meta = (DisplayName = "VTG Encounter"))
class VERTIGO_API AVTGEncounter : public AActor
{
    GENERATED_BODY()
  public:
    AVTGEncounter();

    /** Only used by "Gather Enemies In Area". Has no effect at runtime. */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Encounter")
    TObjectPtr<UBoxComponent> Area;

#if WITH_EDITORONLY_DATA
    /** Editor-only target icon at the centre, to see and click the encounter in the viewport. */
    UPROPERTY()
    TObjectPtr<UBillboardComponent> Icon;
#endif

    /** The enemies of this fight. The fight is over when all of them are dead. */
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Encounter")
    TArray<TObjectPtr<AActor>> Enemies;

    /** Row of DT_EncounterClear to play on the last kill. Empty row (None) = no effect, just OnCleared. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter", meta = (RowType = "/Script/Vertigo.VTGEncounterClearRow"))
    FDataTableRowHandle ClearEffect;

    /** True while more enemies are still coming (a spawner): the fight cannot end until this is false. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter")
    bool bHoldOpen = false;

    UPROPERTY(BlueprintAssignable, Category = "Encounter")
    FVTGEncounterCleared OnCleared;

    /**
     * Seed (种子): the listed enemies are placed now but wait hidden - not seen, no collision, not hittable,
     * AI held, no fight started - until woken, then come out of the ground (their SpawnEmerge row; one without
     * a row just appears). Woken by Wake After clearing, or by calling Wake Enemies (any trigger or event).
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Seed")
    bool bStartHidden = false;

    /** With Start Hidden: wake when this other encounter is cleared. Empty: only Wake Enemies wakes them. */
    UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "Encounter|Seed", meta = (EditCondition = "bStartHidden"))
    TObjectPtr<AVTGEncounter> WakeAfter;

    /**
     * Seconds after Wake After clears, so its clear effect has played out first. Not used when that clear was
     * silent (a reload where it was already done): then they are simply there, without the show.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Seed", meta = (EditCondition = "bStartHidden", ClampMin = "0", ForceUnits = "s"))
    float WakeDelay = 1.5f;

    /** Bring the hidden enemies out now, with their come-out-of-the-ground show. Nothing if already awake. */
    UFUNCTION(BlueprintCallable, Category = "Encounter|Seed")
    void WakeEnemies();

    /** False while Start Hidden enemies are still waiting. */
    UFUNCTION(BlueprintPure, Category = "Encounter|Seed")
    bool IsAwake() const { return bAwake; }

    /** Cleared with the last kill seen in play (false: silently, e.g. it was already over when the map loaded). */
    bool WasClearedLive() const { return bClearedLive; }

    /** Replace Enemies with every damageable, non-dummy pawn inside Area. */
    UFUNCTION(CallInEditor, Category = "Encounter")
    void GatherEnemiesInArea();

    /** Count a runtime-spawned enemy in this fight. */
    UFUNCTION(BlueprintCallable, Category = "Encounter")
    void AddEnemy(AActor* Enemy);

    UFUNCTION(BlueprintCallable, Category = "Encounter")
    void SetHoldOpen(bool bHold) { bHoldOpen = bHold; }

    UFUNCTION(BlueprintPure, Category = "Encounter")
    bool IsCleared() const { return bCleared; }

    /** Listed enemies still alive (spawned or not). */
    UFUNCTION(BlueprintPure, Category = "Encounter")
    int32 GetEnemiesLeft() const;

    /** Run one check now. Tick does this every frame; exposed for tests. */
    void Evaluate();

    /** True when the clear was seen live and the effect was asked for (false when it was cleared silently). */
    bool DidPlayEffect() const { return bPlayedEffect; }

    virtual void PostInitializeComponents() override;
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

  private:
    /** Enemies seen alive at least once. Only those make a kill "seen", see the class comment. */
    TSet<TWeakObjectPtr<AActor>> SeenAlive;
    /** Last place each seen enemy was, so one destroyed the same frame it died still has a position. */
    TMap<TWeakObjectPtr<AActor>, FVector> LastCenter;
    bool bCleared = false;
    bool bPlayedEffect = false;
    bool bClearedLive = false;
    bool bAwake = true;
    double WakeAt = -1.0;
    void Clear(AActor* LastEnemy, const FVector& Focus, bool bSeenKill);
    void Wake(bool bShow);
};

/**
 * Plays an FVTGEncounterClearRow. One at a time; owns the world's time dilation while it runs and
 * gives it back (1.0) when it ends, when a cutscene or dialogue starts, or when the world goes away.
 */
UCLASS()
class VERTIGO_API UVTGEncounterClearSubsystem : public UTickableWorldSubsystem
{
    GENERATED_BODY()
  public:
    /** Play Effect focused on Focus (world position of the last enemy). False if it did not start. */
    bool Play(const FVTGEncounterClearRow& Effect, const FVector& Focus);

    /** Stop now and put everything back. */
    void Stop();

    bool IsPlaying() const { return bPlaying; }

    /** True when something that must not be slowed or covered is going on: a cutscene or a conversation. */
    static bool IsStoryBusy(const UWorld* World);

    /** Advance by RealSeconds. Tick calls this with the frame's real time; tests call it directly. */
    void Step(float RealSeconds);

    float GetCurrentDilation() const { return CurrentDilation; }

    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UVTGEncounterClearSubsystem, STATGROUP_Tickables); }
    virtual bool IsTickable() const override { return bPlaying; }
    virtual void Deinitialize() override;

  private:
    FVTGEncounterClearRow Row;
    FVector Focus = FVector::ZeroVector;
    float Elapsed = 0.f;
    float CurrentDilation = 1.f;
    bool bPlaying = false;
    bool bReleased = false;
    float BannerLeft = 0.f;
    UPROPERTY(Transient) TObjectPtr<UNiagaraComponent> Blur;
    UPROPERTY(Transient) TObjectPtr<AActor> PostProcessHost;
    UPROPERTY(Transient) TObjectPtr<UPostProcessComponent> PostProcess;
    UPROPERTY(Transient) TObjectPtr<UUserWidget> BannerWidget;
    float BlurSeconds = 0.f;
    void Release();
    void StartShake();
    void PlaceBlur();
    void SetDilation(float Dilation);
};

UCLASS()
class VERTIGO_API UVTGEncounterStatics : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
  public:
    /** Play a DT_EncounterClear row without an encounter actor (a scripted boss death, say). */
    UFUNCTION(BlueprintCallable, Category = "Encounter", meta = (WorldContext = "WorldContextObject"))
    static bool PlayEncounterClear(const UObject* WorldContextObject, FDataTableRowHandle Effect, FVector Focus);
};
