#include "Combat/VTGWeaponDissolve.h"

#include "Combat/VTGCombatComponent.h"
#include "Combat/VTGCombatPresentation.h"
#include "Combat/VTGComboTree.h"
#include "Combat/VTGEncounter.h"
#include "GameFramework/Character.h"
#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace VTGDissolve
{
/** Her combat switches live on the Blueprint, so they are read the way the rest of combat reads them. */
bool Flag(const AActor* Owner, FName Name, bool Default = false)
{
    const auto* Property = Owner ? FindFProperty<FBoolProperty>(Owner->GetClass(), Name) : nullptr;
    return Property ? Property->GetPropertyValue_InContainer(Owner) : Default;
}
const TCHAR* CutsceneFlag = TEXT("IsInCineCutscene_LockInput(NotWorkForMont)");
} // namespace VTGDissolve

UVTGWeaponDissolveComponent::UVTGWeaponDissolveComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    // After the animation has run, so the montage position the bare-handed test reads is this frame's.
    PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

UVTGCombatComponent* UVTGWeaponDissolveComponent::Combat() const
{
    return GetOwner() ? GetOwner()->FindComponentByClass<UVTGCombatComponent>() : nullptr;
}

UMeshComponent* UVTGWeaponDissolveComponent::WeaponMesh() const
{
    if (UMeshComponent* Known = Weapon.Get())
        return Known;
    if (const AActor* Owner = GetOwner())
        for (UMeshComponent* Mesh : TInlineComponentArray<UMeshComponent*>(Owner))
            if (Mesh && Mesh->GetFName() == WeaponMeshComponent)
                return Mesh;
    return nullptr;
}

/**
 * Listen for the switch button, from the tick rather than from BeginPlay.
 *
 * BeginPlay is not a reliable moment here: a level manager or a test world can have the character
 * standing before play has begun, and a listener that was never attached would make every switch
 * look like a cutscene's - the weapon would vanish instead of burning away, silently.
 *
 * Nothing else needs starting. The first tick finds whatever she is already holding, sees no
 * announcement behind it and so lands on it in one frame, which is exactly right for a level that
 * starts her armed and for a save loaded mid-level.
 */
void UVTGWeaponDissolveComponent::EnsureBound()
{
    if (bBound)
        return;
    if (UVTGCombatComponent* C = Combat())
    {
        C->OnWeaponWillChange.AddUniqueDynamic(this, &UVTGWeaponDissolveComponent::HandleWeaponWillChange);
        Weapon = WeaponMesh();
        if (const UMeshComponent* Mesh = Weapon.Get())
        {
            // Whatever the Blueprint hung it from is the hand, and exactly where it sits there is
            // part of the answer: returning it is not "attach to the socket", it is "put it back".
            HandSocket = Mesh->GetAttachSocketName();
            HandTransform = Mesh->GetRelativeTransform();
            bHandKnown = true;
        }
        // Start from whatever is true right now, so the first tick sees no change and lands on it in
        // one frame. A level that opens mid-fight must not burn the weapon in as it begins.
        bPeaceful = AwayForPeace();
        bBound = true;
    }
}

void UVTGWeaponDissolveComponent::HandleWeaponWillChange(uint8 Announced)
{
    // The only event that says "the player asked for this". Hold the weapon she still has away for
    // the length of the switch delay, then let the arrival of the new one animate in.
    bHoldingForSwitch = true;
    bSwitchAnimates = true;
}

