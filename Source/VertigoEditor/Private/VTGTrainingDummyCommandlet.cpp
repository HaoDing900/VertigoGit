#include "VTGTrainingDummyCommandlet.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Combat/VTGCombatStatics.h"
#include "Combat/VTGTrainingDummy.h"
#include "Components/StaticMeshComponent.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "Engine/DamageEvents.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "K2Node_CallFunction.h"
#include "K2Node_FunctionResult.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/SavePackage.h"

namespace VTGTrainingDummy
{
const TCHAR* PlayerPath = TEXT("/Game/ThirdPerson/Blueprints/BP_Player_Sa");
const TCHAR* DummyPath = TEXT("/Game/ThirdPerson/Blueprints/BP_TrainingDummy");
const FString Marker(TEXT("VTG hittable is not lockable"));

int32 Failures = 0;
void Expect(bool Condition, const TCHAR* What)
{
    UE_LOG(LogTemp, Display, TEXT("DUMMY TEST %s: %s"), Condition ? TEXT("PASS") : TEXT("FAIL"), What);
    if (!Condition)
    {
        ++Failures;
    }
}
void Say(const FString& Line)
{
    UE_LOG(LogTemp, Display, TEXT("DUMMY %s"), *Line);
}

UEdGraph* FunctionGraph(UBlueprint* Blueprint, const TCHAR* Name)
{
    for (UEdGraph* Graph : Blueprint->FunctionGraphs)
    {
        if (Graph && Graph->GetName() == Name)
        {
            return Graph;
        }
    }
    return nullptr;
}

UEdGraphNode* NodeNamed(UEdGraph* Graph, const TCHAR* Name)
{
    for (UEdGraphNode* Node : Graph->Nodes)
    {
        if (Node->GetName() == Name)
        {
            return Node;
        }
    }
    return nullptr;
}

bool Wired(const UEdGraph* Graph)
{
    for (const UEdGraphNode* Node : Graph->Nodes)
    {
        if (Node->NodeComment.Contains(Marker))
        {
            return true;
        }
    }
    return false;
}

void Join(UEdGraphPin* From, UEdGraphPin* To)
{
    check(GetDefault<UEdGraphSchema_K2>()->TryCreateConnection(From, To));
}

template <class T> T* AddNode(UEdGraph* Graph, int32 X, int32 Y)
{
    T* Node = NewObject<T>(Graph);
    Graph->AddNode(Node, false, false);
    Node->CreateNewGuid();
    Node->NodePosX = X;
    Node->NodePosY = Y;
    Node->NodeComment = Marker;
    return Node;
}

UK2Node_CallFunction* CallNode(UEdGraph* Graph, UClass* Owner, const TCHAR* Function, int32 X, int32 Y)
{
    UFunction* Target = Owner->FindFunctionByName(Function);
    check(Target);
    UK2Node_CallFunction* Node = AddNode<UK2Node_CallFunction>(Graph, X, Y);
    Node->SetFromFunction(Target);
    Node->AllocateDefaultPins();
    return Node;
}

void Backup(UObject* Object)
{
    const FString From = FPackageName::LongPackageNameToFilename(Object->GetOutermost()->GetName(),
                                                                FPackageName::GetAssetPackageExtension());
    const FString To = FPaths::ProjectDir() / TEXT("Scripts/TrainingDummy/Backup") / (Object->GetName() + TEXT(".uasset"));
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(To), true);
    if (IFileManager::Get().FileExists(*From) && !IFileManager::Get().FileExists(*To))
    {
        IFileManager::Get().Copy(*To, *From);
        Say(FString::Printf(TEXT("backed up %s"), *Object->GetName()));
    }
}

bool Save(UObject* Object)
{
    UPackage* Package = Object->GetOutermost();
    Package->MarkPackageDirty();
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    Args.SaveFlags = SAVE_NoError;
    return UPackage::SavePackage(
        Package, nullptr,
        *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
}

void Compile(UBlueprint* Blueprint)
{
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FCompilerResultsLog Log;
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipSave, &Log);
    checkf(Log.NumErrors == 0, TEXT("%s failed to compile"), *Blueprint->GetName());
}

