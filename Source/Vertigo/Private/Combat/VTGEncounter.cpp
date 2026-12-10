#include "Combat/VTGEncounter.h"
#include "Blueprint/UserWidget.h"
#include "Camera/CameraShakeBase.h"
#include "Camera/PlayerCameraManager.h"
#include "Combat/VTGCombatPresentation.h"
#include "Combat/VTGCombatStatics.h"
#include "Combat/VTGSpawnEmerge.h"
#include "Components/BillboardComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/Texture2D.h"
#include "Components/PostProcessComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "NarrativeUIInputComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "UI/VTGHealthSource.h"
#include "UObject/ConstructorHelpers.h"

namespace VTGEncounter
{
const TCHAR* TablePath = TEXT("/Game/Characters/DT_EncounterClear.DT_EncounterClear");

/** Something this fight could be waiting on: it has a health the game tracks (either enemy kit). */
bool HasHealth(const AActor* Actor)
{
    if (!Actor)
        return false;
    if (FindFProperty<FBoolProperty>(Actor->GetClass(), TEXT("Dead?")))
        return true;
    FVTGHealthSource Health;
    return Health.Find(Actor, TEXT("Health"), TEXT("MaxHealth"));
}

FVector Center(const AActor* Actor)
{
    FVector Origin, Extent;
    Actor->GetActorBounds(true, Origin, Extent);
    return Extent.IsNearlyZero() ? Actor->GetActorLocation() : Origin;
}

/** Sa's own Health; no such property means we cannot tell, so she counts as alive. */
bool IsPlayerAlive(const UWorld* World)
{
    const APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0);
    if (!Pawn)
        return false;
    const FNumericProperty* Health = FindFProperty<FNumericProperty>(Pawn->GetClass(), TEXT("Health"));
    if (!Health)
        return true;
    // Sa's Health is an int; reading an int as float asserts (TIsFloatingPoint).
    const void* Value = Health->ContainerPtrToValuePtr<void>(Pawn);
    return (Health->IsInteger() ? double(Health->GetSignedIntPropertyValue(Value))
                                : Health->GetFloatingPointPropertyValue(Value)) > 0.0;
}
} // namespace VTGEncounter

// ---------------------------------------------------------------------------------------------
// AVTGEncounter
// ---------------------------------------------------------------------------------------------

AVTGEncounter::AVTGEncounter()
{
    PrimaryActorTick.bCanEverTick = true;
    Area = CreateDefaultSubobject<UBoxComponent>(TEXT("Area"));
    Area->SetBoxExtent(FVector(800.f, 800.f, 300.f));
    Area->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Area->SetHiddenInGame(true);
    Area->ShapeColor = FColor(255, 120, 40);
    RootComponent = Area;
#if WITH_EDITORONLY_DATA
    // Something to see and click in the viewport; the box alone is just lines. Editor only.
    Icon = CreateEditorOnlyDefaultSubobject<UBillboardComponent>(TEXT("Icon"));
    if (Icon)
    {
        static ConstructorHelpers::FObjectFinderOptional<UTexture2D> Target(TEXT("/Engine/EngineDebugMaterials/TargetIcon.TargetIcon"));
        Icon->Sprite = Target.Get();
        Icon->SetupAttachment(Area);
        Icon->bIsScreenSizeScaled = true;
    }
#endif
    // Pre-pick the table so the row dropdown works straight away. Checked first: before the table is
    // created a missing-asset finder would print an error on every load of this class.
    if (FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(FString(VTGEncounter::TablePath))))
    {
        static ConstructorHelpers::FObjectFinder<UDataTable> Table(VTGEncounter::TablePath);
        ClearEffect.DataTable = Table.Object;
    }
}

void AVTGEncounter::BeginPlay()
{
    Super::BeginPlay();
    // Nothing listed would make "all dead" true at once; say so instead of clearing on the first frame.
    if (Enemies.IsEmpty() && !bHoldOpen)
        UE_LOG(LogTemp, Warning, TEXT("[VTGEncounter] %s lists no enemies; it will never clear"), *GetActorNameOrLabel());
}

