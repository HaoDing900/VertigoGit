#include "VTGPostureCommandlet.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Blueprint/WidgetTree.h"
#include "Combat/VTGComboTree.h"
#include "Combat/VTGCombatPresentation.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Combat/VTGPosture.h"
#include "Combat/VTGStateCue.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/CapsuleComponent.h"
#include "Components/ProgressBar.h"
#include "Components/WidgetComponent.h"
#include "Engine/Blueprint.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"
#include "K2Node_CallFunction.h"
#include "K2Node_Event.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_VariableGet.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/StaticMeshActor.h"
#include "Builders/CubeBuilder.h"
#include "ActorFactories/ActorFactory.h"
#include "Engine/World.h"
#include "FileHelpers.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerStart.h"
#include "HAL/FileManager.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavMesh/RecastNavMesh.h"
#include "UObject/SavePackage.h"
#include "VTGInstanceOverrides.h"
#include "WidgetBlueprint.h"

namespace VTGPostureSetup
{
const TCHAR* TablePath = TEXT("/Game/Characters/DT_EnemyTypes");
const TCHAR* TreePaths[] = {TEXT("/Game/Characters/Sa/Anm/Combat/DA_ComboTree_Unarmed"),
                            TEXT("/Game/Characters/Sa/Anm/Sa_Hammer/DA_ComboTree_Hammer")};
const TCHAR* BarFighterPath = TEXT("/Game/Characters/NPC/GenericOnes/DrunkBarFightGuy/BP_Enm_BarFighter");
const TCHAR* HealthBarPath = TEXT("/Game/Widget/EnemyHealthBar/WBP_EnemyHealthBar");
const TCHAR* LabPath = TEXT("/Game/ThirdPerson/Maps/CombatLab/CombatLab1");
const TCHAR* AIBehaviorsPath = TEXT("/Game/AI/AIBehaviorSystem/Blueprint/Component/BP_AIBehaviorsComponent");
const TCHAR* AIBasePath = TEXT("/Game/AI/AIBehaviorSystem/Blueprint/AI/BP_AI_Base");
const TCHAR* BossBehaviorPath = TEXT("/Game/AI/BossAIToolkit/Blueprints/BPC_Boss_Behavior");
const FName HumanRow(TEXT("Human"));
const TCHAR* CueTablePath = TEXT("/Game/Characters/DT_CombatStateCues");
const FName BreakCueRow(TEXT("DefaultGlassBreak")); // what an empty BreakCue plays (UVTGStateCues::DefaultBreakCue)
const TCHAR* BreakSoundPath = TEXT("/Game/SFX/Combat/SFX_Combat_GlassBreakStance.SFX_Combat_GlassBreakStance");
const TCHAR* BreakEffectPath = TEXT("/Game/Resource/VFX/BloodPack/Burst/Niagara/NS_GlassBurst.NS_GlassBurst");
const FName GuardCueRow(TEXT("GuardBlock"));
const FName ArmorCueRow(TEXT("CounterArmor"));
// A blocked blow still lands - this replaces its impact effect with a smaller one, so it reads as "less".
const TCHAR* GuardEffectPath = TEXT("/Game/VFX/SlashTrail_SoftTofu/Niagara/Sa_HitOnBlock.Sa_HitOnBlock");
const TCHAR* GuardMontagePath = TEXT("/Game/AnimationAsset/HitReact/AM_HitBlock");
const TCHAR* HitMontagePaths[] = {TEXT("/Game/AnimationAsset/HitReact/AM_HitReact_Front"), TEXT("/Game/AnimationAsset/HitReact/AM_HitReact_Back"),
                                  TEXT("/Game/AnimationAsset/HitReact/AM_HitReact_Left"), TEXT("/Game/AnimationAsset/HitReact/AM_HitReact_Right")};
// The bar fighter's own two attacks; the counter is one of them.
const TCHAR* CounterCandidates[] = {TEXT("/Game/AnimationAsset/UnarmedFight/A_UnarmedFightingAnimationsV1_10_IP_Montage"),
                                    TEXT("/Game/AnimationAsset/UnarmedFight/A_UnarmedFightingAnimationsV1_2_IP1_Montage")};
const TCHAR* CounterSeedPath = CounterCandidates[1]; // one punch, 1.33s; the other is a 3.8s string
const FName UniHitMontageVar(TEXT("Uni Hit Montage to Play"));
const FName ResolveFunction(TEXT("ResolveIncomingHit"));
const FName HealthBarReference(TEXT("ProgressBar_Instant"));

// Starting values, written only where nothing is there yet. Derived in Docs/Combat/Posture.md from the
// Combat Ref1 clip: a human breaks after about 2 s of steady unarmed pressure and stays down 2 s.
struct FStartingPosture
{
    const TCHAR* Type;
    float Posture;
};
const FStartingPosture AttackPosture[] = {{TEXT("LeftLight"), 10.f},  {TEXT("LeftHeavy"), 25.f},   {TEXT("RightLight"), 10.f},
                                          {TEXT("RightHeavy"), 15.f}, {TEXT("HammerLight"), 15.f}, {TEXT("HammerHeavy"), 35.f}};

FVTGEnemyTypeRow Row(float Max, float Delay, float Regen, EVTGPostureBreak Break, float Seconds, bool bBar)
{
    FVTGEnemyTypeRow Out;
    Out.MaxPosture = Max;
    Out.RegenDelay = Delay;
    Out.RegenPerSecond = Regen;
    Out.Break = Break;
    Out.BreakSeconds = Seconds;
    Out.bShowPostureBar = bBar;
    return Out;
}
TArray<TPair<FName, FVTGEnemyTypeRow>> StartingRows()
{
    return {{HumanRow, Row(80.f, 1.5f, 30.f, EVTGPostureBreak::Execution, 2.f, true)},
            {TEXT("Egg"), Row(100.f, 1.5f, 30.f, EVTGPostureBreak::None, 2.f, false)},
            {TEXT("SewerBoss"), Row(250.f, 2.f, 25.f, EVTGPostureBreak::FreeHits, 2.5f, true)}};
}

void Backup(const UPackage* Package)
{
    const FString Name = Package->GetName();
    const bool bMap = Package->ContainsMap();
    const FString Extension = bMap ? FPackageName::GetMapPackageExtension() : FPackageName::GetAssetPackageExtension();
    const FString To = FPaths::ProjectDir() / TEXT("Scripts/Posture/Backup") / Name.RightChop(1) + Extension;
    const FString From = FPackageName::LongPackageNameToFilename(Name, Extension);
    if (IFileManager::Get().FileExists(*From) && !IFileManager::Get().FileExists(*To))
        IFileManager::Get().Copy(*To, *From);
}

bool SaveAll(TArray<UPackage*> Packages)
{
    return Packages.IsEmpty() || UEditorLoadingAndSavingUtils::SavePackages(Packages, /*bOnlyDirty*/ false);
}

bool Compile(UBlueprint* Blueprint)
{
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection);
    if (Blueprint->Status == BS_Error)
    {
        UE_LOG(LogTemp, Error, TEXT("POSTURE %s does not compile"), *Blueprint->GetName());
        return false;
    }
    return true;
}

UVTGPostureComponent* PostureOf(UClass* Class)
{
    for (UActorComponent* Template : VTGInstanceOverrides::EffectiveTemplates(Class))
        if (auto* Posture = Cast<UVTGPostureComponent>(Template))
            return Posture;
    return nullptr;
}

/** The child of the health widget's root canvas that holds the health bar: the rect the posture bar sits under. */
UCanvasPanelSlot* HealthBarSlot(UWidgetBlueprint* Widget)
{
    UWidget* Found = Widget->WidgetTree->FindWidget(HealthBarReference);
    while (Found && Found->Slot && !Cast<UCanvasPanelSlot>(Found->Slot))
        Found = Found->GetParent();
    return Found ? Cast<UCanvasPanelSlot>(Found->Slot) : nullptr;
}

FString Layout(const UCanvasPanelSlot* Slot)
{
    const FAnchorData Data = Slot->GetLayout();
    return FString::Printf(TEXT("anchors (%.2f,%.2f)-(%.2f,%.2f) offsets L%.1f T%.1f R%.1f B%.1f align (%.2f,%.2f)"),
                           Data.Anchors.Minimum.X, Data.Anchors.Minimum.Y, Data.Anchors.Maximum.X, Data.Anchors.Maximum.Y,
                           Data.Offsets.Left, Data.Offsets.Top, Data.Offsets.Right, Data.Offsets.Bottom, Data.Alignment.X,
                           Data.Alignment.Y);
}

TArray<UBlueprint*> Enemies()
{
    IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
    TArray<FAssetData> Assets;
    Registry.GetAssetsByPath(TEXT("/Game/Characters"), Assets, true);
    TArray<UBlueprint*> Out;
    for (const FAssetData& Asset : Assets)
    {
        const FString Name = Asset.AssetName.ToString();
        if (Asset.PackagePath.ToString().Contains(TEXT("BackUp")) || Asset.AssetClassPath != UBlueprint::StaticClass()->GetClassPathName() ||
            !(Name.StartsWith(TEXT("BP_Enm")) || Name.StartsWith(TEXT("BP_Boss")) || Name.StartsWith(TEXT("BP_SeaMonster"))))
            continue;
        if (auto* Blueprint = Cast<UBlueprint>(Asset.GetAsset()); Blueprint && Blueprint->GeneratedClass)
            Out.Add(Blueprint);
    }
    return Out;
}

// ---- read-only -------------------------------------------------------------------------------

// ---- guard: BP_AI_Base's damage event asks the posture component about each hit -------------------

UEdGraph* AIBaseEventGraph(UBlueprint* Base)
{
    return Base && Base->UbergraphPages.Num() ? Base->UbergraphPages[0] : nullptr;
}

UK2Node_CallFunction* FindResolve(UEdGraph* Graph)
{
    for (UEdGraphNode* Node : Graph ? Graph->Nodes : TArray<TObjectPtr<UEdGraphNode>>())
        if (auto* Call = Cast<UK2Node_CallFunction>(Node); Call && Call->FunctionReference.GetMemberName() == ResolveFunction)
            return Call;
    return nullptr;
}

/** Wired = the call exists and its three answers are all used. */
bool ResolveIsWired(UEdGraph* Graph)
{
    const UK2Node_CallFunction* Call = FindResolve(Graph);
    auto Used = [Call](const TCHAR* Pin) {
        const UEdGraphPin* Found = Call ? Call->FindPin(Pin) : nullptr;
        return Found && Found->LinkedTo.Num() > 0;
    };
    return Call && Used(TEXT("ReturnValue")) && Used(TEXT("HitMontage")) && Used(TEXT("bReact")) && Used(TEXT("execute"));
}

bool IsVariableGet(const UEdGraphPin* Pin, FName Variable)
{
    const auto* Get = Pin ? Cast<UK2Node_VariableGet>(Pin->GetOwningNode()) : nullptr;
    return Get && Get->GetVarName() == Variable;
}

/** The "Dead?" branch whose false side starts the hit reaction (Hit Stop first). */
UK2Node_IfThenElse* FindReactionBranch(UEdGraph* Graph)
{
    UK2Node_IfThenElse* Found = nullptr;
    int32 Count = 0;
    for (UEdGraphNode* Node : Graph->Nodes)
    {
        auto* Branch = Cast<UK2Node_IfThenElse>(Node);
        if (!Branch)
            continue;
        const UEdGraphPin* Condition = Branch->GetConditionPin();
        const UEdGraphPin* Else = Branch->GetElsePin();
        if (!Condition || Condition->LinkedTo.Num() != 1 || !IsVariableGet(Condition->LinkedTo[0], TEXT("Dead?")) || !Else || Else->LinkedTo.Num() != 1)
            continue;
        const auto* Next = Cast<UK2Node_CallFunction>(Else->LinkedTo[0]->GetOwningNode());
        if (Next && Next->FunctionReference.GetMemberName().ToString().Replace(TEXT(" "), TEXT("")).StartsWith(TEXT("HitStop")))
        {
            Found = Branch;
            ++Count;
        }
    }
    return Count == 1 ? Found : nullptr;
}