void UVTGWeaponDissolveComponent::WrapWeaponMaterials()
{
    UMeshComponent* Mesh = WeaponMesh();
    if (!Mesh || !DissolveMaterial)
        return;
    const auto* Static = Cast<UStaticMeshComponent>(Mesh);
    UObject* Asset = Static ? Cast<UObject>(Static->GetStaticMesh())
                            : Cast<UObject>(Cast<USkeletalMeshComponent>(Mesh) ? Cast<USkeletalMeshComponent>(Mesh)->GetSkeletalMeshAsset() : nullptr);
    if (Asset == WrappedFor.Get() && Slots.Num() == Mesh->GetNumMaterials())
        return;

    // A new level's hammer is a different mesh with its own materials, so the instances are rebuilt
    // from scratch. Clearing the overrides first is what makes this safe to run again: otherwise the
    // source read below would be last run's dissolve instance, and the textures would be lost.
    Mesh->EmptyOverrideMaterials();
    Slots.Reset();
    WrappedFor = Asset;
    for (int32 Index = 0; Index < Mesh->GetNumMaterials(); ++Index)
    {
        UMaterialInstanceDynamic* Instance = UMaterialInstanceDynamic::Create(DissolveMaterial, this);
        // The weapon's own look, copied by parameter name. The dissolve material declares the same
        // surface parameters the weapons' materials use, so this carries the whole set across and
        // nothing here has to know which textures a particular hammer happens to have.
        if (auto* Source = Cast<UMaterialInstance>(Mesh->GetMaterial(Index)))
            Instance->CopyParameterOverrides(Source);
        Mesh->SetMaterial(Index, Instance);
        Slots.Add(Instance);
    }
    if (bDebugLog)
        UE_LOG(LogTemp, Display, TEXT("VTGDissolve wrapped %d slot(s) of %s"), Slots.Num(),
               Asset ? *Asset->GetName() : TEXT("no mesh"));
}

bool UVTGWeaponDissolveComponent::UpdateBareHanded()
{
    const UVTGCombatComponent* C = Combat();
    if (!C)
        return false;
    if (const UAnimMontage* Playing = C->GetCurrentMontage())
    {
        // A move is playing, so it answers. The unarmed tree owns the kick montages the hammer tree
        // borrows, so belonging to it is the same question as "was this authored for empty hands".
        bBareHanded = C->DefaultTree && C->DefaultTree->Contains(Playing);
    }
    else if (C->GetChainInputs().IsEmpty())
    {
        // The chain is over - a hit reaction, a cutscene and simply stopping all land here too.
        bBareHanded = false;
    }
    // Otherwise she is between two moves of one chain: keep the answer, or "kick, kick" would flash
    // the weapon back into her hand for the frames between the two kicks.
    return bBareHanded;
}

bool UVTGWeaponDissolveComponent::AwayForPeace() const
{
    const AActor* Owner = GetOwner();
    // Default true: an owner with no combat switch at all is not "at peace", it simply is not a
    // player, and its weapon should stay where somebody else put it.
    return !VTGDissolve::Flag(Owner, TEXT("InCombat"), true) && !VTGDissolve::Flag(Owner, TEXT("IsDead?"));
}

void UVTGWeaponDissolveComponent::Place(bool bOnBack)
{
    UMeshComponent* Mesh = WeaponMesh();
    const ACharacter* Character = Cast<ACharacter>(GetOwner());
    USkeletalMeshComponent* Body = Character ? Character->GetMesh() : nullptr;
    // Without a body to hang it on, or without knowing the hand to give it back to, leave it where
    // it is. Half a move - on her back with no way home - would be worse than never moving it.
    if (!Mesh || !Body || !bHandKnown)
        return;
    Mesh->AttachToComponent(Body, FAttachmentTransformRules::KeepRelativeTransform,
                            bOnBack ? BackBone : HandSocket);
    Mesh->SetRelativeTransform(bOnBack ? BackTransform : HandTransform);
    bHolstered = bOnBack;
}

void UVTGWeaponDissolveComponent::Push()
{
    for (UMaterialInstanceDynamic* Instance : Slots)
        if (IsValid(Instance))
            Instance->SetScalarParameterValue(DissolveParameter, Dissolve);
}