void AVTGEncounter::PostInitializeComponents()
{
    Super::PostInitializeComponents();
    // Here, not BeginPlay: every actor of the level is initialized before any begins play, so the enemies are
    // asleep before their own BeginPlay could start a fight ("After Spawn") or an idle sound.
    if (!bStartHidden || !GetWorld() || !GetWorld()->IsGameWorld())
        return;
    bAwake = false;
    for (const TObjectPtr<AActor>& Enemy : Enemies)
        if (IsValid(Enemy))
            if (UVTGSpawnEmergeComponent* Emerge = UVTGSpawnEmergeComponent::FindOrAdd(Enemy))
                Emerge->Sleep();
}

void AVTGEncounter::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!bAwake && WakeAfter && WakeAfter->IsCleared() && WakeAt < 0.0)
    {
        // Already over when the map loaded: no moment to dress up, they are just there.
        if (!WakeAfter->WasClearedLive())
            Wake(false);
        else
            WakeAt = GetWorld()->GetTimeSeconds() + WakeDelay;
    }
    if (!bAwake && WakeAt >= 0.0 && GetWorld()->GetTimeSeconds() >= WakeAt)
        Wake(true);
    Evaluate();
}

void AVTGEncounter::WakeEnemies()
{
    Wake(true);
}

void AVTGEncounter::Wake(bool bShow)
{
    if (bAwake)
        return;
    bAwake = true;
    int32 Woken = 0;
    for (const TObjectPtr<AActor>& Enemy : Enemies)
        if (IsValid(Enemy))
            if (auto* Emerge = Enemy->FindComponentByClass<UVTGSpawnEmergeComponent>(); Emerge && Emerge->IsAsleep())
                Woken += Emerge->Wake(bShow) ? 1 : 0;
    UE_LOG(LogTemp, Display, TEXT("[VTGEncounter] %s woke %d enemies (%s)"), *GetActorNameOrLabel(), Woken, bShow ? TEXT("coming out") : TEXT("quietly"));
}

void AVTGEncounter::AddEnemy(AActor* Enemy)
{
    if (Enemy && !bCleared)
        Enemies.AddUnique(Enemy);
}

int32 AVTGEncounter::GetEnemiesLeft() const
{
    int32 Left = 0;
    for (const TObjectPtr<AActor>& Enemy : Enemies)
        Left += IsValid(Enemy) && UVTGCombatStatics::IsAlive(Enemy);
    return Left;
}

void AVTGEncounter::Evaluate()
{
    if (bCleared || Enemies.IsEmpty())
        return;
    int32 Alive = 0;
    TArray<TWeakObjectPtr<AActor>> JustDied;
    for (const TObjectPtr<AActor>& Entry : Enemies)
    {
        // A destroyed enemy reads back as null here (or pending kill), exactly like one that was never
        // loaded because the save had already removed it. SeenAlive is what tells the two apart.
        AActor* Enemy = IsValid(Entry) ? Entry.Get() : nullptr;
        if (Enemy && UVTGCombatStatics::IsAlive(Enemy))
        {
            ++Alive;
            SeenAlive.Add(Enemy);
            LastCenter.Add(Enemy, VTGEncounter::Center(Enemy));
        }
    }
    // Who went from alive to not this frame: seen alive before, now gone or dead.
    for (auto It = SeenAlive.CreateIterator(); It; ++It)
    {
        AActor* Enemy = It->Get();
        if (!Enemy || !UVTGCombatStatics::IsAlive(Enemy))
        {
            JustDied.Add(*It);
            It.RemoveCurrent();
        }
    }
    if (Alive > 0 || bHoldOpen)
        return;

    if (JustDied.IsEmpty())
    {
        // Never saw a kill: the fight was over before this map loaded (save restore), or the last one
        // died while HoldOpen was still up. Either way there is no moment to dress up.
        Clear(nullptr, GetActorLocation(), false);
        return;
    }
    // Several died on the same frame (a sweep): use the one nearest Sa, she is what the camera is on.
    const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
    const FVector From = Player ? Player->GetActorLocation() : GetActorLocation();
    TWeakObjectPtr<AActor> Best;
    FVector BestCenter = GetActorLocation();
    double BestDist = TNumericLimits<double>::Max();
    for (const TWeakObjectPtr<AActor>& Dead : JustDied)
    {
        const FVector* Where = LastCenter.Find(Dead);
        const FVector At = Dead.IsValid() ? VTGEncounter::Center(Dead.Get()) : (Where ? *Where : GetActorLocation());
        const double Dist = FVector::DistSquared(At, From);
        if (Dist < BestDist)
        {
            BestDist = Dist;
            Best = Dead;
            BestCenter = At;
        }
    }
    Clear(Best.Get(), BestCenter, true);
}