/**
 * Split "can she hit it" from "does she lock on to it".
 *
 * BP_Player_Sa::FindNearestEnemy ran FindMeleeTargets - the same query her swings use - and took the
 * nearest of whatever came back as CurrentTarget, returning "found something" for the combat check.
 * One list, two jobs, so anything hittable automatically became the thing her swings and her camera
 * turned to. A dummy you can practise on needs those apart: near it the fight is on (she cannot
 * attack at all otherwise) but she must keep facing where the player is pointing her.
 *
 * Two edits, and nothing else about the function changes:
 *
 *  - the loop that picks CurrentTarget now walks the FILTERED list, so a no-lock-on actor can never
 *    become the target;
 *  - the "nothing valid" return now answers from whether anything was nearby AT ALL, rather than
 *    always false, so standing by a dummy still counts as a fight.
 *
 * Nothing has to clear the nearest-so-far between calls: MinDistance and TempClosestEnemy are the
 * function's own local variables, not the Blueprint's, so they start each call at their defaults.
 * Worth knowing before reading the graph - the two Set nodes at the top look like bookkeeping that
 * a third would have to join.
 */
bool WireLockOn(bool bApply)
{
    UBlueprint* Blueprint = LoadObject<UBlueprint>(nullptr, PlayerPath);
    if (!Blueprint)
    {
        Say(TEXT("no BP_Player_Sa"));
        return false;
    }
    UEdGraph* Graph = FunctionGraph(Blueprint, TEXT("FindNearestEnemy"));
    if (!Graph)
    {
        Say(TEXT("BP_Player_Sa has no FindNearestEnemy"));
        return false;
    }
    if (Wired(Graph))
    {
        Say(TEXT("lock-on already asks separately from the fight"));
        return true;
    }
    if (!bApply)
    {
        Say(TEXT("BROKEN: anything she can hit is still automatically what she locks on to"));
        return false;
    }

    auto* Query = Cast<UK2Node_CallFunction>(NodeNamed(Graph, TEXT("K2Node_CallFunction_3")));
    checkf(Query && Query->FunctionReference.GetMemberName() == TEXT("FindMeleeTargets"),
           TEXT("FindNearestEnemy is not shaped the way this expects"));
    auto* Empty = Cast<UK2Node_FunctionResult>(NodeNamed(Graph, TEXT("K2Node_FunctionResult_0")));
    checkf(Empty, TEXT("FindNearestEnemy's empty-return node is not where this expects"));

    Backup(Blueprint);

    UEdGraphPin* Found = Query->FindPinChecked(TEXT("ReturnValue"));
    const TArray<UEdGraphPin*> Readers = Found->LinkedTo;
    checkf(Readers.Num() == 1, TEXT("something other than the loop reads the melee query"));

    auto* Split = CallNode(Graph, UVTGCombatStatics::StaticClass(), TEXT("FilterLockOnTargets"),
                           Query->NodePosX + 260, Query->NodePosY + 150);
    Found->BreakAllPinLinks();
    Join(Found, Split->FindPinChecked(TEXT("Targets")));
    Join(Split->FindPinChecked(TEXT("ReturnValue")), Readers[0]);
    UEdGraphPin* Nearby = Split->FindPinChecked(TEXT("bAnythingNearby"));
    UEdGraphPin* Answer = Empty->FindPinChecked(TEXT("FoundTarget"));
    Answer->BreakAllPinLinks();
    Join(Nearby, Answer);
    Split->NodeComment = Marker + TEXT(": near a no-lock-on actor the fight is on, but she never turns to it");

    Compile(Blueprint);
    if (!Save(Blueprint))
    {
        Say(TEXT("could not save BP_Player_Sa"));
        return false;
    }
    Say(TEXT("lock-on now asks separately from the fight"));
    return true;
}

