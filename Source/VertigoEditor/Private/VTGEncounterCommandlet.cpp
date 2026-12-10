#include "VTGEncounterCommandlet.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Camera/CameraShakeBase.h"
#include "Combat/VTGCombatStatics.h"
#include "Combat/VTGEncounter.h"
#include "Combat/VTGSpawnEmerge.h"
#include "Combat/VTGTrainingDummy.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Components/BoxComponent.h"
#include "FileHelpers.h"
#include "Misc/Paths.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "NiagaraSystem.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace VTGEncounterTest
{
const TCHAR* TablePackage = TEXT("/Game/Characters/DT_EncounterClear");
const TCHAR* ZoomBlur = TEXT("/Game/VFX/Vefects/Easy_Zoom_Blur/VFX/Blur/Particles/NS_Zoom_Blur_01_Always.NS_Zoom_Blur_01_Always");
const TCHAR* Shake = TEXT("/Game/VFX/Vefects/Easy_Zoom_Blur/BP/Shakes/BP_CS_01.BP_CS_01_C");

int32 CreateTable()
{
    if (FPackageName::DoesPackageExist(TablePackage))
    {
        UE_LOG(LogTemp, Display, TEXT("ENCOUNTER table already exists, left alone: %s"), TablePackage);
        return 0;
    }
    if (!LoadObject<UNiagaraSystem>(nullptr, ZoomBlur) || !LoadClass<UCameraShakeBase>(nullptr, Shake))
    {
        UE_LOG(LogTemp, Error, TEXT("ENCOUNTER default zoom blur or camera shake did not load"));
        return 1;
    }
    UPackage* Package = CreatePackage(TablePackage);
    UDataTable* Table = NewObject<UDataTable>(Package, TEXT("DT_EncounterClear"), RF_Public | RF_Standalone);
    Table->RowStruct = FVTGEncounterClearRow::StaticStruct();

    // Ordinary fights: a beat, not a show. No blur, no colour change.
    FVTGEncounterClearRow Light;
    Light.TimeDilation = .25f;
    Light.HoldSeconds = .15f;
    Light.EaseOutSeconds = .15f;
    Light.CameraShake = TSoftClassPtr<UCameraShakeBase>(FSoftObjectPath(Shake));
    Light.CameraShakeScale = .35f;
    Table->AddRow(TEXT("Light"), Light);

    // Bosses and the fights that matter.
    FVTGEncounterClearRow Heavy;
    Heavy.TimeDilation = .05f;
    Heavy.HoldSeconds = .9f;
    Heavy.EaseOutSeconds = .35f;
    Heavy.ZoomBlur = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(ZoomBlur));
    Heavy.ZoomBlurSize = 30.f;
    Heavy.CameraShake = TSoftClassPtr<UCameraShakeBase>(FSoftObjectPath(Shake));
    Heavy.CameraShakeScale = 1.f;
    Heavy.Desaturate = .5f;
    Heavy.Vignette = .6f;
    Heavy.ChromaticAberration = 1.5f;
    Table->AddRow(TEXT("Heavy"), Heavy);

    FAssetRegistryModule::AssetCreated(Table);
    Package->MarkPackageDirty();
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    Args.SaveFlags = SAVE_NoError;
    const FString File = FPackageName::LongPackageNameToFilename(TablePackage, FPackageName::GetAssetPackageExtension());
    if (!UPackage::SavePackage(Package, Table, *File, Args))
    {
        UE_LOG(LogTemp, Error, TEXT("ENCOUNTER could not save %s"), *File);
        return 1;
    }
    UE_LOG(LogTemp, Display, TEXT("ENCOUNTER created %s (Light, Heavy)"), *File);
    return 0;
}