void AVTGEncounter::Clear(AActor* LastEnemy, const FVector& Focus, bool bSeenKill)
{
    bCleared = true;
    bClearedLive = bSeenKill;
    SetActorTickEnabled(false);
    UWorld* World = GetWorld();
    const FVTGEncounterClearRow* Row = !ClearEffect.DataTable || ClearEffect.RowName.IsNone() ? nullptr : ClearEffect.GetRow<FVTGEncounterClearRow>(TEXT("VTGEncounter"));
    if (bSeenKill && Row && World && VTGEncounter::IsPlayerAlive(World))
        if (auto* Player = World->GetSubsystem<UVTGEncounterClearSubsystem>())
            bPlayedEffect = Player->Play(*Row, Focus);
    UE_LOG(LogTemp, Display, TEXT("[VTGEncounter] %s cleared (last=%s, seen=%d, effect=%s)"), *GetActorNameOrLabel(),
           *GetNameSafe(LastEnemy), bSeenKill, bPlayedEffect ? *ClearEffect.RowName.ToString() : TEXT("none"));
    OnCleared.Broadcast(LastEnemy);
}

void AVTGEncounter::GatherEnemiesInArea()
{
    UWorld* World = GetWorld();
    if (!World || !Area)
        return;
    Modify();
    Enemies.Reset();
    const FTransform Box = Area->GetComponentTransform();
    const FVector Extent = Area->GetUnscaledBoxExtent();
    for (TActorIterator<APawn> It(World); It; ++It)
    {
        APawn* Pawn = *It;
        const FVector Local = Box.InverseTransformPosition(Pawn->GetActorLocation());
        if (FMath::Abs(Local.X) > Extent.X || FMath::Abs(Local.Y) > Extent.Y || FMath::Abs(Local.Z) > Extent.Z)
            continue;
        // Not Sa, not a practice dummy (it carries the no-lock-on tag), and only things that can die.
        if (Pawn->FindComponentByClass<UVTGPlayerPresentationComponent>() || Pawn->AutoPossessPlayer != EAutoReceiveInput::Disabled)
            continue;
        if (!UVTGCombatStatics::CanBeLockedOn(Pawn) || !VTGEncounter::HasHealth(Pawn))
            continue;
        Enemies.Add(Pawn);
    }
    UE_LOG(LogTemp, Display, TEXT("[VTGEncounter] %s gathered %d enemies"), *GetActorNameOrLabel(), Enemies.Num());
}

// ---------------------------------------------------------------------------------------------
// UVTGEncounterClearSubsystem
// ---------------------------------------------------------------------------------------------

bool UVTGEncounterClearSubsystem::IsStoryBusy(const UWorld* World)
{
    if (!World)
        return false;
    for (TActorIterator<ALevelSequenceActor> It(World); It; ++It)
        if (const ULevelSequencePlayer* Sequence = It->GetSequencePlayer(); Sequence && Sequence->IsPlaying())
            return true;
    if (APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0))
        if (const UNarrativeUIInputComponent* Input = UNarrativeUIInputComponent::Find(PC); Input && Input->GetActiveOwner())
            return true;
    return false;
}