void UVTGWeaponDissolveComponent::TickComponent(float Delta, ELevelTick TickType, FActorComponentTickFunction* Function)
{
    Super::TickComponent(Delta, TickType, Function);
    EnsureBound();
    UVTGCombatComponent* C = Combat();
    if (!C)
        return;
    WrapWeaponMaterials();

    // The switch was announced but never finished - a cutscene or a death took it away. Let go, or
    // the weapon she still has stays burnt out forever.
    if (bHoldingForSwitch && !C->IsWeaponSwitchPending())
        bHoldingForSwitch = false;

    const bool bEmptyHanded = C->GetEquippedWeapon() == 0;
    const bool bAwayForMove = UpdateBareHanded();
    // With no fight on she does not carry it at all. She still owns it and still has it equipped -
    // this is only what her hand looks like, so the fight that starts next hands it straight back.
    // A cutscene and the story lock clear InCombat as well, and burning the hammer away in front of
    // the camera is the one thing that must not happen. So only the quiet that follows a fight is
    // animated, and the game taking control of her still snaps, same as every other cause.
    const auto* Presentation = GetOwner() ? GetOwner()->FindComponentByClass<UVTGPlayerPresentationComponent>() : nullptr;
    const bool bCalm = !VTGDissolve::Flag(GetOwner(), VTGDissolve::CutsceneFlag) &&
                       !(Presentation && Presentation->IsStoryCombatLocked());
    bool bAwayForPeace = AwayForPeace();
    // The fight ended on her last swing: InCombat drops in the frame the last enemy dies, but the
    // swing that killed it is still playing - and the encounter-clear slow motion stretches it to
    // seconds. Keep the hammer in her hand until the move (and its chain) is over and time is back
    // to normal, then burn it. Only for a calm end of a fight; a cutscene still snaps at once.
    if (bAwayForPeace && !bPeaceful && bCalm)
    {
        const UWorld* World = GetWorld();
        const UVTGEncounterClearSubsystem* Clear = World ? World->GetSubsystem<UVTGEncounterClearSubsystem>() : nullptr;
        if (C->GetCurrentMontage() || !C->GetChainInputs().IsEmpty() || (Clear && Clear->IsPlaying()))
            bAwayForPeace = false;
    }
    const bool bPeaceChanged = bAwayForPeace != bPeaceful;
    bPeaceful = bAwayForPeace;

    // Where it belongs. Peace puts it on her back so that owning it stays visible, but only while
    // the game is still hers: a cutscene and the story lock get the empty silhouette they always
    // got, because those shots were framed without a hammer in them.
    const bool bWantBack = bAwayForPeace && bCalm && !BackBone.IsNone() && !bEmptyHanded;
    const bool bMoving = bWantBack != bHolstered;

    // The pose's question, and deliberately not "can it be seen": a kick burns it out of her hand
    // for a moment, and her stance must not flicker out of the fight with it.
    bInHand = !bEmptyHanded && !bAwayForPeace;

    // The switch only waits for a weapon that is actually on screen to burn away. Asked from this
    // frame's facts rather than from Dissolve, which on the first frame is still the frame before's.
    C->WeaponSwitchDelay = !bEmptyHanded && !bAwayForPeace && !bAwayForMove ? HideSeconds : 0.f;

    // Gone outright, or on its way between her hand and her back - either way nothing is drawn, and
    // the move itself happens in the frame it reaches 1, where no one can see it jump.
    const bool bGone = bEmptyHanded || bAwayForMove || bHoldingForSwitch || (bAwayForPeace && !bWantBack);
    const float Want = (bGone || bMoving) ? 1.f : 0.f;
    // Animated for a kick, for the player's own press, and for walking out of a fight. Having no
    // weapon at all is never animated: that is the story lock, a load, a level reset and a pickup,
    // and they all simply are the way they are. This is the whole of rule 3.
    const bool bWantAnimate = bAwayForMove || bHoldingForSwitch || bSwitchAnimates || (bPeaceChanged && bCalm);

    if (!FMath::IsNearlyEqual(Want, Target))
    {
        Target = Want;
        bAnimate = bWantAnimate;
        if (bDebugLog)
            UE_LOG(LogTemp, Display,
                   TEXT("VTGDissolve -> %.0f (%s) empty=%d move=%d switch=%d peace=%d calm=%d back=%d held=%d"),
                   Target, bAnimate ? TEXT("burn") : TEXT("snap"), bEmptyHanded, bAwayForMove, bHoldingForSwitch,
                   bAwayForPeace, bCalm, bWantBack, bHolstered);
    }

    const float Seconds = bAnimate ? (Target > Dissolve ? HideSeconds : ShowSeconds) : 0.f;
    Dissolve = Seconds > 0.f ? FMath::FInterpConstantTo(Dissolve, Target, Delta, 1.f / Seconds) : Target;
    Push();

    if (FMath::IsNearlyEqual(Dissolve, Target))
    {
        // Fully burnt out is the only moment the weapon can change place without being seen to fly
        // there. Next tick finds it where it belongs, wants it back, and burns it in on the spot.
        if (bMoving && Dissolve >= 1.f)
            Place(bWantBack);
        bAnimate = false;
        // The player's switch is paid for once it has settled; the next arrival from anywhere else
        // is somebody else's and snaps.
        if (!bHoldingForSwitch)
            bSwitchAnimates = false;
    }
}