template <class T> T* Spawn(UEdGraph* Graph, int32 X, int32 Y, TFunctionRef<void(T*)> Setup)
{
    T* Node = NewObject<T>(Graph);
    Setup(Node);
    Node->NodePosX = X;
    Node->NodePosY = Y;
    Graph->AddNode(Node, false, false);
    Node->CreateNewGuid();
    Node->PostPlacedNewNode();
    Node->AllocateDefaultPins();
    return Node;
}

bool HookAIBase(TArray<UPackage*>& Save, int32& Changed)
{
    UBlueprint* Base = LoadObject<UBlueprint>(nullptr, AIBasePath);
    UEdGraph* Graph = AIBaseEventGraph(Base);
    if (!Graph)
        return false;
    if (FindResolve(Graph))
        return ResolveIsWired(Graph);

    UK2Node_Event* Event = nullptr;
    for (UEdGraphNode* Node : Graph->Nodes)
        if (auto* Each = Cast<UK2Node_Event>(Node); Each && Each->EventReference.GetMemberName() == FName("ReceiveAnyDamage"))
            Event = Each;
    UEdGraphPin* EventDamage = Event ? Event->FindPin(TEXT("Damage")) : nullptr;
    UEdGraphPin* EventCauser = Event ? Event->FindPin(TEXT("DamageCauser")) : nullptr;
    UEdGraphPin* EventThen = Event ? Event->FindPin(UEdGraphSchema_K2::PN_Then) : nullptr;
    UEdGraphPin* MontagePin = nullptr;
    int32 MontageUsers = 0;
    for (UEdGraphNode* Node : Graph->Nodes)
        if (UEdGraphPin* Pin = Node->FindPin(TEXT("MontageToPlay")); Pin && Pin->LinkedTo.Num() == 1 && IsVariableGet(Pin->LinkedTo[0], UniHitMontageVar))
        {
            MontagePin = Pin;
            ++MontageUsers;
        }
    UK2Node_IfThenElse* Reaction = FindReactionBranch(Graph);
    if (!EventDamage || !EventCauser || !EventThen || EventThen->LinkedTo.Num() != 1 || MontageUsers != 1 || !Reaction)
    {
        UE_LOG(LogTemp, Error, TEXT("POSTURE BP_AI_Base's damage event is not the shape the guard hooks into: event %d, montage users %d, reaction branch %d"),
               Event != nullptr, MontageUsers, Reaction != nullptr);
        return false;
    }

    Backup(Base->GetOutermost());
    Base->Modify();
    Graph->Modify();
    const UEdGraphSchema_K2* Schema = GetDefault<UEdGraphSchema_K2>();
    UFunction* Function = UVTGPostureComponent::StaticClass()->FindFunctionByName(ResolveFunction);
    check(Function);
    auto* Call = Spawn<UK2Node_CallFunction>(Graph, Event->NodePosX + 260, Event->NodePosY + 200,
                                             [Function](UK2Node_CallFunction* Node) { Node->SetFromFunction(Function); });
    auto* Default = Spawn<UK2Node_VariableGet>(Graph, Call->NodePosX - 300, Call->NodePosY + 160,
                                               [](UK2Node_VariableGet* Node) { Node->VariableReference.SetSelfMember(UniHitMontageVar); });

    // Exec: event -> resolve -> whatever ran first before.
    UEdGraphPin* Rest = EventThen->LinkedTo[0];
    EventThen->BreakAllPinLinks();
    bool bOK = Schema->TryCreateConnection(EventThen, Call->GetExecPin());
    bOK &= Schema->TryCreateConnection(Call->GetThenPin(), Rest);
    // Everything that read the raw damage now reads the resolved damage.
    TArray<UEdGraphPin*> Readers = EventDamage->LinkedTo;
    for (UEdGraphPin* Reader : Readers)
    {
        EventDamage->BreakLinkTo(Reader);
        bOK &= Schema->TryCreateConnection(Call->GetReturnValuePin(), Reader);
    }
    bOK &= Schema->TryCreateConnection(EventDamage, Call->FindPinChecked(TEXT("Damage")));
    bOK &= Schema->TryCreateConnection(EventCauser, Call->FindPinChecked(TEXT("Causer")));
    bOK &= Schema->TryCreateConnection(Default->FindPinChecked(UniHitMontageVar), Call->FindPinChecked(TEXT("DefaultHitMontage")));
    // The hit montage is the resolved one (by side), falling back to the enemy's own.
    MontagePin->BreakAllPinLinks();
    bOK &= Schema->TryCreateConnection(Call->FindPinChecked(TEXT("HitMontage")), MontagePin);
    // No reaction at all (hit stop, montage, Hitted, knock-back) when the hit is blocked or armored.
    auto* Gate = Spawn<UK2Node_IfThenElse>(Graph, Reaction->NodePosX - 220, Reaction->NodePosY, [](UK2Node_IfThenElse*) {});
    UEdGraphPin* ReactionIn = Reaction->GetExecPin();
    TArray<UEdGraphPin*> Incoming = ReactionIn->LinkedTo;
    for (UEdGraphPin* From : Incoming)
    {
        From->BreakLinkTo(ReactionIn);
        bOK &= Schema->TryCreateConnection(From, Gate->GetExecPin());
    }
    bOK &= Schema->TryCreateConnection(Gate->GetThenPin(), ReactionIn);
    bOK &= Schema->TryCreateConnection(Call->FindPinChecked(TEXT("bReact")), Gate->GetConditionPin());
    if (!bOK)
    {
        UE_LOG(LogTemp, Error, TEXT("POSTURE could not wire ResolveIncomingHit into BP_AI_Base"));
        return false;
    }
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Base);
    if (!Compile(Base))
        return false;
    if (UBlueprint* BarFighter = LoadObject<UBlueprint>(nullptr, BarFighterPath); !BarFighter || !Compile(BarFighter))
        return false;
    Save.AddUnique(Base->GetOutermost());
    ++Changed;
    UE_LOG(LogTemp, Display, TEXT("POSTURE BP_AI_Base's damage event now asks ResolveIncomingHit (%d damage readers moved)"), Readers.Num());
    return ResolveIsWired(Graph);
}

void EnsureGuardCueRows(TArray<UPackage*>& Save, int32& Changed)
{
    UDataTable* Cues = LoadObject<UDataTable>(nullptr, CueTablePath);
    if (!Cues)
        return;
    bool bTouched = false;
    for (const FName Row : {GuardCueRow, ArmorCueRow})
        if (!Cues->FindRowUnchecked(Row))
        {
            if (!bTouched)
                Backup(Cues->GetOutermost());
            Cues->AddRow(Row, FVTGStateCueRow()); // empty on purpose: a hook for the sound and effect
            bTouched = true;
            ++Changed;
            UE_LOG(LogTemp, Display, TEXT("POSTURE cue row %s added (empty)"), *Row.ToString());
        }
    // The block's impact effect, only while nobody has picked one.
    if (auto* Guard = Cues->FindRow<FVTGStateCueRow>(GuardCueRow, TEXT("guard cue"), false); Guard && Guard->Effect.IsNull())
    {
        if (!bTouched)
            Backup(Cues->GetOutermost());
        Guard->Effect = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(GuardEffectPath));
        bTouched = true;
        ++Changed;
        UE_LOG(LogTemp, Display, TEXT("POSTURE cue row %s effect -> %s"), *GuardCueRow.ToString(), GuardEffectPath);
    }
    if (bTouched)
    {
        Cues->MarkPackageDirty();
        Save.AddUnique(Cues->GetOutermost());
    }
}

/** The human row's guard and hit reactions - only while every one of them is still untouched. */
void SeedGuard(UDataTable* Types, TArray<UPackage*>& Save, int32& Changed)
{
    UDataTable* Cues = LoadObject<UDataTable>(nullptr, CueTablePath);
    FVTGEnemyTypeRow* Human = Types ? Types->FindRow<FVTGEnemyTypeRow>(HumanRow, TEXT("Seed"), false) : nullptr;
    if (!Human || !Cues)
        return;
    bool bTouched = false;
    auto Touch = [&] {
        if (!bTouched)
            Backup(Types->GetOutermost());
        bTouched = true;
        ++Changed;
    };
    if (Human->GuardAfterHits == 0 && Human->GuardMontage.IsNull() && Human->CounterMontage.IsNull())
    {
        Touch();
        Human->GuardAfterHits = 3;
        Human->GuardHitGap = 1.f;
        Human->GuardSeconds = .8f;
        Human->GuardPostureMultiplier = 1.25f;
        Human->GuardFinisherPostureMultiplier = 2.5f;
        Human->GuardMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(FString(GuardMontagePath) + TEXT(".AM_HitBlock")));
        Human->CounterMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(FString(CounterSeedPath) + TEXT(".") + FPackageName::GetShortName(CounterSeedPath)));
        Human->GuardCue.DataTable = Cues;
        Human->GuardCue.RowName = GuardCueRow;
        Human->ArmorCue.DataTable = Cues;
        Human->ArmorCue.RowName = ArmorCueRow;
        UE_LOG(LogTemp, Display, TEXT("POSTURE Human guard seeded, counter %s"), CounterSeedPath);
    }
    if (Human->HitFront.IsNull() && Human->HitBack.IsNull() && Human->HitLeft.IsNull() && Human->HitRight.IsNull())
    {
        Touch();
        TSoftObjectPtr<UAnimMontage>* Sides[] = {&Human->HitFront, &Human->HitBack, &Human->HitLeft, &Human->HitRight};
        for (int32 Side = 0; Side < 4; ++Side)
            *Sides[Side] = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(FString(HitMontagePaths[Side]) + TEXT(".") + FPackageName::GetShortName(HitMontagePaths[Side])));
        UE_LOG(LogTemp, Display, TEXT("POSTURE Human hit reactions seeded (four sides)"));
    }
    if (bTouched)
    {
        Types->MarkPackageDirty();
        Save.AddUnique(Types->GetOutermost());
    }
}

