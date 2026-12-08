#include "VTGCombatStage2Commandlet.h"
#include "VTGCombatRegression.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Camera/CameraComponent.h"
#include "Combat/VTGCombatPresentation.h"
#include "Combat/VTGCombatStatics.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Blueprint.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "HAL/FileManager.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "MaterialDomain.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionFresnel.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/SavePackage.h"

namespace VTGCombatStage2
{
const TCHAR* PlayerBlueprint = TEXT("/Game/ThirdPerson/Blueprints/BP_Player_Sa");
const TCHAR* OverlayPackage = TEXT("/Game/VFX/Combat/M_VTG_PerfectDodgeOverlay");
const TCHAR* OverlayName = TEXT("M_VTG_PerfectDodgeOverlay");

void Backup(UObject* Object)
{
    const FString File = FPackageName::LongPackageNameToFilename(Object->GetOutermost()->GetName(),
                                                                FPackageName::GetAssetPackageExtension());
    const FString To = FPaths::ProjectDir() / TEXT("Scripts/CombatStage2/Backup") / FPaths::GetCleanFilename(File);
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(To), true);
    if (IFileManager::Get().FileExists(*File) && !IFileManager::Get().FileExists(*To))
        check(IFileManager::Get().Copy(*To, *File) == COPY_OK);
}
void Save(UObject* Object)
{
    UPackage* Package = Object->GetOutermost();
    Package->FullyLoad();
    ResetLoaders(Package);
    Package->MarkPackageDirty();
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    Args.SaveFlags = SAVE_NoError;
    check(UPackage::SavePackage(Package, Object,
                                *FPackageName::LongPackageNameToFilename(Package->GetName(),
                                                                        FPackageName::GetAssetPackageExtension()),
                                Args));
}
template <typename T> T* Expression(UMaterial* Material, int32 X, int32 Y)
{
    return CastChecked<T>(UMaterialEditingLibrary::CreateMaterialExpression(Material, T::StaticClass(), X, Y));
}

/**
 * A placeholder, and deliberately a dull one: an additive cyan rim so the reward is visible in the
 * Combat Lab today. The art that replaces it only has to be dropped on the component's slot.
 */
UMaterial* BuildOverlay()
{
    auto* Existing = LoadObject<UMaterial>(nullptr, OverlayPackage);
    UMaterial* Material = Existing;
    if (!Material)
    {
        UPackage* Package = CreatePackage(OverlayPackage);
        Material = NewObject<UMaterial>(Package, FName(OverlayName), RF_Public | RF_Standalone);
        FAssetRegistryModule::AssetCreated(Material);
    }
    else
    {
        Backup(Material);
    }
    UMaterialEditingLibrary::DeleteAllMaterialExpressions(Material);
    Material->MaterialDomain = MD_Surface;
    Material->SetShadingModel(MSM_Unlit);
    Material->BlendMode = BLEND_Additive;
    Material->TwoSided = false;
    // An overlay is drawn over a skinned mesh; without these usages it silently renders as default.
    bool bRecompile = false;
    Material->SetMaterialUsage(bRecompile, MATUSAGE_SkeletalMesh);
    Material->SetMaterialUsage(bRecompile, MATUSAGE_MorphTargets);

    auto* Colour = Expression<UMaterialExpressionConstant3Vector>(Material, -600, -120);
    Colour->Constant = FLinearColor(.25f, .85f, 1.f);
    auto* Gain = Expression<UMaterialExpressionConstant>(Material, -600, 40);
    Gain->R = 4.f;
    auto* Rim = Expression<UMaterialExpressionFresnel>(Material, -600, 180);
    Rim->Exponent = 3.f;
    Rim->BaseReflectFraction = .08f;
    auto* Tinted = Expression<UMaterialExpressionMultiply>(Material, -360, -40);
    Tinted->A.Connect(0, Colour);
    Tinted->B.Connect(0, Gain);
    auto* Edge = Expression<UMaterialExpressionMultiply>(Material, -180, 40);
    Edge->A.Connect(0, Tinted);
    Edge->B.Connect(0, Rim);
    check(UMaterialEditingLibrary::ConnectMaterialProperty(Edge, TEXT(""), MP_EmissiveColor));

    UMaterialEditingLibrary::RecompileMaterial(Material);
    // Without this the saved package keeps the previous generation's cached expression data.
    Material->UpdateCachedExpressionData();
    Material->PostEditChange();
    Save(Material);
    UE_LOG(LogTemp, Display, TEXT("STAGE2 overlay material %s expressions=%d skeletalUsage=%d"),
           *Material->GetPathName(), Material->GetExpressions().Num(),
           Material->GetUsageByFlag(MATUSAGE_SkeletalMesh));
    return Material;
}

