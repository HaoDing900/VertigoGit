#include "VTGSmallLeechCommandlet.h"

#include "Animation/AnimSequenceBase.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "Combat/VTGCombatStatics.h"
#include "Combat/VTGEncounter.h"
#include "Combat/VTGLeechColony.h"
#include "Combat/VTGLeechWall.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Sound/SoundBase.h"
#include "Combat/VTGSmallLeech.h"
#include "Combat/VTGSpawnEmerge.h"
#include "Combat/VTGStateCue.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/DecalComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/DamageEvents.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkinnedAssetCommon.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Interfaces/ITargetPlatformManagerModule.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "LODUtilities.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "NiagaraSystem.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace VTGSmallLeechSetup
{
const TCHAR* Folder = TEXT("/Game/Characters/Monster/AbyssLeech");
const TCHAR* MeshPath = TEXT("/Game/Characters/Monster/AbyssLeech/AbyssLeech");
const TCHAR* BigPath = TEXT("/Game/Characters/Monster/AbyssLeech/BP_Enm_AbyssLeech");
const TCHAR* SmallPath = TEXT("/Game/Characters/Monster/AbyssLeech/BP_SmallLeech");
const TCHAR* AnimFolder = TEXT("/Game/Characters/Monster/AbyssLeech/Animation/");
const TCHAR* TablePath = TEXT("/Game/Characters/DT_HitEffects");
const TCHAR* BloodFolder = TEXT("/Game/Resource/VFX/BloodPack/Hit/Niagara");
const TCHAR* BloodSource = TEXT("/Game/Resource/VFX/BloodPack/Hit/Niagara/NS_BulletHit_Cyan_Med1");
const TCHAR* BloodSmall = TEXT("/Game/Resource/VFX/BloodPack/Hit/Niagara/NS_BulletHit_Cyan_Small");
const FName MidRow(TEXT("Blood.Cyan.Mid"));
const FName SmallRow(TEXT("Blood.Cyan.Small"));
/** The two emitters the small blood leaves out: the big see-through smoke puff and the drips. */
const FName DroppedEmitters[] = {TEXT("Smoke"), TEXT("Drip")};
const FName ColonyNode(TEXT("LeechColony"));
const TCHAR* WallPath = TEXT("/Game/Characters/Monster/AbyssLeech/BP_LeechWall");
const TCHAR* PoofPath = TEXT("/Game/Resource/VFX/BloodPack/Hit/Niagara/NS_LeechWall_Poof");
const TCHAR* BasePath = TEXT("/Game/Characters/Monster/AbyssLeech/BaseGooSmall_AbyssLeech");
const TCHAR* PuddlePath = TEXT("/Game/Resource/VFX/BloodPack/_Commons/Materials/Decals/MI_Decal_SpawnGool2.MI_Decal_SpawnGool2");

int32 Failures = 0;
void Say(const FString& Line) { UE_LOG(LogTemp, Display, TEXT("SMALLLEECH %s"), *Line); }
void Expect(bool Condition, const TCHAR* What)
{
    UE_LOG(LogTemp, Display, TEXT("SMALLLEECH TEST %s: %s"), Condition ? TEXT("PASS") : TEXT("FAIL"), What);
    Failures += Condition ? 0 : 1;
}

FString FileOf(const UPackage* Package)
{
    return FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
}

void Backup(const UPackage* Package)
{
    const FString File = FileOf(Package);
    const FString Copy = FPaths::ProjectDir() / TEXT("Scripts/SmallLeech/Backup") / FPaths::GetCleanFilename(File);
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Copy), true);
    if (IFileManager::Get().FileExists(*File) && !IFileManager::Get().FileExists(*Copy))
        IFileManager::Get().Copy(*Copy, *File);
}

bool Save(UObject* Asset)
{
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    Args.SaveFlags = SAVE_NoError;
    UPackage* Package = Asset->GetOutermost();
    Package->MarkPackageDirty();
    const bool bOk = UPackage::SavePackage(Package, Asset, *FileOf(Package), Args);
    Say(FString::Printf(TEXT("%s %s"), bOk ? TEXT("saved") : TEXT("SAVE FAILED"), *Package->GetName()));
    return bOk;
}

UAnimSequenceBase* Anim(const TCHAR* Name)
{
    return LoadObject<UAnimSequenceBase>(nullptr, *(FString(AnimFolder) + Name));
}

