#include "Combat/VTGStateCue.h"

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "Materials/MaterialInterface.h"
#include "Containers/Ticker.h"
#include "GameFramework/WorldSettings.h"

UVTGStateCues::FOnPlayed UVTGStateCues::OnPlayed;

namespace
{
const FVTGStateCueRow* RowOf(const FDataTableRowHandle& Cue)
{
    return Cue.DataTable && !Cue.RowName.IsNone() ? Cue.DataTable->FindRow<FVTGStateCueRow>(Cue.RowName, TEXT("State cue"), false)
                                                  : nullptr;
}

USceneComponent* AnchorOf(AActor* On, FName Socket)
{
    const ACharacter* Character = Cast<ACharacter>(On);
    USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : On->FindComponentByClass<USkeletalMeshComponent>();
    if (Mesh && !Socket.IsNone() && Mesh->DoesSocketExist(Socket))
        return Mesh;
    return On->GetRootComponent();
}

/**
 * An effect that follows an actor runs on that actor's clock: in a perfect dodge's slow motion Sa keeps her
 * speed (CustomTimeDilation), and a trail on the slowed world clock would emit two points while she crosses
 * the room. "Seconds" is counted on the same clock, then the effect is deactivated rather than destroyed:
 * what was already emitted (a ribbon's tail) fades by its own lifetime.
 */
void KeepOnActorClock(UNiagaraComponent* Effect, AActor* On, bool bFollow, float Seconds)
{
    TWeakObjectPtr<UNiagaraComponent> WeakEffect(Effect);
    TWeakObjectPtr<AActor> WeakOn(On);
    if (bFollow)
        Effect->SetCustomTimeDilation(On->CustomTimeDilation);
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
        [WeakEffect, WeakOn, bFollow, Seconds, Elapsed = 0.f, bStopped = false](float RealDelta) mutable
        {
            // Keeps syncing after the stop too, until the tail is gone (the component auto-destroys).
            UNiagaraComponent* Effect = WeakEffect.Get();
            UWorld* World = Effect ? Effect->GetWorld() : nullptr;
            if (!World || (!bStopped && !Effect->IsActive()) || (bStopped && !bFollow))
                return false;
            if (World->IsPaused())
                return true;
            const float Clock = bFollow && WeakOn.IsValid() ? WeakOn->CustomTimeDilation : 1.f;
            if (bFollow && !FMath::IsNearlyEqual(Effect->GetCustomTimeDilation(), Clock))
                Effect->SetCustomTimeDilation(Clock);
            Elapsed += RealDelta * World->GetWorldSettings()->GetEffectiveTimeDilation() * Clock;
            if (!bStopped && Seconds > 0.f && Elapsed >= Seconds)
            {
                Effect->Deactivate();
                bStopped = true;
            }
            return true;
        }));
}

/**
 * FlickerInterval: the same effect again and again until Seconds is up, on the same clock KeepOnActorClock
 * uses. Each copy is told how long is left, so a looping system put on a flicker still stops on time.
 * Following copies keep the first one's place relative to the anchor, so the flicker moves with the actor.
 */
void SpawnFlicker(UNiagaraSystem* System, AActor* On, USceneComponent* Anchor, FName Socket, bool bFollow, const FVector& At,
             const FRotator& Facing, float Scale, float Interval, float Seconds)
{
    const FTransform Base = bFollow && Anchor ? Anchor->GetSocketTransform(Socket) : FTransform::Identity;
    const FVector Local = Base.InverseTransformPosition(At);
    const FQuat LocalFacing = Base.InverseTransformRotation(Facing.Quaternion());
    TWeakObjectPtr<AActor> WeakOn(On);
    TWeakObjectPtr<USceneComponent> WeakAnchor(Anchor);
    TWeakObjectPtr<UNiagaraSystem> WeakSystem(System);
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
        [=, Elapsed = 0.f, Next = Interval](float RealDelta) mutable
        {
            AActor* Actor = WeakOn.Get();
            UWorld* World = Actor ? Actor->GetWorld() : nullptr;
            if (!World || !WeakSystem.IsValid() || (bFollow && !WeakAnchor.IsValid()))
                return false;
            if (World->IsPaused())
                return true;
            Elapsed += RealDelta * World->GetWorldSettings()->GetEffectiveTimeDilation() * (bFollow ? Actor->CustomTimeDilation : 1.f);
            while (Next <= Elapsed && Next < Seconds)
            {
                UNiagaraComponent* Copy = nullptr;
                if (bFollow)
                {
                    const FTransform Now = WeakAnchor->GetSocketTransform(Socket);
                    Copy = UNiagaraFunctionLibrary::SpawnSystemAttached(
                        WeakSystem.Get(), WeakAnchor.Get(), Socket, Now.TransformPosition(Local),
                        Now.TransformRotation(LocalFacing).Rotator(), FVector(Scale), EAttachLocation::KeepWorldPosition, true,
                        ENCPoolMethod::None);
                }
                else
                    Copy = UNiagaraFunctionLibrary::SpawnSystemAtLocation(Actor, WeakSystem.Get(), At, Facing, FVector(Scale));
                if (Copy)
                    KeepOnActorClock(Copy, Actor, bFollow, Seconds - Next);
                Next += Interval;
            }
            return Next < Seconds;
        }));
}