UVTGPlayerPresentationComponent* Template(UBlueprint* Blueprint)
{
    if (Blueprint->SimpleConstructionScript)
        for (USCS_Node* Node : Blueprint->SimpleConstructionScript->GetAllNodes())
            if (auto* Found = Cast<UVTGPlayerPresentationComponent>(Node->ComponentTemplate))
                return Found;
    return nullptr;
}

int32 Player(bool bApply)
{
    auto* Blueprint = LoadObject<UBlueprint>(nullptr, PlayerBlueprint);
    check(Blueprint);
    UVTGPlayerPresentationComponent* Component = Template(Blueprint);
    checkf(Component, TEXT("no VTGPlayerPresentation component on the player"));
    if (bApply)
    {
        UMaterial* Overlay = BuildOverlay();
        // Only into an empty slot: the real overlay (MI_Dodge_Hologram, -run=VTGPerfectDodge -ApplyLook) replaced this placeholder.
        if (!Component->PerfectDodgeOverlay)
        {
            Backup(Blueprint);
            Component->Modify();
            Component->PerfectDodgeOverlay = Overlay;
            FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
            FCompilerResultsLog Results;
            FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
            UE_LOG(LogTemp, Display, TEXT("STAGE2 player compile errors=%d warnings=%d"), Results.NumErrors,
                   Results.NumWarnings);
            if (Results.NumErrors || Blueprint->Status == BS_Error)
                return 20;
            Save(Blueprint);
        }
    }
    UE_LOG(LogTemp, Display,
           TEXT("STAGE2 knobs overlay=%s for %.2fs | punch %.1fdeg over %.2fs | dash blur %.2f over %.2fs armPull=%.0f"),
           *GetNameSafe(Component->PerfectDodgeOverlay), Component->PerfectDodgeOverlaySeconds, Component->HitPunchFOV,
           Component->HitPunchSeconds, Component->DashMotionBlur, Component->DashMotionBlurSeconds,
           Component->DashArmPull);
    check(Component->PerfectDodgeOverlay);
    return 0;
}