/** 1. The cheap blood. Copy of the big leech's, minus two emitters. */
UNiagaraSystem* Blood(bool bWrite)
{
    if (auto* Existing = LoadObject<UNiagaraSystem>(nullptr, BloodSmall))
        return Existing;
    if (!bWrite)
    {
        Say(TEXT("NS_BulletHit_Cyan_Small not made yet"));
        return nullptr;
    }
    auto* Source = LoadObject<UNiagaraSystem>(nullptr, BloodSource);
    if (!Source)
    {
        Say(TEXT("source blood NS_BulletHit_Cyan_Med1 missing"));
        return nullptr;
    }
    IAssetTools& Assets = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
    auto* Made = Cast<UNiagaraSystem>(Assets.DuplicateAsset(TEXT("NS_BulletHit_Cyan_Small"), BloodFolder, Source));
    if (!Made)
        return nullptr;
    for (FNiagaraEmitterHandle& Handle : Made->GetEmitterHandles())
        for (const FName& Drop : DroppedEmitters)
            if (Handle.GetName() == Drop)
                Handle.SetIsEnabled(false, *Made, false);
    Made->RequestCompile(false);
    Made->WaitForCompilationComplete();
    return Save(Made) ? Made : nullptr;
}

/** The wall's puff: the same blood effect with only its dark cyan smoke left - one sprite. */
UNiagaraSystem* Poof(bool bWrite)
{
    if (auto* Existing = LoadObject<UNiagaraSystem>(nullptr, PoofPath))
        return Existing;
    auto* Source = bWrite ? LoadObject<UNiagaraSystem>(nullptr, BloodSource) : nullptr;
    if (!Source)
    {
        Say(TEXT("NS_LeechWall_Poof not made yet"));
        return nullptr;
    }
    IAssetTools& Assets = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
    auto* Made = Cast<UNiagaraSystem>(Assets.DuplicateAsset(TEXT("NS_LeechWall_Poof"), BloodFolder, Source));
    if (!Made)
        return nullptr;
    for (FNiagaraEmitterHandle& Handle : Made->GetEmitterHandles())
        if (Handle.GetName() != FName(TEXT("Smoke")))
            Handle.SetIsEnabled(false, *Made, false);
    Made->RequestCompile(false);
    Made->WaitForCompilationComplete();
    return Save(Made) ? Made : nullptr;
}

/** BP_LeechWall: fills only what is empty. */
bool Wall(UBlueprint* Small, UNiagaraSystem* Puff, bool bWrite)
{
    auto* Blueprint = LoadObject<UBlueprint>(nullptr, WallPath);
    if (!Blueprint && (!bWrite || !Small))
    {
        Say(TEXT("BP_LeechWall not made yet"));
        return true;
    }
    bool bDirty = false;
    if (!Blueprint)
    {
        UPackage* Package = CreatePackage(WallPath);
        Blueprint = Cast<UBlueprint>(FKismetEditorUtilities::CreateBlueprint(AVTGLeechWall::StaticClass(), Package, TEXT("BP_LeechWall"),
                                                                            BPTYPE_Normal, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass()));
        if (!Blueprint)
            return false;
        FAssetRegistryModule::AssetCreated(Blueprint);
        FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipSave);
        bDirty = true;
    }
    auto* Default = Blueprint->GeneratedClass->GetDefaultObject<AVTGLeechWall>();
    if (bWrite && !Default->SmallLeechClass && Small)
        Default->SmallLeechClass = Small->GeneratedClass.Get(), bDirty = true;
    if (bWrite && !Default->PoofEffect && Puff)
        Default->PoofEffect = Puff, bDirty = true;
    if (bWrite && Default->CloseSound.RowName.IsNone())
    {
        Default->CloseSound.DataTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/Characters/DT_SpawnSounds"));
        Default->CloseSound.RowName = TEXT("SeaMonsterGoon"); // the row the leech's own emerge uses
        bDirty = true;
    }
    if (bWrite && !Default->PuddleDecal)
        Default->PuddleDecal = LoadObject<UMaterialInterface>(nullptr, PuddlePath), bDirty = true;
    Say(FString::Printf(TEXT("BP_LeechWall: puddle %s r=%.0f from x%.2f, hold %.2fs, shrink %.2fs"), *GetNameSafe(Default->PuddleDecal),
                        Default->PuddleRadius, Default->PuddleStartScale, Default->PuddleHoldSeconds, Default->PuddleShrinkSeconds));
    if (bDirty)
    {
        Default->MarkPackageDirty();
        if (!Save(Blueprint))
            return false;
    }
    Say(FString::Printf(TEXT("BP_LeechWall: %s every %.0fcm, size %.2f-%.2f, rise %.2fs (+%.2f), close sound %s, poof %s x%.1f (+%.2f)"),
                        *GetNameSafe(Default->SmallLeechClass), Default->Spacing, Default->MinScale, Default->MaxScale, Default->RiseSeconds,
                        Default->RiseStagger, *Default->CloseSound.RowName.ToString(), *GetNameSafe(Default->PoofEffect), Default->PoofScale,
                        Default->PoofStagger));
    return true;
}