/** Overlays a cue laid on a mesh, so a repeat play extends it and the end puts back what was there before. */
struct FCueOverlay
{
    TWeakObjectPtr<USkeletalMeshComponent> Mesh;
    TWeakObjectPtr<UMaterialInterface> Previous;
    TWeakObjectPtr<UMaterialInterface> Shown;
    float Left = 0.f;
};
TArray<FCueOverlay>& CueOverlays()
{
    static TArray<FCueOverlay> Overlays;
    return Overlays;
}
FTSTicker::FDelegateHandle OverlayTicker;

void ShowOverlay(AActor* On, UMaterialInterface* Material, float Seconds)
{
    TArray<FCueOverlay>& Overlays = CueOverlays();
    // Every skeletal mesh: a body split over several meshes would otherwise light up only in part.
    for (UActorComponent* Component : On->GetComponents())
        if (auto* Mesh = Cast<USkeletalMeshComponent>(Component))
        {
            FCueOverlay* Entry = Overlays.FindByPredicate([Mesh](const FCueOverlay& O) { return O.Mesh.Get() == Mesh; });
            if (!Entry)
            {
                Entry = &Overlays.AddDefaulted_GetRef();
                Entry->Mesh = Mesh;
                Entry->Previous = Mesh->GetOverlayMaterial();
            }
            Entry->Shown = Material;
            Entry->Left = Seconds;
            Mesh->SetOverlayMaterial(Material);
        }
    if (!OverlayTicker.IsValid() && Overlays.Num() > 0)
        OverlayTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
            [](float RealDelta)
            {
                UVTGStateCues::AdvanceOverlays(RealDelta);
                if (CueOverlays().Num() > 0)
                    return true;
                OverlayTicker.Reset();
                return false;
            }));
}

bool PlayCueRow(AActor* On, const FDataTableRowHandle& Cue, const FVector* AtPoint, const FRotator* AtFacing,
                TArray<TWeakObjectPtr<USceneComponent>>* Kept = nullptr)
{
    const FVTGStateCueRow* Row = RowOf(Cue);
    UWorld* World = On ? On->GetWorld() : nullptr;
    if (!Row || !World)
        return false;
    // A given point is a moment in space (an impact), so it never follows anything.
    USceneComponent* Anchor = AtPoint ? nullptr : AnchorOf(On, Row->Socket);
    const bool bSocket = Anchor && Anchor != On->GetRootComponent();
    const FName Socket = bSocket ? Row->Socket : NAME_None;
    const bool bFollow = Row->bFollow && Anchor;
    const FRotator Facing = AtFacing ? *AtFacing : FRotator(0.f, On->GetActorRotation().Yaw, 0.f);
    FVector At;
    if (AtPoint)
    {
        At = *AtPoint;
    }
    else
    {
        const FTransform Base = Anchor ? Anchor->GetSocketTransform(Socket) : On->GetActorTransform();
        At = Base.GetLocation() + Facing.RotateVector(Row->Offset);
    }

    if (USoundBase* Sound = Row->Sound.LoadSynchronous())
    {
        if (bFollow)
        {
            UAudioComponent* Audio = UGameplayStatics::SpawnSoundAttached(
                Sound, Anchor, Socket, At, Facing, EAttachLocation::KeepWorldPosition, false, Row->Volume, Row->Pitch);
            if (Kept && Audio)
                Kept->Add(Audio);
        }
        else if (Kept)
        {
            // Kept means somebody will stop it, so it needs a component even when it stays put.
            if (UAudioComponent* Audio = UGameplayStatics::SpawnSoundAtLocation(On, Sound, At, Facing, Row->Volume, Row->Pitch))
                Kept->Add(Audio);
        }
        else
            UGameplayStatics::PlaySoundAtLocation(On, Sound, At, Facing, Row->Volume, Row->Pitch);
    }
    if (UNiagaraSystem* Effect = Row->Effect.LoadSynchronous())
    {
        UNiagaraComponent* Spawned =
            bFollow ? UNiagaraFunctionLibrary::SpawnSystemAttached(Effect, Anchor, Socket, At, Facing, FVector(Row->EffectScale),
                                                                   EAttachLocation::KeepWorldPosition, true, ENCPoolMethod::None)
                    : UNiagaraFunctionLibrary::SpawnSystemAtLocation(On, Effect, At, Facing, FVector(Row->EffectScale));
        if (Spawned && (Row->Seconds > 0.f || bFollow))
            KeepOnActorClock(Spawned, On, bFollow, Row->Seconds);
        if (Spawned && Row->FlickerInterval > 0.f && Row->Seconds > Row->FlickerInterval)
            SpawnFlicker(Effect, On, Anchor, Socket, bFollow, At, Facing, Row->EffectScale, Row->FlickerInterval, Row->Seconds);
        if (Kept && Spawned)
            Kept->Add(Spawned);
    }
    if (UMaterialInterface* Overlay = Row->Overlay.LoadSynchronous())
        ShowOverlay(On, Overlay, Row->OverlaySeconds);
    UE_LOG(LogTemp, Display, TEXT("[VTGCombat] state cue: %s on %s"), *Cue.RowName.ToString(), *GetNameSafe(On));
    UVTGStateCues::OnPlayed.Broadcast(On, Cue.RowName, At);
    return true;
}
} // namespace

