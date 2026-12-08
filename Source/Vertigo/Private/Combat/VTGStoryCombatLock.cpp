#include "Combat/VTGCombatPresentation.h"
#include "Combat/VTGCombatComponent.h"
#include "Combat/VTGComboTree.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/WeaponBase_ISX.h"
#include "GameFramework/Character.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "UObject/StructOnScope.h"
#include "UI/VTGActionHUD.h"

namespace
{
void SetFlag(AActor* Owner, FName Name, bool Value)
{
    if (auto* P = FindFProperty<FBoolProperty>(Owner->GetClass(), Name))
        P->SetPropertyValue_InContainer(Owner, Value);
}
bool Flag(AActor* Owner, FName Name)
{
    auto* P = FindFProperty<FBoolProperty>(Owner->GetClass(), Name);
    return P && P->GetPropertyValue_InContainer(Owner);
}
/**
 * Put the weapon away for a cutscene. This changes only what is in her hands; what she owns is kept
 * (UVTGCombatComponent's weapon section), so the switch button can take the weapon back out
 * afterwards and the lock never has to decide whether she still has one.
 */
void HolsterMelee(AActor* Owner)
{
    auto* Current = FindFProperty<FNumericProperty>(Owner->GetClass(), TEXT("CurrentMeleeWeapon"));
    if (!Current || Current->GetSignedIntPropertyValue(Current->ContainerPtrToValuePtr<void>(Owner)) == 0) return;
    // The enum's zero entry is the existing unarmed equipment entry.
    UVTGCombatComponent::EquipWeapon(Owner, 0);
}
/**
 * Stop any attack montage of any weapon. The combo trees are the list of her moves - the whole list,
 * for every weapon - so this needs no second register of montages to fall out of date.
 */
void StopWeaponMontages(AActor* Owner)
{
    auto* Character = Cast<ACharacter>(Owner);
    auto* Anim = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
    auto* Combat = Owner->FindComponentByClass<UVTGCombatComponent>();
    if (!Anim || !Combat) return;
    TArray<UVTGComboTree*> Trees{Combat->DefaultTree};
    for (const auto& Pair : Combat->WeaponTrees)
        Trees.AddUnique(Pair.Value);
    for (const UVTGComboTree* Tree : Trees)
        if (Tree)
            for (const FVTGComboMove& Move : Tree->Moves)
                if (Move.Montage && Anim->Montage_IsPlaying(Move.Montage))
                    Anim->Montage_Stop(.1f, Move.Montage);
}
}

void UVTGPlayerPresentationComponent::SetStoryCombatLock(bool Enabled)
{
    auto* Owner = GetOwner();
    if (!Owner) return;
    if (Enabled)
    {
        if (!bStoryCombatLocked)
        {
            StoryLockPreviousFlags.Reset();
            for (FName Name : {FName(TEXT("CanAttack?")), FName(TEXT("CanPunch?")), FName(TEXT("StoryMode?"))})
                StoryLockPreviousFlags.Add(Name, Flag(Owner, Name));
            if (const auto* Combat = Owner->FindComponentByClass<UVTGCombatComponent>())
                StoryLockPreviousWeapon = int32(Combat->GetEquippedWeapon());
            bStoryCombatLocked = true;
            // Forget the move and anything buffered, and stop whatever it was playing - a kick is not
            // in the weapon map StopWeaponMontages walks.
            if (auto* Combat = Owner->FindComponentByClass<UVTGCombatComponent>())
                Combat->Interrupt(true);
            StopWeaponMontages(Owner);
            if (auto* Reset = Owner->FindFunction(TEXT("ResetCombo")); Reset && Reset->ParmsSize == 0)
                Owner->ProcessEvent(Reset, nullptr);
        }
        EnforceStoryCombatLock();
        RefreshBrassKnuckles();
        if (auto* Action = Cast<UVTGActionHUD>(Hearts)) Action->RefreshBloodOverlay(false);
        if (Hearts) Hearts->SetVisibility(ESlateVisibility::Collapsed);
    }
    else if (bStoryCombatLocked)
    {
        bStoryCombatLocked = false;
        // Never revive, re-equip, force combat, or release another system's cinematic input lock.
        auto* Health = FindFProperty<FNumericProperty>(Owner->GetClass(), TEXT("Health"));
        const void* HealthValue = Health ? Health->ContainerPtrToValuePtr<void>(Owner) : nullptr;
        const bool Alive = !Flag(Owner, TEXT("IsDead?")) && (!Health ||
            (Health->IsInteger() ? double(Health->GetSignedIntPropertyValue(HealthValue)) : Health->GetFloatingPointPropertyValue(HealthValue)) > 0);
        if (Alive)
            for (const auto& Pair : StoryLockPreviousFlags)
                if (Pair.Key != TEXT("StoryMode?") || !Flag(Owner, TEXT("IsInCineCutscene_LockInput(NotWorkForMont)")))
                    SetFlag(Owner, Pair.Key, Pair.Value);
        // Hand the weapon back, and only the weapon: this is the one thing the lock took away that it
        // can give back without reviving her, forcing combat or re-entering a fight she walked out of.
        // It is still hers (she owns it), so this is where she was, not a new weapon out of nowhere.
        if (Alive && StoryLockPreviousWeapon > 0)
            if (const auto* Combat = Owner->FindComponentByClass<UVTGCombatComponent>();
                Combat && Combat->IsWeaponOwned(uint8(StoryLockPreviousWeapon)) && Combat->GetEquippedWeapon() == 0)
                UVTGCombatComponent::EquipWeapon(Owner, StoryLockPreviousWeapon);
        StoryLockPreviousWeapon = INDEX_NONE;
        StoryLockPreviousFlags.Reset();
    }
}

void UVTGPlayerPresentationComponent::EnforceStoryCombatLock()
{
    auto* Owner = GetOwner();
    if (!Owner) return;
    HolsterMelee(Owner);
    TInlineComponentArray<UWeaponBase_ISX*> Weapons(Owner);
    for (auto* Weapon : Weapons)
        if (Weapon->GetEquippedItem()) Weapon->HideWeapon();
    if (auto* Timer = FindFProperty<FStructProperty>(Owner->GetClass(), TEXT("FullAutoTimer"));
        Timer && Timer->Struct == FTimerHandle::StaticStruct() && GetWorld())
        GetWorld()->GetTimerManager().ClearTimer(*Timer->ContainerPtrToValuePtr<FTimerHandle>(Owner));
    for (FName Name : {FName(TEXT("InCombat")), FName(TEXT("GunOrFistEquipped")), FName(TEXT("HasWeaponInHand")),
                      FName(TEXT("IsAutoFiring")), FName(TEXT("IsAiming")), FName(TEXT("CanAttack?")),
                      FName(TEXT("CanPunch?"))})
        SetFlag(Owner, Name, false);
    SetFlag(Owner, TEXT("StoryMode?"), true);
}