int32 Tests()
{
    TGuardValue<bool> Scripts(GAllowActorScriptExecutionInEditor, true);
    auto Init = UWorld::InitializationValues()
                    .AllowAudioPlayback(false)
                    .CreatePhysicsScene(true)
                    .CreateNavigation(false)
                    .CreateAISystem(false)
                    .ShouldSimulatePhysics(false)
                    .SetTransactional(false);
    auto* World =
        UWorld::CreateWorld(EWorldType::Game, false, TEXT("CombatStage2Test"), nullptr, true, ERHIFeatureLevel::Num, &Init);
    auto& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
    Context.SetCurrentWorld(World);
    auto* GI = NewObject<UGameInstance>();
    World->SetGameInstance(GI);
    Context.OwningGameInstance = GI;
    check(World->SetGameMode(FURL(nullptr, TEXT("/Engine/Maps/Entry?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute)));
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Class = LoadClass<ACharacter>(nullptr, TEXT("/Game/ThirdPerson/Blueprints/BP_Player_Sa.BP_Player_Sa_C"));
    check(Class);
    auto* Player = World->SpawnActor<ACharacter>(Class, FTransform::Identity, Spawn);
    check(Player);
    auto* Component = Player->FindComponentByClass<UVTGPlayerPresentationComponent>();
    check(Component);
    int32 Fail = 0;
    auto Expect = [&](bool OK, const TCHAR* What)
    {
        Fail += !OK;
        UE_LOG(LogTemp, Display, TEXT("STAGE2 TEST %s: %s"), OK ? TEXT("PASS") : TEXT("FAIL"), What);
    };
    auto Tick = [&](float Seconds, int32 Steps)
    {
        for (int32 Step = 0; Step < Steps; ++Step)
        {
            ++GFrameCounter;
            World->TimeSeconds += Seconds / Steps;
            FVTGCombatStage1Regression::Tick(Component, Seconds / Steps);
            World->GetTimerManager().Tick(Seconds / Steps);
        }
    };
    // The player carries several cameras; the one under test is whichever the component drives.
    UCameraComponent* Camera = FVTGCombatStage1Regression::Camera(Component);
    check(Camera);

    const float BaseFOV = Camera->FieldOfView;
    Component->PlayCameraPunch(1.f);
    Tick(Component->HitPunchSeconds * .5f, 2);
    Expect(Camera->FieldOfView < BaseFOV - 1.f, TEXT("the frame dents inward on a landed hit"));
    Tick(Component->HitPunchSeconds, 4);
    Expect(FMath::IsNearlyEqual(Camera->FieldOfView, BaseFOV, .01f), TEXT("and the camera is handed back as found"));

    const bool bBlurBefore = Camera->PostProcessSettings.bOverride_MotionBlurAmount != 0;
    Component->BeginMotionStreak();
    Expect(Camera->PostProcessSettings.bOverride_MotionBlurAmount &&
               FMath::IsNearlyEqual(Camera->PostProcessSettings.MotionBlurAmount, Component->DashMotionBlur),
           TEXT("a dash holds the motion blur up"));
    Tick(Component->DashMotionBlurSeconds * 1.5f, 4);
    Expect((Camera->PostProcessSettings.bOverride_MotionBlurAmount != 0) == bBlurBefore,
           TEXT("and puts the post process override back"));

    TArray<USkeletalMeshComponent*> Meshes;
    Player->GetComponents(Meshes);
    Expect(Meshes.Num() > 0, TEXT("the player has skeletal meshes to light up"));
    Component->SetDodgeInvincible(true);
    Expect(Component->TryPerfectDodge(), TEXT("perfect dodge pays out"));
    const bool bLit = Meshes.ContainsByPredicate([&](USkeletalMeshComponent* Mesh)
                                                 { return Mesh->GetOverlayMaterial() == Component->PerfectDodgeOverlay; });
    Expect(bLit && Component->PerfectDodgeOverlay != nullptr, TEXT("the emissive overlay goes on the player"));
    Tick(Component->PerfectDodgeOverlaySeconds * 2.f, 4);
    const bool bCleared = !Meshes.ContainsByPredicate([](USkeletalMeshComponent* Mesh)
                                                      { return Mesh->GetOverlayMaterial() != nullptr; });
    Expect(bCleared, TEXT("and comes off again"));

    UE_LOG(LogTemp, Display, TEXT("STAGE2 TEST failures=%d"), Fail);
    GEngine->DestroyWorldContext(World);
    World->DestroyWorld(false);
    return Fail ? 30 : 0;
}
} // namespace VTGCombatStage2

UVTGCombatStage2Commandlet::UVTGCombatStage2Commandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UVTGCombatStage2Commandlet::Main(const FString& Params)
{
    using namespace VTGCombatStage2;
    const bool bApply = FParse::Param(*Params, TEXT("Apply"));
    if (!FParse::Param(*Params, TEXT("Tests")))
        if (const int32 Bad = Player(bApply))
            return Bad;
    return Tests();
}