/** 2. The table row: the cheap blood at half size. */
bool Row(UNiagaraSystem* Effect, bool bWrite)
{
    auto* Table = LoadObject<UDataTable>(nullptr, TablePath);
    if (!Table)
        return false;
    if (const auto* Existing = Table->FindRow<FVTGHitEffectRow>(SmallRow, TEXT(""), false))
    {
        Say(FString::Printf(TEXT("row %s: %s x%.2f"), *SmallRow.ToString(), *Existing->Effect.ToSoftObjectPath().GetAssetName(), Existing->EffectScale));
        return true;
    }
    if (!bWrite || !Effect)
    {
        Say(TEXT("row Blood.Cyan.Small not made yet"));
        return true;
    }
    const auto* Mid = Table->FindRow<FVTGHitEffectRow>(MidRow, TEXT(""), false);
    FVTGHitEffectRow Small = Mid ? *Mid : FVTGHitEffectRow();
    Small.Effect = Effect;
    Small.EffectScale = .5f;
    Backup(Table->GetOutermost());
    Table->AddRow(SmallRow, Small);
    return Save(Table);
}

/** 3. Cheaper LODs on the shared mesh (the big leech gets them too). Only when it has none. */
bool Lods(bool bWrite)
{
    auto* Mesh = LoadObject<USkeletalMesh>(nullptr, MeshPath);
    if (!Mesh)
        return false;
    if (Mesh->GetLODNum() > 1 || !bWrite)
    {
        for (int32 i = 0; i < Mesh->GetLODNum(); ++i)
            if (const FSkeletalMeshLODInfo* Info = Mesh->GetLODInfo(i))
                Say(FString::Printf(TEXT("mesh LOD%d: %.0f%% triangles, from screen size %.2f"), i,
                                    i ? Info->ReductionSettings.NumOfTrianglesPercentage * 100.f : 100.f, Info->ScreenSize.Default));
        return true;
    }
    Backup(Mesh->GetOutermost());
    const ITargetPlatform* Platform = GetTargetPlatformManagerRef().GetRunningTargetPlatform();
    // First pass makes the two LOD entries; then they get our numbers and are rebuilt from them.
    FLODUtilities::RegenerateLOD(Mesh, Platform, 3, false, false);
    const float Share[] = {1.f, .5f, .25f};
    const float Screen[] = {1.f, .3f, .15f};
    for (int32 i = 1; i < 3; ++i)
        if (FSkeletalMeshLODInfo* Info = Mesh->GetLODInfo(i))
        {
            Info->ReductionSettings.TerminationCriterion = SMTC_NumOfTriangles;
            Info->ReductionSettings.NumOfTrianglesPercentage = Share[i];
            Info->ScreenSize = Screen[i];
            Info->bHasBeenSimplified = true;
        }
    FLODUtilities::RegenerateLOD(Mesh, Platform, 3, false, false);
    Mesh->PostEditChange();
    return Save(Mesh);
}