/** The placeable asset. Everything about it lives in C++, so this exists to be dropped in a level. */
bool MakeDummy()
{
    if (LoadObject<UBlueprint>(nullptr, DummyPath))
    {
        Say(TEXT("BP_TrainingDummy already exists - left alone"));
        return true;
    }
    UPackage* Package = CreatePackage(DummyPath);
    auto* Blueprint = Cast<UBlueprint>(FKismetEditorUtilities::CreateBlueprint(
        AVTGTrainingDummy::StaticClass(), Package, TEXT("BP_TrainingDummy"), BPTYPE_Normal,
        UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass()));
    if (!Blueprint)
    {
        Say(TEXT("could not create BP_TrainingDummy"));
        return false;
    }
    FAssetRegistryModule::AssetCreated(Blueprint);
    Compile(Blueprint);
    if (!Save(Blueprint))
    {
        Say(TEXT("could not save BP_TrainingDummy"));
        return false;
    }
    Say(TEXT("created BP_TrainingDummy"));
    return true;
}

void Tests()
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("VTGDummyTest"),
                                        CreatePackage(TEXT("/Temp/TrainingDummy/World")));
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    World->InitializeActorsForPlay(FURL());
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

    auto* Dummy = World->SpawnActor<AVTGTrainingDummy>(AVTGTrainingDummy::StaticClass(), FTransform::Identity, Spawn);
    check(Dummy);

    Expect(Dummy->ActorHasTag(UVTGCombatStatics::NoLockOnTag),
           TEXT("a dummy is born carrying the no-lock-on tag - nobody has to remember to add it"));
    Expect(UVTGCombatStatics::CanReceiveDamage(Dummy),
           TEXT("and it counts as something her swings can land on"));
    Expect(!UVTGCombatStatics::CanBeLockedOn(Dummy), TEXT("but never as something to lock on to"));

    // The whole reason it has a Pawn-typed capsule: this is the query that both decides what a swing
    // hits and, through FindNearestEnemy, whether there is a fight on at all.
    const TArray<AActor*> Hittable = UVTGCombatStatics::FindMeleeTargets(World, FVector::ZeroVector, 300.f, {});
    Expect(Hittable.Contains(Dummy), TEXT("the melee query finds it, which is what lets her attack near it"));

    bool bNearby = false;
    const TArray<AActor*> Lockable = UVTGCombatStatics::FilterLockOnTargets(Hittable, bNearby);
    Expect(bNearby && !Lockable.Contains(Dummy),
           TEXT("so standing by it is a fight, with nothing for her to lock on to"));

    // An ordinary opponent must be untouched by the split - this is the regression that matters.
    // Standing off to one side, not on top of it: the recoil is taken from where the blow came from,
    // so an attacker in the same spot as the dummy has no direction to rock it away from.
    auto* Enemy = World->SpawnActor<ACharacter>(ACharacter::StaticClass(),
                                                FTransform(FVector(-150.f, 0.f, 0.f)), Spawn);
    check(Enemy);
    bool bEnemyNearby = false;
    const TArray<AActor*> WithEnemy = UVTGCombatStatics::FilterLockOnTargets({Enemy, Dummy}, bEnemyNearby);
    Expect(bEnemyNearby && WithEnemy.Num() == 1 && WithEnemy[0] == Enemy,
           TEXT("an enemy standing next to it is still the one she locks on to"));
    bool bNothing = true;
    Expect(UVTGCombatStatics::FilterLockOnTargets({}, bNothing).IsEmpty() && !bNothing,
           TEXT("and an empty sweep is still no fight"));

    // A hit has to be visible on the thing that was hit. Everything else about how a hit feels - the
    // stop, the shake, the sound, the VFX - already comes from her swing.
    const FRotator Resting = Dummy->Mesh->GetRelativeRotation();
    Dummy->TakeDamage(Dummy->RecoilReferenceDamage, FDamageEvent(), nullptr, Enemy);
    Expect(!Dummy->Mesh->GetRelativeRotation().Equals(Resting, .5f), TEXT("a hit rocks it back"));
    Expect(Dummy->GetComboHits() == 1 && Dummy->GetComboDamage() == Dummy->RecoilReferenceDamage,
           TEXT("and is counted, with its damage"));

    Dummy->TakeDamage(Dummy->RecoilReferenceDamage, FDamageEvent(), nullptr, Enemy);
    Expect(Dummy->GetComboHits() == 2 && Dummy->GetTotalHits() == 2,
           TEXT("a second hit straight after is the same combo, two hits long"));

    for (int32 Frame = 0; Frame < 120; ++Frame)
    {
        Dummy->Tick(.016f);
    }
    Expect(Dummy->Mesh->GetRelativeRotation().Equals(Resting, .5f),
           TEXT("then it stands all the way back up - a dummy that stays leaning is a broken dummy"));

    // Time only moves in this hand-made world when told to, which is exactly what the combo gap needs.
    ++GFrameCounter;
    World->TimeSeconds += Dummy->ComboGapSeconds + 1.f;
    Dummy->TakeDamage(1.f, FDamageEvent(), nullptr, Enemy);
    Expect(Dummy->GetComboHits() == 1 && Dummy->GetTotalHits() == 3,
           TEXT("after a pause the next hit starts a new combo, and the running total keeps counting"));

    // A dummy only counts as a fight while she is close to it, so one can sit in a corridor without
    // the corridor turning into a combat zone. Needs a possessed pawn, because that is what it asks.
    auto* Controller = World->SpawnActor<APlayerController>();
    check(Controller);
    Controller->Possess(Enemy);
    Dummy->WakeRadius = 400.f;
    Enemy->SetActorLocation(FVector(1200.f, 0.f, 0.f));
    Dummy->Tick(.016f);
    Expect(Dummy->Body->GetCollisionObjectType() != ECC_Pawn &&
               !UVTGCombatStatics::FindMeleeTargets(World, FVector::ZeroVector, 750.f, {}).Contains(Dummy),
           TEXT("from across the room it is out of the melee query, so it starts no fight"));
    Enemy->SetActorLocation(FVector(200.f, 0.f, 0.f));
    Dummy->Tick(.016f);
    Expect(Dummy->Body->GetCollisionObjectType() == ECC_Pawn &&
               UVTGCombatStatics::FindMeleeTargets(World, FVector::ZeroVector, 750.f, {}).Contains(Dummy),
           TEXT("and back in it as she walks up"));

    Dummy->RecoilDegrees = 0.f;
    const FRotator Still = Dummy->Mesh->GetRelativeRotation();
    Dummy->TakeDamage(100.f, FDamageEvent(), nullptr, Enemy);
    Expect(Dummy->Mesh->GetRelativeRotation().Equals(Still, .01f) && Dummy->GetTotalHits() == 4,
           TEXT("with the recoil turned off it still counts hits, it just does not move"));

    GEngine->DestroyWorldContext(World);
    World->DestroyWorld(false);
}

