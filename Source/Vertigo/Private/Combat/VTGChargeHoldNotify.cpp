#include "Combat/VTGChargeHoldNotify.h"

#include "Animation/AnimMontage.h"
#include "Combat/VTGCombatComponent.h"
#include "Components/SkeletalMeshComponent.h"

UVTGChargeHoldNotify::UVTGChargeHoldNotify()
{
    bIsNativeBranchingPoint = true;
#if WITH_EDITORONLY_DATA
    NotifyColor = FColor(255, 200, 40);
#endif
}

FString UVTGChargeHoldNotify::GetNotifyName_Implementation() const
{
    return TEXT("Charge Hold 蓄力停在这");
}

void UVTGChargeHoldNotify::BranchingPointNotify(FBranchingPointNotifyPayload& Payload)
{
    Super::BranchingPointNotify(Payload);
    const USkeletalMeshComponent* Mesh = Payload.SkelMeshComponent;
    AActor* Owner = Mesh ? Mesh->GetOwner() : nullptr;
    if (auto* Combat = Owner ? Owner->FindComponentByClass<UVTGCombatComponent>() : nullptr)
        Combat->ReachChargeHold(Payload.MontageInstanceID);
}

#if WITH_EDITOR
bool UVTGChargeHoldNotify::CanBePlaced(UAnimSequenceBase* Animation) const
{
    return Animation && Animation->IsA<UAnimMontage>();
}
#endif

bool UVTGChargeHoldNotify::FindHold(const UAnimMontage* Montage, float& OutTime)
{
    if (!Montage)
        return false;
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
        if (Cast<UVTGChargeHoldNotify>(Event.Notify))
        {
            OutTime = Event.GetTriggerTime();
            return true;
        }
    return false;
}