/** 4. BP_SmallLeech: fills only what is empty. */
UBlueprint* SmallBlueprint(bool bWrite)
{
    auto* Blueprint = LoadObject<UBlueprint>(nullptr, SmallPath);
    if (!Blueprint && !bWrite)
    {
        Say(TEXT("BP_SmallLeech not made yet"));
        return nullptr;
    }
    bool bDirty = false;
    if (!Blueprint)
    {
        UPackage* Package = CreatePackage(SmallPath);
        Blueprint = Cast<UBlueprint>(FKismetEditorUtilities::CreateBlueprint(AVTGSmallLeech::StaticClass(), Package, TEXT("BP_SmallLeech"),
                                                                            BPTYPE_Normal, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass()));
        if (!Blueprint)
            return nullptr;
        FAssetRegistryModule::AssetCreated(Blueprint);
        FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipSave);
        bDirty = true;
    }
    auto* Default = Blueprint->GeneratedClass->GetDefaultObject<AVTGSmallLeech>();
    auto Fill = [&](TObjectPtr<UAnimSequenceBase>& Slot, const TCHAR* Name)
    {
        if (!Slot && bWrite)
        {
            Slot = Anim(Name);
            bDirty |= Slot != nullptr;
        }
    };
    Fill(Default->IdleAnim, TEXT("ANM_AbyssLeech_idle"));
    Fill(Default->HitFront, TEXT("Hit/ANM_AbyssLeech_Hit_Fwd"));
    Fill(Default->HitBack, TEXT("Hit/ANM_AbyssLeech_Hit_Bwd"));
    Fill(Default->HitLeft, TEXT("Hit/ANM_AbyssLeech_Hit_L"));
    Fill(Default->HitRight, TEXT("Hit/ANM_AbyssLeech_Hit_R"));
    Fill(Default->DeathAnim, TEXT("Hit/ANM_AbyssLeech_YieldNRecover"));
    if (bWrite && Default->Mesh && !Default->Mesh->GetSkeletalMeshAsset())
    {
        Default->Mesh->SetSkeletalMeshAsset(LoadObject<USkeletalMesh>(nullptr, MeshPath));
        bDirty = true;
    }
    if (bWrite && Default->Base && !Default->Base->GetStaticMesh())
    {
        Default->Base->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, BasePath));
        bDirty |= Default->Base->GetStaticMesh() != nullptr;
    }
    if (bWrite && Default->HitEffect.RowName.IsNone())
    {
        Default->HitEffect.DataTable = LoadObject<UDataTable>(nullptr, TablePath);
        Default->HitEffect.RowName = SmallRow;
        bDirty = true;
    }
    if (bDirty)
    {
        Default->MarkPackageDirty();
        if (!Save(Blueprint))
            return nullptr;
    }
    Say(FString::Printf(TEXT("BP_SmallLeech: base %s at %.1fcm"), *GetNameSafe(Default->Base ? Default->Base->GetStaticMesh() : nullptr), Default->BaseOffsetZ));
    Say(FString::Printf(TEXT("BP_SmallLeech: mesh %s, idle %s, hits %s/%s/%s/%s, death %s ragdoll at %.2fs from '%s', blood row %s"),
                        *GetNameSafe(Default->Mesh ? Default->Mesh->GetSkeletalMeshAsset() : nullptr), *GetNameSafe(Default->IdleAnim),
                        *GetNameSafe(Default->HitFront), *GetNameSafe(Default->HitBack), *GetNameSafe(Default->HitLeft),
                        *GetNameSafe(Default->HitRight), *GetNameSafe(Default->DeathAnim), Default->RagdollAt,
                        *Default->RagdollFromBone.ToString(), *Default->HitEffect.RowName.ToString()));
    return Blueprint;
}

/** 5. The colony on the big leech (the crust leech inherits it). */
bool Colony(UBlueprint* Small, bool bWrite)
{
    auto* Big = LoadObject<UBlueprint>(nullptr, BigPath);
    if (!Big || !Big->SimpleConstructionScript)
        return false;
    for (USCS_Node* Node : Big->SimpleConstructionScript->GetAllNodes())
        if (const auto* Existing = Node ? Cast<UVTGLeechColonyComponent>(Node->ComponentTemplate) : nullptr)
        {
            Say(FString::Printf(TEXT("BP_Enm_AbyssLeech: colony of %d-%d, %.0f-%.0fcm out, gap %.0f, arc %.0f, size %.2f-%.2f, class %s"),
                                Existing->MinCount, Existing->MaxCount, Existing->MinDistance, Existing->MaxDistance, Existing->MinSpacing,
                                Existing->ArcDegrees, Existing->MinScale, Existing->MaxScale, *GetNameSafe(Existing->SmallLeechClass)));
            return true;
        }
    if (!bWrite || !Small)
    {
        Say(TEXT("BP_Enm_AbyssLeech: no colony yet"));
        return true;
    }
    Backup(Big->GetOutermost());
    Big->Modify();
    USCS_Node* Node = Big->SimpleConstructionScript->CreateNode(UVTGLeechColonyComponent::StaticClass(), ColonyNode);
    CastChecked<UVTGLeechColonyComponent>(Node->ComponentTemplate)->SmallLeechClass = Small->GeneratedClass.Get();
    Big->SimpleConstructionScript->AddNode(Node);
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Big);
    FKismetEditorUtilities::CompileBlueprint(Big, EBlueprintCompileOptions::SkipSave);
    if (Big->Status == BS_Error)
        return false;
    return Save(Big);
}

void Step(UWorld* World, float Seconds)
{
    for (float T = 0.f; T < Seconds; T += .05f)
    {
        ++GFrameCounter;
        World->Tick(LEVELTICK_All, .05f);
    }
}

