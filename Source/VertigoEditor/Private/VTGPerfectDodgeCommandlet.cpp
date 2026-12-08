#include "VTGPerfectDodgeCommandlet.h"
#include "VTGCombatRegression.h"
#include "Combat/VTGCombatPresentation.h"
#include "Combat/VTGStateCue.h"
#include "Engine/DataTable.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraSystem.h"
#include "NiagaraRibbonRendererProperties.h"
#include "NiagaraScript.h"
#include "NiagaraEmitter.h"
#include "NiagaraEmitterHandle.h"
#include "Components/PoseableMeshComponent.h"
#include "Combat/VTGCombatStatics.h"
#include "Components/SkeletalMeshComponent.h"
#include "EdGraph/EdGraph.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "HAL/FileManager.h"
#include "K2Node_CallFunction.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_Self.h"
#include "K2Node_Timeline.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/SavePackage.h"
#include "UObject/UnrealType.h"

namespace VTGPerfectDodgePass
{
const TCHAR* PlayerBlueprint = TEXT("/Game/ThirdPerson/Blueprints/BP_Player_Sa");
/** The payout both damage branches already call once the i-frame window denied the hit. */
const TCHAR* RewardEvent = TEXT("PerfectDodge_SlowMo");
const TCHAR* HealEvent = TEXT("UpdateHealthByItem");

// ---- the look of a payout ----------------------------------------------------------------------------
const TCHAR* CueTablePath = TEXT("/Game/Characters/DT_CombatStateCues");
const FName FlashRow(TEXT("PerfectDodgeFlash"));
const FName TrailRow(TEXT("PerfectDodgeTrail"));
const TCHAR* FlashEffectPath = TEXT("/Game/VFX/Vefects/Rainbow_Lens_Flare_VFX/VFX/NS_Rainbow_PerfectDodge.NS_Rainbow_PerfectDodge");
const TCHAR* TrailEffectPath = TEXT("/Game/VFX/SlashTrail_SoftTofu/Niagara/NS_Trail_PerfectDodge.NS_Trail_PerfectDodge");
const TCHAR* OverlayPath = TEXT("/Game/EnvArt/CyberpunkRestaurant/Materials/MI_Dodge_Hologram.MI_Dodge_Hologram");
/** Stage 2's placeholder; replaced, anything else someone picked is left alone. */
const TCHAR* PlaceholderOverlayName = TEXT("M_VTG_PerfectDodgeOverlay");
/** First seeds only: the trail keeps emitting for about the i-frame window, then its tail fades on its own. */
constexpr float TrailSeconds = .3f;
const FVector FlashOffset(0.f, 0.f, 10.f);

UEdGraphPin* Pin(UEdGraphNode* Node, const TCHAR* Name)
{
    for (UEdGraphPin* Candidate : Node->Pins)
        if (Candidate->PinName == FName(Name))
            return Candidate;
    checkf(false, TEXT("no pin %s on %s"), Name, *Node->GetName());
    return nullptr;
}
template <typename TNode> TNode* Add(UEdGraph* Graph, UEdGraphNode* Beside, int32 Column, int32 Row)
{
    auto* Node = NewObject<TNode>(Graph);
    Graph->AddNode(Node, false, false);
    Node->CreateNewGuid();
    Node->PostPlacedNewNode();
    Node->NodePosX = Beside->NodePosX + Column;
    Node->NodePosY = Beside->NodePosY + Row;
    return Node;
}
UK2Node_CallFunction* AddCall(UEdGraph* Graph, UFunction* Function, UEdGraphNode* Beside, int32 Column, int32 Row)
{
    auto* Node = Add<UK2Node_CallFunction>(Graph, Beside, Column, Row);
    Node->SetFromFunction(Function);
    Node->AllocateDefaultPins();
    return Node;
}
/** DefaultToSelf resolves at compile time; wiring it leaves nothing about this graph to infer. */
void WireSelf(UEdGraph* Graph, UK2Node_CallFunction* Node, const TCHAR* Name)
{
    UEdGraphPin* Target = Pin(Node, Name);
    if (!Target->LinkedTo.IsEmpty())
        return;
    auto* Self = Add<UK2Node_Self>(Graph, Node, -220, 90);
    Self->AllocateDefaultPins();
    check(GetDefault<UEdGraphSchema_K2>()->TryCreateConnection(Self->Pins[0], Target));
}
void Backup(UObject* Object)
{
    const FString File = FPackageName::LongPackageNameToFilename(Object->GetOutermost()->GetName(),
                                                                FPackageName::GetAssetPackageExtension());
    const FString To = FPaths::ProjectDir() / TEXT("Scripts/PerfectDodge/Backup") / FPaths::GetCleanFilename(File);
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(To), true);
    if (!IFileManager::Get().FileExists(*To))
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

UEdGraph* EventGraph(UBlueprint* Blueprint)
{
    for (UEdGraph* Page : Blueprint->UbergraphPages)
        if (Page->GetName() == TEXT("EventGraph"))
            return Page;
    checkf(false, TEXT("no EventGraph"));
    return nullptr;
}
UK2Node_CustomEvent* Reward(UEdGraph* Graph)
{
    for (UEdGraphNode* Node : Graph->Nodes)
        if (auto* Event = Cast<UK2Node_CustomEvent>(Node); Event && Event->CustomFunctionName == FName(RewardEvent))
            return Event;
    return nullptr;
}
/** The node a pin's single exec link lands on, or null. */
UEdGraphNode* Next(UEdGraphPin* Exec)
{
    return !Exec || Exec->LinkedTo.IsEmpty() ? nullptr : Exec->LinkedTo[0]->GetOwningNode();
}
UEdGraphPin* ThenOf(UEdGraphNode* Node)
{
    for (UEdGraphPin* Candidate : Node->Pins)
        if (Candidate->Direction == EGPD_Output && Candidate->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec &&
            Candidate->PinName == UEdGraphSchema_K2::PN_Then)
            return Candidate;
    return nullptr;
}
FString Describe(UEdGraphNode* Node)
{
    FString Extra;
    if (auto* Call = Cast<UK2Node_CallFunction>(Node))
        Extra = FString::Printf(TEXT(" calls=%s"), *Call->FunctionReference.GetMemberName().ToString());
    return FString::Printf(TEXT("%s%s"), *Node->GetClass()->GetName(), *Extra);
}
/** Walk the reward chain in order; a timeline on it is the baked slow motion C++ now replaces. */
void WalkChain(UEdGraphNode* From, TArray<UEdGraphNode*>& Out)
{
    UEdGraphNode* Node = From;
    for (int32 Step = 0; Node && Step < 24; ++Step)
    {
        Out.Add(Node);
        UEdGraphNode* Ahead = Next(ThenOf(Node));
        if (!Ahead || Out.Contains(Ahead))
            break;
        Node = Ahead;
    }
}
UK2Node_Timeline* TimelineOn(const TArray<UEdGraphNode*>& Chain)
{
    for (UEdGraphNode* Node : Chain)
        if (auto* Timeline = Cast<UK2Node_Timeline>(Node))
            return Timeline;
    return nullptr;
}
/** Every exec pin that still drives a node, so "already unplugged" can be told from "never was". */
int32 IncomingExec(UEdGraphNode* Node)
{
    int32 Links = 0;
    for (UEdGraphPin* Candidate : Node->Pins)
        if (Candidate->Direction == EGPD_Input && Candidate->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec)
            Links += Candidate->LinkedTo.Num();
    return Links;
}
UVTGPlayerPresentationComponent* Knobs(UBlueprint* Blueprint)
{
    if (Blueprint->SimpleConstructionScript)
        for (USCS_Node* Node : Blueprint->SimpleConstructionScript->GetAllNodes())
            if (auto* Found = Cast<UVTGPlayerPresentationComponent>(Node->ComponentTemplate))
                return Found;
    if (UClass* Class = Blueprint->GeneratedClass)
        if (AActor* Defaults = Cast<AActor>(Class->GetDefaultObject()))
            return Defaults->FindComponentByClass<UVTGPlayerPresentationComponent>();
    return nullptr;
}

/** The call node that gates the payout, when this pass has already run on the asset. */
UK2Node_CallFunction* Gate(UK2Node_CustomEvent* Event)
{
    auto* Call = Cast<UK2Node_CallFunction>(Next(ThenOf(Event)));
    return Call && Call->FunctionReference.GetMemberName() == FName("TryPerfectDodge") ? Call : nullptr;
}

int32 Inspect(UBlueprint* Blueprint)
{
    UEdGraph* Graph = EventGraph(Blueprint);
    UK2Node_CustomEvent* Event = Reward(Graph);
    check(Event);
    TArray<UEdGraphNode*> Chain;
    WalkChain(Next(ThenOf(Event)), Chain);
    UE_LOG(LogTemp, Display, TEXT("DODGE INSPECT %s chain (%d):"), RewardEvent, Chain.Num());
    for (UEdGraphNode* Node : Chain)
        UE_LOG(LogTemp, Display, TEXT("DODGE INSPECT   %s"), *Describe(Node));
    if (UK2Node_Timeline* Timeline = TimelineOn(Chain))
        UE_LOG(LogTemp, Display, TEXT("DODGE INSPECT timeline %s incomingExec=%d"),
               *Timeline->TimelineName.ToString(), IncomingExec(Timeline));

    // The heal is reused through the Blueprint's own item heal, so its signature is part of the contract.
    if (UFunction* Heal = Blueprint->GeneratedClass ? Blueprint->GeneratedClass->FindFunctionByName(FName(HealEvent))
                                                    : nullptr)
    {
        FString Params;
        for (TFieldIterator<FProperty> It(Heal); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
            Params += FString::Printf(TEXT("%s(%s) "), *It->GetName(), *It->GetCPPType());
        UE_LOG(LogTemp, Display, TEXT("DODGE INSPECT %s(%s) parmsSize=%d"), HealEvent, *Params, Heal->ParmsSize);
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("DODGE INSPECT no %s on the player"), HealEvent);
    }

    if (UVTGPlayerPresentationComponent* Component = Knobs(Blueprint))
    {
        UE_LOG(LogTemp, Display,
               TEXT("DODGE INSPECT knobs window=%.3f heal=%.3f slowMo=%.2f for %.3fs keepsPlayerSpeed=%d"),
               Component->PerfectDodgeWindow, Component->PerfectDodgeHealPercent, Component->PerfectDodgeSlowMoScale,
               Component->PerfectDodgeSlowMoDuration, Component->bPerfectDodgeKeepsPlayerSpeed);
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("DODGE INSPECT no VTGPlayerPresentationComponent on the player"));
    }
    return 0;
}