void InspectGuard()
{
    if (const UDataTable* Table = LoadObject<UDataTable>(nullptr, TablePath))
        Table->ForeachRow<FVTGEnemyTypeRow>(TEXT("Inspect"), [](const FName& Name, const FVTGEnemyTypeRow& R) {
            UE_LOG(LogTemp, Display, TEXT("POSTURE guard %s: after %d hits (gap %.2fs), up %.2fs, posture x%.2f / finisher x%.2f, guard %s, counter %s, hits %s|%s|%s|%s"),
                   *Name.ToString(), R.GuardAfterHits, R.GuardHitGap, R.GuardSeconds, R.GuardPostureMultiplier, R.GuardFinisherPostureMultiplier,
                   *R.GuardMontage.GetAssetName(), *R.CounterMontage.GetAssetName(), *R.HitFront.GetAssetName(), *R.HitBack.GetAssetName(),
                   *R.HitLeft.GetAssetName(), *R.HitRight.GetAssetName());
        });
    for (const TCHAR* Path : TreePaths)
        if (const UVTGComboTree* Tree = LoadObject<UVTGComboTree>(nullptr, Path))
            UE_LOG(LogTemp, Display, TEXT("POSTURE weapon %s: guard lets %.0f%% of damage through"), *Tree->GetName(), Tree->GuardDamageScale * 100.f);
    for (const TCHAR* Path : CounterCandidates)
        if (const UAnimMontage* Montage = LoadObject<UAnimMontage>(nullptr, Path))
            UE_LOG(LogTemp, Display, TEXT("POSTURE counter candidate %s: %.2fs long, rate %.2f, hit window opens at %.2fs"), *Montage->GetName(),
                   Montage->GetPlayLength(), Montage->RateScale, UVTGPostureComponent::HitWindowStart(Montage));
    for (const TCHAR* Path : HitMontagePaths)
        if (const UAnimMontage* Montage = LoadObject<UAnimMontage>(nullptr, Path))
            UE_LOG(LogTemp, Display, TEXT("POSTURE hit montage %s: %.2fs, skeleton %s"), *Montage->GetName(), Montage->GetPlayLength(), *GetNameSafe(Montage->GetSkeleton()));
    if (UBlueprint* BarFighter = LoadObject<UBlueprint>(nullptr, BarFighterPath); BarFighter && BarFighter->GeneratedClass)
    {
        const UObject* CDO = BarFighter->GeneratedClass->GetDefaultObject();
        const auto* Point = CastField<FBoolProperty>(CDO->GetClass()->FindPropertyByName(TEXT("UsePointDamage?")));
        const auto* Uni = CastField<FObjectPropertyBase>(CDO->GetClass()->FindPropertyByName(UniHitMontageVar));
        UE_LOG(LogTemp, Display, TEXT("POSTURE bar fighter: UsePointDamage? %s, own hit montage %s"),
               Point ? (Point->GetPropertyValue_InContainer(CDO) ? TEXT("true") : TEXT("false")) : TEXT("missing"),
               Uni ? *GetNameSafe(Uni->GetObjectPropertyValue_InContainer(CDO)) : TEXT("missing"));
    }
    UBlueprint* Base = LoadObject<UBlueprint>(nullptr, AIBasePath);
    UEdGraph* Graph = AIBaseEventGraph(Base);
    UE_LOG(LogTemp, Display, TEXT("POSTURE BP_AI_Base damage event asks ResolveIncomingHit: %s"),
           !FindResolve(Graph) ? TEXT("no") : ResolveIsWired(Graph) ? TEXT("yes, wired") : TEXT("PRESENT BUT NOT WIRED"));
}

void Inspect()
{
    InspectGuard();
    if (const UDataTable* Table = LoadObject<UDataTable>(nullptr, TablePath))
        Table->ForeachRow<FVTGEnemyTypeRow>(TEXT("Inspect"), [](const FName& Name, const FVTGEnemyTypeRow& R) {
            UE_LOG(LogTemp, Display, TEXT("POSTURE row %s: max %.0f, regen after %.1fs at %.0f/s, break %s for %.1fs, bar %d, montage %s, cue %s"),
                   *Name.ToString(), R.MaxPosture, R.RegenDelay, R.RegenPerSecond, *UEnum::GetValueAsString(R.Break), R.BreakSeconds,
                   R.bShowPostureBar, *R.BreakMontage.ToString(), *R.BreakCue.RowName.ToString());
        });
    else
        UE_LOG(LogTemp, Display, TEXT("POSTURE no %s yet"), TablePath);
    if (const UDataTable* Cues = LoadObject<UDataTable>(nullptr, CueTablePath))
        Cues->ForeachRow<FVTGStateCueRow>(TEXT("Inspect"), [](const FName& Name, const FVTGStateCueRow& R) {
            UE_LOG(LogTemp, Display, TEXT("POSTURE cue %s: sound %s x%.2f, effect %s x%.2f, socket %s, offset %s, follow %d"), *Name.ToString(),
                   *R.Sound.ToString(), R.Volume, *R.Effect.ToString(), R.EffectScale, *R.Socket.ToString(), *R.Offset.ToString(), R.bFollow);
        });

    for (const TCHAR* Path : TreePaths)
        if (const UVTGComboTree* Tree = LoadObject<UVTGComboTree>(nullptr, Path))
            for (const FVTGAttackType& Type : Tree->AttackTypes)
                UE_LOG(LogTemp, Display, TEXT("POSTURE %s %s: damage %.0f posture %.0f"), *Tree->GetName(), *Type.Name.ToString(),
                       Type.Damage, Type.Posture);

    for (UBlueprint* Enemy : Enemies())
    {
        const UVTGPostureComponent* Posture = PostureOf(Enemy->GeneratedClass);
        UE_LOG(LogTemp, Display, TEXT("POSTURE enemy %s: %s"), *Enemy->GetName(),
               Posture ? *FString::Printf(TEXT("row %s"), *Posture->EnemyType.RowName.ToString()) : TEXT("no posture component"));
    }

    if (UBlueprint* BarFighter = LoadObject<UBlueprint>(nullptr, BarFighterPath))
    {
        const UObject* CDO = BarFighter->GeneratedClass->GetDefaultObject();
        const FNumericProperty* Health = CastField<FNumericProperty>(BarFighter->GeneratedClass->FindPropertyByName(UVTGPostureComponent::KitAIHealth));
        UE_LOG(LogTemp, Display, TEXT("POSTURE BarFighter CurrentHealth default %s"),
               Health ? *FString::SanitizeFloat(Health->GetFloatingPointPropertyValue(Health->ContainerPtrToValuePtr<void>(CDO))) : TEXT("?"));
        for (UActorComponent* Template : VTGInstanceOverrides::EffectiveTemplates(BarFighter->GeneratedClass))
            if (const auto* Widget = Cast<UWidgetComponent>(Template))
                UE_LOG(LogTemp, Display, TEXT("POSTURE BarFighter widget %s class %s draw %s space %d"), *Widget->GetName(),
                       *GetNameSafe(Widget->GetWidgetClass()), *Widget->GetDrawSize().ToString(), int32(Widget->GetWidgetSpace()));
    }

    if (UWidgetBlueprint* Widget = LoadObject<UWidgetBlueprint>(nullptr, HealthBarPath))
        Widget->WidgetTree->ForEachWidget([](UWidget* Each) {
            UE_LOG(LogTemp, Display, TEXT("POSTURE widget %s (%s) parent %s %s"), *Each->GetName(), *Each->GetClass()->GetName(),
                   *GetNameSafe(Each->GetParent()), Cast<UCanvasPanelSlot>(Each->Slot) ? *Layout(Cast<UCanvasPanelSlot>(Each->Slot)) : TEXT(""));
        });

    UWorld* Lab = LoadObject<UWorld>(nullptr, LabPath);
    for (const ULevel* Level : VTGInstanceOverrides::LevelsOf(LabPath))
        for (const AActor* Actor : Level->Actors)
            if (Actor && (Actor->IsA<APlayerStart>() || Actor->IsA<ANavMeshBoundsVolume>() || Actor->IsA<ARecastNavMesh>() ||
                          VTGInstanceOverrides::IsCombatClass(Actor->GetClass())))
            {
                const USceneComponent* Root = Actor->GetRootComponent();
                UE_LOG(LogTemp, Display, TEXT("POSTURE lab %s (%s) at %s yaw %.0f scale %s"), *Actor->GetActorLabel(), *Actor->GetClass()->GetName(),
                       Root ? *Root->GetRelativeLocation().ToString() : TEXT("?"), Root ? Root->GetRelativeRotation().Yaw : 0.f,
                       Root ? *Root->GetRelativeScale3D().ToString() : TEXT("?"));
            }
    (void)Lab;
    if (UWorld* Editor = UEditorLoadingAndSavingUtils::LoadMap(LabPath))
    {
        const APlayerStart* Start = nullptr;
        for (AActor* Actor : Editor->PersistentLevel->Actors)
            if (!Start)
                Start = Cast<APlayerStart>(Actor);
        for (AActor* Actor : Editor->PersistentLevel->Actors)
            if (const auto* Mesh = Cast<AStaticMeshActor>(Actor); Mesh && Start)
            {
                const FBox Box = Mesh->GetComponentsBoundingBox(true);
                if (Box.IsValid && FVector::Dist2D(Box.GetCenter(), Start->GetActorLocation()) < 6000.f)
                    UE_LOG(LogTemp, Display, TEXT("POSTURE lab mesh %s (%s) min %s max %s"), *Mesh->GetActorLabel(),
                           *GetNameSafe(Mesh->GetStaticMeshComponent()->GetStaticMesh()), *Box.Min.ToString(), *Box.Max.ToString());
            }
    }
}

// ---- write -----------------------------------------------------------------------------------

UDataTable* EnsureTable(TArray<UPackage*>& Save, int32& Changed)
{
    UDataTable* Table = LoadObject<UDataTable>(nullptr, TablePath);
    if (!Table)
    {
        UPackage* Package = CreatePackage(TablePath);
        Table = NewObject<UDataTable>(Package, FName(FPackageName::GetShortName(TablePath)), RF_Public | RF_Standalone | RF_Transactional);
        Table->RowStruct = FVTGEnemyTypeRow::StaticStruct();
        FAssetRegistryModule::AssetCreated(Table);
        UE_LOG(LogTemp, Display, TEXT("POSTURE created %s"), TablePath);
    }
    else
        Backup(Table->GetOutermost());
    check(Table->RowStruct == FVTGEnemyTypeRow::StaticStruct());
    bool bTouched = false;
    for (const TPair<FName, FVTGEnemyTypeRow>& Each : StartingRows())
        if (!Table->FindRowUnchecked(Each.Key))
        {
            Table->AddRow(Each.Key, Each.Value);
            bTouched = true;
            ++Changed;
            UE_LOG(LogTemp, Display, TEXT("POSTURE added row %s"), *Each.Key.ToString());
        }
    if (bTouched)
    {
        Table->MarkPackageDirty();
        Save.AddUnique(Table->GetOutermost());
    }
    return Table;
}

void SeedAttackTypes(TArray<UPackage*>& Save, int32& Changed)
{
    const float Default = FVTGAttackType().Posture;
    for (const TCHAR* Path : TreePaths)
    {
        UVTGComboTree* Tree = LoadObject<UVTGComboTree>(nullptr, Path);
        check(Tree);
        bool bTouched = false;
        for (FVTGAttackType& Type : Tree->AttackTypes)
            for (const FStartingPosture& Start : AttackPosture)
                if (Type.Name == FName(Start.Type) && FMath::IsNearlyEqual(Type.Posture, Default) && !FMath::IsNearlyEqual(Start.Posture, Default))
                {
                    if (!bTouched)
                        Backup(Tree->GetOutermost()), Tree->Modify();
                    Type.Posture = Start.Posture;
                    bTouched = true;
                    ++Changed;
                    UE_LOG(LogTemp, Display, TEXT("POSTURE %s %s posture = %.0f"), *Tree->GetName(), Start.Type, Start.Posture);
                }
        if (bTouched)
        {
            Tree->MarkPackageDirty();
            Save.AddUnique(Tree->GetOutermost());
        }
    }
}

bool GiveBarFighterPosture(UDataTable* Table, TArray<UPackage*>& Save, int32& Changed)
{
    UBlueprint* BarFighter = LoadObject<UBlueprint>(nullptr, BarFighterPath);
    check(BarFighter && BarFighter->SimpleConstructionScript);
    if (PostureOf(BarFighter->GeneratedClass))
        return true;
    Backup(BarFighter->GetOutermost());
    BarFighter->Modify();
    USCS_Node* Node = BarFighter->SimpleConstructionScript->CreateNode(UVTGPostureComponent::StaticClass(), TEXT("Posture"));
    auto* Template = CastChecked<UVTGPostureComponent>(Node->ComponentTemplate);
    Template->EnemyType.DataTable = Table;
    Template->EnemyType.RowName = HumanRow;
    BarFighter->SimpleConstructionScript->AddNode(Node);
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BarFighter);
    if (!Compile(BarFighter))
        return false;
    Save.AddUnique(BarFighter->GetOutermost());
    ++Changed;
    UE_LOG(LogTemp, Display, TEXT("POSTURE BP_Enm_BarFighter: Posture component on row Human"));
    return true;
}