UAnimSequenceBase* Playing(const AVTGSmallLeech* Leech)
{
    UAnimSingleNodeInstance* Node = Leech && Leech->Mesh ? Leech->Mesh->GetSingleNodeInstance() : nullptr;
    return Node ? Cast<UAnimSequenceBase>(Node->GetCurrentAsset()) : nullptr;
}

int32 Tests()
{
    auto* Small = LoadObject<UBlueprint>(nullptr, SmallPath);
    if (!Small)
    {
        Say(TEXT("run -Apply first"));
        return 1;
    }
    UClass* SmallClass = Small->GeneratedClass;
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("VTGSmallLeechTest"), CreatePackage(TEXT("/Temp/SmallLeech/World")));
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    World->InitializeActorsForPlay(FURL());
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

    // A floor: one big flat box, top at z=0.
    auto* FloorActor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Spawn);
    auto* Floor = NewObject<UBoxComponent>(FloorActor, TEXT("Floor"));
    Floor->SetBoxExtent(FVector(2000.f, 2000.f, 10.f));
    Floor->SetCollisionObjectType(ECC_WorldStatic);
    Floor->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Floor->SetCollisionResponseToAllChannels(ECR_Block);
    FloorActor->SetRootComponent(Floor);
    Floor->RegisterComponent();
    FloorActor->SetActorLocation(FVector(0, 0, -10.f));

    // A stand-in big leech: a capsule standing on the floor, carrying the colony.
    auto* BigLeech = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(FVector(0, 0, 100.f)), Spawn);
    auto* Capsule = NewObject<UCapsuleComponent>(BigLeech, TEXT("Capsule"));
    Capsule->InitCapsuleSize(40.f, 100.f);
    Capsule->SetCollisionObjectType(ECC_Pawn);
    BigLeech->SetRootComponent(Capsule);
    Capsule->RegisterComponent();
    BigLeech->SetActorLocation(FVector(0, 0, 100.f));
    auto* Colony = NewObject<UVTGLeechColonyComponent>(BigLeech, TEXT("LeechColony"));
    Colony->SmallLeechClass = SmallClass;
    Colony->RegisterComponent();

    const TArray<FVTGColonySpot> A = Colony->ComputeLayout(), B = Colony->ComputeLayout();
    bool bSame = A.Num() == B.Num();
    for (int32 i = 0; bSame && i < A.Num(); ++i)
        bSame = A[i].Location.Equals(B[i].Location) && A[i].Yaw == B[i].Yaw && A[i].Scale == B[i].Scale;
    Expect(bSame && A.Num() >= Colony->MinCount && A.Num() <= Colony->MaxCount, TEXT("same layout every time, with a count in range"));
    bool bShape = true;
    for (int32 i = 0; i < A.Num(); ++i)
    {
        const float D = FVector::Dist2D(A[i].Location, BigLeech->GetActorLocation());
        bShape &= D >= Colony->MinDistance - 1.f && D <= Colony->MaxDistance + 1.f;
        bShape &= A[i].Scale >= Colony->MinScale && A[i].Scale <= Colony->MaxScale;
        bShape &= FMath::IsNearlyZero(A[i].Location.Z, 1.f);
        for (int32 j = i + 1; j < A.Num(); ++j)
            bShape &= FVector::Dist2D(A[i].Location, A[j].Location) >= Colony->MinSpacing - 1.f;
    }
    Expect(bShape, TEXT("each on the floor, within the ring, 40-60% size, and not crowding another"));

    Colony->Seed = 12345;
    const TArray<FVTGColonySpot> C = Colony->ComputeLayout();
    Expect(C.Num() != A.Num() || !C[0].Location.Equals(A[0].Location), TEXT("a different Seed gives a different layout"));

    Colony->ArcDegrees = 90.f;
    Colony->ArcDirection = 0.f;
    bool bInArc = true;
    for (const FVTGColonySpot& S : Colony->ComputeLayout())
        bInArc &= FMath::Abs(FRotator::NormalizeAxis((S.Location - BigLeech->GetActorLocation()).Rotation().Yaw)) <= 45.f + 1.f;
    Expect(bInArc, TEXT("a 90 degree arc keeps them all in front"));
    Colony->ArcDegrees = 360.f;
    Colony->Seed = 0;

    BigLeech->SetActorLocation(FVector(0, 0, 5000.f));
    Expect(Colony->ComputeLayout().IsEmpty(), TEXT("no floor under the ring: no small leeches floating in the air"));
    BigLeech->SetActorLocation(FVector(0, 0, 100.f));

    Colony->Grow();
    const TArray<AVTGSmallLeech*> Leeches = Colony->GetSmallLeeches();
    Expect(Leeches.Num() == A.Num() && Leeches.Num() > 0, TEXT("growing spawns one small leech per spot"));
    if (Leeches.IsEmpty())
        return 1;
    AVTGSmallLeech* One = Leeches[0];
    Expect(UVTGCombatStatics::CanReceiveDamage(One) && !UVTGCombatStatics::CanBeLockedOn(One), TEXT("hittable, never locked on to"));
    Expect(UVTGCombatStatics::FindMeleeTargets(World, One->GetActorLocation(), 200.f, {BigLeech}).Contains(One), TEXT("her melee query finds it"));
    Expect(Playing(One) == One->IdleAnim && One->IdleAnim, TEXT("it idles"));
    Expect(One->GetActorScale3D().X >= .4f && One->GetActorScale3D().X <= .6f && One->Mesh->CastShadow == false,
           TEXT("spawned at its spot's size, with no shadow"));

    bool bBaseYaws = false, bBaseOk = true;
    for (AVTGSmallLeech* L : Leeches)
    {
        bBaseOk &= L->Base && L->Base->GetStaticMesh() && L->Base->GetCollisionEnabled() == ECollisionEnabled::NoCollision && !L->Base->CastShadow;
        bBaseYaws |= !FMath::IsNearlyEqual(L->Base->GetRelativeRotation().Yaw, Leeches[0]->Base->GetRelativeRotation().Yaw, 1.f);
    }
    Expect(bBaseOk, TEXT("each stands on its goo base, which has no collision and no shadow"));
    Expect(bBaseYaws, TEXT("and the bases are turned to different angles"));
    Expect(FMath::IsNearlyEqual(One->Base->GetComponentLocation().Z, One->GetActorLocation().Z - One->Body->GetScaledCapsuleHalfHeight(), 6.f),
           TEXT("the base sits on the floor"));

    auto* Hitter = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(One->GetActorLocation() + One->GetActorForwardVector() * 150.f), Spawn);
    Hitter->SetRootComponent(NewObject<USceneComponent>(Hitter, TEXT("Root")));
    Hitter->GetRootComponent()->RegisterComponent();
    Hitter->SetActorLocation(One->GetActorLocation() + One->GetActorForwardVector() * 150.f);
    One->TakeDamage(10.f, FDamageEvent(), nullptr, Hitter);
    Expect(Playing(One) == One->HitFront, TEXT("hit from in front plays the front hit"));
    Hitter->SetActorLocation(One->GetActorLocation() - One->GetActorForwardVector() * 150.f);
    One->TakeDamage(10.f, FDamageEvent(), nullptr, Hitter);
    Expect(Playing(One) == One->HitBack, TEXT("hit from behind plays the back hit"));
    Step(World, One->HitBack->GetPlayLength() + .2f);
    Expect(Playing(One) == One->IdleAnim, TEXT("then goes back to its idle"));
    One->TakeDamage(10.f, FDamageEvent(), nullptr, BigLeech);
    Expect(Playing(One) == One->IdleAnim, TEXT("its own big leech's attack does not make it flinch"));

    BigLeech->SetActorHiddenInGame(true);
    Colony->Poll();
    Expect(One->IsHidden() && !One->GetActorEnableCollision(), TEXT("a hidden big leech (an encounter seed) hides its colony"));
    BigLeech->SetActorHiddenInGame(false);
    Colony->Poll();
    Expect(!One->IsHidden() && One->GetActorEnableCollision(), TEXT("and shows it again when it wakes"));

    Colony->KillColony();
    bool bAllDying = true;
    for (AVTGSmallLeech* L : Leeches)
        bAllDying &= L->IsDying() && !L->CanBeDamaged() && L->Body->GetCollisionEnabled() == ECollisionEnabled::NoCollision;
    Expect(bAllDying, TEXT("killing the colony: every one dies, stops being hittable, stops blocking"));
    Expect(!UVTGCombatStatics::FindMeleeTargets(World, One->GetActorLocation(), 300.f, {BigLeech}).Contains(One),
           TEXT("and no longer keeps her in a fight"));
    Step(World, Colony->DeathStagger + One->RagdollAt + .3f);
    bool bLimp = true;
    for (AVTGSmallLeech* L : Leeches)
        bLimp &= L->Mesh->IsSimulatingPhysics(L->RagdollFromBone);
    Expect(bLimp, TEXT("after the death animation's first 1.8s, each goes limp from Body up"));

    // ---- The wall ----
    auto* WallBP = LoadObject<UBlueprint>(nullptr, WallPath);
    if (!WallBP)
    {
        Say(TEXT("BP_LeechWall missing - run -Apply"));
        return 1;
    }
    auto* Foe = World->SpawnActor<ACharacter>(ACharacter::StaticClass(), FTransform(FVector(0, 1500.f, 100.f)), Spawn);
    auto* Fight = World->SpawnActor<AVTGEncounter>(AVTGEncounter::StaticClass(), FTransform(FVector(0, 1500.f, 100.f)), Spawn);
    Fight->Enemies.Add(Foe);
    auto* Player = World->SpawnActor<ACharacter>(ACharacter::StaticClass(), FTransform(FVector(1500.f, -1500.f, 100.f)), Spawn);
    auto* Controller = World->SpawnActor<APlayerController>();
    Controller->Possess(Player);

    auto* LeechWall = World->SpawnActor<AVTGLeechWall>(WallBP->GeneratedClass, FTransform(FVector(0, 1000.f, 200.f)), Spawn);
    LeechWall->Encounter = Fight;
    LeechWall->DispatchBeginPlay();
    Fight->Evaluate();
    const TArray<AVTGSmallLeech*> Wallers = LeechWall->GetSmallLeeches();
    Expect(Wallers.Num() == 6, TEXT("a 4m wall at 70cm spacing gets 6 leeches"));
    bool bHiddenAll = true;
    for (AVTGSmallLeech* L : Wallers)
        bHiddenAll &= L->IsHidden() && !L->GetActorEnableCollision() && !L->CanBeDamaged() && L->GetActorLocation().Z < 0.f;
    Expect(bHiddenAll && LeechWall->Blocker->GetCollisionEnabled() == ECollisionEnabled::NoCollision,
           TEXT("before the fight: wall open, leeches hidden under the floor, not hittable"));
    LeechWall->Poll();
    Expect(!LeechWall->IsClosed(), TEXT("she is outside the arena: it stays open"));

    Player->SetActorLocation(LeechWall->Trigger->GetComponentLocation());
    LeechWall->Poll();
    Expect(LeechWall->IsClosed() && LeechWall->Blocker->GetCollisionEnabled() != ECollisionEnabled::NoCollision,
           TEXT("she walks into the arena: the wall is solid at once"));
    Expect(!UVTGCombatStatics::FindMeleeTargets(World, LeechWall->GetActorLocation(), 300.f, {}).Contains(LeechWall),
           TEXT("the wall itself is never something she swings at"));
    UDecalComponent* WallPuddle = LeechWall->GetPuddle();
    Expect(WallPuddle && FVector::Dist2D(WallPuddle->GetComponentLocation(), LeechWall->GetActorLocation()) <= LeechWall->Blocker->GetScaledBoxExtent().X &&
               FMath::IsNearlyZero(WallPuddle->GetComponentLocation().Z, 1.f),
           TEXT("one goo puddle appears on the floor, among the leeches"));
    Step(World, LeechWall->RiseStagger + LeechWall->RiseSeconds + LeechWall->PuddleHoldSeconds + LeechWall->PuddleShrinkSeconds + .2f);
    Expect(!LeechWall->GetPuddle(), TEXT("and is gone once they are up"));
    bool bUp = true;
    for (AVTGSmallLeech* L : Wallers)
        bUp &= !L->IsHidden() && L->GetActorEnableCollision() && L->CanBeDamaged() && L->GetActorLocation().Z > 0.f;
    Expect(bUp && !LeechWall->IsActorTickEnabled(), TEXT("the leeches come up, can be hit, and the wall stops ticking"));
    Expect(UVTGCombatStatics::FindMeleeTargets(World, Wallers[0]->GetActorLocation(), 200.f, {}).Contains(Wallers[0]) &&
               !UVTGCombatStatics::CanBeLockedOn(Wallers[0]),
           TEXT("a wall leech can be hit, never locked on to"));

    Foe->Destroy();
    Fight->Evaluate();
    Expect(Fight->IsCleared() && !LeechWall->IsClosed() && LeechWall->Blocker->GetCollisionEnabled() == ECollisionEnabled::NoCollision,
           TEXT("fight won: the way is open at once"));
    Step(World, LeechWall->PoofStagger + .2f);
    bool bGone = true;
    for (AVTGSmallLeech* L : Wallers)
        bGone &= !IsValid(L);
    Expect(bGone, TEXT("and every leech has gone up in smoke"));

    // A seed fight: its enemy waits hidden until woken.
    auto* Sleeper = World->SpawnActor<ACharacter>(ACharacter::StaticClass(), FTransform(FVector(0, 3500.f, 100.f)), Spawn);
    auto* Seed = World->SpawnActorDeferred<AVTGEncounter>(AVTGEncounter::StaticClass(), FTransform(FVector(0, 3500.f, 100.f)), nullptr, nullptr,
                                                         ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    Seed->Enemies.Add(Sleeper);
    Seed->bStartHidden = true;
    Seed->FinishSpawning(FTransform(FVector(0, 3500.f, 100.f)));
    auto MakeSeedWall = [&](bool bWait)
    {
        auto* W = World->SpawnActor<AVTGLeechWall>(WallBP->GeneratedClass, FTransform(FVector(0, 3000.f, 200.f)), Spawn);
        W->Encounter = Seed;
        W->bWaitForHiddenEnemies = bWait;
        W->DispatchBeginPlay();
        return W;
    };
    Expect(!Seed->IsAwake(), TEXT("(setup) the seed fight starts asleep"));
    AVTGLeechWall* Waiting = MakeSeedWall(true);
    Player->SetActorLocation(Waiting->Trigger->GetComponentLocation());
    Waiting->Poll();
    Expect(!Waiting->IsClosed(), TEXT("waiting wall: she is in the arena but the enemies are still hidden, so it stays open"));
    AVTGLeechWall* Eager = MakeSeedWall(false);
    Eager->Poll();
    Expect(Eager->IsClosed(), TEXT("with the switch off it closes at once, hidden enemies or not"));
    Seed->WakeEnemies();
    Waiting->Poll();
    Expect(Waiting->IsClosed(), TEXT("waiting wall: the enemies come out, the wall comes up with them"));

    auto* Late = World->SpawnActor<AVTGLeechWall>(WallBP->GeneratedClass, FTransform(FVector(0, 1000.f, 200.f)), Spawn);
    Late->Encounter = Fight;
    Late->DispatchBeginPlay();
    Late->Poll();
    Late->Close();
    Expect(!Late->IsClosed(), TEXT("a wall whose fight is already won (a reload) never closes"));

    // One goo sound when the wall and a leech come out together.
    const FDataTableRowHandle WallSound = WallBP->GeneratedClass->GetDefaultObject<AVTGLeechWall>()->CloseSound;
    Expect(WallSound.RowName == FName(TEXT("SeaMonsterGoon")), TEXT("the wall's sound is the leech emerge's own sound row"));
    Step(World, 1.f);
    const bool bEnemyPlays = UVTGSpawnEmergeComponent::PlaySoundClass(World, WallSound, FVector::ZeroVector);
    Step(World, .25f);
    const bool bWallPlays = UVTGSpawnEmergeComponent::PlaySoundClass(World, WallSound, FVector::ZeroVector);
    Expect(bEnemyPlays && !bWallPlays, TEXT("an enemy emerging and the wall closing 0.25s later make one sound, not two"));
    Step(World, 1.f);
    Expect(UVTGSpawnEmergeComponent::PlaySoundClass(World, WallSound, FVector::ZeroVector), TEXT("a wall closing on its own still sounds"));

    Say(FString::Printf(TEXT("%d failure(s)"), Failures));
    return Failures ? 1 : 0;
}
} // namespace VTGSmallLeechSetup

