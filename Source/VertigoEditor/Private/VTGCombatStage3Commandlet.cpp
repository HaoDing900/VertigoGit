#include "VTGCombatStage3Commandlet.h"
#include "VTGCombatRegression.h"
#include "Combat/VTGCombatPresentation.h"
#include "Combat/VTGCombatStatics.h"
#include "Combat/VTGStateCue.h"
#include "Engine/DataTable.h"
#include "NiagaraSystem.h"
#include "Components/PointLightComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SceneComponent.h"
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
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/SavePackage.h"

namespace VTGCombatStage3
{
const TCHAR* PlayerBlueprint = TEXT("/Game/ThirdPerson/Blueprints/BP_Player_Sa");
const TCHAR* CueTablePath = TEXT("/Game/Characters/DT_CombatStateCues");
const FName LungeTrailRow(TEXT("AttackLungeTrail"));
/**
 * The lunge's row exists and is wired, but carries NO effect.
 *
 * It used to borrow the perfect dodge's trail. Every swing lunges, so every swing left the dodge's
 * streak behind, and the one mark the player has to recognise instantly stopped meaning anything.
 * The swing already draws itself: each attack montage has its own "5 Trail" bar on the striking hand.
 * The row stays wired so bringing a streak back is one field - point it at a trail of its OWN.
 */
const TCHAR* DodgeTrailPath = TEXT("/Game/VFX/SlashTrail_SoftTofu/Niagara/NS_Trail_PerfectDodge.NS_Trail_PerfectDodge");
/** First seed only: a little past the push itself, so a streak someone adds covers the whole lunge. */
constexpr float LungeTrailSeconds = .2f;

void Backup(UObject* Object)
{
    const FString File = FPackageName::LongPackageNameToFilename(Object->GetOutermost()->GetName(),
                                                                FPackageName::GetAssetPackageExtension());
    const FString To = FPaths::ProjectDir() / TEXT("Scripts/CombatStage3/Backup") / FPaths::GetCleanFilename(File);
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
    UDataTable* Cues = LoadObject<UDataTable>(nullptr, CueTablePath);
    check(Cues);
    if (bApply)
    {
        // The row: seeded once, then it belongs to whoever tunes it.
        if (!Cues->FindRowUnchecked(LungeTrailRow))
        {
            Backup(Cues);
            FVTGStateCueRow Row;
            Row.bFollow = true;
            Row.Seconds = LungeTrailSeconds;
            Cues->AddRow(LungeTrailRow, Row);
            Cues->MarkPackageDirty();
            Save(Cues);
            UE_LOG(LogTemp, Display, TEXT("STAGE3 cue row %s added, no effect"), *LungeTrailRow.ToString());
        }
        // Converge the one value this pass got wrong before: the dodge's streak on every swing.
        // Only that exact asset - a trail someone chose for the lunge itself is left alone.
        else if (auto* Row = Cues->FindRow<FVTGStateCueRow>(LungeTrailRow, TEXT("stage3"), false);
                 Row && Row->Effect.ToString() == DodgeTrailPath)
        {
            Backup(Cues);
            Cues->Modify();
            Row->Effect.Reset();
            Cues->MarkPackageDirty();
            Save(Cues);
            UE_LOG(LogTemp, Display, TEXT("STAGE3 cue row %s: dropped the perfect dodge's trail"),
                   *LungeTrailRow.ToString());
        }
        if (!Component->LungeTrail.DataTable)
        {
            Backup(Blueprint);
            Component->Modify();
            Component->LungeTrail.DataTable = Cues;
            Component->LungeTrail.RowName = LungeTrailRow;
            FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
            FCompilerResultsLog Results;
            FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
            UE_LOG(LogTemp, Display, TEXT("STAGE3 player compile errors=%d warnings=%d"), Results.NumErrors,
                   Results.NumWarnings);
            if (Results.NumErrors || Blueprint->Status == BS_Error)
                return 20;
            Save(Blueprint);
        }
    }
    const FVTGStateCueRow* Row = Component->LungeTrail.DataTable
                                     ? Component->LungeTrail.DataTable->FindRow<FVTGStateCueRow>(Component->LungeTrail.RowName, TEXT("stage3"), false)
                                     : nullptr;
    UE_LOG(LogTemp, Display, TEXT("STAGE3 knobs lungeTrail=%s effect=%s for %.2fs | light %.0fcd r%.0f for %.2fs"),
           *Component->LungeTrail.RowName.ToString(),
           !Row ? TEXT("(no row)") : Row->Effect.IsNull() ? TEXT("(none - the swing's own 5 Trail bar draws it)")
                                                          : *Row->Effect.ToString(),
           Row ? Row->Seconds : 0.f,
           Component->HitLightIntensity, Component->HitLightRadius, Component->HitLightSeconds);
    return Row ? 0 : 21;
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
        UWorld::CreateWorld(EWorldType::Game, false, TEXT("CombatStage3Test"), nullptr, true, ERHIFeatureLevel::Num, &Init);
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
        UE_LOG(LogTemp, Display, TEXT("STAGE3 TEST %s: %s"), OK ? TEXT("PASS") : TEXT("FAIL"), What);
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
    auto Ghosts = [&]
    {
        int32 Visible = 0;
        for (UActorComponent* Found : Player->GetComponents())
            if (auto* Ghost = Cast<UPoseableMeshComponent>(Found); Ghost && Ghost->IsVisible())
                ++Visible;
        return Visible;
    };
    auto Lights = [&]
    {
        int32 Visible = 0;
        for (UActorComponent* Found : Player->GetComponents())
            if (auto* Light = Cast<UPointLightComponent>(Found); Light && Light->IsVisible())
                ++Visible;
        return Visible;
    };

    // A lunge plays its cue row, lays no pose copies - and never the perfect dodge's streak. The row's
    // effect is whatever the designer put there (today: nothing), so only the borrowing is pinned here.
    TArray<FName> Played;
    const FDelegateHandle Listen = UVTGStateCues::OnPlayed.AddLambda([&](AActor* On, FName Row, FVector)
    {
        if (On == Player)
            Played.Add(Row);
    });
    Component->StartAttackLunge(nullptr);
    Tick(Component->LungeDuration * 2.f, 6);
    UVTGStateCues::OnPlayed.Remove(Listen);
    Expect(!Component->LungeTrail.RowName.IsNone() && Played.Contains(Component->LungeTrail.RowName),
           TEXT("a lunge plays its trail cue"));
    Expect(Ghosts() == 0, TEXT("and lays no pose copies"));
    const FVTGStateCueRow* LungeRow =
        Component->LungeTrail.DataTable
            ? Component->LungeTrail.DataTable->FindRow<FVTGStateCueRow>(Component->LungeTrail.RowName, TEXT("stage3"), false)
            : nullptr;
    Expect(LungeRow && LungeRow->Effect.ToString() != DodgeTrailPath,
           TEXT("and never the perfect dodge's streak - that mark belongs to the dodge alone"));

    Component->FlashHitLight(Player->GetActorLocation() + FVector(100.f, 0.f, 35.f), 1.f);
    Expect(Lights() == 1, TEXT("a landed hit throws a light"));
    Tick(Component->HitLightSeconds * 1.5f, 6);
    Expect(Lights() == 0, TEXT("which fades out on its own"));

    // The whole hit path, as the attack graph calls it: hit stop, camera, light, delegate.
    auto* Target = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Spawn);
    auto* Root = NewObject<USceneComponent>(Target);
    Target->SetRootComponent(Root);
    Root->RegisterComponent();
    Target->SetActorLocation(Player->GetActorLocation() + FVector(150.f, 0.f, 0.f));
    UVTGCombatStatics::PlayMeleeHitFeedback(Player, {Target}, .1f, nullptr, 0.f);
    Expect(Lights() == 1, TEXT("PlayMeleeHitFeedback lights the impact without any Blueprint change"));

    UE_LOG(LogTemp, Display, TEXT("STAGE3 TEST failures=%d"), Fail);
    GEngine->DestroyWorldContext(World);
    World->DestroyWorld(false);
    return Fail ? 30 : 0;
}
} // namespace VTGCombatStage3

UVTGCombatStage3Commandlet::UVTGCombatStage3Commandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UVTGCombatStage3Commandlet::Main(const FString& Params)
{
    using namespace VTGCombatStage3;
    const bool bApply = FParse::Param(*Params, TEXT("Apply"));
    if (!FParse::Param(*Params, TEXT("Tests")))
        if (const int32 Bad = Player(bApply))
            return Bad;
    return Tests();
}