bool AddPostureBar(TArray<UPackage*>& Save, int32& Changed)
{
    UWidgetBlueprint* Widget = LoadObject<UWidgetBlueprint>(nullptr, HealthBarPath);
    check(Widget);
    if (Widget->WidgetTree->FindWidget(UVTGPostureComponent::BarWidgetName))
        return true;
    UCanvasPanelSlot* Reference = HealthBarSlot(Widget);
    auto* Canvas = Reference ? Cast<UCanvasPanel>(Reference->Parent) : nullptr;
    auto* Health = Cast<UProgressBar>(Widget->WidgetTree->FindWidget(HealthBarReference));
    if (!Canvas || !Health)
    {
        UE_LOG(LogTemp, Error, TEXT("POSTURE %s: no %s on a canvas - place the posture bar by hand"), HealthBarPath,
               *HealthBarReference.ToString());
        return false;
    }
    FAnchorData Layout = Reference->GetLayout();
    if (!FMath::IsNearlyEqual(Layout.Anchors.Minimum.Y, Layout.Anchors.Maximum.Y))
    {
        UE_LOG(LogTemp, Error, TEXT("POSTURE %s: the health bar stretches vertically - place the posture bar by hand"), HealthBarPath);
        return false;
    }
    Backup(Widget->GetOutermost());
    Widget->Modify();
    auto* Bar = Widget->WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), UVTGPostureComponent::BarWidgetName);
    // Same look as the health bar, thinner and quieter: it must read as secondary at a glance.
    FProgressBarStyle Style = Health->GetWidgetStyle();
    Style.BackgroundImage.TintColor = FSlateColor(FLinearColor(0.f, 0.f, 0.f, .35f));
    Bar->SetWidgetStyle(Style);
    Bar->SetFillColorAndOpacity(FLinearColor(1.f, .78f, .35f, .7f));
    Bar->SetPercent(1.f);
    Bar->SetVisibility(ESlateVisibility::Collapsed);
    UCanvasPanelSlot* Slot = Canvas->AddChildToCanvas(Bar);
    // Directly under the health bar's rect: its top edge is the health bar's bottom plus a 2 px gap.
    // Point-anchored vertically, so Offsets.Top is the top edge (after alignment) and Offsets.Bottom the height.
    const float Height = Layout.Offsets.Bottom;
    Layout.Offsets.Top += Height * (1.f - Layout.Alignment.Y) + 2.f;
    Layout.Alignment.Y = 0.f;
    Layout.Offsets.Bottom = 3.f;
    Slot->SetLayout(Layout);
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Widget);
    if (!Compile(Widget))
        return false;
    Save.AddUnique(Widget->GetOutermost());
    ++Changed;
    UE_LOG(LogTemp, Display, TEXT("POSTURE %s: added %s at %s"), HealthBarPath, *UVTGPostureComponent::BarWidgetName.ToString(), *VTGPostureSetup::Layout(Slot));
    return true;
}

// ---- the sewer boss (Eyed Broodnest) ---------------------------------------------------------
//
// It has no head bar: its health is the HUD bar at the bottom of the screen (UVTGBossHealthBarComponent),
// and the Posture component finds its bar there too. So the boss gets the component, and the HUD bar gets
// a thin posture bar right under its health bar.

const TCHAR* SewerBossPath = TEXT("/Game/Characters/Monster/SeaMonsterBoss/BP_Boss_SeaMonster_L3Sewer");
const TCHAR* BossBarPath = TEXT("/Game/Widget/BossHealthBar/WBP_BossHealthBar");
const FName SewerBossRow(TEXT("SewerBoss"));
const FName BossHealthBarName(TEXT("HealthBar"));

bool GiveSewerBossPosture(UDataTable* Table, TArray<UPackage*>& Save, int32& Changed)
{
    UBlueprint* Boss = LoadObject<UBlueprint>(nullptr, SewerBossPath);
    if (!Boss || !Boss->SimpleConstructionScript)
    {
        UE_LOG(LogTemp, Error, TEXT("POSTURE %s not found"), SewerBossPath);
        return false;
    }
    if (PostureOf(Boss->GeneratedClass))
        return true;
    // The row was seeded before anyone used it, with the default "anything interrupts". This boss's moves
    // carry no VTG Interruptible windows, so that would let every punch cancel every move. Until now it was
    // never interruptible (empty InterruptedBy): breaking its posture is the way through its super armour
    // (Posture.md), so the row says so. Only done here, the one time the row gets its first user.
    if (FVTGEnemyTypeRow* Row = Table->FindRow<FVTGEnemyTypeRow>(SewerBossRow, TEXT("Posture")))
    {
        if (Row->Interrupt == EVTGInterruptBy::Anything)
        {
            Backup(Table->GetOutermost());
            Table->Modify();
            Row->Interrupt = EVTGInterruptBy::Nothing;
            Table->MarkPackageDirty();
            Save.AddUnique(Table->GetOutermost());
            UE_LOG(LogTemp, Display, TEXT("POSTURE DT_EnemyTypes.SewerBoss: Interrupt Anything -> Nothing"));
        }
    }
    else
    {
        UE_LOG(LogTemp, Error, TEXT("POSTURE DT_EnemyTypes has no row %s"), *SewerBossRow.ToString());
        return false;
    }
    Backup(Boss->GetOutermost());
    Boss->Modify();
    USCS_Node* Node = Boss->SimpleConstructionScript->CreateNode(UVTGPostureComponent::StaticClass(), TEXT("Posture"));
    auto* Template = CastChecked<UVTGPostureComponent>(Node->ComponentTemplate);
    Template->EnemyType.DataTable = Table;
    Template->EnemyType.RowName = SewerBossRow;
    Boss->SimpleConstructionScript->AddNode(Node);
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Boss);
    if (!Compile(Boss))
        return false;
    Save.AddUnique(Boss->GetOutermost());
    ++Changed;
    UE_LOG(LogTemp, Display, TEXT("POSTURE %s: Posture component on row %s"), SewerBossPath, *SewerBossRow.ToString());
    return true;
}

bool AddBossPostureBar(TArray<UPackage*>& Save, int32& Changed)
{
    UWidgetBlueprint* Widget = LoadObject<UWidgetBlueprint>(nullptr, BossBarPath);
    if (!Widget)
    {
        UE_LOG(LogTemp, Error, TEXT("POSTURE %s not found"), BossBarPath);
        return false;
    }
    if (Widget->WidgetTree->FindWidget(UVTGPostureComponent::BarWidgetName))
        return true;
    // The health bar sits inside a few wrappers (frame, size box, layers); the posture bar goes under the
    // outermost one that is placed on the root canvas, so it lines up with the whole visible bar.
    UWidget* Holder = Widget->WidgetTree->FindWidget(BossHealthBarName);
    for (UWidget* W = Holder; W; W = W->GetParent())
        UE_LOG(LogTemp, Display, TEXT("POSTURE boss bar chain: %s (%s) slot %s"), *W->GetName(), *W->GetClass()->GetName(),
               W->Slot ? *W->Slot->GetClass()->GetName() : TEXT("-"));
    while (Holder && Holder->Slot && !Cast<UCanvasPanelSlot>(Holder->Slot))
        Holder = Holder->GetParent();
    auto* Reference = Holder ? Cast<UCanvasPanelSlot>(Holder->Slot) : nullptr;
    auto* Canvas = Reference ? Cast<UCanvasPanel>(Reference->Parent) : nullptr;
    if (!Canvas)
    {
        UE_LOG(LogTemp, Error, TEXT("POSTURE %s: %s is not under a canvas - place the posture bar by hand"), BossBarPath,
               *BossHealthBarName.ToString());
        return false;
    }
    FAnchorData Layout = Reference->GetLayout();
    UE_LOG(LogTemp, Display, TEXT("POSTURE boss bar holder %s at %s"), *Holder->GetName(), *VTGPostureSetup::Layout(Reference));
    if (!FMath::IsNearlyEqual(Layout.Anchors.Minimum.Y, Layout.Anchors.Maximum.Y))
    {
        UE_LOG(LogTemp, Error, TEXT("POSTURE %s: the health bar stretches vertically - place the posture bar by hand"), BossBarPath);
        return false;
    }
    Backup(Widget->GetOutermost());
    Widget->Modify();
    auto* Bar = Widget->WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), UVTGPostureComponent::BarWidgetName);
    // Plain style, not the health bar's: that one fills with the liquid material. Thin and quiet amber, the
    // same colour as the head bars' posture bar, so it reads as the same thing and as secondary.
    FProgressBarStyle Style = Bar->GetWidgetStyle();
    Style.BackgroundImage.TintColor = FSlateColor(FLinearColor(0.f, 0.f, 0.f, .35f));
    Bar->SetWidgetStyle(Style);
    Bar->SetFillColorAndOpacity(FLinearColor(1.f, .78f, .35f, .8f));
    Bar->SetPercent(1.f);
    Bar->SetVisibility(ESlateVisibility::Collapsed);
    UCanvasPanelSlot* Slot = Canvas->AddChildToCanvas(Bar);
    // Same width as the holder, directly under its rect with a 3 px gap, 4 px tall.
    const float Height = Layout.Offsets.Bottom;
    Layout.Offsets.Top += Height * (1.f - Layout.Alignment.Y) + 3.f;
    Layout.Alignment.Y = 0.f;
    Layout.Offsets.Bottom = 4.f;
    Slot->SetLayout(Layout);
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Widget);
    if (!Compile(Widget))
        return false;
    Save.AddUnique(Widget->GetOutermost());
    ++Changed;
    UE_LOG(LogTemp, Display, TEXT("POSTURE %s: added %s at %s"), BossBarPath, *UVTGPostureComponent::BarWidgetName.ToString(),
           *VTGPostureSetup::Layout(Slot));
    return true;
}

/**
 * The lab has no nav mesh bounds, and the AI kit walks on nav. Navigation generates at runtime in this
 * project (RuntimeGeneration=Dynamic), so a bounds volume is all it needs: one box around the floor
 * near the player start.
 */
bool EnsureNav(UWorld* World, const APlayerStart* Start)
{
    FBox Floor(ForceInit);
    for (AActor* Actor : World->PersistentLevel->Actors)
        if (const auto* Mesh = Cast<AStaticMeshActor>(Actor))
        {
            const FBox Box = Mesh->GetComponentsBoundingBox(true);
            if (Box.IsValid && FVector::Dist2D(Box.GetCenter(), Start->GetActorLocation()) < 6000.f && Box.GetSize().GetMax() < 20000.f) // not the sky sphere
                Floor += Box;
        }
    if (!Floor.IsValid)
    {
        UE_LOG(LogTemp, Error, TEXT("POSTURE %s: no static geometry near the player start to put nav bounds around"), LabPath);
        return false;
    }
    const FVector Min(Floor.Min.X - 100.f, Floor.Min.Y - 100.f, Floor.Min.Z - 100.f);
    const FVector Max(Floor.Max.X + 100.f, Floor.Max.Y + 100.f, FMath::Max(Floor.Min.Z, Start->GetActorLocation().Z) + 600.f);
    const FBox Bounds(Min, Max);
    auto* Volume = World->SpawnActor<ANavMeshBoundsVolume>(Bounds.GetCenter(), FRotator::ZeroRotator);
    auto* Builder = NewObject<UCubeBuilder>();
    const FVector Size = Bounds.GetSize();
    Builder->X = Size.X;
    Builder->Y = Size.Y;
    Builder->Z = Size.Z;
    UActorFactory::CreateBrushForVolumeActor(Volume, Builder);
    Volume->SetActorLabel(TEXT("NavMeshBounds_Lab"));
    UE_LOG(LogTemp, Display, TEXT("POSTURE %s: added NavMeshBoundsVolume %s around %s"), LabPath, *Size.ToString(), *Bounds.GetCenter().ToString());
    return true;
}

/**
 * Top of the highest static mesh under Where that is still below Ceiling. A commandlet's editor world
 * has no physics collision, so a line trace finds nothing; mesh bounds are enough for a flat lab floor.
 */