bool UVTGEncounterClearSubsystem::Play(const FVTGEncounterClearRow& Effect, const FVector& InFocus)
{
    UWorld* World = GetWorld();
    if (bPlaying || !World || IsStoryBusy(World))
        return false;
    // The perfect dodge also drives world time; its end timer would otherwise snap us back to 1.
    if (const APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0))
        if (auto* Presentation = Pawn->FindComponentByClass<UVTGPlayerPresentationComponent>())
            Presentation->CancelPerfectDodgeSlowMotion();

    Row = Effect;
    Focus = InFocus;
    Elapsed = 0.f;
    bReleased = false;
    BannerLeft = 0.f;
    bPlaying = true;
    SetDilation(Row.HoldSeconds > 0.f ? Row.TimeDilation : 1.f);

    if (USoundBase* Sound = Row.Sound.LoadSynchronous())
        UGameplayStatics::PlaySound2D(World, Sound);

    if (UNiagaraSystem* System = Row.ZoomBlur.LoadSynchronous())
    {
        BlurSeconds = Row.ZoomBlurSeconds > 0.f ? Row.ZoomBlurSeconds : FMath::Max(.05f, Row.HoldSeconds + Row.EaseOutSeconds);
        Blur = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, System, Focus, FRotator::ZeroRotator, FVector::OneVector,
                                                              true, false, ENCPoolMethod::None, false);
        if (Blur)
        {
            // The effect reads these three as User.* parameters. Its clock is undone from the world's
            // (custom dilation = 1 / world dilation), so Lifetime is real seconds like everything else here.
            Blur->SetVariableFloat(TEXT("Lifetime"), BlurSeconds);
            Blur->SetVariableFloat(TEXT("cameraPush"), 0.f);
            PlaceBlur();
            Blur->Activate(true);
        }
    }

    if (Row.Desaturate > 0.f || Row.Vignette > 0.f || Row.ChromaticAberration > 0.f || !Row.PostProcessMaterial.IsNull())
    {
        FActorSpawnParameters Params;
        Params.ObjectFlags |= RF_Transient;
        PostProcessHost = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
        if (PostProcessHost)
        {
            PostProcess = NewObject<UPostProcessComponent>(PostProcessHost, TEXT("EncounterClearPP"));
            PostProcess->bUnbound = true;
            PostProcess->Priority = 1000.f;
            PostProcess->BlendWeight = 1.f;
            FPostProcessSettings& S = PostProcess->Settings;
            if (Row.Desaturate > 0.f)
            {
                const float Sat = 1.f - Row.Desaturate;
                S.bOverride_ColorSaturation = true;
                S.ColorSaturation = FVector4(Sat, Sat, Sat, 1.f);
            }
            if (Row.Vignette > 0.f)
            {
                S.bOverride_VignetteIntensity = true;
                S.VignetteIntensity = Row.Vignette;
            }
            if (Row.ChromaticAberration > 0.f)
            {
                S.bOverride_SceneFringeIntensity = true;
                S.SceneFringeIntensity = Row.ChromaticAberration;
            }
            if (UMaterialInterface* Material = Row.PostProcessMaterial.LoadSynchronous())
                S.WeightedBlendables.Array.Add(FWeightedBlendable(1.f, Material));
            PostProcess->RegisterComponent();
        }
    }

    if (!Row.bShakeOnRelease)
        StartShake();
    if (Row.HoldSeconds <= 0.f)
        Release();
    return true;
}

void UVTGEncounterClearSubsystem::Tick(float DeltaTime)
{
    // The world's delta is the slowed one; this effect is timed in real seconds. Capped so a hitch
    // (or a breakpoint) does not skip the whole hold in one frame.
    const UWorld* World = GetWorld();
    Step(World ? FMath::Min(World->DeltaRealTimeSeconds, .1f) : DeltaTime);
}

void UVTGEncounterClearSubsystem::Step(float RealSeconds)
{
    if (!bPlaying)
        return;
    if (IsStoryBusy(GetWorld()))
    {
        // A cutscene or conversation must never run in slow motion or under the effect.
        Stop();
        return;
    }
    Elapsed += RealSeconds;
    float Weight = 1.f;
    float Dilation = Row.TimeDilation;
    bool bTimeDone = false;
    if (Elapsed >= Row.HoldSeconds)
    {
        if (!bReleased)
            Release();
        const float T = Row.EaseOutSeconds > 0.f ? FMath::Clamp((Elapsed - Row.HoldSeconds) / Row.EaseOutSeconds, 0.f, 1.f) : 1.f;
        const float Smooth = FMath::SmoothStep(0.f, 1.f, T);
        Dilation = FMath::Lerp(Row.TimeDilation, 1.f, Smooth);
        Weight = 1.f - Smooth;
        bTimeDone = T >= 1.f;
    }
    SetDilation(bTimeDone ? 1.f : Dilation);
    if (PostProcess)
        PostProcess->BlendWeight = Weight;
    if (IsValid(Blur))
    {
        PlaceBlur();
        Blur->SetCustomTimeDilation(1.f / FMath::Max(.01f, CurrentDilation));
    }
    if (bReleased && BannerWidget)
    {
        BannerLeft -= RealSeconds;
        if (BannerLeft <= 0.f)
        {
            BannerWidget->RemoveFromParent();
            BannerWidget = nullptr;
        }
    }
    if (bTimeDone)
    {
        if (PostProcessHost)
            PostProcessHost->Destroy();
        PostProcessHost = nullptr;
        PostProcess = nullptr;
        // Keep ticking only while the banner is still up; time and colour are already back.
        if (!BannerWidget)
            bPlaying = false;
    }
}