void Inspect()
{
    UBlueprint* Player = LoadObject<UBlueprint>(nullptr, PlayerPath);
    UEdGraph* Graph = Player ? FunctionGraph(Player, TEXT("FindNearestEnemy")) : nullptr;
    Say(Graph && Wired(Graph) ? TEXT("lock-on asks separately from the fight")
                              : TEXT("BROKEN: anything she can hit is still what she locks on to"));
    Say(LoadObject<UBlueprint>(nullptr, DummyPath) ? TEXT("BP_TrainingDummy is on disk")
                                                   : TEXT("BROKEN: no BP_TrainingDummy yet"));
    const auto* Defaults = GetDefault<AVTGTrainingDummy>();
    Say(FString::Printf(TEXT("dummy defaults: recoil %.0f deg at %.0f damage, back up in %.2fs, combo gap %.2fs, mesh=%s"),
                        Defaults->RecoilDegrees, Defaults->RecoilReferenceDamage, Defaults->RecoilRecoverSeconds,
                        Defaults->ComboGapSeconds,
                        Defaults->Mesh && Defaults->Mesh->GetStaticMesh() ? *Defaults->Mesh->GetStaticMesh()->GetName()
                                                                          : TEXT("(none)")));
}
} // namespace VTGTrainingDummy

UVTGTrainingDummyCommandlet::UVTGTrainingDummyCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UVTGTrainingDummyCommandlet::Main(const FString& Params)
{
    using namespace VTGTrainingDummy;
    Failures = 0;
    if (FParse::Param(*Params, TEXT("Apply")))
    {
        if (!WireLockOn(true) || !MakeDummy())
        {
            UE_LOG(LogTemp, Error, TEXT("DUMMY apply failed"));
            return 1;
        }
    }
    Inspect();
    Tests();
    UE_LOG(LogTemp, Display, TEXT("DUMMY TEST failures=%d"), Failures);
    return Failures == 0 ? 0 : 2;
}