FDataTableRowHandle UVTGStateCues::DefaultBreakCue()
{
    FDataTableRowHandle Out;
    // Found, not loaded, on every call after the first: breaks are rare and the table stays referenced by DT_EnemyTypes.
    Out.DataTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/Characters/DT_CombatStateCues.DT_CombatStateCues"));
    Out.RowName = TEXT("DefaultGlassBreak");
    return Out;
}

FDataTableRowHandle UVTGStateCues::BreakCueOr(const FDataTableRowHandle& Cue)
{
    return Cue.DataTable && !Cue.RowName.IsNone() ? Cue : DefaultBreakCue();
}

bool UVTGStateCues::HasContent(const FDataTableRowHandle& Cue)
{
    const FVTGStateCueRow* Row = RowOf(Cue);
    return Row && (!Row->Sound.IsNull() || !Row->Effect.IsNull() || !Row->Overlay.IsNull());
}

TArray<TObjectPtr<UObject>> UVTGStateCues::Preload(const FDataTableRowHandle& Cue)
{
    TArray<TObjectPtr<UObject>> Out;
    if (const FVTGStateCueRow* Row = RowOf(Cue))
    {
        if (USoundBase* Sound = Row->Sound.LoadSynchronous())
            Out.Add(Sound);
        if (UNiagaraSystem* Effect = Row->Effect.LoadSynchronous())
            Out.Add(Effect);
        if (UMaterialInterface* Overlay = Row->Overlay.LoadSynchronous())
            Out.Add(Overlay);
    }
    return Out;
}

UMaterialInterface* UVTGStateCues::GetCueOverlay(const USkeletalMeshComponent* Mesh)
{
    const FCueOverlay* Entry = CueOverlays().FindByPredicate([Mesh](const FCueOverlay& O) { return O.Mesh.Get() == Mesh; });
    return Entry && Mesh && Mesh->GetOverlayMaterial() == Entry->Shown.Get() ? Entry->Shown.Get() : nullptr;
}

void UVTGStateCues::AdvanceOverlays(float Seconds)
{
    TArray<FCueOverlay>& Overlays = CueOverlays();
    for (int32 Index = Overlays.Num() - 1; Index >= 0; --Index)
    {
        FCueOverlay& Entry = Overlays[Index];
        USkeletalMeshComponent* Mesh = Entry.Mesh.Get();
        Entry.Left -= Seconds;
        if (Mesh && Entry.Left > 0.f)
            continue;
        // Put back what was there, unless someone else has changed the overlay meanwhile.
        if (Mesh && Mesh->GetOverlayMaterial() == Entry.Shown.Get())
            Mesh->SetOverlayMaterial(Entry.Previous.Get());
        Overlays.RemoveAtSwap(Index);
    }
}

bool UVTGStateCues::PlayStateCue(AActor* On, const FDataTableRowHandle& Cue)
{
    return PlayCueRow(On, Cue, nullptr, nullptr);
}

bool UVTGStateCues::PlayStateCueAt(AActor* On, const FDataTableRowHandle& Cue, const FVector& At, const FRotator& Facing)
{
    return PlayCueRow(On, Cue, &At, &Facing);
}

bool UVTGStateCues::PlayStateCueKept(AActor* On, const FDataTableRowHandle& Cue, TArray<TWeakObjectPtr<USceneComponent>>& Kept)
{
    return PlayCueRow(On, Cue, nullptr, nullptr, &Kept);
}

void UVTGStateCues::StopKept(TArray<TWeakObjectPtr<USceneComponent>>& Kept, float FadeSeconds)
{
    for (const TWeakObjectPtr<USceneComponent>& Each : Kept)
    {
        if (auto* Audio = Cast<UAudioComponent>(Each.Get()))
            Audio->FadeOut(FMath::Max(0.f, FadeSeconds), 0.f);
        else if (auto* Effect = Cast<UNiagaraComponent>(Each.Get()))
            Effect->Deactivate();
    }
    Kept.Reset();
}
