#include "VTGCombatStage1Commandlet.h"
#include "VTGCombatRegression.h"
#include "Animation/AnimMontage.h"
#include "Combat/VTGActionWindowNotify.h"
#include "Combat/VTGCombatPresentation.h"
#include "Combat/VTGCombatStatics.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "HAL/FileManager.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Character.h"
#include "K2Node_CallFunction.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_MacroInstance.h"
#include "K2Node_Self.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/SavePackage.h"
#include "UObject/UnrealType.h"

namespace VTGCombatStage1
{
const TCHAR* PlayerBlueprint = TEXT("/Game/ThirdPerson/Blueprints/BP_Player_Sa");
const TCHAR* DodgeMontages[] = {TEXT("/Game/Characters/Sa/Anm/Dodge/ANM_Sa_Dodge_F2_Montage"),
                                TEXT("/Game/Characters/Sa/Anm/Dodge/ANM_Sa_Dodge_B_Montage"),
                                TEXT("/Game/Characters/Sa/Anm/Dodge/ANM_Sa_Dodge_L_Montage"),
                                TEXT("/Game/Characters/Sa/Anm/Dodge/ANM_Sa_Dodge_R_Montage")};

FString Describe(UEdGraphNode* Node)
{
    FString Extra;
    if (auto* Call = Cast<UK2Node_CallFunction>(Node))
        Extra = TEXT(" -> ") + Call->FunctionReference.GetMemberName().ToString();
    else if (auto* Macro = Cast<UK2Node_MacroInstance>(Node))
        Extra = TEXT(" -> ") + GetNameSafe(Macro->GetMacroGraph());
    return FString::Printf(TEXT("%s%s"), *Node->GetClass()->GetName(), *Extra);
}
/** Every node of a graph with every pin and where it goes: enough to plan an edit without the editor. */
void DumpGraph(UEdGraph* Graph, const TCHAR* Label)
{
    UE_LOG(LogTemp, Display, TEXT("STAGE1 ==== %s (%s, %d nodes) ===="), Label, *Graph->GetName(), Graph->Nodes.Num());
    for (UEdGraphNode* Node : Graph->Nodes)
    {
        UE_LOG(LogTemp, Display, TEXT("STAGE1 node %s | %s | %s"), *Node->GetName(), *Describe(Node),
               *Node->GetNodeTitle(ENodeTitleType::ListView).ToString());
        for (UEdGraphPin* Pin : Node->Pins)
        {
            FString Links;
            for (UEdGraphPin* Linked : Pin->LinkedTo)
                Links += FString::Printf(TEXT("%s.%s "), *Linked->GetOwningNode()->GetName(), *Linked->PinName.ToString());
            if (Links.IsEmpty() && Pin->DefaultValue.IsEmpty() && !Pin->DefaultObject)
                continue;
            UE_LOG(LogTemp, Display, TEXT("STAGE1      %s %s = %s%s"), Pin->Direction == EGPD_Input ? TEXT("in ") : TEXT("out"),
                   *Pin->PinName.ToString(), *Links,
                   Links.IsEmpty() ? *(Pin->DefaultObject ? GetNameSafe(Pin->DefaultObject) : Pin->DefaultValue) : TEXT(""));
        }
    }
}
UEdGraph* GraphNamed(UBlueprint* Blueprint, const TCHAR* Name)
{
    for (UEdGraph* Page : Blueprint->FunctionGraphs)
        if (Page->GetName() == Name)
            return Page;
    for (UEdGraph* Page : Blueprint->MacroGraphs)
        if (Page->GetName() == Name)
            return Page;
    for (UEdGraph* Page : Blueprint->UbergraphPages)
        if (Page->GetName() == Name)
            return Page;
    return nullptr;
}
/** The event node that starts a custom event chain inside the ubergraph. */
UK2Node_CustomEvent* Event(UEdGraph* Graph, const TCHAR* Name)
{
    for (UEdGraphNode* Node : Graph->Nodes)
        if (auto* Found = Cast<UK2Node_CustomEvent>(Node); Found && Found->CustomFunctionName == FName(Name))
            return Found;
    return nullptr;
}
void DumpChain(UEdGraph* Graph, const TCHAR* EventName)
{
    UK2Node_CustomEvent* Entry = Event(Graph, EventName);
    if (!Entry)
    {
        UE_LOG(LogTemp, Warning, TEXT("STAGE1 no event %s"), EventName);
        return;
    }
    UE_LOG(LogTemp, Display, TEXT("STAGE1 ==== event %s ===="), EventName);
    TSet<UEdGraphNode*> Seen;
    TArray<UEdGraphNode*> Queue{Entry};
    while (Queue.Num() && Seen.Num() < 40)
    {
        UEdGraphNode* Node = Queue.Pop();
        if (Seen.Contains(Node))
            continue;
        Seen.Add(Node);
        UE_LOG(LogTemp, Display, TEXT("STAGE1 node %s | %s"), *Node->GetName(), *Describe(Node));
        for (UEdGraphPin* Pin : Node->Pins)
        {
            FString Links;
            for (UEdGraphPin* Linked : Pin->LinkedTo)
            {
                Links += FString::Printf(TEXT("%s.%s "), *Linked->GetOwningNode()->GetName(), *Linked->PinName.ToString());
                if (Pin->Direction == EGPD_Output && Pin->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec)
                    Queue.Add(Linked->GetOwningNode());
            }
            if (Links.IsEmpty() && Pin->DefaultValue.IsEmpty() && !Pin->DefaultObject)
                continue;
            UE_LOG(LogTemp, Display, TEXT("STAGE1      %s %s = %s%s"), Pin->Direction == EGPD_Input ? TEXT("in ") : TEXT("out"),
                   *Pin->PinName.ToString(), *Links,
                   Links.IsEmpty() ? *(Pin->DefaultObject ? GetNameSafe(Pin->DefaultObject) : Pin->DefaultValue) : TEXT(""));
        }
    }
}
void DumpMontages()
{
    for (const TCHAR* Path : DodgeMontages)
    {
        auto* Montage = LoadObject<UAnimMontage>(nullptr, Path);
        if (!Montage)
        {
            UE_LOG(LogTemp, Warning, TEXT("STAGE1 missing montage %s"), Path);
            continue;
        }
        UE_LOG(LogTemp, Display, TEXT("STAGE1 montage %s length=%.3f rate=%.2f played=%.3f"), *Montage->GetName(),
               Montage->GetPlayLength(), Montage->RateScale, Montage->GetPlayLength() / FMath::Max(.01f, Montage->RateScale));
        for (const FAnimNotifyEvent& Notify : Montage->Notifies)
            UE_LOG(LogTemp, Display, TEXT("STAGE1      notify %s %.3f -> %.3f"),
                   *GetNameSafe(Notify.NotifyStateClass ? (UObject*)Notify.NotifyStateClass : (UObject*)Notify.Notify),
                   Notify.GetTriggerTime(), Notify.GetEndTriggerTime());
    }
}

// =================================================================================================
//  Editing
// =================================================================================================

/** Dodge recovery is the single biggest gap to the reference: 0.79-1.11s committed, against ~0.25s. */
const float DodgeRateMultiplier = 1.4f;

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
    const FString To = FPaths::ProjectDir() / TEXT("Scripts/CombatStage1/Backup") / FPaths::GetCleanFilename(File);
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
UEdGraphNode* Next(UEdGraphPin* Exec)
{
    return !Exec || Exec->LinkedTo.IsEmpty() ? nullptr : Exec->LinkedTo[0]->GetOwningNode();
}
/** The i-frame window authored on a dodge montage; the cancel window starts where it ends. */
const FAnimNotifyEvent* IFrames(UAnimMontage* Montage)
{
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
        if (Cast<UVTGDodgeInvincibleNotify>(Event.NotifyStateClass))
            return &Event;
    return nullptr;
}
const FAnimNotifyEvent* CancelWindow(UAnimMontage* Montage)
{
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
        if (const auto* Bar = Cast<UVTGActionWindowNotify>(Event.NotifyStateClass); Bar && Bar->Window == EVTGActionWindow::Dodge)
            return &Event;
    return nullptr;
}

int32 Montages(bool bApply)
{
    for (const TCHAR* Path : DodgeMontages)
    {
        auto* Montage = LoadObject<UAnimMontage>(nullptr, Path);
        check(Montage);
        const FAnimNotifyEvent* Window = IFrames(Montage);
        checkf(Window, TEXT("%s has no i-frame notify to hang a cancel window off"), *Montage->GetName());
        const float RecoveryStart = Window->GetEndTriggerTime();
        if (bApply)
        {
            Backup(Montage);
            // Idempotent: the multiplier is applied once, against the rate this pass recorded first.
            if (!CancelWindow(Montage))
            {
                Montage->RateScale *= DodgeRateMultiplier;
                FAnimNotifyEvent Cancel;
                Cancel.NotifyStateClass = NewObject<UVTGActionWindowNotify>(Montage, NAME_None, RF_Transactional);
                Cancel.NotifyName = TEXT("Cancel Window");
                Cancel.TrackIndex = 0;
                Cancel.Link(Montage, RecoveryStart);
                Cancel.SetDuration(FMath::Max(.01f, Montage->GetPlayLength() - RecoveryStart));
                Cancel.EndLink.Link(Montage, Montage->GetPlayLength());
                Montage->Notifies.Add(Cancel);
                Montage->PostEditChange();
                Save(Montage);
            }
        }
        const FAnimNotifyEvent* Cancel = CancelWindow(Montage);
        const float Rate = FMath::Max(.01f, Montage->RateScale);
        UE_LOG(LogTemp, Display,
               TEXT("STAGE1 %s rate=%.2f played=%.3fs iframes %.3f-%.3f cancelFrom %.3fs (real)"), *Montage->GetName(),
               Rate, Montage->GetPlayLength() / Rate, Window->GetTriggerTime() / Rate, Window->GetEndTriggerTime() / Rate,
               Cancel ? Cancel->GetTriggerTime() / Rate : -1.f);
        if (bApply)
        {
            check(Cancel);
            // What the player feels is "when can I act again", and that is the cancel window.
            check(Cancel->GetTriggerTime() / Rate < .40f);
        }
    }
    return 0;
}

/** The gate that refuses a second dodge while one is playing. */
UK2Node_IfThenElse* DodgeGate(UEdGraph* Graph)
{
    UK2Node_CustomEvent* Entry = Event(Graph, TEXT("DodgeSystem"));
    check(Entry);
    UEdGraphNode* Node = Next(Pin(Entry, TEXT("then")));
    for (int32 Step = 0; Node && Step < 6; ++Step)
    {
        auto* Branch = Cast<UK2Node_IfThenElse>(Node);
        if (!Branch)
            return nullptr;
        for (UEdGraphPin* Source : Pin(Branch, TEXT("Condition"))->LinkedTo)
            if (Source->PinName == FName("IsDodging?") || Source->GetOwningNode()->IsA<UK2Node_CallFunction>())
                return Branch;
        Node = Next(Pin(Branch, TEXT("else")));
    }
    return nullptr;
}
UK2Node_CallFunction* LungeCall(UEdGraph* Graph)
{
    UK2Node_CustomEvent* Entry = Event(Graph, TEXT("ExcuteCombo"));
    check(Entry);
    for (UEdGraphNode* Node : Graph->Nodes)
        if (auto* Call = Cast<UK2Node_CallFunction>(Node);
            Call && Call->FunctionReference.GetMemberName() == FName("StartAttackLunge"))
            return Call;
    return nullptr;
}
/** The one node that parks the character for the whole swing; the lunge goes straight after it. */
UK2Node_CallFunction* MovementModeNode(UEdGraph* Graph)
{
    for (UEdGraphNode* Node : Graph->Nodes)
        if (auto* Call = Cast<UK2Node_CallFunction>(Node);
            Call && Call->FunctionReference.GetMemberName() == FName("SetMovementMode") &&
            Pin(Call, TEXT("NewMovementMode"))->DefaultValue == TEXT("MOVE_None") &&
            Next(Pin(Call, TEXT("then"))) && Next(Pin(Call, TEXT("then")))->GetClass()->GetName() == TEXT("K2Node_PlayMontage"))
            return Call;
    return nullptr;
}

int32 Player(bool bApply)
{
    auto* Blueprint = LoadObject<UBlueprint>(nullptr, PlayerBlueprint);
    check(Blueprint);
    UEdGraph* Graph = GraphNamed(Blueprint, TEXT("EventGraph"));
    check(Graph);
    const UEdGraphSchema_K2* Schema = GetDefault<UEdGraphSchema_K2>();
    UK2Node_IfThenElse* Gate = DodgeGate(Graph);
    checkf(Gate, TEXT("DodgeSystem no longer starts with the IsDodging? gate"));

    if (bApply)
    {
        // ---- a dodge in its recovery can be cancelled by the next one ---------------------------
        UEdGraphPin* Condition = Pin(Gate, TEXT("Condition"));
        check(!Condition->LinkedTo.IsEmpty());
        auto* Source = Cast<UK2Node_CallFunction>(Condition->LinkedTo[0]->GetOwningNode());
        if (!Source || Source->FunctionReference.GetMemberName() != FName("IsDodgeCommitted"))
        {
            UFunction* Committed = UVTGCombatStatics::StaticClass()->FindFunctionByName(TEXT("IsDodgeCommitted"));
            check(Committed);
            // Whatever drove the gate before - the IsDodging? flag, or an earlier shape of this pass -
            // is replaced outright, and anything it fed nothing else is taken out with it.
            TArray<UEdGraphNode*> Stale;
            for (UEdGraphNode* Node = Condition->LinkedTo[0]->GetOwningNode(); Node;)
            {
                Stale.Add(Node);
                UEdGraphNode* Upstream = nullptr;
                for (UEdGraphPin* Candidate : Node->Pins)
                    if (Candidate->Direction == EGPD_Input && !Candidate->LinkedTo.IsEmpty())
                        Upstream = Candidate->LinkedTo[0]->GetOwningNode();
                Node = Upstream;
            }
            Schema->BreakPinLinks(*Condition, true);
            auto* Check = AddCall(Graph, Committed, Gate, -300, 60);
            WireSelf(Graph, Check, TEXT("Actor"));
            check(Schema->TryCreateConnection(Pin(Check, TEXT("ReturnValue")), Condition));
            for (UEdGraphNode* Node : Stale)
                if (Node != Check && !Node->Pins.ContainsByPredicate([](UEdGraphPin* P)
                                                                    { return !P->LinkedTo.IsEmpty(); }))
                    Graph->RemoveNode(Node);
        }

        // ---- the swing carries the character into range ------------------------------------------
        if (!LungeCall(Graph))
        {
            UK2Node_CallFunction* Park = MovementModeNode(Graph);
            checkf(Park, TEXT("ExcuteCombo no longer parks the character before the montage"));
            UFunction* LungeFunction = UVTGCombatStatics::StaticClass()->FindFunctionByName(TEXT("StartAttackLunge"));
            check(LungeFunction);
            UEdGraphPin* Then = Pin(Park, TEXT("then"));
            UEdGraphPin* Montage = Then->LinkedTo[0];
            Schema->BreakPinLinks(*Then, true);
            auto* Lunge = AddCall(Graph, LungeFunction, Park, 0, 180);
            WireSelf(Graph, Lunge, TEXT("Attacker"));
            check(Schema->TryCreateConnection(Then, Pin(Lunge, TEXT("execute"))));
            check(Schema->TryCreateConnection(Pin(Lunge, TEXT("then")), Montage));
        }
    }

    // ---- verify ---------------------------------------------------------------------------------
    UEdGraphPin* Condition = Pin(Gate, TEXT("Condition"));
    auto* Check = Condition->LinkedTo.IsEmpty() ? nullptr : Cast<UK2Node_CallFunction>(Condition->LinkedTo[0]->GetOwningNode());
    const bool bGated = Check && Check->FunctionReference.GetMemberName() == FName("IsDodgeCommitted") &&
                        !Pin(Check, TEXT("Actor"))->LinkedTo.IsEmpty();
    UK2Node_CallFunction* Lunge = LungeCall(Graph);
    const bool bLungeWired = Lunge && !Pin(Lunge, TEXT("Attacker"))->LinkedTo.IsEmpty() &&
                             Next(Pin(Lunge, TEXT("then"))) && Next(Pin(Lunge, TEXT("then")))->GetClass()->GetName() == TEXT("K2Node_PlayMontage");
    UE_LOG(LogTemp, Display, TEXT("STAGE1 player gate=%d lunge=%d"), bGated, bLungeWired);
    if (!bApply)
    {
        check(bGated && bLungeWired);
        return 0;
    }
    check(bGated && bLungeWired);
    Backup(Blueprint);
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FCompilerResultsLog Results;
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
    UE_LOG(LogTemp, Display, TEXT("STAGE1 player compile errors=%d warnings=%d"), Results.NumErrors, Results.NumWarnings);
    if (Results.NumErrors || Blueprint->Status == BS_Error)
        return 20;
    Save(Blueprint);
    return 0;
}

int32 Inspect(UBlueprint* Blueprint)
{
    UEdGraph* Ubergraph = GraphNamed(Blueprint, TEXT("EventGraph"));
    check(Ubergraph);
    DumpChain(Ubergraph, TEXT("DodgeSystem"));
    DumpChain(Ubergraph, TEXT("ExcuteCombo"));
    if (UEdGraph* Dodge = GraphNamed(Blueprint, TEXT("DodgeCalculate")))
        DumpGraph(Dodge, TEXT("DodgeCalculate"));
    DumpMontages();
    return 0;
}

/** The lunge on a real spawned player, and the timings the dodge now actually plays at. */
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
        UWorld::CreateWorld(EWorldType::Game, false, TEXT("CombatStage1Test"), nullptr, true, ERHIFeatureLevel::Num, &Init);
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
    int32 Fail = 0;
    auto Expect = [&](bool OK, const TCHAR* What)
    {
        Fail += !OK;
        UE_LOG(LogTemp, Display, TEXT("STAGE1 TEST %s: %s"), OK ? TEXT("PASS") : TEXT("FAIL"), What);
    };
    // The lunge is driven from the component tick, so the test ticks the component, not the world.
    auto Tick = [&](float Seconds, int32 Steps)
    {
        for (int32 Step = 0; Step < Steps; ++Step)
            FVTGCombatStage1Regression::Tick(Component, Seconds / Steps);
    };
    auto PlaceTarget = [&](float Ahead)
    {
        auto* Target = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Spawn);
        // An actor with no root reports the world origin whatever you set, which would silently
        // put the target on top of the player and make every distance test pass for the wrong reason.
        auto* Root = NewObject<USceneComponent>(Target);
        Target->SetRootComponent(Root);
        Root->RegisterComponent();
        Target->SetActorLocation(Player->GetActorLocation() + Player->GetActorForwardVector() * Ahead);
        check(FMath::IsNearlyEqual(FVector::Dist2D(Target->GetActorLocation(), Player->GetActorLocation()), Ahead, 1.f));
        return Target;
    };
    const FVector Start = Player->GetActorLocation();

    AActor* Near = PlaceTarget(400.f);
    Component->StartAttackLunge(Near);
    Tick(Component->LungeDuration * 2.f, 8);
    const float Closed = FVector::Dist2D(Player->GetActorLocation(), Start);
    const float Gap = FVector::Dist2D(Player->GetActorLocation(), Near->GetActorLocation());
    UE_LOG(LogTemp, Display, TEXT("STAGE1 TEST lunge closed=%.1fcm gap=%.1fcm"), Closed, Gap);
    Expect(Closed > 200.f && Closed < 260.f, TEXT("the swing carries the character most of the way in"));
    Expect(FMath::Abs(Gap - Component->LungeStopDistance) < 25.f, TEXT("it stops at arm's length, not inside the target"));

    Player->SetActorLocation(Start);
    AActor* Far = PlaceTarget(900.f);
    Component->StartAttackLunge(Far);
    Tick(Component->LungeDuration * 2.f, 8);
    Expect(FVector::Dist2D(Player->GetActorLocation(), Start) < 1.f, TEXT("a target out of reach is not chased"));

    Player->SetActorLocation(Start);
    Component->StartAttackLunge(Near);
    Component->SetDodgeInvincible(true);
    Tick(Component->LungeDuration * 2.f, 8);
    Expect(FVector::Dist2D(Player->GetActorLocation(), Start) < 1.f, TEXT("a dodge takes the motion over from the lunge"));
    Component->SetDodgeInvincible(false);

    // Cancel windows are no longer counted from notify callbacks: they are read off the playing
    // montage's timeline by UVTGCombatComponent, and -run=VTGCombo -Test covers them.
    // The value is the user's to tune (VTGPlayerPresentation, Combat | Perfect Dodge); only its being set is a rule.
    Expect(Component->PerfectDodgeWindow > 0.f, TEXT("perfect dodge has a reward window"));

    // The re-dodge lock moved to UVTGCombatComponent (read off the dodge montage's Dodge bar);
    // -run=VTGCombo -Test covers it.

    UE_LOG(LogTemp, Display, TEXT("STAGE1 TEST failures=%d"), Fail);
    GEngine->DestroyWorldContext(World);
    World->DestroyWorld(false);
    return Fail ? 30 : 0;
}
} // namespace VTGCombatStage1

UVTGCombatStage1Commandlet::UVTGCombatStage1Commandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UVTGCombatStage1Commandlet::Main(const FString& Params)
{
    using namespace VTGCombatStage1;
    auto* Blueprint = LoadObject<UBlueprint>(nullptr, PlayerBlueprint);
    check(Blueprint);
    if (FParse::Param(*Params, TEXT("Inspect")))
        return Inspect(Blueprint);
    if (FParse::Param(*Params, TEXT("Apply")))
    {
        if (const int32 Bad = Montages(true))
            return Bad;
        if (const int32 Bad = Player(true))
            return Bad;
        return Tests(Blueprint);
    }
    if (FParse::Param(*Params, TEXT("Tests")))
        return Tests(Blueprint);
    if (const int32 Bad = Montages(false))
        return Bad;
    if (const int32 Bad = Player(false))
        return Bad;
    return Tests(Blueprint);
}