bool FloorUnder(UWorld* World, const FVector& Where, float Ceiling, float& OutZ)
{
    bool bFound = false;
    for (AActor* Actor : World->PersistentLevel->Actors)
        if (const auto* Mesh = Cast<AStaticMeshActor>(Actor))
        {
            const FBox Box = Mesh->GetComponentsBoundingBox(true);
            if (Box.IsValid && Box.GetSize().GetMax() < 20000.f && Where.X >= Box.Min.X && Where.X <= Box.Max.X && Where.Y >= Box.Min.Y &&
                Where.Y <= Box.Max.Y && Box.Max.Z <= Ceiling && (!bFound || Box.Max.Z > OutZ))
            {
                OutZ = Box.Max.Z;
                bFound = true;
            }
        }
    return bFound;
}

bool PlaceInLab(TArray<UPackage*>& Save, int32& Changed)
{
    UBlueprint* BarFighter = LoadObject<UBlueprint>(nullptr, BarFighterPath);
    UWorld* World = UEditorLoadingAndSavingUtils::LoadMap(LabPath);
    check(BarFighter && World);
    const APlayerStart* Start = nullptr;
    bool bNav = false, bFighter = false;
    for (AActor* Actor : World->PersistentLevel->Actors)
    {
        bFighter |= Actor && Actor->IsA(BarFighter->GeneratedClass);
        if (!Start)
            Start = Cast<APlayerStart>(Actor);
        bNav |= Actor && Actor->IsA<ANavMeshBoundsVolume>();
    }
    if (bFighter && bNav)
        return true;
    if (!Start)
    {
        UE_LOG(LogTemp, Error, TEXT("POSTURE %s has no player start to place the bar fighter by"), LabPath);
        return false;
    }
    Backup(World->GetOutermost());
    if (!bNav)
    {
        if (!EnsureNav(World, Start))
            return false;
        ++Changed;
    }
    World->MarkPackageDirty();
    Save.AddUnique(World->GetOutermost());
    if (bFighter)
        return true;

    // 7 m in front of the player start, on the floor, facing her.
    const FVector From = Start->GetActorLocation();
    const FVector Forward = Start->GetActorForwardVector().GetSafeNormal2D();
    FVector Where = From + Forward * 700.f;
    float FloorZ = 0.f;
    if (FloorUnder(World, Where, From.Z, FloorZ))
    {
        const auto* CDO = Cast<ACharacter>(BarFighter->GeneratedClass->GetDefaultObject());
        Where.Z = FloorZ + (CDO && CDO->GetCapsuleComponent() ? CDO->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.f : 92.f);
        UE_LOG(LogTemp, Display, TEXT("POSTURE floor under the spot at Z %.1f"), FloorZ);
    }
    else
        UE_LOG(LogTemp, Warning, TEXT("POSTURE no floor under %s - placed at the player start's height"), *Where.ToString());
    const FRotator Facing(0.f, (-Forward).Rotation().Yaw, 0.f);

    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
    AActor* Placed = World->SpawnActor<AActor>(BarFighter->GeneratedClass, FTransform(Facing, Where), Spawn);
    if (!Placed)
    {
        UE_LOG(LogTemp, Error, TEXT("POSTURE could not spawn the bar fighter in %s"), LabPath);
        return false;
    }
    Placed->SetActorLabel(TEXT("BarFighter_Human"));
    ++Changed;
    UE_LOG(LogTemp, Display, TEXT("POSTURE placed BP_Enm_BarFighter in %s at %s yaw %.0f"), LabPath, *Where.ToString(), Facing.Yaw);
    return true;
}

// The state cue table with its default break row. Enemy rows are left empty: empty plays that row.
bool EnsureCueTable(UDataTable* Types, TArray<UPackage*>& Save, int32& Changed)
{
    UDataTable* Cues = LoadObject<UDataTable>(nullptr, CueTablePath);
    if (Cues)
        return Cues->RowStruct == FVTGStateCueRow::StaticStruct();
    UPackage* Package = CreatePackage(CueTablePath);
    Cues = NewObject<UDataTable>(Package, FName(FPackageName::GetShortName(CueTablePath)), RF_Public | RF_Standalone | RF_Transactional);
    Cues->RowStruct = FVTGStateCueRow::StaticStruct();
    FVTGStateCueRow Break;
    Break.Sound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(BreakSoundPath));
    Break.Effect = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(BreakEffectPath));
    if (!Break.Sound.LoadSynchronous() || !Break.Effect.LoadSynchronous())
    {
        UE_LOG(LogTemp, Error, TEXT("POSTURE break sound or effect is missing"));
        return false;
    }
    Cues->AddRow(BreakCueRow, Break);
    FAssetRegistryModule::AssetCreated(Cues);
    Cues->MarkPackageDirty();
    Save.AddUnique(Package);
    ++Changed;
    UE_LOG(LogTemp, Display, TEXT("POSTURE created %s with row %s"), CueTablePath, *BreakCueRow.ToString());
    return true;
}

int32 Apply()
{
    TArray<UPackage*> Save;
    int32 Changed = 0;
    UDataTable* Table = EnsureTable(Save, Changed);
    bool bCues = EnsureCueTable(Table, Save, Changed);
    EnsureGuardCueRows(Save, Changed);
    SeedGuard(Table, Save, Changed);
    SeedAttackTypes(Save, Changed);
    bool bOK = GiveBarFighterPosture(Table, Save, Changed);
    bOK &= bCues;
    bOK &= AddPostureBar(Save, Changed);
    bOK &= AddBossPostureBar(Save, Changed);
    bOK &= GiveSewerBossPosture(Table, Save, Changed);
    bOK &= HookAIBase(Save, Changed);
    // Assets first: the map's new actor refers to the Blueprint just compiled.
    if (!SaveAll(Save))
        return 2;
    Save.Reset();
    bOK &= PlaceInLab(Save, Changed);
    if (!SaveAll(Save))
        return 2;
    UE_LOG(LogTemp, Display, TEXT("POSTURE apply changed=%d"), Changed);
    return bOK ? 0 : 1;
}

// ---- test ------------------------------------------------------------------------------------

struct FTest
{
    int32 Failures = 0;
    void Expect(bool bOK, const FString& What)
    {
        UE_LOG(LogTemp, Display, TEXT("POSTURE TEST %s  %s"), bOK ? TEXT("PASS") : TEXT("FAIL"), *What);
        Failures += bOK ? 0 : 1;
    }
};