int32 Shape(UBlueprint* Blueprint)
{
    UEdGraph* Graph = EventGraph(Blueprint);
    UK2Node_CustomEvent* Event = Reward(Graph);
    check(Event);
    UK2Node_CallFunction* Try = Gate(Event);
    checkf(Try, TEXT("%s does not start with TryPerfectDodge"), RewardEvent);
    check(!Pin(Try, TEXT("Actor"))->LinkedTo.IsEmpty());
    auto* Branch = Cast<UK2Node_IfThenElse>(Next(Pin(Try, TEXT("then"))));
    checkf(Branch, TEXT("TryPerfectDodge is not followed by a branch"));
    UEdGraphPin* Condition = Pin(Branch, TEXT("Condition"));
    check(!Condition->LinkedTo.IsEmpty() && Condition->LinkedTo[0]->GetOwningNode() == Try);
    // The feedback the payout earns still hangs off the true side, where the Blueprint put it.
    UEdGraphNode* Feedback = Next(Pin(Branch, TEXT("then")));
    checkf(Feedback, TEXT("nothing left on the rewarded branch"));
    TArray<UEdGraphNode*> Chain;
    WalkChain(Feedback, Chain);
    UK2Node_Timeline* Timeline = TimelineOn(Chain);
    UE_LOG(LogTemp, Display, TEXT("DODGE VERIFY gate=%s branch=%s reward=%s timelineOnChain=%d"),
           *Describe(Try), *Describe(Branch), *Describe(Feedback), Timeline != nullptr);
    // C++ owns the slow motion now: a timeline still driving global dilation would fight it.
    check(!Timeline);
    return 0;
}

