#include "Animation/AnimInstance.h"
#include "Combat/VTGCombatComponent.h"
#include "Combat/VTGComboTree.h"
#include "Combat/VTGEncounter.h"
#include "Combat/VTGWeaponDissolve.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Blueprint.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstance.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/UnrealType.h"

extern TArray<FString> VTGWeaponDissolveTrouble(UMaterial* Material);

/** Reaches the dissolve component's private state; declared a friend on the component. */
struct FVTGWeaponDissolveRegression
{
    static TArray<TObjectPtr<UMaterialInstanceDynamic>>& Slots(UVTGWeaponDissolveComponent& C) { return C.Slots; }
    static float Dissolve(const UVTGWeaponDissolveComponent& C) { return C.Dissolve; }
};

/**
 * What the weapon dissolve has to keep true.
 *
 * Deliberately NOT asserted: how long a burn takes, how wide or how bright its edge is. Those are the
 * user's to tune, and a test that pins them turns every taste decision into a build failure. What is
 * asserted is the structure under them - the parameter names that let a weapon keep its own look, the
 * fact that a weapon nobody is burning is solid, and the one rule that decides when a burn animates.
 */
bool VTGVerifyWeaponDissolve()
{
    int32 Failures = 0;
    auto Expect = [&Failures](bool bOK, const TCHAR* Text) {
        UE_LOG(LogTemp, Display, TEXT("DISSOLVE TEST %s: %s"), bOK ? TEXT("PASS") : TEXT("FAIL"), Text);
        Failures += bOK ? 0 : 1;
    };

    auto* Material = LoadObject<UMaterial>(nullptr, TEXT("/Game/VFX/M_Weapon_Dissolve1"));
    if (!Material)
    {
        UE_LOG(LogTemp, Error, TEXT("DISSOLVE TEST no material - run -Apply first"));
        return false;
    }
    Expect(Material->BlendMode == BLEND_Masked, TEXT("the weapon is rendered through a masked material"));

    // The one failure that looks like nothing: a sampler whose declared type does not match its
    // texture stops the material translating, and a material that does not translate is drawn as flat
    // engine grey with every parameter on it dead - no error, no warning, just a grey hammer that
    // never dissolves. This is the assertion that was missing the first time round.
    const TArray<FString> Problems = VTGWeaponDissolveTrouble(Material);
    for (const FString& Problem : Problems)
        UE_LOG(LogTemp, Display, TEXT("DISSOLVE      %s"), *Problem);
    Expect(Problems.IsEmpty(), TEXT("and that material actually renders - no sampler or shader error in it"));

    // The dissolve instance lives on the weapon for good, so "nobody is burning it" has to be the
    // ordinary weapon: parameter at 0, and the burn's own maths then puts the glow at zero too.
    float Default = -1.f;
    Material->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Dissolve")), Default);
    Expect(Default == 0.f, TEXT("its default is a solid weapon, so it can simply stay on the mesh"));

    // The contract: a weapon's own material instance is copied into this material by parameter NAME,
    // so every texture the hammer overrides has to be a name this material declares. Rename one on
    // either side and the hammer dissolves as a blank grey shape - this is the test that catches it.
    auto* Hammer = LoadObject<UMaterialInstance>(nullptr, TEXT("/Game/Weapon/Hammer/M_Hammer_Orange"));
    if (Hammer)
    {
        TArray<FString> Missing;
        for (const FTextureParameterValue& Value : Hammer->TextureParameterValues)
        {
            UTexture* Found = nullptr;
            if (!Material->GetTextureParameterValue(FHashedMaterialParameterInfo(Value.ParameterInfo.Name), Found))
                Missing.Add(Value.ParameterInfo.Name.ToString());
        }
        for (const FString& Name : Missing)
            UE_LOG(LogTemp, Display, TEXT("DISSOLVE      the hammer overrides '%s' and the dissolve material has no such parameter"), *Name);
        Expect(Missing.IsEmpty() && Hammer->TextureParameterValues.Num() > 0,
               TEXT("every texture the hammer's material overrides has a parameter of the same name here"));
    }

    // The kick rule is not a list of moves: it asks whether the montage playing also belongs to the
    // unarmed tree. That only works because the hammer's R moves ARE the fist tree's kick montages.
    auto* Unarmed = LoadObject<UVTGComboTree>(nullptr, TEXT("/Game/Characters/Sa/Anm/Combat/DA_ComboTree_Unarmed"));
    auto* HammerTree = LoadObject<UVTGComboTree>(nullptr, TEXT("/Game/Characters/Sa/Anm/Sa_Hammer/DA_ComboTree_Hammer"));
    if (Unarmed && HammerTree)
    {
        bool bKicksShared = true, bSwingsOwn = true;
        for (const FVTGComboMove& Move : HammerTree->Moves)
        {
            if (!Move.Montage)
                continue;
            const bool bShared = Unarmed->Contains(Move.Montage);
            if (Move.Input == EVTGAttackInput::Right)
                bKicksShared &= bShared;
            else
                bSwingsOwn &= !bShared;
        }
        Expect(bKicksShared, TEXT("every hammer R move plays a montage the unarmed tree owns - so a kick reads as bare-handed"));
        Expect(bSwingsOwn, TEXT("no hammer swing does - so swinging it never puts the hammer away"));
    }

    // On a real spawned player: the slots get wrapped, the hammer keeps its textures, and a weapon
    // that arrives without the player asking for it lands in a single frame.
    TGuardValue<bool> Script(GAllowActorScriptExecutionInEditor, true);
    auto Values = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("WeaponDissolveTest"), nullptr, true, ERHIFeatureLevel::Num, &Values);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    auto* Blueprint = LoadObject<UBlueprint>(nullptr, TEXT("/Game/ThirdPerson/Blueprints/BP_Player_Sa"));
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    ACharacter* Sa = Blueprint ? World->SpawnActor<ACharacter>(Blueprint->GeneratedClass, FTransform::Identity, Spawn) : nullptr;
    auto* Dissolve = Sa ? Sa->FindComponentByClass<UVTGWeaponDissolveComponent>() : nullptr;
    auto* Combat = Sa ? Sa->FindComponentByClass<UVTGCombatComponent>() : nullptr;
    if (!Dissolve || !Combat)
    {
        Expect(false, TEXT("the player carries a weapon dissolve component next to her combat component"));
        return Failures == 0;
    }
    Sa->GetMesh()->SetAnimInstanceClass(UAnimInstance::StaticClass());
    Sa->GetMesh()->InitAnim(true);
    Expect(Dissolve->DissolveMaterial == Material, TEXT("and it is pointed at the dissolve material"));

    auto Flag = [&](const TCHAR* Name, bool Value) {
        if (auto* Property = FindFProperty<FBoolProperty>(Sa->GetClass(), Name))
            Property->SetPropertyValue_InContainer(Sa, Value);
    };
    for (const TCHAR* Name : {TEXT("InCombat"), TEXT("CanAttack?"), TEXT("CanPunch?")})
        Flag(Name, true);
    for (const TCHAR* Name : {TEXT("StoryMode?"), TEXT("HasWeaponInHand"), TEXT("IsDead?")})
        Flag(Name, false);
    if (auto* Health = FindFProperty<FIntProperty>(Sa->GetClass(), TEXT("Health")))
        Health->SetPropertyValue_InContainer(Sa, 100);

    // Put the hammer in her hand the way everything except the switch button does: straight in, with
    // no warning. One tick has to land it solid - this IS the cutscene and the load.
    UVTGCombatComponent::EquipWeapon(Sa, 1);
    Combat->GrantWeapon(1);
    Dissolve->TickComponent(.016f, LEVELTICK_All, nullptr);
    Expect(Combat->GetEquippedWeapon() == 1, TEXT("the hammer is in her hand"));
    Expect(FVTGWeaponDissolveRegression::Dissolve(*Dissolve) == 0.f,
           TEXT("a weapon that arrives unannounced is solid in one frame - no burn in front of a cutscene"));

    TArray<TObjectPtr<UMaterialInstanceDynamic>>& Slots = FVTGWeaponDissolveRegression::Slots(*Dissolve);
    UMeshComponent* Mesh = nullptr;
    for (UMeshComponent* Candidate : TInlineComponentArray<UMeshComponent*>(Sa))
        if (Candidate && Candidate->GetFName() == Dissolve->WeaponMeshComponent)
            Mesh = Candidate;
    Expect(Mesh != nullptr, TEXT("her weapon mesh component is where the component looks for it"));
    if (Mesh && Mesh->GetNumMaterials() > 0)
    {
        Expect(Slots.Num() == Mesh->GetNumMaterials() && Slots[0] && Slots[0]->Parent == Material,
               TEXT("every slot of the hammer renders through a dissolve instance of its own"));
        UTexture* Mine = nullptr;
        UTexture* Theirs = nullptr;
        if (Slots.Num() > 0 && Slots[0] && Hammer)
        {
            Slots[0]->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("BaseColor")), Mine);
            Hammer->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("BaseColor")), Theirs);
        }
        Expect(Mine != nullptr && Mine == Theirs, TEXT("and carries the hammer's own texture, so it still looks like the hammer"));
    }
    else
        UE_LOG(LogTemp, Display, TEXT("DISSOLVE      no mesh in her hand to wrap - the level's hammer is not set yet"));

    // Now the one thing that does animate: the player's own press. The switch announces itself first
    // and waits, and the component is what asks it to wait.
    Expect(Combat->WeaponSwitchDelay > 0.f, TEXT("holding a weapon, the switch button is asked to wait for the burn"));
    const EVTGActionResult Pressed = Combat->RequestWeaponCycle();
    Expect(Combat->IsWeaponSwitchPending() && Pressed != EVTGActionResult::Rejected,
           TEXT("pressing it announces the next weapon instead of equipping it at once"));
    Dissolve->TickComponent(.016f, LEVELTICK_All, nullptr);
    const float Burning = FVTGWeaponDissolveRegression::Dissolve(*Dissolve);
    Expect(Burning > 0.f && Burning < 1.f, TEXT("and the hammer starts burning away rather than vanishing"));
    Expect(Dissolve->IsAnimating(), TEXT("the player's own press is the one change that is animated"));
    // The weapon on its way out must not get one more swing in, and the next swing belongs to the
    // weapon arriving. (The dodge is let through the same gate on purpose, but there is nothing to
    // assert about it here: a dodge in this world is refused by the Blueprint's own DodgeSystem long
    // before the gate has an opinion, so a check would pass for the wrong reason.)
    Expect(Combat->RequestAction(EVTGCombatAction::AttackLeft) == EVTGActionResult::Rejected,
           TEXT("she cannot attack with a weapon that is burning out of her hand"));

    // Anything that takes the move away abandons the switch, so she keeps what she had rather than
    // being handed a weapon mid-cutscene - and the hammer she kept must not stay burnt out.
    Combat->Interrupt(false);
    Expect(!Combat->IsWeaponSwitchPending(), TEXT("an interrupt abandons the announced switch"));
    for (int32 Frame = 0; Frame < 60; ++Frame)
        Dissolve->TickComponent(.016f, LEVELTICK_All, nullptr);
    Expect(FVTGWeaponDissolveRegression::Dissolve(*Dissolve) == 0.f && Combat->GetEquippedWeapon() == 1,
           TEXT("she keeps the hammer she had and it comes back solid"));

    auto Settle = [&] {
        for (int32 Frame = 0; Frame < 60; ++Frame)
            Dissolve->TickComponent(.016f, LEVELTICK_All, nullptr);
    };

    // The third thing that animates: walking out of a fight. She is not disarmed by it - the weapon
    // stays equipped and hers, and it does not leave the frame either: it goes on her back, because
    // a weapon nobody can see reads as a weapon she lost.
    const FName Hand = Mesh ? Mesh->GetAttachSocketName() : NAME_None;
    Expect(Dissolve->IsWeaponInHand() && !Dissolve->IsHolstered(),
           TEXT("in a fight the hammer is in her hand, which is what her stance is held on"));
    // The last kill of an encounter drops InCombat while the clear slow motion is still running (and
    // the killing swing with it). The hammer waits for time to come back, then burns.
    if (auto* Clear = World->GetSubsystem<UVTGEncounterClearSubsystem>())
    {
        FVTGEncounterClearRow Slow;
        Slow.HoldSeconds = 1.f;
        Expect(Clear->Play(Slow, FVector::ZeroVector), TEXT("an encounter clear can play in this world"));
        Flag(TEXT("InCombat"), false);
        Settle();
        Expect(Dissolve->IsWeaponInHand() && FVTGWeaponDissolveRegression::Dissolve(*Dissolve) == 0.f,
               TEXT("while the clear slow motion runs, the fight being over does not take the hammer yet"));
        Clear->Stop();
        Flag(TEXT("InCombat"), true);
        Settle();
    }
    else
        Expect(false, TEXT("the world has an encounter clear subsystem"));

    Flag(TEXT("InCombat"), false);
    Dissolve->TickComponent(.016f, LEVELTICK_All, nullptr);
    Expect(Dissolve->IsAnimating() && FVTGWeaponDissolveRegression::Dissolve(*Dissolve) > 0.f,
           TEXT("with no fight on she stops carrying it, and that burns rather than blinks"));
    Expect(!Dissolve->IsWeaponInHand(),
           TEXT("and her stance lets go in the same frame - an empty hammer stance was the bug"));
    Settle();
    Expect(FVTGWeaponDissolveRegression::Dissolve(*Dissolve) == 0.f && Dissolve->IsHolstered() &&
               Combat->GetEquippedWeapon() == 1,
           TEXT("it comes back solid on her back, still equipped - not holding it is not losing it"));
    if (Mesh)
        Expect(Mesh->GetAttachSocketName() == Dissolve->BackBone,
               TEXT("hanging from the back bone rather than her hand"));

    Flag(TEXT("InCombat"), true);
    Dissolve->TickComponent(.016f, LEVELTICK_All, nullptr);
    Expect(Dissolve->IsAnimating() && FVTGWeaponDissolveRegression::Dissolve(*Dissolve) > 0.f,
           TEXT("the next fight burns it off her back"));
    Settle();
    Expect(FVTGWeaponDissolveRegression::Dissolve(*Dissolve) == 0.f && !Dissolve->IsHolstered() &&
               Dissolve->IsWeaponInHand(),
           TEXT("and back into the hand it came from, solid, with her stance back"));
    if (Mesh)
        Expect(Mesh->GetAttachSocketName() == Hand,
               TEXT("exactly where the Blueprint had put it, not merely somewhere on that hand"));

    // A cutscene clears InCombat too. That one is the whole reason the burn is the exception: it has
    // to take the weapon away without anybody watching it go - and without hanging a hammer on her
    // back in a shot that was framed without one.
    Flag(TEXT("InCombat"), false);
    Flag(TEXT("IsInCineCutscene_LockInput(NotWorkForMont)"), true);
    Dissolve->TickComponent(.016f, LEVELTICK_All, nullptr);
    Expect(FVTGWeaponDissolveRegression::Dissolve(*Dissolve) == 1.f && !Dissolve->IsAnimating() &&
               !Dissolve->IsHolstered(),
           TEXT("a cutscene takes it away entirely, in one frame - nothing burns in front of the camera"));

    // Dying is not peace. Whatever was in her hand falls with her, as it always did.
    Flag(TEXT("IsInCineCutscene_LockInput(NotWorkForMont)"), false);
    Flag(TEXT("InCombat"), true);
    Settle();
    Flag(TEXT("IsDead?"), true);
    Flag(TEXT("InCombat"), false);
    Settle();
    Expect(FVTGWeaponDissolveRegression::Dissolve(*Dissolve) == 0.f && !Dissolve->IsHolstered(),
           TEXT("death leaves the weapon in her hand rather than popping it onto her back as she falls"));

    // The back can be turned off, and then this is what it was before her back existed: gone.
    Flag(TEXT("IsDead?"), false);
    Flag(TEXT("InCombat"), true);
    Settle();
    const FName Back = Dissolve->BackBone;
    Dissolve->BackBone = NAME_None;
    Flag(TEXT("InCombat"), false);
    Settle();
    Expect(FVTGWeaponDissolveRegression::Dissolve(*Dissolve) == 1.f && !Dissolve->IsHolstered(),
           TEXT("with no back bone set, peace simply burns it away and she looks empty-handed"));
    Dissolve->BackBone = Back;
    Flag(TEXT("InCombat"), true);
    Settle();

    UE_LOG(LogTemp, Display, TEXT("DISSOLVE TEST failures=%d"), Failures);
    return Failures == 0;
}