int32 UVTGSmallLeechCommandlet::Main(const FString& Params)
{
    using namespace VTGSmallLeechSetup;
    if (FParse::Param(*Params, TEXT("Test")))
        return Tests();
    const bool bWrite = FParse::Param(*Params, TEXT("Apply"));
    UNiagaraSystem* Effect = Blood(bWrite);
    if (Effect)
        for (const FNiagaraEmitterHandle& Handle : Effect->GetEmitterHandles())
            Say(FString::Printf(TEXT("small blood emitter %s: %s"), *Handle.GetName().ToString(), Handle.GetIsEnabled() ? TEXT("on") : TEXT("off")));
    if (!Row(Effect, bWrite) || !Lods(bWrite))
        return 2;
    UBlueprint* Small = SmallBlueprint(bWrite);
    if (bWrite && !Small)
        return 2;
    UNiagaraSystem* Puff = Poof(bWrite);
    if (Puff)
        for (const FNiagaraEmitterHandle& Handle : Puff->GetEmitterHandles())
            Say(FString::Printf(TEXT("wall poof emitter %s: %s"), *Handle.GetName().ToString(), Handle.GetIsEnabled() ? TEXT("on") : TEXT("off")));
    return Colony(Small, bWrite) && Wall(Small, Puff, bWrite) ? 0 : 2;
}