/** Exercise the real payout on a real spawned player: the window, the heal, the slow motion, the dedupe. */
int32 Tests(UBlueprint* Blueprint)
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
        UWorld::CreateWorld(EWorldType::Game, false, TEXT("PerfectDodgeTest"), nullptr, true, ERHIFeatureLevel::Num, &Init);
    auto& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
    Context.SetCurrentWorld(World);
    auto* GI = NewObject<UGameInstance>();
    World->SetGameInstance(GI);
    Context.OwningGameInstance = GI;
    check(World->SetGameMode(FURL(nullptr, TEXT("/Engine/Maps/Entry?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute)));
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Player = World->SpawnActor<ACharacter>(Blueprint->GeneratedClass, FTransform::Identity, Spawn);
    check(Player);
    auto* Component = Player->FindComponentByClass<UVTGPlayerPresentationComponent>();
    check(Component);
    auto* HealthProp = FindFProperty<FNumericProperty>(Player->GetClass(), TEXT("Health"));
    check(HealthProp);
    auto Health = [&] { return int32(HealthProp->GetSignedIntPropertyValue(HealthProp->ContainerPtrToValuePtr<void>(Player))); };
    auto SetHealth = [&](int32 Value)
    { HealthProp->SetIntPropertyValue(HealthProp->ContainerPtrToValuePtr<void>(Player), int64(Value)); };
    int32 Fail = 0;
    auto Expect = [&](bool OK, const TCHAR* What)
    {
        Fail += !OK;
        UE_LOG(LogTemp, Display, TEXT("DODGE TEST %s: %s"), OK ? TEXT("PASS") : TEXT("FAIL"), What);
    };
    auto* Notify = NewObject<UVTGDodgeInvincibleNotify>();
    FAnimNotifyEventReference Ref;
    auto Open = [&] { Notify->NotifyBegin(Player->GetMesh(), nullptr, .44f, Ref); };
    auto Close = [&] { Notify->NotifyEnd(Player->GetMesh(), nullptr, Ref); };
    // A world created by hand never runs the game tick, so move its clock and its timers directly.
    // The frame counter has to move too: FTimerManager::Tick ignores a second call in the same frame.
    // The empty first step stands in for the end of the frame the timer was set on, where the manager
    // promotes a pending timer to its heap - in game that is the frame the dodge happened on.
    auto Advance = [&](float Seconds)
    {
        auto Step = [&](float Delta)
        {
            ++GFrameCounter;
            World->TimeSeconds += Delta;
            World->GetTimerManager().Tick(Delta);
        };
        Step(0.f);
        Step(Seconds);
    };
    const float Dilation = [World] { return UGameplayStatics::GetGlobalTimeDilation(World); }();
    Expect(FMath::IsNearlyEqual(Dilation, 1.f), TEXT("world starts at normal speed"));

    // Read back from the knob rather than written in, so retuning the reward retunes this test
    // instead of turning it into a false alarm.
    auto* MaxProp = FindFProperty<FNumericProperty>(Player->GetClass(), TEXT("MaxHealth_Normal"));
    check(MaxProp);
    void* MaxAt = MaxProp->ContainerPtrToValuePtr<void>(Player);
    const float MaxHealth = MaxProp->IsFloatingPoint() ? float(MaxProp->GetFloatingPointPropertyValue(MaxAt))
                                                       : float(MaxProp->GetSignedIntPropertyValue(MaxAt));
    const int32 RewardHeal = FMath::Max(1, FMath::RoundToInt(MaxHealth * Component->PerfectDodgeHealPercent));
    Expect(RewardHeal > 0 && RewardHeal < int32(MaxHealth),
           TEXT("the reward is a share of max health, not all of it"));

    SetHealth(50);
    Expect(!Component->TryPerfectDodge() && Health() == 50, TEXT("no reward and no heal outside the i-frame window"));

    Open();
    Expect(Component->bDodgeInvincible, TEXT("the authored notify opens the window"));
    Expect(Component->TryPerfectDodge(), TEXT("a hit inside the reward window pays out"));
    Expect(Health() == 50 + RewardHeal,
           TEXT("the configured share of MaxHealth_Normal restored through the Blueprint's own heal"));
    Expect(FMath::IsNearlyEqual(UGameplayStatics::GetGlobalTimeDilation(World), .4f, .001f),
           TEXT("world slows to the configured scale"));
    Expect(FMath::IsNearlyEqual(Player->CustomTimeDilation, 2.5f, .01f),
           TEXT("player keeps real speed while the world slows"));
    Expect(!Component->TryPerfectDodge() && Health() == 50 + RewardHeal,
           TEXT("one payout per dodge, so a multi-hit swing cannot farm health"));
    Advance(.1f);
    Expect(FMath::IsNearlyEqual(UGameplayStatics::GetGlobalTimeDilation(World), 1.f, .001f),
           TEXT("slow motion ends on its own"));
    Expect(FMath::IsNearlyEqual(Player->CustomTimeDilation, 1.f, .001f), TEXT("player time dilation restored"));
    Close();
    Expect(!Component->bDodgeInvincible && !Component->TryPerfectDodge(), TEXT("the window closes with the notify"));

    // "Late" follows the tuned window, so retuning it does not turn these into false alarms.
    const float Late = Component->PerfectDodgeWindow + .05f;
    // Dodging early still denies the hit upstream; it just must not pay a reward.
    Open();
    Advance(Late);
    Expect(!Component->TryPerfectDodge() && Health() == 50 + RewardHeal,
           TEXT("a hit late in the window is a normal dodge, and heals nothing"));
    Close();

    // The look is the reward's own mark: an ordinary dodge, several of which happen a fight,
    // has to leave the screen clean or the tell stops meaning anything.
    auto Ghosts = [&]
    {
        int32 Up = 0;
        for (UActorComponent* Found : Player->GetComponents())
            if (auto* Ghost = Cast<UPoseableMeshComponent>(Found); Ghost && Ghost->IsVisible())
                ++Up;
        return Up;
    };
    auto TickGhosts = [&](float Seconds)
    {
        for (int32 Step = 0; Step < 6; ++Step)
            FVTGCombatStage1Regression::Tick(Component, Seconds / 6.f);
    };
    // Let the earlier payout's effects run out before counting.
    TickGhosts(.5f);
    Open();
    Advance(Late);
    Expect(!Component->TryPerfectDodge(), TEXT("a late dodge earns nothing"));
    TickGhosts(.12f);
    Expect(Ghosts() == 0, TEXT("and an ordinary dodge lays no pose copies"));
    Close();
    // Its look is two state cues now (flash at the head, trail behind her), and no pose copies.
    TArray<FName> Cues;
    const FDelegateHandle Listen = UVTGStateCues::OnPlayed.AddLambda([&](AActor* On, FName Row, FVector)
    {
        if (On == Player)
            Cues.Add(Row);
    });
    Open();
    Expect(Component->TryPerfectDodge(), TEXT("a perfect dodge still pays"));
    TickGhosts(.12f);
    Expect(Ghosts() == 0, TEXT("and lays no pose copies either - the trail replaced them"));
    Expect(Cues.Contains(Component->PerfectDodgeFlash.RowName) && Cues.Contains(Component->PerfectDodgeTrail.RowName) &&
               !Component->PerfectDodgeFlash.RowName.IsNone() && !Component->PerfectDodgeTrail.RowName.IsNone(),
           TEXT("and plays its flash and trail cues"));
    Advance(.1f);
    Close();
    Cues.Reset();
    Open();
    Advance(Late);
    Expect(!Component->TryPerfectDodge() && Cues.IsEmpty(), TEXT("an ordinary dodge plays neither"));
    Close();
    UVTGStateCues::OnPlayed.Remove(Listen);
    TickGhosts(.5f);

    SetHealth(98);
    Open();
    Expect(Component->TryPerfectDodge(), TEXT("payout with health nearly full"));
    Expect(Health() == 100, TEXT("the heal is clamped to max health"));
    Advance(.1f);
    Close();

    UE_LOG(LogTemp, Display, TEXT("DODGE TEST failures=%d"), Fail);
    GEngine->DestroyWorldContext(World);
    World->DestroyWorld(false);
    return Fail ? 30 : 0;
}

/** A bone on Sa's skeleton: the first exact name that exists, else the first containing Contains (not an end/top bone). */
FName PickBone(const USkeletalMesh* Mesh, std::initializer_list<const TCHAR*> Exact, const TCHAR* Contains)
{
    if (!Mesh)
        return NAME_None;
    const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
    for (const TCHAR* Name : Exact)
        if (Ref.FindBoneIndex(FName(Name)) != INDEX_NONE)
            return FName(Name);
    for (int32 Index = 0; Index < Ref.GetNum(); ++Index)
    {
        const FString Bone = Ref.GetBoneName(Index).ToString();
        if (Bone.Contains(Contains) && !Bone.Contains(TEXT("end")) && !Bone.Contains(TEXT("top")))
            return Ref.GetBoneName(Index);
    }
    return NAME_None;
}

USkeletalMesh* SaMesh(UBlueprint* Blueprint)
{
    const auto* Defaults = Blueprint->GeneratedClass ? Cast<ACharacter>(Blueprint->GeneratedClass->GetDefaultObject()) : nullptr;
    return Defaults && Defaults->GetMesh() ? Defaults->GetMesh()->GetSkeletalMeshAsset() : nullptr;
}

/** One line per piece of the payout's look, as saved. */
void InspectLook(UBlueprint* Blueprint)
{
    UVTGPlayerPresentationComponent* Component = Knobs(Blueprint);
    if (!Component)
        return;
    const UMaterialInterface* Overlay = Component->PerfectDodgeOverlay;
    const UMaterial* Base = Overlay ? Overlay->GetMaterial() : nullptr;
    UE_LOG(LogTemp, Display, TEXT("DODGE LOOK overlay=%s base=%s skeletalUsage=%d for %.2fs"),
           *GetNameSafe(Overlay), *GetNameSafe(Base), Base ? int32(Base->bUsedWithSkeletalMesh) : -1, Component->PerfectDodgeOverlaySeconds);
    for (const FDataTableRowHandle* Handle : {&Component->PerfectDodgeFlash, &Component->PerfectDodgeTrail})
    {
        const FVTGStateCueRow* Row =
            Handle->DataTable ? Handle->DataTable->FindRow<FVTGStateCueRow>(Handle->RowName, TEXT("look"), false) : nullptr;
        UE_LOG(LogTemp, Display, TEXT("DODGE LOOK cue %s: effect=%s socket=%s follow=%d seconds=%.2f scale=%.2f"),
               *Handle->RowName.ToString(), Row ? *Row->Effect.ToString() : TEXT("(no row)"), Row ? *Row->Socket.ToString() : TEXT("-"),
               Row ? int32(Row->bFollow) : 0, Row ? Row->Seconds : 0.f, Row ? Row->EffectScale : 0.f);
    }
    if (const USkeletalMesh* Mesh = SaMesh(Blueprint))
    {
        FString Bones;
        const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
        for (int32 Index = 0; Index < Ref.GetNum(); ++Index)
        {
            const FString Bone = Ref.GetBoneName(Index).ToString();
            for (const TCHAR* Part : {TEXT("head"), TEXT("Head"), TEXT("neck"), TEXT("Neck"), TEXT("pelvis"), TEXT("Pelvis"), TEXT("hip"), TEXT("Hip"),
                                      TEXT("spine"), TEXT("Spine")})
                if (Bone.Contains(Part, ESearchCase::CaseSensitive))
                {
                    Bones += Bone + TEXT(" ");
                    break;
                }
        }
        UE_LOG(LogTemp, Display, TEXT("DODGE LOOK %s bones: %s"), *Mesh->GetName(), *Bones);
    }
}


/** The trail's own knobs: the effect's User Parameters, as saved in the asset. */
void InspectTrailParams()
{
    const UNiagaraSystem* Trail = LoadObject<UNiagaraSystem>(nullptr, TrailEffectPath);
    if (!Trail)
        return;
    TArray<FNiagaraVariable> Vars;
    Trail->GetExposedParameters().GetParameters(Vars);
    FString Line;
    for (const FNiagaraVariable& Var : Vars)
        if (Var.GetType() == FNiagaraTypeDefinition::GetFloatDef())
            Line += FString::Printf(TEXT("%s=%.3f "), *Var.GetName().ToString(), Trail->GetExposedParameters().GetParameterValue<float>(Var));
        else if (Var.GetType() == FNiagaraTypeDefinition::GetVec3Def() || Var.GetType() == FNiagaraTypeDefinition::GetPositionDef())
            Line += FString::Printf(TEXT("%s=(%s) "), *Var.GetName().ToString(), *Trail->GetExposedParameters().GetParameterValue<FVector3f>(Var).ToString());
        else if (Var.GetType() == FNiagaraTypeDefinition::GetVec2Def())
            Line += FString::Printf(TEXT("%s=(%s) "), *Var.GetName().ToString(), *Trail->GetExposedParameters().GetParameterValue<FVector2f>(Var).ToString());
        else
            Line += FString::Printf(TEXT("%s(%s) "), *Var.GetName().ToString(), *Var.GetType().GetName());
    UE_LOG(LogTemp, Display, TEXT("DODGE LOOK trail params: %s"), *Line);
}

/** Set one of the trail asset's User Parameter floats (width, lifetime). Both trail rows (dodge and lunge) use this asset. */
int32 SetTrailFloat(const TCHAR* Param, float Width)
{
    UNiagaraSystem* Trail = LoadObject<UNiagaraSystem>(nullptr, TrailEffectPath);
    check(Trail);
    FNiagaraUserRedirectionParameterStore& Store = Trail->GetExposedParameters();
    const FNiagaraVariable Var(FNiagaraTypeDefinition::GetFloatDef(), Param);
    if (Store.IndexOf(Var) == INDEX_NONE)
    {
        UE_LOG(LogTemp, Error, TEXT("DODGE LOOK %s has no %s"), *Trail->GetName(), Param);
        return 30;
    }
    const float Old = Store.GetParameterValue<float>(Var);
    if (FMath::IsNearlyEqual(Old, Width))
    {
        UE_LOG(LogTemp, Display, TEXT("DODGE LOOK %s already %.3f, changed=0"), Param, Width);
        return 0;
    }
    Backup(Trail);
    Trail->Modify();
    Store.SetParameterValue<float>(Width, Var);
    Trail->MarkPackageDirty();
    Save(Trail);
    UE_LOG(LogTemp, Display, TEXT("DODGE LOOK %s %.3f -> %.3f, changed=1"), Param, Old, Width);
    InspectTrailParams();
    return 0;
}


/** Read-only: how the trail asset is built - emitters, space, renderers, module constants. */
void DumpTrail(const TCHAR* Path)
{
    UNiagaraSystem* System = LoadObject<UNiagaraSystem>(nullptr, Path);
    if (!System)
        return;
    auto DumpScript = [](const TCHAR* Label, UNiagaraScript* Script)
    {
        if (!Script)
            return;
        TArray<FNiagaraVariable> Vars;
        Script->RapidIterationParameters.GetParameters(Vars);
        for (const FNiagaraVariable& Var : Vars)
        {
            FString Value;
            const FNiagaraTypeDefinition Type = Var.GetType();
            if (Type == FNiagaraTypeDefinition::GetFloatDef())
                Value = FString::SanitizeFloat(Script->RapidIterationParameters.GetParameterValue<float>(Var));
            else if (Type == FNiagaraTypeDefinition::GetVec3Def())
                Value = Script->RapidIterationParameters.GetParameterValue<FVector3f>(Var).ToString();
            else if (Type == FNiagaraTypeDefinition::GetIntDef() || Type.IsEnum())
                Value = FString::FromInt(Script->RapidIterationParameters.GetParameterValue<int32>(Var));
            else if (Type == FNiagaraTypeDefinition::GetBoolDef())
                Value = Script->RapidIterationParameters.GetParameterValue<FNiagaraBool>(Var).GetValue() ? TEXT("true") : TEXT("false");
            else
                Value = Type.GetName();
            UE_LOG(LogTemp, Display, TEXT("TRAIL   %s %s = %s"), Label, *Var.GetName().ToString(), *Value);
        }
    };
    DumpScript(TEXT("sysSpawn"), System->GetSystemSpawnScript());
    DumpScript(TEXT("sysUpdate"), System->GetSystemUpdateScript());
    for (const FNiagaraEmitterHandle& Handle : System->GetEmitterHandles())
    {
        FVersionedNiagaraEmitterData* Data = Handle.GetEmitterData();
        if (!Data)
            continue;
        UE_LOG(LogTemp, Display, TEXT("TRAIL emitter %s enabled=%d local=%d sim=%d"), *Handle.GetName().ToString(), Handle.GetIsEnabled(),
               Data->bLocalSpace, int32(Data->SimTarget));
        for (UNiagaraRendererProperties* Renderer : Data->GetRenderers())
        {
            FString Extra;
            if (const auto* Ribbon = Cast<UNiagaraRibbonRendererProperties>(Renderer))
                Extra = FString::Printf(TEXT("facing=%d drawDir=%d"), int32(Ribbon->FacingMode), int32(Ribbon->DrawDirection));
            UE_LOG(LogTemp, Display, TEXT("TRAIL   renderer %s enabled=%d %s"), *GetNameSafe(Renderer->GetClass()), Renderer->GetIsEnabled(), *Extra);
        }
        DumpScript(TEXT("spawn"), Data->SpawnScriptProps.Script);
        DumpScript(TEXT("update"), Data->UpdateScriptProps.Script);
    }
}


// ---- the trail's shape: a streak along the path, out of her back ---------------------------------------
/** Bones tried for "her back", best first. */
const TCHAR* BackBones[] = {TEXT("spine_03_x"), TEXT("spine_03"), TEXT("spine_02_x"), TEXT("spine_02")};
/** Behind the spine bone, in her frame (cm). */
const FVector BackOffset(-20.f, 0.f, 0.f);
/** The template's wobble breaks the band into blobs; the look wanted is one clean band (sketch, 2026-12). */
constexpr float TrailNoiseStrength = 0.f;
const FName TrailRows[] = {TEXT("PerfectDodgeTrail"), TEXT("AttackLungeTrail")};

/**
 * Make the trail a streak left along her path, growing out of her back:
 *  - no launch velocity (the template shot every ribbon point upward via User.EndParticle_Position),
 *  - camera-facing ribbon (the template's custom side vector made a vertical sheet, edge-on from behind),
 *  - weaker curl noise,
 *  - both trail rows still on the capsule centre (the old seed) move to her back.
 * Idempotent; anything already changed by hand is left alone.
 */
int32 ApplyTrail(UBlueprint* Blueprint)
{
    UNiagaraSystem* Trail = LoadObject<UNiagaraSystem>(nullptr, TrailEffectPath);
    UDataTable* Cues = LoadObject<UDataTable>(nullptr, CueTablePath);
    check(Trail && Cues);
    int32 Changed = 0;
    bool bAsset = false;
    auto TouchAsset = [&]
    {
        if (!bAsset)
        {
            Backup(Trail);
            Trail->Modify();
        }
        bAsset = true;
        ++Changed;
    };

    FNiagaraUserRedirectionParameterStore& Store = Trail->GetExposedParameters();
    for (const FNiagaraTypeDefinition& Type : {FNiagaraTypeDefinition::GetVec3Def(), FNiagaraTypeDefinition::GetPositionDef()})
    {
        const FNiagaraVariable Launch(Type, TEXT("User.EndParticle_Position"));
        if (Store.IndexOf(Launch) != INDEX_NONE && !Store.GetParameterValue<FVector3f>(Launch).IsNearlyZero())
        {
            TouchAsset();
            UE_LOG(LogTemp, Display, TEXT("TRAIL launch velocity %s -> 0"), *Store.GetParameterValue<FVector3f>(Launch).ToString());
            Store.SetParameterValue<FVector3f>(FVector3f::ZeroVector, Launch);
        }
    }

    for (FNiagaraEmitterHandle& Handle : Trail->GetEmitterHandles())
    {
        FVersionedNiagaraEmitterData* Data = Handle.GetEmitterData();
        if (!Data)
            continue;
        // Only the ribbon stays: the template's drop and splash sprites are what read as leaking water.
        const bool bRibbon = Data->GetRenderers().ContainsByPredicate([](const UNiagaraRendererProperties* R) { return R && R->IsA<UNiagaraRibbonRendererProperties>(); });
        if (!bRibbon && Handle.GetIsEnabled())
        {
            TouchAsset();
            Handle.SetIsEnabled(false, *Trail, false);
            UE_LOG(LogTemp, Display, TEXT("TRAIL emitter %s turned off"), *Handle.GetName().ToString());
            continue;
        }
        for (UNiagaraRendererProperties* Renderer : Data->GetRenderers())
            if (auto* Ribbon = Cast<UNiagaraRibbonRendererProperties>(Renderer); Ribbon && Ribbon->FacingMode == ENiagaraRibbonFacingMode::CustomSideVector)
            {
                TouchAsset();
                Ribbon->Modify();
                Ribbon->FacingMode = ENiagaraRibbonFacingMode::Screen;
                FPropertyChangedEvent Event(FindFProperty<FProperty>(UNiagaraRibbonRendererProperties::StaticClass(),
                                                                     GET_MEMBER_NAME_CHECKED(UNiagaraRibbonRendererProperties, FacingMode)));
                Ribbon->PostEditChangeProperty(Event);
                UE_LOG(LogTemp, Display, TEXT("TRAIL %s ribbon now faces the camera"), *Handle.GetName().ToString());
            }
        if (UNiagaraScript* Update = Data->UpdateScriptProps.Script)
        {
            const FNiagaraVariable Noise(FNiagaraTypeDefinition::GetFloatDef(),
                                         *FString::Printf(TEXT("Constants.%s.CurlNoiseForce.Noise Strength"), *Handle.GetUniqueInstanceName()));
            if (Update->RapidIterationParameters.IndexOf(Noise) != INDEX_NONE)
            {
                const float Old = Update->RapidIterationParameters.GetParameterValue<float>(Noise);
                if (Old > TrailNoiseStrength + 1.f)
                {
                    TouchAsset();
                    Update->Modify();
                    Update->RapidIterationParameters.SetParameterValue<float>(TrailNoiseStrength, Noise);
                    UE_LOG(LogTemp, Display, TEXT("TRAIL %s curl noise %.0f -> %.0f"), *Handle.GetName().ToString(), Old, TrailNoiseStrength);
                }
            }
        }
    }
    if (bAsset)
    {
        Trail->RequestCompile(false);
        Trail->WaitForCompilationComplete();
        Trail->MarkPackageDirty();
        Save(Trail);
    }

    // Rows: only the ones still on the old seed (no socket) move.
    const USkeletalMesh* Mesh = SaMesh(Blueprint);
    FName Back = NAME_None;
    for (const TCHAR* Bone : BackBones)
        if (Mesh && Mesh->GetRefSkeleton().FindBoneIndex(FName(Bone)) != INDEX_NONE)
        {
            Back = FName(Bone);
            break;
        }
    bool bTable = false;
    for (const FName& Name : TrailRows)
    {
        FVTGStateCueRow* Row = Cues->FindRow<FVTGStateCueRow>(Name, TEXT("trail"), false);
        if (!Row || !Row->Socket.IsNone() || Back.IsNone())
            continue;
        if (!bTable)
            Backup(Cues);
        bTable = true;
        Row->Socket = Back;
        Row->Offset = BackOffset;
        ++Changed;
        UE_LOG(LogTemp, Display, TEXT("TRAIL row %s now grows from %s %s"), *Name.ToString(), *Back.ToString(), *BackOffset.ToString());
    }
    if (bTable)
    {
        Cues->MarkPackageDirty();
        Save(Cues);
    }
    UE_LOG(LogTemp, Display, TEXT("TRAIL changed=%d"), Changed);
    InspectTrailParams();
    return 0;
}


/** Swap the trail ribbon's material (a path, or a name under the SoftTofu SlashTrail instances). */
int32 SetTrailMaterial(const FString& Which)
{
    UNiagaraSystem* Trail = LoadObject<UNiagaraSystem>(nullptr, TrailEffectPath);
    const FString Path = Which.StartsWith(TEXT("/")) ? Which
                                                     : FString::Printf(TEXT("/Game/VFX/SlashTrail_SoftTofu/Material/SlashTrail/Instances/%s.%s"), *Which, *Which);
    UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, *Path);
    if (!Trail || !Material)
    {
        UE_LOG(LogTemp, Error, TEXT("TRAIL no material %s"), *Path);
        return 31;
    }
    bool bChanged = false;
    for (FNiagaraEmitterHandle& Handle : Trail->GetEmitterHandles())
        if (FVersionedNiagaraEmitterData* Data = Handle.GetEmitterData())
            for (UNiagaraRendererProperties* Renderer : Data->GetRenderers())
                if (auto* Ribbon = Cast<UNiagaraRibbonRendererProperties>(Renderer); Ribbon && Ribbon->Material != Material)
                {
                    if (!bChanged)
                    {
                        Backup(Trail);
                        Trail->Modify();
                    }
                    bChanged = true;
                    UE_LOG(LogTemp, Display, TEXT("TRAIL ribbon material %s -> %s"), *GetNameSafe(Ribbon->Material), *Material->GetName());
                    Ribbon->Modify();
                    Ribbon->Material = Material;
                    FPropertyChangedEvent Event(FindFProperty<FProperty>(UNiagaraRibbonRendererProperties::StaticClass(),
                                                                         GET_MEMBER_NAME_CHECKED(UNiagaraRibbonRendererProperties, Material)));
                    Ribbon->PostEditChangeProperty(Event);
                }
    if (bChanged)
    {
        Trail->RequestCompile(false);
        Trail->WaitForCompilationComplete();
        Trail->MarkPackageDirty();
        Save(Trail);
    }
    UE_LOG(LogTemp, Display, TEXT("TRAIL material changed=%d"), int32(bChanged));
    return 0;
}

int32 ApplyLook(UBlueprint* Blueprint)
{
    UVTGPlayerPresentationComponent* Component = Knobs(Blueprint);
    UDataTable* Cues = LoadObject<UDataTable>(nullptr, CueTablePath);
    auto* Overlay = LoadObject<UMaterialInterface>(nullptr, OverlayPath);
    check(Component && Cues && Overlay);
    int32 Changed = 0;

    // The rows: seeded once, then they belong to whoever tunes them.
    const USkeletalMesh* Mesh = SaMesh(Blueprint);
    const FName Head = PickBone(Mesh, {TEXT("head"), TEXT("Head")}, TEXT("head"));
    FName Back = NAME_None;
    for (const TCHAR* Bone : BackBones)
        if (Back.IsNone() && Mesh && Mesh->GetRefSkeleton().FindBoneIndex(FName(Bone)) != INDEX_NONE)
            Back = FName(Bone);
    bool bTable = false;
    auto Seed = [&](FName Name, const TCHAR* Effect, FName Socket, const FVector& Offset, float Seconds)
    {
        if (Cues->FindRowUnchecked(Name))
            return;
        if (!bTable)
            Backup(Cues);
        bTable = true;
        FVTGStateCueRow Row;
        Row.Effect = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(Effect));
        Row.Socket = Socket;
        Row.Offset = Offset;
        Row.bFollow = true;
        Row.Seconds = Seconds;
        Cues->AddRow(Name, Row);
        ++Changed;
        UE_LOG(LogTemp, Display, TEXT("DODGE LOOK row %s added: %s on %s"), *Name.ToString(), Effect, *Socket.ToString());
    };
    Seed(FlashRow, FlashEffectPath, Head, FlashOffset, 0.f);
    Seed(TrailRow, TrailEffectPath, Back, Back.IsNone() ? FVector::ZeroVector : BackOffset, TrailSeconds);
    if (bTable)
    {
        Cues->MarkPackageDirty();
        Save(Cues);
    }

    // The overlay only shows on a skinned mesh if its base material says it may; otherwise the engine
    // silently draws the default material instead.
    if (UMaterial* Base = Overlay->GetMaterial(); Base && !Base->bUsedWithSkeletalMesh)
    {
        Backup(Base);
        bool bRecompile = false;
        Base->SetMaterialUsage(bRecompile, MATUSAGE_SkeletalMesh);
        Save(Base);
        ++Changed;
        UE_LOG(LogTemp, Display, TEXT("DODGE LOOK %s: skeletal-mesh usage turned on"), *Base->GetName());
    }

    // The component: fill what is empty, replace only the stage-2 placeholder.
    bool bComponent = false;
    auto Point = [&](FDataTableRowHandle& Handle, FName Row)
    {
        if (Handle.DataTable)
            return;
        Handle.DataTable = Cues;
        Handle.RowName = Row;
        bComponent = true;
    };
    Component->Modify();
    Point(Component->PerfectDodgeFlash, FlashRow);
    Point(Component->PerfectDodgeTrail, TrailRow);
    if (!Component->PerfectDodgeOverlay || Component->PerfectDodgeOverlay->GetName() == PlaceholderOverlayName)
        if (Component->PerfectDodgeOverlay != Overlay)
        {
            Component->PerfectDodgeOverlay = Overlay;
            bComponent = true;
        }
    if (bComponent)
    {
        Backup(Blueprint);
        ++Changed;
        FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
        FCompilerResultsLog Results;
        FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
        UE_LOG(LogTemp, Display, TEXT("DODGE LOOK compile errors=%d warnings=%d"), Results.NumErrors, Results.NumWarnings);
        if (Results.NumErrors || Blueprint->Status == BS_Error)
            return 20;
        Save(Blueprint);
    }
    UE_LOG(LogTemp, Display, TEXT("DODGE LOOK changed=%d"), Changed);
    InspectLook(Blueprint);
    return 0;
}

int32 Apply(UBlueprint* Blueprint)
{
    UEdGraph* Graph = EventGraph(Blueprint);
    const UEdGraphSchema_K2* Schema = GetDefault<UEdGraphSchema_K2>();
    UK2Node_CustomEvent* Event = Reward(Graph);
    check(Event);
    UFunction* TryFunction = UVTGCombatStatics::StaticClass()->FindFunctionByName(TEXT("TryPerfectDodge"));
    check(TryFunction);

    TArray<UEdGraphNode*> Chain;
    WalkChain(Next(ThenOf(Event)), Chain);
    UK2Node_Timeline* Timeline = TimelineOn(Chain);
    int32 Unplugged = 0;
    if (Timeline)
    {
        // The curve baked the scale and the length into the asset; both are component knobs now.
        for (UEdGraphPin* Candidate : Timeline->Pins)
            if (Candidate->Direction == EGPD_Input && Candidate->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec &&
                !Candidate->LinkedTo.IsEmpty())
            {
                Unplugged += Candidate->LinkedTo.Num();
                Schema->BreakPinLinks(*Candidate, true);
            }
    }

    UK2Node_CallFunction* Try = Gate(Event);
    if (!Try)
    {
        UEdGraphPin* Then = ThenOf(Event);
        check(Then);
        UEdGraphPin* Downstream = Then->LinkedTo.IsEmpty() ? nullptr : Then->LinkedTo[0];
        checkf(Downstream, TEXT("%s has an empty body - nothing to gate"), RewardEvent);
        Schema->BreakPinLinks(*Then, true);
        Try = AddCall(Graph, TryFunction, Event, 260, 0);
        WireSelf(Graph, Try, TEXT("Actor"));
        auto* Branch = Add<UK2Node_IfThenElse>(Graph, Try, 300, 0);
        Branch->AllocateDefaultPins();
        check(Schema->TryCreateConnection(Then, Pin(Try, TEXT("execute"))));
        check(Schema->TryCreateConnection(Pin(Try, TEXT("then")), Pin(Branch, TEXT("execute"))));
        check(Schema->TryCreateConnection(Pin(Try, TEXT("ReturnValue")), Pin(Branch, TEXT("Condition"))));
        // Only a rewarded dodge plays the feedback; a plain one still had its damage denied upstream.
        check(Schema->TryCreateConnection(Pin(Branch, TEXT("then")), Downstream));
    }
    WireSelf(Graph, Try, TEXT("Actor"));
    UE_LOG(LogTemp, Display, TEXT("DODGE APPLY gate added=%d timelineUnplugged=%d"), Gate(Event) != nullptr, Unplugged);

    Backup(Blueprint);
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FCompilerResultsLog Results;
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
    UE_LOG(LogTemp, Display, TEXT("DODGE APPLY compile errors=%d warnings=%d"), Results.NumErrors, Results.NumWarnings);
    if (Results.NumErrors || Blueprint->Status == BS_Error)
        return 20;
    if (const int32 Bad = Shape(Blueprint))
        return Bad;
    Save(Blueprint);
    return 0;
}
} // namespace VTGPerfectDodgePass

