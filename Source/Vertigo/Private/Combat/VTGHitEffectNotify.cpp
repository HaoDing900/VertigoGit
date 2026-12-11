#include "Combat/VTGHitEffectNotify.h"
#include "Combat/VTGPosture.h"
#include "Combat/VTGSmallLeech.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/MeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

UVTGHitEffectNotify::FOnPlayed UVTGHitEffectNotify::OnPlayed;

UVTGHitEffectNotify::UVTGHitEffectNotify()
{
#if WITH_EDITORONLY_DATA
    NotifyColor = FColor(255, 200, 60);
#endif
}

FString UVTGHitEffectNotify::GetNotifyName_Implementation() const
{
    return FString::Printf(TEXT("Hit VFX 命中特效: %s"), System ? *System->GetName() : TEXT("(none)"));
}

#if WITH_EDITOR
bool UVTGHitEffectNotify::CanBePlaced(UAnimSequenceBase* Animation) const
{
    // Read off the active montage, like the action windows; on a sequence it would never be seen.
    return Animation && Animation->IsA<UAnimMontage>();
}
#endif

const UVTGHitEffectNotify* UVTGHitEffectNotify::FindOpen(const UAnimMontage* Montage, float Position)
{
    if (!Montage)
        return nullptr;
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
    {
        const auto* Bar = Cast<UVTGHitEffectNotify>(Event.NotifyStateClass);
        if (Bar && Position >= Event.GetTriggerTime() && Position <= Event.GetEndTriggerTime())
            return Bar;
    }
    return nullptr;
}

bool UVTGHitEffectNotify::StrikePoint(const AActor* Attacker, FName Socket, FVector& Out)
{
    if (!Attacker || Socket.IsNone())
        return false;
    const auto* Character = Cast<ACharacter>(Attacker);
    if (const USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr; Mesh && Mesh->DoesSocketExist(Socket))
    {
        Out = Mesh->GetSocketLocation(Socket);
        return true;
    }
    // Then what she is holding. Hidden meshes are skipped, so the socket of a weapon put away never
    // answers - the strike point can never disagree with what is on screen.
    for (const UMeshComponent* Mesh : TInlineComponentArray<UMeshComponent*>(Attacker))
        if (Mesh && Mesh->IsVisible() && !Mesh->bHiddenInGame && Mesh->DoesSocketExist(Socket))
        {
            Out = Mesh->GetSocketLocation(Socket);
            return true;
        }
    return false;
}

FVector UVTGHitEffectNotify::ImpactPoint(const AActor* Attacker, const AActor* Target, FName Socket, const FVector& Offset)
{
    if (!Target)
        return FVector::ZeroVector;
    // Fallback: roughly where a blow lands on a standing target, the height the old hit VFX used.
    FVector At = Target->GetActorLocation() + FVector(0.f, 0.f, 35.f);
    FVector Joint = FVector::ZeroVector;
    if (StrikePoint(Attacker, Socket, Joint))
    {
        // The target's own surface nearest the fist or foot: where the reference flashes.
        FVector Surface;
        const auto* Body = Cast<UPrimitiveComponent>(Target->GetRootComponent());
        const float Distance = Body ? Body->GetClosestPointOnCollision(Joint, Surface) : -1.f;
        At = Distance > 0.f ? Surface : Distance == 0.f ? Joint : At;
    }
    const FRotator Facing(0.f, Attacker ? Attacker->GetActorRotation().Yaw : 0.f, 0.f);
    return At + Facing.RotateVector(Offset);
}

const UVTGHitEffectNotify* UVTGHitEffectNotify::OpenOn(const AActor* Attacker)
{
    const auto* Character = Cast<ACharacter>(Attacker);
    UAnimInstance* Animation = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
    const FAnimMontageInstance* Playing = Animation ? Animation->GetActiveMontageInstance() : nullptr;
    return Playing ? FindOpen(Playing->Montage, Playing->GetPosition()) : nullptr;
}

bool UVTGHitEffectNotify::PlayFor(AActor* Attacker, const TArray<AActor*>& Targets)
{
    const UVTGHitEffectNotify* Bar = OpenOn(Attacker);
    const bool bSpark = Bar && Bar->System;
    for (AActor* Target : Targets)
    {
        if (!IsValid(Target) || Target == Attacker)
            continue;
        // Blocked: the guard plays its own, smaller impact here (the enemy type's GuardCue).
        if (UVTGPostureComponent::BlocksHitFrom(Target, Attacker))
            continue;
        const FVector At = ImpactPoint(Attacker, Target, Bar ? Bar->Socket : NAME_None, Bar ? Bar->Offset : FVector::ZeroVector);
        // Facing from her to the target, so a directional burst sprays away from the blow.
        const FRotator Toward = (Target->GetActorLocation() - Attacker->GetActorLocation()).GetSafeNormal2D().Rotation();
        if (bSpark)
        {
            UNiagaraFunctionLibrary::SpawnSystemAtLocation(Attacker, Bar->System, At, Toward, FVector(Bar->Scale));
            OnPlayed.Broadcast(Bar, Target, At);
        }
        // What the target is made of (blood, rock...), from its enemy type: the same point, with or without a bar.
        if (!UVTGPostureComponent::PlayHitEffect(Target, Attacker, At, Toward))
            if (auto* Small = Cast<AVTGSmallLeech>(Target))
                Small->PlayHitEffectAt(At, Toward); // no posture bar: its own row (small cheap blood)
    }
    return bSpark;
}