void UVTGEncounterClearSubsystem::Release()
{
    bReleased = true;
    if (Row.bShakeOnRelease)
        StartShake();
    UWorld* World = GetWorld();
    if (UClass* BannerClass = Row.Banner.LoadSynchronous(); BannerClass && World && Row.BannerSeconds > 0.f)
        if (APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0))
            if ((BannerWidget = CreateWidget<UUserWidget>(PC, BannerClass)))
            {
                BannerWidget->AddToViewport(50);
                BannerLeft = Row.BannerSeconds;
            }
}

void UVTGEncounterClearSubsystem::StartShake()
{
    UWorld* World = GetWorld();
    TSubclassOf<UCameraShakeBase> Shake = Row.CameraShake.LoadSynchronous();
    if (!Shake || Row.CameraShakeScale <= 0.f || !World)
        return;
    if (APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(World, 0))
        Camera->StartCameraShake(Shake, Row.CameraShakeScale);
}

void UVTGEncounterClearSubsystem::PlaceBlur()
{
    // On the camera->enemy line, just past the near plane: same spot on screen as the enemy, but in
    // front of every wall, pillar and Sa herself, which in a tight room would otherwise cut the blur.
    // Scaled by distance so it covers the screen the way it would at the enemy's own depth.
    static constexpr float Near = 50.f;
    const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0);
    if (!Blur || !Camera)
        return;
    const FVector Eye = Camera->GetCameraLocation();
    const FVector Forward = Camera->GetCameraRotation().Vector();
    FVector Dir = Focus - Eye;
    double Dist = Dir.Size();
    Dir = Dist > 1.0 ? Dir / Dist : Forward;
    if (FVector::DotProduct(Dir, Forward) < .2)
    {
        // Behind or far off to the side: centre it on screen instead of off the edge.
        Dir = Forward;
        Dist = FMath::Max(Dist, 300.0);
    }
    Blur->SetWorldLocation(Eye + Dir * Near);
    Blur->SetVariableFloat(TEXT("Size"), Row.ZoomBlurSize * float(Near / FMath::Max(Dist, double(Near))));
}

void UVTGEncounterClearSubsystem::SetDilation(float Dilation)
{
    if (UWorld* World = GetWorld(); World && !FMath::IsNearlyEqual(CurrentDilation, Dilation))
        UGameplayStatics::SetGlobalTimeDilation(World, Dilation);
    CurrentDilation = Dilation;
}

void UVTGEncounterClearSubsystem::Stop()
{
    SetDilation(1.f);
    if (IsValid(Blur))
        Blur->DestroyComponent();
    Blur = nullptr;
    if (IsValid(PostProcessHost))
        PostProcessHost->Destroy();
    PostProcessHost = nullptr;
    PostProcess = nullptr;
    if (BannerWidget)
        BannerWidget->RemoveFromParent();
    BannerWidget = nullptr;
    bPlaying = false;
}

void UVTGEncounterClearSubsystem::Deinitialize()
{
    if (bPlaying)
        Stop();
    Super::Deinitialize();
}

bool UVTGEncounterStatics::PlayEncounterClear(const UObject* WorldContextObject, FDataTableRowHandle Effect, FVector Focus)
{
    UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::LogAndReturnNull) : nullptr;
    const FVTGEncounterClearRow* Row = !Effect.DataTable || Effect.RowName.IsNone() ? nullptr : Effect.GetRow<FVTGEncounterClearRow>(TEXT("PlayEncounterClear"));
    auto* Player = World ? World->GetSubsystem<UVTGEncounterClearSubsystem>() : nullptr;
    return Row && Player && Player->Play(*Row, Focus);
}