int32 Test()
{
    FTest T;
    // The names the component reads in the two kits.
    auto HasProperty = [](const TCHAR* Path, FName Name) {
        const UBlueprint* Blueprint = LoadObject<UBlueprint>(nullptr, Path);
        return Blueprint && Blueprint->GeneratedClass && Blueprint->GeneratedClass->FindPropertyByName(Name);
    };
    auto HasFunction = [](const TCHAR* Path, FName Name) {
        const UBlueprint* Blueprint = LoadObject<UBlueprint>(nullptr, Path);
        return Blueprint && Blueprint->GeneratedClass && Blueprint->GeneratedClass->FindFunctionByName(Name);
    };
    T.Expect(HasProperty(AIBehaviorsPath, UVTGPostureComponent::KitAIState), TEXT("01 AI kit: BP_AIBehaviorsComponent.CurrentState exists"));
    T.Expect(HasProperty(AIBasePath, UVTGPostureComponent::KitAIHealth), TEXT("01 AI kit: BP_AI_Base.CurrentHealth exists"));
    T.Expect(HasFunction(BossBehaviorPath, UVTGPostureComponent::KitToolkitPlaying), TEXT("01 toolkit: BPC_Boss_Behavior.IsPlayingAbility exists"));
    T.Expect(HasProperty(BossBehaviorPath, UVTGPostureComponent::KitToolkitHealth), TEXT("01 toolkit: BPC_Boss_Behavior.Health exists"));

    // The assets -Apply sets up.
    UDataTable* Table = LoadObject<UDataTable>(nullptr, TablePath);
    const FVTGEnemyTypeRow* Human = Table ? Table->FindRow<FVTGEnemyTypeRow>(HumanRow, TEXT("Test")) : nullptr;
    T.Expect(Human != nullptr, TEXT("02 DT_EnemyTypes has row Human"));
    UBlueprint* BarFighter = LoadObject<UBlueprint>(nullptr, BarFighterPath);
    const UVTGPostureComponent* Template = BarFighter ? PostureOf(BarFighter->GeneratedClass) : nullptr;
    T.Expect(Template && Template->EnemyType.DataTable == Table && Template->EnemyType.RowName == HumanRow,
             TEXT("02 BP_Enm_BarFighter carries a Posture component on row Human"));
    const UWidgetBlueprint* Widget = LoadObject<UWidgetBlueprint>(nullptr, HealthBarPath);
    T.Expect(Widget && Cast<UProgressBar>(Widget->WidgetTree->FindWidget(UVTGPostureComponent::BarWidgetName)),
             TEXT("02 WBP_EnemyHealthBar has ProgressBar_Posture"));
    if (!Human || !BarFighter)
        return FMath::Max(1, T.Failures);

    auto Init = UWorld::InitializationValues()
                    .AllowAudioPlayback(false)
                    .RequiresHitProxies(false)
                    .CreatePhysicsScene(true)
                    .CreateNavigation(false)
                    .CreateAISystem(false)
                    .ShouldSimulatePhysics(false)
                    .SetTransactional(false);
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("PostureTest"), nullptr, true, ERHIFeatureLevel::Num, &Init);
    FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
    Context.SetCurrentWorld(World);
    auto* GameInstance = NewObject<UGameInstance>();
    World->SetGameInstance(GameInstance);
    Context.OwningGameInstance = GameInstance;
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

    // The rules, on a bare actor: nothing else in the way.
    AActor* Dummy = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Spawn);
    auto* Posture = NewObject<UVTGPostureComponent>(Dummy, TEXT("Posture"));
    Posture->EnemyType.DataTable = Table;
    Posture->EnemyType.RowName = HumanRow;
    Dummy->AddInstanceComponent(Posture);
    Posture->RegisterComponent();
    int32 Breaks = 0, Recoveries = 0;
    const float Max = Human->MaxPosture;
    T.Expect(FMath::IsNearlyEqual(Posture->GetPosture(), 0.f) || FMath::IsNearlyEqual(Posture->GetPosture(), Max),
             TEXT("03 a fresh bar is full once touched"));
    const float Chunk = Max / 8.f;
    for (int32 Hit = 0; Hit < 7; ++Hit)
        Posture->ApplyPosture(Chunk);
    T.Expect(!Posture->IsBroken() && FMath::IsNearlyEqual(Posture->GetPosture(), Chunk),
             FString::Printf(TEXT("03 seven of eight chunks: %.1f left, not broken"), Posture->GetPosture()));
    Posture->Advance(Human->RegenDelay - .1f);
    T.Expect(FMath::IsNearlyEqual(Posture->GetPosture(), Chunk), TEXT("04 no regen before RegenDelay"));
    Posture->Advance(.6f);
    const float Expected = Chunk + Human->RegenPerSecond * .6f;
    T.Expect(FMath::IsNearlyEqual(Posture->GetPosture(), FMath::Min(Max, Expected), .01f),
             FString::Printf(TEXT("04 regen once RegenDelay passed: %.1f (expected %.1f)"), Posture->GetPosture(), Expected));
    Posture->ApplyPosture(Max);
    Breaks += Posture->IsBroken();
    T.Expect(Posture->IsBroken() && FMath::IsNearlyEqual(Posture->GetPosture(), 0.f), TEXT("05 emptying the bar breaks it"));
    T.Expect(FMath::IsNearlyEqual(Posture->ApplyPosture(Chunk), 0.f), TEXT("05 a broken bar takes nothing"));
    {
        // The bar climbs back from 0 over the break, after the flicker: the window to punish.
        const float Flash = UVTGPostureComponent::BarFlashSeconds, Climb = Human->BreakSeconds - Flash;
        T.Expect(Climb > 0.f, TEXT("19 the break outlasts the flicker"));
        Posture->Advance(Flash * .5f);
        T.Expect(Posture->IsBroken() && FMath::IsNearlyEqual(Posture->GetPosture(), 0.f), TEXT("19 the emptied bar stays at 0 while it flickers"));
        Posture->Advance(Flash * .5f + Climb * .5f);
        T.Expect(Posture->IsBroken() && FMath::IsNearlyEqual(Posture->GetPosture(), Max * .5f, Max * .02f),
                 FString::Printf(TEXT("19 halfway through the climb: half the bar, still broken (%.1f of %.0f)"), Posture->GetPosture(), Max));
        Posture->Advance(Climb * .5f - .05f);
    }
    T.Expect(Posture->IsBroken(), FString::Printf(TEXT("06 still broken just before %.1fs"), Human->BreakSeconds));
    Posture->Advance(.1f);
    Recoveries += !Posture->IsBroken();
    T.Expect(!Posture->IsBroken() && FMath::IsNearlyEqual(Posture->GetPosture(), Max), TEXT("06 the break ends with a full bar"));
    T.Expect(Breaks == 1 && Recoveries == 1, TEXT("06 one break, one recovery"));
    T.Expect(Posture->GetBarRecoverLeft() > 0.f && Posture->IsComponentTickEnabled(),
             TEXT("06 a full bar after a break still flashes and fades before it hides"));
    Posture->Advance(UVTGPostureComponent::BarRecoverSeconds + .05f);
    T.Expect(FMath::IsNearlyEqual(Posture->GetBarRecoverLeft(), 0.f) && !Posture->IsComponentTickEnabled(),
             TEXT("06 then it goes quiet"));

    // The break cue: the table, the human row pointing at it, and a break playing it exactly once.
    const UDataTable* Cues = LoadObject<UDataTable>(nullptr, CueTablePath);
    const FVTGStateCueRow* Cue = Cues ? Cues->FindRow<FVTGStateCueRow>(BreakCueRow, TEXT("Test"), false) : nullptr;
    T.Expect(Cue && Cue->Sound.LoadSynchronous() && Cue->Effect.LoadSynchronous(), TEXT("09 DT_CombatStateCues.DefaultGlassBreak has its sound and effect"));
    T.Expect(UVTGStateCues::BreakCueOr(Human->BreakCue).RowName == BreakCueRow, TEXT("09 Human breaks with DefaultGlassBreak"));
    int32 Played = 0;
    const FDelegateHandle Listen = UVTGStateCues::OnPlayed.AddLambda([&](AActor* On, FName Name, FVector) {
        Played += On == Dummy && Name == BreakCueRow;
    });
    Posture->ApplyPosture(Max);
    Posture->ApplyPosture(Max);
    UVTGStateCues::OnPlayed.Remove(Listen);
    T.Expect(Played == 1, FString::Printf(TEXT("09 a break plays its cue once (played %d)"), Played));
    Posture->Advance(Human->BreakSeconds + .1f);

    // The real human template: spawned, it carries the bar, and a counter is read off its AI state.
    AActor* Fighter = World->SpawnActor<AActor>(BarFighter->GeneratedClass, FTransform(FVector(500, 0, 0)), Spawn);
    UVTGPostureComponent* Live = Fighter ? Fighter->FindComponentByClass<UVTGPostureComponent>() : nullptr;
    T.Expect(Live && FMath::IsNearlyEqual(Live->GetMaxPosture(), Max), TEXT("07 a spawned bar fighter has the Human bar"));
    UActorComponent* Behaviors = nullptr;
    if (Fighter)
        for (UActorComponent* Component : Fighter->GetComponents())
            if (Component->GetClass()->GetName().Contains(TEXT("AIBehaviors")))
                Behaviors = Component;
    const FNumericProperty* State = Behaviors ? CastField<FNumericProperty>(Behaviors->GetClass()->FindPropertyByName(UVTGPostureComponent::KitAIState)) : nullptr;
    if (State)
    {
        State->SetIntPropertyValue(State->ContainerPtrToValuePtr<void>(Behaviors), int64(UVTGPostureComponent::KitAIAttacking));
        const bool bAttacking = UVTGPostureComponent::IsAttacking(Fighter);
        State->SetIntPropertyValue(State->ContainerPtrToValuePtr<void>(Behaviors), int64(0));
        const bool bIdle = UVTGPostureComponent::IsAttacking(Fighter);
        T.Expect(bAttacking && !bIdle, TEXT("08 counter: mid-attack reads as attacking, idle does not"));
    }
    else
        T.Expect(false, TEXT("08 counter: the bar fighter's AI state is readable"));
    T.Expect(!UVTGPostureComponent::IsAttacking(Dummy), TEXT("08 counter: an actor with no AI never counts"));

    // ---- guard ----
    T.Expect(Human->GuardAfterHits > 0 && Human->GuardPostureMultiplier > 1.f && Human->GuardFinisherPostureMultiplier > Human->GuardPostureMultiplier,
             TEXT("10 Human guards; a blocked hit takes extra posture, a blocked finisher more"));
    const UAnimMontage* CounterMontage = Human->CounterMontage.LoadSynchronous();
    T.Expect(CounterMontage && UVTGPostureComponent::HitWindowStart(CounterMontage) < CounterMontage->GetPlayLength(),
             TEXT("10 Human's counter montage has a hit window (ANS_HitCollision) - the armor ends there"));
    T.Expect(Human->GuardMontage.LoadSynchronous() && Human->HitFront.LoadSynchronous() && Human->HitBack.LoadSynchronous() &&
                 Human->HitLeft.LoadSynchronous() && Human->HitRight.LoadSynchronous(),
             TEXT("10 Human's guard and four hit reactions load"));
    {
        UBlueprint* Base = LoadObject<UBlueprint>(nullptr, AIBasePath);
        T.Expect(ResolveIsWired(AIBaseEventGraph(Base)), TEXT("11 BP_AI_Base's damage event asks ResolveIncomingHit and uses all three answers"));
        T.Expect(Base && Base->GeneratedClass && CastField<FObjectPropertyBase>(Base->GeneratedClass->FindPropertyByName(UniHitMontageVar)),
                 TEXT("11 AI kit: BP_AI_Base.\"Uni Hit Montage to Play\" exists"));
    }

    AActor* Pressed = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Spawn);
    Pressed->SetRootComponent(NewObject<USceneComponent>(Pressed, TEXT("Root")));
    Pressed->GetRootComponent()->RegisterComponent();
    auto* Guard = NewObject<UVTGPostureComponent>(Pressed, TEXT("Posture"));
    Guard->EnemyType.DataTable = Table;
    Guard->EnemyType.RowName = HumanRow;
    Pressed->AddInstanceComponent(Guard);
    Guard->RegisterComponent();
    FVTGIncomingHit Front;
    Front.bSaAttack = true;
    Front.From = FVector(100, 0, 0);
    FVTGIncomingHit Back = Front;
    Back.bFromFront = false;
    Back.Side = 1;
    Back.From = FVector(-100, 0, 0);
    bool bReact = false;
    UAnimMontage* HitMontage = nullptr;
    bool bAllReacted = true;
    // The early-guard roll always misses here, so the string runs to GuardAfterHits; test 20 makes it hit.
    UVTGPostureComponent::ForcedGuardRoll = 1.f;
    for (int32 Hit = 1; Hit < Human->GuardAfterHits; ++Hit)
    {
        Guard->ResolveHit(10.f, Front, nullptr, bReact, HitMontage);
        bAllReacted &= bReact && Guard->GetGuardPhase() == EVTGGuardPhase::None;
    }
    T.Expect(bAllReacted, TEXT("12 the first hits of a string land and react"));
    const float Landed = Guard->ResolveHit(10.f, Front, nullptr, bReact, HitMontage);
    T.Expect(bReact && FMath::IsNearlyEqual(Landed, 10.f) && Guard->GetGuardPhase() == EVTGGuardPhase::Guard,
             FString::Printf(TEXT("12 hit %d still lands, and the guard goes up"), Human->GuardAfterHits));
    T.Expect(HitMontage == Human->HitFront.Get(), TEXT("12 a hit from the front plays HitFront"));
    T.Expect(!UVTGPostureComponent::BlocksHitFrom(Pressed, Dummy), TEXT("17 the hit that raised the guard keeps its normal impact effect"));
    FVector BlockAt(FLT_MAX);
    const FDelegateHandle ListenBlock = UVTGStateCues::OnPlayed.AddLambda([&](AActor* On, FName Name, FVector At) {
        if (On == Pressed && Name == GuardCueRow)
            BlockAt = At;
    });
    Front.Causer = Dummy;
    Front.GuardDamageScale = 0.f;
    const float Bare = Guard->ResolveHit(10.f, Front, nullptr, bReact, HitMontage);
    UVTGStateCues::OnPlayed.Remove(ListenBlock);
    Front.Causer = nullptr;
    T.Expect(UVTGPostureComponent::BlocksHitFrom(Pressed, Dummy), TEXT("17 a blocked hit tells the impact effect to stand down"));
    // Pressed stands at the origin; with no hit bar open the impact sits at chest height, like the normal effect.
    T.Expect(BlockAt.Equals(FVector(0.f, 0.f, 35.f), 1.f), FString::Printf(TEXT("17 the GuardBlock cue plays where the blow lands (%s)"), *BlockAt.ToString()));
    {
        const FVTGStateCueRow* GuardRow = Cues ? Cues->FindRow<FVTGStateCueRow>(GuardCueRow, TEXT("test"), false) : nullptr;
        T.Expect(Human->GuardCue.RowName == GuardCueRow && GuardRow && GuardRow->Effect.LoadSynchronous(),
                 TEXT("17 Human's GuardBlock row has its impact effect"));
    }
    ++GFrameCounter;
    T.Expect(!UVTGPostureComponent::BlocksHitFrom(Pressed, Dummy), TEXT("17 a new frame and no Sa attack: nothing predicted blocked"));
    Front.GuardDamageScale = .5f;
    const float Armed = Guard->ResolveHit(10.f, Front, nullptr, bReact, HitMontage);
    T.Expect(!bReact && FMath::IsNearlyEqual(Bare, 0.f) && FMath::IsNearlyEqual(Armed, 5.f),
             FString::Printf(TEXT("13 a blocked hit does not react and lets the weapon's share through (%.1f bare, %.1f at 50%%)"), Bare, Armed));
    const float FromBehind = Guard->ResolveHit(10.f, Back, nullptr, bReact, HitMontage);
    T.Expect(bReact && FMath::IsNearlyEqual(FromBehind, 10.f) && HitMontage == Human->HitBack.Get() && Guard->GetGuardPhase() == EVTGGuardPhase::Guard,
             TEXT("13 the back is never guarded: full damage, HitBack, guard stays up"));
    Guard->Advance(Human->GuardSeconds + .05f);
    T.Expect(Guard->GetGuardPhase() == EVTGGuardPhase::None, TEXT("14 with no character to swing, the guard just drops when its time is up"));
    FVTGIncomingHit Stray = Front;
    Stray.bSaAttack = false;
    for (int32 Hit = 0; Hit < Human->GuardAfterHits + 2; ++Hit)
        Guard->ResolveHit(10.f, Stray, nullptr, bReact, HitMontage);
    T.Expect(Guard->GetGuardPhase() == EVTGGuardPhase::None, TEXT("14 hits that are not Sa's attacks never raise the guard"));

    // Early guard: the first hit always lands, the chance ramps up, at GuardAfterHits it is certain.
    {
        bool bRamp = FMath::IsNearlyEqual(Guard->GuardChanceAt(1), 0.f) && FMath::IsNearlyEqual(Guard->GuardChanceAt(Human->GuardAfterHits), 1.f);
        for (int32 Hit = 2; Hit < Human->GuardAfterHits; ++Hit)
            bRamp &= Guard->GuardChanceAt(Hit) >= Guard->GuardChanceAt(Hit - 1) && Guard->GuardChanceAt(Hit) <= 1.f;
        T.Expect(bRamp, TEXT("20 guard chance: 0 on the first hit, never falling, certain at GuardAfterHits"));
        Guard->Advance(Human->GuardHitGap + .1f);
        UVTGPostureComponent::ForcedGuardRoll = 0.f; // every roll succeeds
        Guard->ResolveHit(10.f, Front, nullptr, bReact, HitMontage);
        const bool bFirstLanded = bReact && Guard->GetGuardPhase() == EVTGGuardPhase::None;
        T.Expect(bFirstLanded, TEXT("20 even a lucky roll never guards the first hit"));
        if (Human->GuardChance > 0.f && Human->GuardAfterHits > 2)
        {
            Guard->ResolveHit(10.f, Front, nullptr, bReact, HitMontage);
            T.Expect(Guard->GetGuardPhase() == EVTGGuardPhase::Guard, TEXT("20 a lucky roll raises the guard on the second hit"));
        }
        UVTGPostureComponent::ForcedGuardRoll.Reset();
        Guard->Advance(Human->GuardSeconds + .05f);
    }
    T.Expect(UVTGPostureComponent::SideOf(Pressed, FVector(100, 0, 0)) == 0 && UVTGPostureComponent::SideOf(Pressed, FVector(-100, 0, 0)) == 1 &&
                 UVTGPostureComponent::SideOf(Pressed, FVector(0, -100, 0)) == 2 && UVTGPostureComponent::SideOf(Pressed, FVector(0, 100, 0)) == 3,
             TEXT("15 sides: ahead front, behind back, -Y left, +Y right"));

    // The real human: the guard runs out into the counter, and the counter's wind-up shrugs hits off.
    if (Live)
    {
        UVTGPostureComponent::ForcedGuardRoll = 1.f; // up exactly on hit GuardAfterHits, so no hit here is blocked
        for (int32 Hit = 0; Hit < Human->GuardAfterHits; ++Hit)
            Live->ResolveHit(10.f, Front, nullptr, bReact, HitMontage);
        UVTGPostureComponent::ForcedGuardRoll.Reset();
        const bool bGuarding = Live->GetGuardPhase() == EVTGGuardPhase::Guard;
        Live->Advance(Human->GuardSeconds + .05f);
        const bool bArmor = Live->GetGuardPhase() == EVTGGuardPhase::Armor;
        Live->ResolveHit(10.f, Front, nullptr, bReact, HitMontage);
        T.Expect(bGuarding && bArmor && !bReact && UVTGPostureComponent::IsAttacking(Fighter),
                 TEXT("16 bar fighter: guard -> counter wind-up; hits land without stopping it, and count as counters"));
        Live->ApplyPosture(Live->GetMaxPosture());
        T.Expect(Live->IsBroken() && Live->GetGuardPhase() == EVTGGuardPhase::None, TEXT("16 emptying the bar during the wind-up breaks it and cancels the counter"));
    }

    // The break's push-back: straight back from where he faces, the row's distance, and only on his own clock.
    if (Live && Fighter && Human->BreakPushDistance > 0.f)
    {
        Live->Advance(Human->BreakSeconds + UVTGPostureComponent::BarRecoverSeconds + .1f);
        Fighter->SetActorLocation(FVector(500, 0, 300));
        Fighter->SetActorRotation(FRotator(0, 90, 0));
        const FVector Before = Fighter->GetActorLocation();
        Live->ApplyPosture(Live->GetMaxPosture());
        Live->AdvancePush(0.f);
        const bool bHeld = Fighter->GetActorLocation().Equals(Before, .01f);
        Live->AdvancePush(Human->BreakPushSeconds + .05f);
        const FVector Moved = Fighter->GetActorLocation() - Before;
        T.Expect(bHeld, TEXT("18 frozen (hit stop): no push-back yet"));
        T.Expect(FMath::IsNearlyEqual(Moved.Y, -Human->BreakPushDistance, 1.f) && FMath::Abs(Moved.X) < 1.f && FMath::IsNearlyZero(Live->GetPushLeft()),
                 FString::Printf(TEXT("18 a break pushes him straight back %.0f cm (moved %s)"), Human->BreakPushDistance, *Moved.ToString()));
    }

    // Attack armor: the wind-up can be stopped; once the first blow is out, hits land without stopping the attack.
    ACharacter* FighterCharacter = Cast<ACharacter>(Fighter);
    UAnimInstance* FighterAnim = FighterCharacter && FighterCharacter->GetMesh() ? FighterCharacter->GetMesh()->GetAnimInstance() : nullptr;
    UAnimMontage* Attack = LoadObject<UAnimMontage>(nullptr, TEXT("/Game/AnimationAsset/UnarmedFight/A_UnarmedFightingAnimationsV1_7_IP_Montage"));
    if (Live && FighterAnim && Attack && State)
    {
        Live->Advance(Human->BreakSeconds + UVTGPostureComponent::BarRecoverSeconds + .1f);
        T.Expect(Human->bAttackArmor, TEXT("21 Human attacks carry armor"));
        const float FirstBlow = UVTGPostureComponent::HitWindowStart(Attack);
        FighterCharacter->PlayAnimMontage(Attack);
        State->SetIntPropertyValue(State->ContainerPtrToValuePtr<void>(Behaviors), int64(UVTGPostureComponent::KitAIAttacking));
        UVTGPostureComponent::ForcedGuardRoll = 1.f;
        FighterAnim->Montage_SetPosition(Attack, FMath::Max(0.f, FirstBlow - .05f));
        Live->ResolveHit(10.f, Front, nullptr, bReact, HitMontage);
        const bool bWindUpStopped = bReact && !Live->InAttackArmor();
        FighterAnim->Montage_SetPosition(Attack, FirstBlow + .05f);
        bool bShrugged = true;
        for (int32 Hit = 0; Hit < Human->GuardAfterHits + 1; ++Hit)
        {
            const float Taken = Live->ResolveHit(10.f, Front, nullptr, bReact, HitMontage);
            bShrugged &= !bReact && FMath::IsNearlyEqual(Taken, 10.f);
        }
        T.Expect(bWindUpStopped, TEXT("21 before the first blow the attack can be stopped"));
        T.Expect(Live->InAttackArmor() && bShrugged && Live->GetGuardPhase() == EVTGGuardPhase::None,
                 TEXT("21 after it: full damage, no reaction, and armored hits do not count toward the guard"));
        // The table's Interrupt cell decides which hits count in the wind-up; the montage's windows decide when.
        {
            auto* Row = const_cast<FVTGEnemyTypeRow*>(Human);
            const EVTGInterruptBy Was = Row->Interrupt;
            Row->Interrupt = EVTGInterruptBy::Finisher;
            FighterCharacter->StopAnimMontage();
            FighterCharacter->PlayAnimMontage(Attack);
            FighterAnim->Montage_SetPosition(Attack, FMath::Max(0.f, FirstBlow - .05f));
            FVTGIncomingHit Jab = Front;
            Jab.bFinisher = false;
            Live->ResolveHit(10.f, Jab, nullptr, bReact, HitMontage);
            const bool bJabShrugged = !bReact;
            FVTGIncomingHit Last = Front;
            Last.bFinisher = true;
            Live->ResolveHit(10.f, Last, nullptr, bReact, HitMontage);
            const bool bFinisherStops = bReact;
            Row->Interrupt = Was;
            T.Expect(bJabShrugged && bFinisherStops,
                     TEXT("28 a row set to 'finisher only': a jab in the wind-up does not stop the attack, a finisher does"));
            T.Expect(UVTGInterruptibleNotify::HasAny(Attack) && !UVTGInterruptibleNotify::IsInterruptibleAt(Attack, FirstBlow + .02f),
                     TEXT("28 the human attack has windows, and its first blow is outside them"));
        }
        State->SetIntPropertyValue(State->ContainerPtrToValuePtr<void>(Behaviors), int64(0));
        T.Expect(!Live->InAttackArmor(), TEXT("21 no armor once the AI is no longer attacking"));
        UVTGPostureComponent::ForcedGuardRoll.Reset();
        FighterCharacter->StopAnimMontage();
    }
    else
        T.Expect(false, TEXT("21 the bar fighter can play its third attack"));

    // The block hologram: every skeletal mesh wears GuardBlock's overlay for its seconds, then gets its own back.
    {
        const FVTGStateCueRow* GuardRow = Cues ? Cues->FindRow<FVTGStateCueRow>(GuardCueRow, TEXT("test"), false) : nullptr;
        UMaterialInterface* Hologram = GuardRow ? GuardRow->Overlay.LoadSynchronous() : nullptr;
        T.Expect(Hologram != nullptr, TEXT("22 GuardBlock has an overlay material"));
        TArray<USkeletalMeshComponent*> Meshes;
        if (Fighter)
            Fighter->GetComponents(Meshes);
        if (Hologram && Meshes.Num() > 0)
        {
            UVTGStateCues::AdvanceOverlays(60.f); // nothing left over from earlier tests
            TArray<UMaterialInterface*> Own;
            for (USkeletalMeshComponent* Mesh : Meshes)
                Own.Add(Mesh->GetOverlayMaterial());
            UVTGStateCues::PlayStateCue(Fighter, Human->GuardCue);
            bool bAll = true;
            for (USkeletalMeshComponent* Mesh : Meshes)
                bAll &= Mesh->GetOverlayMaterial() == Hologram && UVTGStateCues::GetCueOverlay(Mesh) == Hologram;
            T.Expect(bAll, FString::Printf(TEXT("22 a block lays the hologram over all %d meshes"), Meshes.Num()));
            UVTGStateCues::AdvanceOverlays(GuardRow->OverlaySeconds * .6f);
            UVTGStateCues::PlayStateCue(Fighter, Human->GuardCue);
            UVTGStateCues::AdvanceOverlays(GuardRow->OverlaySeconds * .6f);
            T.Expect(Meshes[0]->GetOverlayMaterial() == Hologram, TEXT("22 a second block before it ends keeps it up"));
            UVTGStateCues::AdvanceOverlays(GuardRow->OverlaySeconds);
            bool bBack = true;
            for (int32 I = 0; I < Meshes.Num(); ++I)
                bBack &= Meshes[I]->GetOverlayMaterial() == Own[I];
            T.Expect(bBack, TEXT("22 then every mesh has its own overlay back"));
        }
    }

    // ---- the guard answers: shove, counter combo, step-in; hit stun has a limit; a cut attack does not wait ----
    ACharacter* Sa = World->SpawnActor<ACharacter>(ACharacter::StaticClass(), FTransform::Identity, Spawn);
    UVTGPlayerPresentationComponent* SaShow = nullptr;
    if (Sa)
    {
        Sa->GetCharacterMovement()->Activate(true);
        Sa->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        SaShow = NewObject<UVTGPlayerPresentationComponent>(Sa, TEXT("CombatPresentation"));
        Sa->AddInstanceComponent(SaShow);
        SaShow->RegisterComponent();
    }
    auto ResetLive = [&]() {
        // Out of any break, guard or combo; bar full; old reactions aged out.
        if (FighterCharacter)
            FighterCharacter->StopAnimMontage();
        if (State)
            State->SetIntPropertyValue(State->ContainerPtrToValuePtr<void>(Behaviors), int64(0));
        for (int32 Step = 0; Step < 8 && Live && (Live->IsBroken() || Live->GetGuardPhase() != EVTGGuardPhase::None || Live->IsPoised() ||
                                                  Live->GetPosture() < Live->GetMaxPosture()); ++Step)
        {
            if (FighterCharacter)
                FighterCharacter->StopAnimMontage();
            Live->Advance(Human->BreakSeconds + UVTGPostureComponent::BarRecoverSeconds + Human->PoiseWindow + Human->PoiseSeconds + 1.f);
        }
        if (Live)
            Live->Advance(Human->PoiseWindow + 1.f);
    };
    auto Place = [&](float SaAhead) {
        // Fighter at the origin of its patch facing +X; Sa SaAhead cm in front of him.
        Fighter->SetActorLocation(FVector(2000, 0, 300));
        Fighter->SetActorRotation(FRotator::ZeroRotator);
        Sa->SetActorLocation(FVector(2000 + SaAhead, 0, 300));
        Sa->SetActorRotation(FRotator(0, 180, 0));
    };
    FVTGIncomingHit FromSa = Front;
    FromSa.Causer = Sa;
    auto RaiseLiveGuard = [&]() {
        UVTGPostureComponent::ForcedGuardRoll = 1.f; // only GuardAfterHits raises it
        for (int32 Hit = 0; Hit < Human->GuardAfterHits; ++Hit)
            Live->ResolveHit(10.f, FromSa, nullptr, bReact, HitMontage);
        UVTGPostureComponent::ForcedGuardRoll.Reset();
        return Live->GetGuardPhase() == EVTGGuardPhase::Guard;
    };
    const UAnimMontage* CounterMove = Human->CounterMontage.LoadSynchronous();
    if (Live && Fighter && FighterCharacter && FighterAnim && Sa && SaShow && CounterMove && Human->PushOffAbove > 0.f)
    {
        // 23: a healthy bar shoves Sa off on the block and goes straight into the counter, which runs on into follow-ups.
        ResetLive();
        Place(150.f);
        FromSa.From = Sa->GetActorLocation();
        const bool bGuard = RaiseLiveGuard();
        bool bShoveCue = false;
        const FDelegateHandle ListenShove = UVTGStateCues::OnPlayed.AddLambda([&](AActor* On, FName Name, FVector) {
            bShoveCue |= On == Fighter && Name == Human->PushOffCue.RowName;
        });
        for (int32 Block = 0; Block < Human->PushOffAfterBlocks; ++Block)
            Live->ResolveHit(10.f, FromSa, nullptr, bReact, HitMontage);
        const bool bBlocked = !bReact && Live->GetGuardPhase() == EVTGGuardPhase::Guard;
        Live->Advance(.01f);
        UVTGStateCues::OnPlayed.Remove(ListenShove);
        const FVector Launch = Sa->GetCharacterMovement()->PendingLaunchVelocity;
        T.Expect(bGuard && bBlocked, TEXT("23 guard up, the next hit is blocked"));
        T.Expect(Live->GetGuardPhase() == EVTGGuardPhase::Armor && FighterAnim->Montage_IsPlaying(CounterMove) && bShoveCue,
                 TEXT("23 a block on a healthy bar: the counter starts at once (no waiting out the guard), the shove cue plays"));
        T.Expect(SaShow->IsInHitStun() && Launch.X > 0.f && FMath::Abs(Launch.Y) < 1.f,
                 FString::Printf(TEXT("23 Sa is shoved straight away from him and cannot act (launch %s)"), *Launch.ToString()));
        const int32 Planned = Live->GetFollowUpsLeft();
        T.Expect(Planned >= Human->FollowUpsMin && Planned <= FMath::Max(Human->FollowUpsMin, Human->FollowUpsMax),
                 FString::Printf(TEXT("23 the combo plans %d follow-ups (row: %d to %d)"), Planned, Human->FollowUpsMin, Human->FollowUpsMax));

        // 24: once the counter's blows are out it hands over to a follow-up, with its own unstoppable wind-up.
        FighterAnim->Montage_SetPosition(CounterMove, FMath::Min(UVTGPostureComponent::HitWindowEnd(CounterMove) + Human->FollowUpGap + .01f,
                                                                 CounterMove->GetPlayLength() - .01f));
        Live->Advance(.01f);
        const UAnimMontage* Next = FighterAnim->GetCurrentActiveMontage();
        const bool bIsFollowUp = Next && Human->FollowUps.ContainsByPredicate([Next](const TSoftObjectPtr<UAnimMontage>& M) { return M.Get() == Next; });
        T.Expect(Planned == 0 || (bIsFollowUp && Next != CounterMove && Live->GetGuardPhase() == EVTGGuardPhase::Armor &&
                                  Live->GetFollowUpsLeft() == Planned - 1),
                 FString::Printf(TEXT("24 the counter chains into a different move, wind-up armored (%s)"), *GetNameSafe(Next)));
        // Step-in: Sa slid away; through the wind-up he turns to her and closes in at the row's speed.
        if (Planned > 0 && Human->ComboStepSpeed > 0.f)
        {
            Sa->SetActorLocation(FVector(2000, 600, 300));
            const FVector Before = Fighter->GetActorLocation();
            Live->AdvanceStepIn(.1f);
            const FVector Moved = Fighter->GetActorLocation() - Before;
            T.Expect(FMath::IsNearlyEqual(Moved.Size2D(), Human->ComboStepSpeed * .1f, 1.f) && Moved.Y > 0.f &&
                         Fighter->GetActorForwardVector().Y > .99f,
                     FString::Printf(TEXT("24 he turns to her and steps in %.0f cm in 0.1s (moved %s)"), Human->ComboStepSpeed * .1f, *Moved.ToString()));
            Place(150.f);
        }
        // Past the first blow of a combo move: armored rows still shrug hits off.
        if (Next)
        {
            FighterAnim->Montage_SetPosition(const_cast<UAnimMontage*>(Next), UVTGPostureComponent::HitWindowStart(Next) + .01f);
            Live->Advance(.01f);
            Live->ResolveHit(10.f, FromSa, nullptr, bReact, HitMontage);
            T.Expect(!Human->bAttackArmor || (!bReact && Live->GetGuardPhase() == EVTGGuardPhase::Counter),
                     TEXT("24 past its first blow a combo move keeps going through hits (attack armor)"));
        }
        // The combo ends: every move stopped in turn, it runs out of follow-ups and the guard is over.
        for (int32 Step = 0; Step < Human->FollowUpsMax + 3 && Live->GetGuardPhase() != EVTGGuardPhase::None; ++Step)
        {
            FighterCharacter->StopAnimMontage();
            Live->Advance(.01f);
        }
        T.Expect(Live->GetGuardPhase() == EVTGGuardPhase::None && Live->GetFollowUpsLeft() == 0, TEXT("24 the combo runs out and the guard is over"));

        // 25: a weak bar only holds: no shove, the guard stays up and can be broken.
        ResetLive();
        Place(150.f);
        Live->ApplyPosture(Live->GetMaxPosture() * (1.f - Human->PushOffAbove) + 1.f);
        RaiseLiveGuard();
        const float LaunchBefore = Sa->GetCharacterMovement()->PendingLaunchVelocity.X;
        for (int32 Block = 0; Block < Human->PushOffAfterBlocks + 1; ++Block)
            Live->ResolveHit(10.f, FromSa, nullptr, bReact, HitMontage);
        Live->Advance(.01f);
        T.Expect(Live->GetGuardPhase() == EVTGGuardPhase::Guard && FMath::IsNearlyEqual(Sa->GetCharacterMovement()->PendingLaunchVelocity.X, LaunchBefore),
                 FString::Printf(TEXT("25 below %.0f%% of the bar the guard only holds: no shove, no counter yet"), Human->PushOffAbove * 100.f));
        Live->ApplyPosture(Live->GetMaxPosture());
        T.Expect(Live->IsBroken(), TEXT("25 and it breaks"));
    }
    else
        T.Expect(false, TEXT("23 the bar fighter, a stand-in Sa and a Human row that shoves are all there"));

    // 26: hit stun has a limit. Guard switched off for this, so only the reactions count.
    if (Live && FighterCharacter && FighterAnim && Attack && State && Human->PoiseAfterReactions > 0)
    {
        ResetLive();
        FVTGEnemyTypeRow* Editable = const_cast<FVTGEnemyTypeRow*>(Human);
        const int32 GuardWas = Editable->GuardAfterHits;
        Editable->GuardAfterHits = 0;
        bool bAllFlinched = true;
        for (int32 Hit = 0; Hit < Human->PoiseAfterReactions; ++Hit)
        {
            Live->ResolveHit(10.f, FromSa, nullptr, bReact, HitMontage);
            bAllFlinched &= bReact;
        }
        Live->ResolveHit(10.f, FromSa, nullptr, bReact, HitMontage);
        T.Expect(bAllFlinched && Live->IsPoised() && !bReact,
                 FString::Printf(TEXT("26 %d reactions in a row, then it stops flinching"), Human->PoiseAfterReactions));
        FighterCharacter->PlayAnimMontage(Attack);
        State->SetIntPropertyValue(State->ContainerPtrToValuePtr<void>(Behaviors), int64(UVTGPostureComponent::KitAIAttacking));
        FighterAnim->Montage_SetPosition(Attack, 0.f);
        Live->Advance(.01f);
        T.Expect(Live->InAttackArmor(), TEXT("26 its next attack cannot be stopped even in the wind-up"));
        FighterCharacter->StopAnimMontage();
        State->SetIntPropertyValue(State->ContainerPtrToValuePtr<void>(Behaviors), int64(0));
        Live->Advance(.01f);
        T.Expect(!Live->IsPoised(), TEXT("26 and once that attack is over it flinches again"));
        Live->ResolveHit(10.f, FromSa, nullptr, bReact, HitMontage);
        T.Expect(bReact, TEXT("26 (the next hit reacts)"));
        // Poised but never attacking: it lets go after PoiseSeconds.
        Live->Advance(Human->PoiseWindow + .1f);
        for (int32 Hit = 0; Hit < Human->PoiseAfterReactions; ++Hit)
            Live->ResolveHit(10.f, FromSa, nullptr, bReact, HitMontage);
        const bool bPoisedAgain = Live->IsPoised();
        Live->Advance(Human->PoiseSeconds + .05f);
        T.Expect(bPoisedAgain && !Live->IsPoised(), TEXT("26 poised with no attack coming: it lets go after PoiseSeconds"));
        Editable->GuardAfterHits = GuardWas;
    }
    else
        T.Expect(false, TEXT("26 the Human row has a hit-stun limit"));

    // 27: an attack cut off by a hit reaction is noticed; another montage (the guard's own, a non-attack) is not.
    if (Live && Attack)
    {
        ResetLive();
        Live->HandleMontageBlendingOut(Attack, true);
        const bool bCut = Live->HasCutAttack();
        Live->Advance(.01f); // nothing playing and no AI controller here: it clears without restarting anything
        const bool bCleared = !Live->HasCutAttack();
        Live->HandleMontageBlendingOut(Attack, false);
        const bool bEndedNaturally = !Live->HasCutAttack();
        Live->HandleMontageBlendingOut(const_cast<UAnimMontage*>(Human->HitFront.LoadSynchronous()), true);
        T.Expect(bCut && bCleared && bEndedNaturally && !Live->HasCutAttack(),
                 TEXT("27 a cut-off attack is noticed and handled once; a finished attack or a cut hit reaction is not"));
    }

    World->DestroyWorld(false);
    GEngine->DestroyWorldContext(World);
    UE_LOG(LogTemp, Display, TEXT("POSTURE TEST failures=%d"), T.Failures);
    return T.Failures;
}
} // namespace VTGPostureSetup

UVTGPostureCommandlet::UVTGPostureCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UVTGPostureCommandlet::Main(const FString& Params)
{
    if (FParse::Param(*Params, TEXT("Test")))
        return VTGPostureSetup::Test();
    if (FParse::Param(*Params, TEXT("Apply")))
        return VTGPostureSetup::Apply();
    VTGPostureSetup::Inspect();
    return 0;
}