int32 Tests()
{
    auto Init = UWorld::InitializationValues()
                    .AllowAudioPlayback(false)
                    .CreatePhysicsScene(false)
                    .CreateNavigation(false)
                    .CreateAISystem(false)
                    .ShouldSimulatePhysics(false)
                    .SetTransactional(false);
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("EncounterTest"), nullptr, true, ERHIFeatureLevel::Num, &Init);
    FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
    Context.SetCurrentWorld(World);
    UGameInstance* GI = NewObject<UGameInstance>(GEngine);
    World->SetGameInstance(GI);
    Context.OwningGameInstance = GI;
    check(World->SetGameMode(FURL(nullptr, TEXT("/Engine/Maps/Entry?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute)));

    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Player = World->SpawnActor<AVTGEncounterTestPlayer>(FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
    auto* PC = World->SpawnActor<APlayerController>(FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
    PC->Possess(Player);
    if (!UGameplayStatics::GetPlayerController(World, 0))
        World->AddController(PC);
    auto* Clear = World->GetSubsystem<UVTGEncounterClearSubsystem>();
    const UDataTable* Table = LoadObject<UDataTable>(nullptr, TEXT("/Game/Characters/DT_EncounterClear.DT_EncounterClear"));

    int32 Fail = 0;
    auto Expect = [&](bool OK, const TCHAR* What) {
        Fail += !OK;
        UE_LOG(LogTemp, Display, TEXT("ENCOUNTER TEST %s: %s"), OK ? TEXT("PASS") : TEXT("FAIL"), What);
    };
    auto Enemy = [&](FVector At) { return World->SpawnActor<AVTGEncounterTestEnemy>(At, FRotator::ZeroRotator, Spawn); };
    auto Kill = [](AVTGEncounterTestEnemy* E) { E->Life->Health = 0.f; };
    auto Encounter = [&](FName Row) {
        auto* E = World->SpawnActor<AVTGEncounter>(FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
        E->ClearEffect.DataTable = Table;
        E->ClearEffect.RowName = Row;
        return E;
    };
    auto Dilation = [&] { return UGameplayStatics::GetGlobalTimeDilation(World); };
    auto Finish = [&] {
        for (int32 i = 0; i < 400 && Clear->IsPlaying(); ++i)
            Clear->Step(1.f / 60.f);
    };

    Expect(Table && Table->RowStruct == FVTGEncounterClearRow::StaticStruct(), TEXT("DT_EncounterClear exists with the clear row struct"));
    const FVTGEncounterClearRow* Heavy = Table ? Table->FindRow<FVTGEncounterClearRow>(TEXT("Heavy"), TEXT("")) : nullptr;
    Expect(Heavy && Table->FindRow<FVTGEncounterClearRow>(TEXT("Light"), TEXT("")), TEXT("it has Light and Heavy rows"));
    Expect(Heavy && Heavy->ZoomBlur.LoadSynchronous() && Heavy->CameraShake.LoadSynchronous(), TEXT("Heavy's zoom blur and shake load"));
    if (!Heavy)
        return 1;

    // 1. Two enemies: not over until both are dead, then the effect plays and time comes back.
    {
        auto* A = Enemy(FVector(300, 0, 0));
        auto* B = Enemy(FVector(600, 0, 0));
        auto* E = Encounter(TEXT("Heavy"));
        E->Enemies = {A, B};
        auto* L = NewObject<UVTGEncounterTestListener>();
        E->OnCleared.AddDynamic(L, &UVTGEncounterTestListener::HandleCleared);
        E->Evaluate();
        Kill(A);
        E->Evaluate();
        Expect(!E->IsCleared() && E->GetEnemiesLeft() == 1, TEXT("one of two dead is not cleared"));
        Kill(B);
        E->Evaluate();
        Expect(E->IsCleared() && L->Cleared == 1 && L->Last == B, TEXT("the last death clears it and names that enemy"));
        Expect(E->DidPlayEffect() && Clear->IsPlaying(), TEXT("a seen last kill plays the effect"));
        Expect(FMath::IsNearlyEqual(Dilation(), Heavy->TimeDilation, .001f), TEXT("world slows to the row's dilation"));
        Clear->Step(Heavy->HoldSeconds * .5f);
        Expect(FMath::IsNearlyEqual(Dilation(), Heavy->TimeDilation, .001f), TEXT("still held halfway through the hold"));
        Finish();
        Expect(!Clear->IsPlaying() && FMath::IsNearlyEqual(Dilation(), 1.f), TEXT("time is back to 1 when it ends"));
        E->Evaluate();
        Expect(L->Cleared == 1, TEXT("it clears once"));
    }
    // 2. Killed and destroyed on the same frame still counts as a seen kill.
    {
        auto* A = Enemy(FVector(300, 0, 0));
        auto* E = Encounter(TEXT("Light"));
        E->Enemies = {A};
        E->Evaluate();
        A->Destroy();
        E->Evaluate();
        Expect(E->IsCleared() && E->DidPlayEffect(), TEXT("an enemy destroyed as it dies still plays the effect"));
        Finish();
    }
    // 3. Loaded after the fight was won: the enemies are gone before the encounter ever saw them.
    {
        auto* A = Enemy(FVector(300, 0, 0));
        auto* E = Encounter(TEXT("Heavy"));
        E->Enemies = {A};
        A->Destroy();
        E->Evaluate();
        Expect(E->IsCleared() && !E->DidPlayEffect() && !Clear->IsPlaying(), TEXT("a fight already won on load clears silently"));
    }
    // 4. HoldOpen: the spawner still has enemies to send.
    {
        auto* A = Enemy(FVector(300, 0, 0));
        auto* E = Encounter(TEXT("Heavy"));
        E->Enemies = {A};
        E->bHoldOpen = true;
        E->Evaluate();
        auto* B = Enemy(FVector(500, 0, 0));
        E->AddEnemy(B);
        Kill(A);
        E->Evaluate();
        Expect(!E->IsCleared(), TEXT("an added enemy keeps the fight open"));
        Kill(B);
        E->Evaluate();
        Expect(!E->IsCleared(), TEXT("HoldOpen keeps it open with everyone dead"));
        E->SetHoldOpen(false);
        E->Evaluate();
        Expect(E->IsCleared() && !E->DidPlayEffect(), TEXT("releasing HoldOpen afterwards clears without the effect"));
    }
    // 5. A sweep killing two on one frame: the one nearest Sa is "the last".
    {
        auto* Far = Enemy(FVector(900, 0, 0));
        auto* Close = Enemy(FVector(200, 0, 0));
        auto* E = Encounter(TEXT("Light"));
        E->Enemies = {Far, Close};
        auto* L = NewObject<UVTGEncounterTestListener>();
        E->OnCleared.AddDynamic(L, &UVTGEncounterTestListener::HandleCleared);
        E->Evaluate();
        Kill(Far);
        Kill(Close);
        E->Evaluate();
        Expect(L->Last == Close, TEXT("same-frame deaths pick the one nearest the player"));
        Finish();
    }
    // 6. No row picked: OnCleared still fires, nothing plays.
    {
        auto* A = Enemy(FVector(300, 0, 0));
        auto* E = Encounter(NAME_None);
        E->Enemies = {A};
        E->Evaluate();
        Kill(A);
        E->Evaluate();
        Expect(E->IsCleared() && !E->DidPlayEffect() && !Clear->IsPlaying(), TEXT("an empty row clears without an effect"));
    }
    // 7. Sa died on the same hit: no celebration.
    {
        auto* A = Enemy(FVector(300, 0, 0));
        auto* E = Encounter(TEXT("Heavy"));
        E->Enemies = {A};
        E->Evaluate();
        Player->Health = 0;
        Kill(A);
        E->Evaluate();
        Expect(E->IsCleared() && !E->DidPlayEffect(), TEXT("no effect when the player is dead"));
        Player->Health = 100;
    }
    // 8. Gather: enemies in the box only, never the dummy-tagged ones or the player.
    {
        auto* E = Encounter(TEXT("Heavy"));
        auto* In = Enemy(FVector(100, 0, 0));
        auto* Out = Enemy(FVector(5000, 0, 0));
        auto* Tagged = Enemy(FVector(150, 0, 0));
        Tagged->Tags.Add(UVTGCombatStatics::NoLockOnTag);
        E->GatherEnemiesInArea();
        Expect(E->Enemies.Contains(In) && !E->Enemies.Contains(Out) && !E->Enemies.Contains(Tagged) && !E->Enemies.Contains(Player),
               TEXT("gather takes the enemy in the box, not the far one, the no-lock-on one or the player"));
    }
    // 9. A second clear while one is playing does not stack.
    {
        auto Row = [&](FName Name) {
            FDataTableRowHandle Handle;
            Handle.DataTable = Table;
            Handle.RowName = Name;
            return Handle;
        };
        Expect(UVTGEncounterStatics::PlayEncounterClear(World, Row(TEXT("Heavy")), FVector(300, 0, 0)),
               TEXT("PlayEncounterClear plays a row without an encounter"));
        Expect(!UVTGEncounterStatics::PlayEncounterClear(World, Row(TEXT("Light")), FVector(300, 0, 0)),
               TEXT("a second one while playing is refused"));
        Clear->Stop();
        Expect(!Clear->IsPlaying() && FMath::IsNearlyEqual(Dilation(), 1.f), TEXT("Stop gives time back"));
    }
    // 10. Seed: Start Hidden enemies wait out of the fight until the room before is cleared, then come out.
    {
        auto Seeded = [&](TArray<TObjectPtr<AActor>> List, AVTGEncounter* After) {
            auto* E = World->SpawnActorDeferred<AVTGEncounter>(AVTGEncounter::StaticClass(), FTransform::Identity, nullptr, nullptr,
                                                               ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
            E->Enemies = MoveTemp(List);
            E->bStartHidden = true;
            E->WakeAfter = After;
            E->WakeDelay = 0.f;
            E->FinishSpawning(FTransform::Identity);
            // A level runs this for every actor before any BeginPlay; this hand-made world never initializes actors.
            if (!World->AreActorsInitialized())
                E->PostInitializeComponents();
            return E;
        };
        auto Asleep = [](AVTGEncounterTestEnemy* X) {
            const auto* S = X->FindComponentByClass<UVTGSpawnEmergeComponent>();
            return S && S->IsAsleep() && X->IsHidden() && !X->GetActorEnableCollision() && !X->CanBeDamaged() &&
                   X->Life->CombatTrigger == 2 && !UVTGCombatStatics::CanBeLockedOn(X);
        };
        auto Awake = [](AVTGEncounterTestEnemy* X) {
            const auto* S = X->FindComponentByClass<UVTGSpawnEmergeComponent>();
            return S && !S->IsAsleep() && !X->IsHidden() && X->GetActorEnableCollision() && X->CanBeDamaged() &&
                   X->Life->CombatTrigger == 0 && UVTGCombatStatics::CanBeLockedOn(X);
        };
        auto* First = Enemy(FVector(300, 0, 0));
        auto* Room1 = Encounter(TEXT("Light"));
        Room1->Enemies = {First};
        auto* W1 = Enemy(FVector(800, 0, 0));
        auto* W2 = Enemy(FVector(900, 0, 0));
        auto* Room2 = Seeded({W1, W2}, Room1);
        Expect(Asleep(W1) && Asleep(W2) && !Room2->IsAwake(), TEXT("seeded enemies start hidden, untouchable, unlockable, fight held"));
        Room1->Evaluate();
        Room2->Tick(0.f);
        Room2->Evaluate();
        Expect(Asleep(W1) && !Room2->IsCleared() && Room2->GetEnemiesLeft() == 2, TEXT("asleep they still count, and nothing wakes them early"));
        Kill(First);
        Room1->Evaluate();
        Room2->Tick(0.f);
        Room2->Tick(0.f);
        Expect(Room1->IsCleared() && Room1->WasClearedLive() && Awake(W1) && Awake(W2) && Room2->IsAwake(),
               TEXT("the room before cleared: they wake with everything restored"));
        Expect(W1->Life->bFighting && W2->Life->bFighting, TEXT("an After Spawn fighter that woke joins the fight"));
        Finish();
        Kill(W1);
        Kill(W2);
        Room2->Evaluate();
        Expect(Room2->IsCleared(), TEXT("and their room clears as usual"));
        Finish();

        // Loaded with the room before already won: no show, they are simply there.
        auto* Gone = Enemy(FVector(300, 0, 0));
        auto* Won = Encounter(TEXT("Light"));
        Won->Enemies = {Gone};
        Gone->Destroy();
        Won->Evaluate();
        auto* Q = Enemy(FVector(800, 0, 0));
        auto* Later = Seeded({Q}, Won);
        Later->Tick(0.f);
        Expect(!Won->WasClearedLive() && Awake(Q) && Later->IsAwake(), TEXT("a room won before loading wakes them quietly at once"));

        // No Wake After: only a call wakes them.
        auto* R = Enemy(FVector(800, 0, 0));
        auto* Manual = Seeded({R}, nullptr);
        Manual->Tick(0.f);
        Expect(Asleep(R), TEXT("without Wake After they wait"));
        Manual->WakeEnemies();
        Expect(Awake(R) && R->Life->bFighting, TEXT("Wake Enemies brings them out"));
    }

    GEngine->DestroyWorldContext(World);
    World->DestroyWorld(false);
    UE_LOG(LogTemp, Display, TEXT("ENCOUNTER TESTS %s (%d failed)"), Fail ? TEXT("FAILED") : TEXT("PASSED"), Fail);
    return Fail ? 1 : 0;
}
} // namespace VTGEncounterTest

UVTGEncounterCommandlet::UVTGEncounterCommandlet()
{
    IsClient = false;
    IsEditor = true;
    LogToConsole = true;
}

namespace VTGEncounterTest
{
/**
 * -Place=<map> [-Write] [-Row=Heavy]: list every pawn the encounter could count, then (with -Write) put one
 * AVTGEncounter (label "VTG_Encounter") around them, gather, pick the row and save the map. Reuses an
 * encounter already carrying that label, so running it twice does not stack two. Backs the map up first.
 */
int32 Place(const FString& Params)
{
    FString MapPath, RowName = TEXT("Heavy");
    FParse::Value(*Params, TEXT("Place="), MapPath);
    FParse::Value(*Params, TEXT("Row="), RowName);
    FString Only;
    FParse::Value(*Params, TEXT("Only="), Only);
    const bool bWrite = FParse::Param(*Params, TEXT("Write"));
    UWorld* World = UEditorLoadingAndSavingUtils::LoadMap(MapPath);
    if (!World)
    {
        UE_LOG(LogTemp, Error, TEXT("ENCOUNTER could not load %s"), *MapPath);
        return 1;
    }
    FBox Box(ForceInit);
    int32 Count = 0;
    for (TActorIterator<APawn> It(World); It; ++It)
    {
        const bool bDummyTag = !UVTGCombatStatics::CanBeLockedOn(*It);
        const bool bAlive = UVTGCombatStatics::IsAlive(*It);
        const bool bDamage = UVTGCombatStatics::CanReceiveDamage(*It);
        UE_LOG(LogTemp, Display, TEXT("ENCOUNTER pawn %-40s class=%-36s at %s damageable=%d noLockOn=%d"), *It->GetActorLabel(),
               *It->GetClass()->GetName(), *It->GetActorLocation().ToCompactString(), bDamage, bDummyTag);
        if (bDamage && !bDummyTag && bAlive && It->AutoPossessPlayer == EAutoReceiveInput::Disabled && (Only.IsEmpty() || It->GetActorLabel().Contains(Only)))
        {
            Box += It->GetActorLocation();
            ++Count;
        }
    }
    for (TActorIterator<AVTGEncounter> It(World); It; ++It)
        UE_LOG(LogTemp, Display, TEXT("ENCOUNTER existing %s row=%s enemies=%d"), *It->GetActorLabel(), *It->ClearEffect.RowName.ToString(), It->Enemies.Num());
    if (!bWrite || Count == 0)
    {
        UE_LOG(LogTemp, Display, TEXT("ENCOUNTER %d candidate enemies; %s"), Count, bWrite ? TEXT("nothing to place") : TEXT("read-only, add -Write to place"));
        return 0;
    }
    const FString File = FPackageName::LongPackageNameToFilename(World->GetOutermost()->GetName(), FPackageName::GetMapPackageExtension());
    const FString Backup = FPaths::ProjectDir() / TEXT("Scripts/EncounterClear/Backup") / FPaths::GetCleanFilename(File);
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Backup), true);
    if (!IFileManager::Get().FileExists(*Backup))
        IFileManager::Get().Copy(*Backup, *File);

    AVTGEncounter* Encounter = nullptr;
    for (TActorIterator<AVTGEncounter> It(World); It; ++It)
        if (It->GetActorLabel() == TEXT("VTG_Encounter"))
            Encounter = *It;
    if (!Encounter)
    {
        Encounter = World->SpawnActor<AVTGEncounter>(Box.GetCenter(), FRotator::ZeroRotator);
        Encounter->SetActorLabel(TEXT("VTG_Encounter"));
    }
    Encounter->Modify();
    Encounter->SetActorLocation(Box.GetCenter());
    Encounter->Area->SetBoxExtent(Box.GetExtent() + FVector(400.f, 400.f, 300.f));
    Encounter->ClearEffect.DataTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/Characters/DT_EncounterClear.DT_EncounterClear"));
    Encounter->ClearEffect.RowName = FName(*RowName);
    Encounter->GatherEnemiesInArea();
    for (AActor* Enemy : Encounter->Enemies)
        UE_LOG(LogTemp, Display, TEXT("ENCOUNTER listed %s"), *Enemy->GetActorLabel());
    if (!UEditorLoadingAndSavingUtils::SaveMap(World, World->GetOutermost()->GetName()))
    {
        UE_LOG(LogTemp, Error, TEXT("ENCOUNTER could not save %s"), *MapPath);
        return 1;
    }
    UE_LOG(LogTemp, Display, TEXT("ENCOUNTER placed in %s with %d enemies, row %s (backup %s)"), *MapPath, Encounter->Enemies.Num(), *RowName, *Backup);
    return 0;
}
} // namespace VTGEncounterTest

int32 UVTGEncounterCommandlet::Main(const FString& Params)
{
    if (Params.Contains(TEXT("Place=")))
        return VTGEncounterTest::Place(Params);
    if (FParse::Param(*Params, TEXT("CreateTable")))
        return VTGEncounterTest::CreateTable();
    return VTGEncounterTest::Tests();
}
