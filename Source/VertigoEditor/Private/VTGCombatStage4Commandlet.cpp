#include "VTGCombatStage4Commandlet.h"
#include "VTGCombatRegression.h"
#include "Animation/AnimMontage.h"
#include "Combat/VTGCombatPresentation.h"
#include "Components/SceneComponent.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "UObject/UnrealType.h"

namespace VTGCombatStage4
{
const TCHAR* PlayerClass = TEXT("/Game/ThirdPerson/Blueprints/BP_Player_Sa.BP_Player_Sa_C");
/** The enemies the Combat Lab and the street fight actually use. */
const TCHAR* Enemies[] = {
    TEXT("/Game/Characters/NPC/GenericOnes/DrunkBarFightGuy/BP_Enm_BarFighter"),
    TEXT("/Game/AI/AIBehaviorSystem/Blueprint/AI/BP_AI_Base"),
};

void SetFlag(AActor* Actor, const TCHAR* Name, bool Value)
{
    if (auto* Property = FindFProperty<FBoolProperty>(Actor->GetClass(), Name))
        Property->SetPropertyValue_InContainer(Actor, Value);
}

/**
 * Read-only: what a victim can actually play when it is hit.
 *
 * Tiering reactions by how hard the hit was needs more than one reaction to choose between. This
 * prints what exists so the answer is from the assets, not from memory.
 */
int32 Audit()
{
    for (const TCHAR* Path : Enemies)
    {
        auto* Blueprint = LoadObject<UBlueprint>(nullptr, Path);
        if (!Blueprint || !Blueprint->GeneratedClass)
        {
            UE_LOG(LogTemp, Warning, TEXT("STAGE4 AUDIT missing %s"), Path);
            continue;
        }
        int32 Montages = 0;
        // Components added by a Blueprint live on its construction script, not on the class default
        // object - and the one that owns the hit reactions is inherited, so walk the whole chain.
        TArray<UActorComponent*> Templates;
        for (UClass* Step = Blueprint->GeneratedClass; Step; Step = Step->GetSuperClass())
            if (auto* Generated = Cast<UBlueprintGeneratedClass>(Step); Generated && Generated->SimpleConstructionScript)
                for (USCS_Node* Node : Generated->SimpleConstructionScript->GetAllNodes())
                    if (Node->ComponentTemplate)
                        Templates.Add(Node->ComponentTemplate);
        for (UActorComponent* Component : Templates)
        {
            for (TFieldIterator<FStructProperty> It(Component->GetClass()); It; ++It)
            {
                if (!It->GetName().Contains(TEXT("HitAnimation")))
                    continue;
                const void* Value = It->ContainerPtrToValuePtr<void>(Component);
                for (TFieldIterator<FObjectPropertyBase> Field(It->Struct); Field; ++Field)
                {
                    UObject* Montage = Field->GetObjectPropertyValue(Field->ContainerPtrToValuePtr<void>(Value));
                    if (Cast<UAnimMontage>(Montage))
                    {
                        ++Montages;
                        UE_LOG(LogTemp, Display, TEXT("STAGE4 AUDIT %s %s -> %s"), *Blueprint->GetName(),
                               *Field->GetName(), *Montage->GetName());
                    }
                }
            }
        }
        UE_LOG(LogTemp, Display, TEXT("STAGE4 AUDIT %s hit reactions=%d"), *Blueprint->GetName(), Montages);
    }
    UE_LOG(LogTemp, Display,
           TEXT("STAGE4 AUDIT tiering by weight needs a second reaction per direction; the kit ships one."));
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
        UWorld::CreateWorld(EWorldType::Game, false, TEXT("CombatStage4Test"), nullptr, true, ERHIFeatureLevel::Num, &Init);
    auto& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
    Context.SetCurrentWorld(World);
    auto* GI = NewObject<UGameInstance>();
    World->SetGameInstance(GI);
    Context.OwningGameInstance = GI;
    check(World->SetGameMode(FURL(nullptr, TEXT("/Engine/Maps/Entry?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute)));
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Class = LoadClass<ACharacter>(nullptr, PlayerClass);
    check(Class);
    auto* Player = World->SpawnActor<ACharacter>(Class, FTransform::Identity, Spawn);
    check(Player);
    auto* Component = Player->FindComponentByClass<UVTGPlayerPresentationComponent>();
    check(Component);
    int32 Fail = 0;
    auto Expect = [&](bool OK, const TCHAR* What)
    {
        Fail += !OK;
        UE_LOG(LogTemp, Display, TEXT("STAGE4 TEST %s: %s"), OK ? TEXT("PASS") : TEXT("FAIL"), What);
    };

    auto* Target = World->SpawnActor<ACharacter>(Class, FTransform::Identity, Spawn);
    check(Target);
    Target->SetActorLocation(Player->GetActorLocation() + FVector(300.f, 0.f, 0.f));
    auto* Property = FindFProperty<FObjectPropertyBase>(Player->GetClass(), TEXT("CurrentTarget"));
    check(Property);
    Property->SetObjectPropertyValue_InContainer(Player, Target);

    SetFlag(Player, TEXT("InCombat"), false);
    Expect(FVTGCombatStage1Regression::LockOnTarget(Component) == nullptr, TEXT("nothing is marked out of combat"));
    SetFlag(Player, TEXT("InCombat"), true);
    Expect(FVTGCombatStage1Regression::LockOnTarget(Component) == Target, TEXT("the target the next swing goes to is marked"));
    SetFlag(Player, TEXT("HidePlayerNCam"), true);
    Expect(FVTGCombatStage1Regression::LockOnTarget(Component) == nullptr, TEXT("and nothing while the HUD is hidden"));
    SetFlag(Player, TEXT("HidePlayerNCam"), false);
    Component->bShowLockOn = false;
    Expect(FVTGCombatStage1Regression::LockOnTarget(Component) == nullptr, TEXT("the marker can be switched off"));
    Component->bShowLockOn = true;
    Property->SetObjectPropertyValue_InContainer(Player, nullptr);
    Expect(FVTGCombatStage1Regression::LockOnTarget(Component) == nullptr, TEXT("and there is nothing to mark with no target"));

    // A 1.8m target a metre of which covers 100px: a 180px tall subject, boxed at LockOnScale.
    Component->LockOnScale = .75f;
    FVTGCombatStage1Regression::SetLockOnBox(Component, FVector2D(960.f, 540.f), 100.f, 180.f, 1.f);
    Expect(FMath::IsNearlyEqual(FVTGCombatStage1Regression::LockOnSize(Component), 135.f, .5f),
           TEXT("the box is sized from the target's own height on screen"));
    Expect(FVTGCombatStage1Regression::LockOnCentre(Component).Equals(FVector2D(960.f, 540.f), .5f),
           TEXT("and centred on it"));
    FVTGCombatStage1Regression::SetLockOnBox(Component, FVector2D(960.f, 540.f), 100.f, 180.f, 2.f);
    Expect(FMath::IsNearlyEqual(FVTGCombatStage1Regression::LockOnSize(Component), 67.5f, .5f) &&
               FVTGCombatStage1Regression::LockOnCentre(Component).Equals(FVector2D(480.f, 270.f), .5f),
           TEXT("DPI scaling moves and shrinks it together"));
    FVTGCombatStage1Regression::SetLockOnBox(Component, FVector2D(0.f, 0.f), 100.f, 10000.f, 1.f);
    Expect(FVTGCombatStage1Regression::LockOnSize(Component) <= 400.f, TEXT("a target in your face does not fill the screen"));

    UE_LOG(LogTemp, Display, TEXT("STAGE4 TEST failures=%d"), Fail);
    GEngine->DestroyWorldContext(World);
    World->DestroyWorld(false);
    return Fail ? 30 : 0;
}
} // namespace VTGCombatStage4

UVTGCombatStage4Commandlet::UVTGCombatStage4Commandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UVTGCombatStage4Commandlet::Main(const FString& Params)
{
    using namespace VTGCombatStage4;
    if (FParse::Param(*Params, TEXT("Audit")))
        return Audit();
    if (const int32 Bad = Tests())
        return Bad;
    return Audit();
}