UVTGPerfectDodgeCommandlet::UVTGPerfectDodgeCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UVTGPerfectDodgeCommandlet::Main(const FString& Params)
{
    using namespace VTGPerfectDodgePass;
    auto* Blueprint = LoadObject<UBlueprint>(nullptr, PlayerBlueprint);
    check(Blueprint);
    if (FParse::Param(*Params, TEXT("Inspect")))
    {
        InspectLook(Blueprint);
        InspectTrailParams();
        return Inspect(Blueprint);
    }
    if (FString Material; FParse::Value(*Params, TEXT("TrailMaterial="), Material))
        return SetTrailMaterial(Material);
    if (FParse::Param(*Params, TEXT("ApplyTrail")))
        return ApplyTrail(Blueprint);
    if (FString System; FParse::Value(*Params, TEXT("DumpSystem="), System))
    {
        DumpTrail(*System);
        return 0;
    }
    if (FParse::Param(*Params, TEXT("DumpTrail")))
    {
        DumpTrail(TrailEffectPath);
        return 0;
    }
    if (float Width = 0.f; FParse::Value(*Params, TEXT("TrailWidth="), Width))
        return SetTrailFloat(TEXT("User.Trail Width"), Width);
    if (float Life = 0.f; FParse::Value(*Params, TEXT("TrailLifetime="), Life))
        return SetTrailFloat(TEXT("User.Lifetime_SlashTrail"), Life);
    // Before -Apply: a looser parser would read "-ApplyLook" as "-Apply".
    if (FParse::Param(*Params, TEXT("ApplyLook")))
        return ApplyLook(Blueprint);
    if (FParse::Param(*Params, TEXT("Apply")))
        return Apply(Blueprint);
    if (FParse::Param(*Params, TEXT("Tests")))
        return Tests(Blueprint);
    Inspect(Blueprint);
    InspectLook(Blueprint);
    if (const int32 Bad = Shape(Blueprint))
        return Bad;
    return Tests(Blueprint);
}
