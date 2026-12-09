#include "VTGInterruptCommandlet.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Combat/VTGCombatComponent.h"
#include "Combat/VTGCombatPresentation.h"
#include "Combat/VTGComboTree.h"
#include "Combat/VTGDamageTypes.h"
#include "Combat/VTGHitEffectNotify.h"
#include "Combat/VTGPosture.h"
#include "Engine/DataTable.h"
#include "Misc/FileHelper.h"
#include "VTGInstanceOverrides.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "GameFramework/DamageType.h"
#include "HAL/FileManager.h"
#include "K2Node_CallFunction.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace VTGInterrupt
{
const TCHAR* PlayerPath = TEXT("/Game/ThirdPerson/Blueprints/BP_Player_Sa");
const TCHAR* ToolkitDamage = TEXT("/Game/AI/BossAIToolkit/Blueprints/DamageTypes/BP_DamageType_Default.BP_DamageType_Default_C");
const TCHAR* TypesFolder = TEXT("/Game/Blueprints/Combat/DamageTypes/");
const TCHAR* StrikeName = TEXT("BP_DamageType_Strike");
const TCHAR* HeavyName = TEXT("BP_DamageType_HeavyStrike");
const TCHAR* HumanHits = TEXT("/Game/AI/AIBehaviorSystem/Blueprint/Component/BP_CollisionComponent");
const TCHAR* HeavyClip = TEXT("/Game/Characters/Sa/Anm/GetHit/Sa_Large_Hit_Inplace");
const TCHAR* HeavyMontage = TEXT("/Game/Characters/Sa/Anm/GetHit/AM_Sa_HitReact_Heavy");
const TCHAR* Trees[] = {TEXT("/Game/Characters/Sa/Anm/Combat/DA_ComboTree_Unarmed"),
                        TEXT("/Game/Characters/Sa/Anm/Sa_Hammer/DA_ComboTree_Hammer")};
/** The heavy row as C++ first gave it: only that value is replaced, a tuned one is the user's. */
constexpr float OldHeavyStun = .93f;
/**
 * The heavy stun: "a little longer" than a normal hit's 0.58s. The clip is 2.6s (a knockback and a
 * recovery); the reaction is retimed to the stun, so the whole motion plays, faster. HeavyHit.Stun =
 * the clip's length plays it at its own speed.
 */
constexpr float HeavyStun = 1.5f;
const FName Track(TEXT("7 Interruptible"));

// ---- enemies -------------------------------------------------------------------------------------

const TCHAR* EnemyTable = TEXT("/Game/Characters/DT_EnemyTypes");
const TCHAR* EggPath = TEXT("/Game/Characters/Monster/SeaMonsterBoss/BP_SeaMonster_Egg");
/** Written once the starting cells and enemy windows are in: after that the table and the montages are the user's. */
const TCHAR* EnemyMarker = TEXT("Scripts/Interrupt/EnemyPresetsWritten.txt");
/** -EnemyWindows: preset windows on enemy attack montages that have none, even after the marker (cells untouched). */
bool bEnemyWindowsOnly = false;

/** The starting classes. Two cells per row: while the crust is up, and once it is gone (or never there). */
struct FStartRule
{
    const TCHAR* Row;
    EVTGInterruptBy WhileArmored;
    EVTGInterruptBy Bare;
};
const FStartRule StartRules[] = {
    {TEXT("AbyssLeech"), EVTGInterruptBy::Nothing, EVTGInterruptBy::Finisher}, // crust: nothing; bare: only finishers
    {TEXT("Egg"), EVTGInterruptBy::Nothing, EVTGInterruptBy::Finisher},        // its old InterruptedBy=Heavy: jabs cannot lock it out of Gas Burst
    {TEXT("Human"), EVTGInterruptBy::Nothing, EVTGInterruptBy::Anything},
    {TEXT("HumanBat"), EVTGInterruptBy::Nothing, EVTGInterruptBy::Anything},
};

FString RuleName(EVTGInterruptBy Rule)
{
    return StaticEnum<EVTGInterruptBy>()->GetDisplayNameTextByValue(int64(Rule)).ToString();
}

bool IsEnemyAttack(const UAnimMontage* Montage)
{
    return Montage && UVTGPostureComponent::HitWindowStart(Montage) < Montage->GetPlayLength();
}

/** Every enemy blueprint that carries a Posture component, with that component (inherited ones included). */
TArray<TPair<UBlueprint*, const UVTGPostureComponent*>> Enemies()
{
    TArray<TPair<UBlueprint*, const UVTGPostureComponent*>> Out;
    TArray<FAssetData> Assets;
    FARFilter Filter;
    Filter.ClassPaths.Add(UBlueprint::StaticClass()->GetClassPathName());
    Filter.PackagePaths.Add(TEXT("/Game/Characters"));
    Filter.bRecursivePaths = true;
    FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get().GetAssets(Filter, Assets);
    Assets.Sort([](const FAssetData& A, const FAssetData& B) { return A.AssetName.LexicalLess(B.AssetName); });
    for (const FAssetData& Asset : Assets)
    {
        const FString Name = Asset.AssetName.ToString();
        if (!Name.StartsWith(TEXT("BP_Enm_")) && Name != TEXT("BP_SeaMonster_Egg"))
            continue;
        auto* Blueprint = Cast<UBlueprint>(Asset.GetAsset());
        if (!Blueprint || !Blueprint->GeneratedClass)
            continue;
        const UVTGPostureComponent* Posture = nullptr;
        for (UActorComponent* Template : VTGInstanceOverrides::EffectiveTemplates(Blueprint->GeneratedClass))
            if ((Posture = Cast<UVTGPostureComponent>(Template)) != nullptr)
                break;
        if (Posture || Name == TEXT("BP_SeaMonster_Egg")) // the egg is listed before it has one, so -Inspect shows its attacks
            Out.Add({Blueprint, Posture});
    }
    return Out;
}

/** The attacks an enemy can play: montages with a hit window reachable from its blueprint through its own data
 *  (ability blueprints, phase tables). The kits' shared folders are not walked, only collected from. */
TArray<UAnimMontage*> EnemyAttacks(const UBlueprint* Enemy)
{
    IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
    TArray<UAnimMontage*> Out;
    TSet<FName> Seen;
    TArray<TPair<FName, int32>> Open = {{Enemy->GetOutermost()->GetFName(), 0}};
    while (!Open.IsEmpty())
    {
        const TPair<FName, int32> Next = Open.Pop();
        if (Seen.Contains(Next.Key))
            continue;
        Seen.Add(Next.Key);
        const FString Package = Next.Key.ToString();
        // DT_EnemyTypes is everyone's table: through it every enemy would "own" the humans' counters.
        if (!Package.StartsWith(TEXT("/Game/")) || Package.StartsWith(TEXT("/Game/Characters/Sa/")) || Package.StartsWith(TEXT("/Game/ThirdPerson/")) ||
            Package == EnemyTable)
            continue;
        TArray<FAssetData> Assets;
        Registry.GetAssetsByPackageName(Next.Key, Assets);
        bool bWalk = Next.Value == 0;
        for (const FAssetData& Asset : Assets)
        {
            const FName Class = Asset.AssetClassPath.GetAssetName();
            if (Class == UAnimMontage::StaticClass()->GetFName())
            {
                if (auto* Montage = Cast<UAnimMontage>(Asset.GetAsset()); IsEnemyAttack(Montage))
                    Out.AddUnique(Montage);
            }
            else if (Next.Value > 0 && Next.Value < 4 && !Package.StartsWith(TEXT("/Game/AI/")) &&
                     (Class == TEXT("Blueprint") || Class == TEXT("DataTable") || Class.ToString().Contains(TEXT("DataAsset"))))
                bWalk = true;
        }
        if (!bWalk)
            continue;
        TArray<FName> Deps;
        Registry.GetDependencies(Next.Key, Deps, UE::AssetRegistry::EDependencyCategory::Package);
        for (const FName& Dep : Deps)
            Open.Add({Dep, Next.Value + 1});
    }
    Out.Sort([](const UAnimMontage& A, const UAnimMontage& B) { return A.GetName() < B.GetName(); });
    return Out;
}

void Say(const FString& Line) { UE_LOG(LogTemp, Display, TEXT("INTERRUPT %s"), *Line); }

template <class T> T* Load(const FString& Path) { return LoadObject<T>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet); }

void Backup(UObject* Object)
{
    const FString File = FPackageName::LongPackageNameToFilename(Object->GetOutermost()->GetName(),
                                                                FPackageName::GetAssetPackageExtension());
    const FString To = FPaths::ProjectDir() / TEXT("Scripts/Interrupt/Backup") / FPaths::GetCleanFilename(File);
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(To), true);
    if (IFileManager::Get().FileExists(*File) && !IFileManager::Get().FileExists(*To))
        IFileManager::Get().Copy(*To, *File);
}

bool Save(UObject* Object)
{
    UPackage* Package = Object->GetOutermost();
    Package->MarkPackageDirty();
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    Args.SaveFlags = SAVE_NoError;
    return UPackage::SavePackage(Package, Object,
                                 *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()),
                                 Args);
}

bool Compile(UBlueprint* Blueprint)
{
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FCompilerResultsLog Log;
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection, &Log);
    return Log.NumErrors == 0 && Blueprint->Status != BS_Error;
}

UClass* TypeClass(const TCHAR* Name)
{
    return LoadObject<UClass>(nullptr, *FString::Printf(TEXT("%s%s.%s_C"), TypesFolder, Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
}

UVTGPlayerPresentationComponent* Presentation(UBlueprint* Blueprint)
{
    for (USCS_Node* Node : Blueprint->SimpleConstructionScript->GetAllNodes())
        if (auto* Found = Cast<UVTGPlayerPresentationComponent>(Node->ComponentTemplate))
            return Found;
    return nullptr;
}

/** The Apply Point Damage call in the AI kit's hit component, whose class pin decides what a human hit is. */
UEdGraphPin* HumanDamagePin(UBlueprint* Blueprint)
{
    TArray<UEdGraph*> Graphs;
    Blueprint->GetAllGraphs(Graphs);
    for (UEdGraph* Graph : Graphs)
        for (UEdGraphNode* Node : Graph->Nodes)
            if (auto* Call = Cast<UK2Node_CallFunction>(Node);
                Call && Call->GetTargetFunction() && Call->GetTargetFunction()->GetFName() == TEXT("ApplyPointDamage"))
                if (UEdGraphPin* Pin = Call->FindPin(TEXT("DamageTypeClass")); Pin && Pin->LinkedTo.IsEmpty())
                    return Pin;
    return nullptr;
}

/** Where the montage strikes: the union of its "6 Hit VFX" bars. False when it has none. */
bool StrikeSpan(const UAnimMontage* Montage, float& From, float& To)
{
    From = TNumericLimits<float>::Max();
    To = -1.f;
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
        if (Cast<UVTGHitEffectNotify>(Event.NotifyStateClass))
        {
            From = FMath::Min(From, Event.GetTriggerTime());
            To = FMath::Max(To, Event.GetEndTriggerTime());
        }
    return To >= 0.f;
}

TArray<UAnimMontage*> AttackMontages()
{
    TArray<UAnimMontage*> Out;
    for (const TCHAR* Path : Trees)
        if (auto* Tree = Load<UVTGComboTree>(Path))
        {
            for (const FVTGComboMove& Move : Tree->Moves)
                if (Move.Montage)
                    Out.AddUnique(Move.Montage);
            for (const FVTGComboOverride& Override : Tree->Overrides)
                if (Override.Montage)
                    Out.AddUnique(Override.Montage);
        }
    return Out;
}

FString Windows(const UAnimMontage* Montage)
{
    FString Out;
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
        if (Cast<UVTGInterruptibleNotify>(Event.NotifyStateClass))
            Out += FString::Printf(TEXT(" [%.2f-%.2f]"), Event.GetTriggerTime(), Event.GetEndTriggerTime());
    return Out.IsEmpty() ? TEXT(" (none: always interruptible)") : Out;
}

void Inspect()
{
    if (UBlueprint* Player = Load<UBlueprint>(PlayerPath))
        if (UVTGPlayerPresentationComponent* Component = Presentation(Player))
        {
            for (const auto& Pair : Component->HitWeights)
                Say(FString::Printf(TEXT("hit table %s -> %s"), *GetNameSafe(Pair.Key.Get()), *UEnum::GetValueAsString(Pair.Value)));
            Say(FString::Printf(TEXT("heavy row stun=%.2f invincible=%.2f lockMove=%d montage=%s"), Component->HeavyHit.Stun,
                                Component->HeavyHit.Invincible, Component->HeavyHit.bLockMovement, *GetNameSafe(Component->HitReactHeavy)));
        }
    if (UBlueprint* Human = Load<UBlueprint>(HumanHits))
        if (UEdGraphPin* Pin = HumanDamagePin(Human))
            Say(FString::Printf(TEXT("human hits deal %s"), *GetNameSafe(Pin->DefaultObject)));
    if (auto* Clip = Load<UAnimSequence>(HeavyClip))
        Say(FString::Printf(TEXT("heavy clip %s %.3fs"), *Clip->GetName(), Clip->GetPlayLength()));
    for (UAnimMontage* Montage : AttackMontages())
    {
        float From, To;
        const bool bStrike = StrikeSpan(Montage, From, To);
        Say(FString::Printf(TEXT("%s len=%.2f strike=%s windows:%s"), *Montage->GetName(), Montage->GetPlayLength(),
                            bStrike ? *FString::Printf(TEXT("%.2f-%.2f"), From, To) : TEXT("NONE"), *Windows(Montage)));
    }
    if (const auto* Table = Load<UDataTable>(EnemyTable))
        for (const auto& Pair : Table->GetRowMap())
        {
            const auto* Row = reinterpret_cast<const FVTGEnemyTypeRow*>(Pair.Value);
            Say(FString::Printf(TEXT("enemy row %s: crust up=%s, bare=%s (MaxArmor %.0f)"), *Pair.Key.ToString(),
                                *RuleName(Row->InterruptWhileArmored), *RuleName(Row->Interrupt), Row->MaxArmor));
        }
    for (const auto& Enemy : Enemies())
    {
        Say(FString::Printf(TEXT("enemy %s row=%s"), *Enemy.Key->GetName(),
                            Enemy.Value ? *Enemy.Value->EnemyType.RowName.ToString() : TEXT("(no Posture component)")));
        for (UAnimMontage* Montage : EnemyAttacks(Enemy.Key))
            Say(FString::Printf(TEXT("   %s len=%.2f hit=%.2f-%.2f windows:%s"), *Montage->GetName(), Montage->GetPlayLength(),
                                UVTGPostureComponent::HitWindowStart(Montage), UVTGPostureComponent::HitWindowEnd(Montage),
                                *Windows(Montage)));
    }
}

// ---- apply ----------------------------------------------------------------------------------------

UClass* EnsureType(const TCHAR* Name, UClass* Parent, int32& Changed)
{
    if (UClass* Existing = TypeClass(Name))
        return Existing;
    if (!Parent)
        return nullptr;
    UPackage* Package = CreatePackage(*(FString(TypesFolder) + Name));
    UBlueprint* Blueprint = FKismetEditorUtilities::CreateBlueprint(Parent, Package, FName(Name), BPTYPE_Normal,
                                                                    UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
    if (!Blueprint || !Compile(Blueprint))
        return nullptr;
    FAssetRegistryModule::AssetCreated(Blueprint);
    if (!Save(Blueprint))
        return nullptr;
    ++Changed;
    Say(FString::Printf(TEXT("made %s (parent %s)"), Name, *Parent->GetName()));
    return Blueprint->GeneratedClass;
}

UAnimMontage* EnsureHeavyMontage(int32& Changed)
{
    if (auto* Existing = Load<UAnimMontage>(HeavyMontage))
        return Existing;
    auto* Clip = Load<UAnimSequence>(HeavyClip);
    if (!Clip)
        return nullptr;
    const FString Name = FPackageName::GetShortName(HeavyMontage);
    UPackage* Package = CreatePackage(HeavyMontage);
    auto* Montage = NewObject<UAnimMontage>(Package, FName(Name), RF_Public | RF_Standalone);
    Montage->SetSkeleton(Clip->GetSkeleton());
    Montage->SetPreviewMesh(Clip->GetPreviewMesh());
    FSlotAnimationTrack& Slot = Montage->SlotAnimTracks[0];
    Slot.SlotName = FAnimSlotGroup::DefaultSlotName; // DefaultSlot: it has to cut whatever she was swinging
    FAnimSegment Segment;
    Segment.SetAnimReference(Clip, true);
    Segment.AnimStartTime = 0.f;
    Segment.AnimEndTime = Clip->GetPlayLength();
    Segment.AnimPlayRate = 1.f;
    Segment.StartPos = 0.f;
    Slot.AnimTrack.AnimSegments.Add(Segment);
    FCompositeSection Section;
    Section.SectionName = TEXT("Default");
    Section.Link(Clip, 0.f);
    Montage->CompositeSections.Add(Section);
    Montage->BlendIn.SetBlendTime(.1f);
    Montage->BlendOut.SetBlendTime(.25f);
    Montage->RateScale = 1.f;
    Montage->SetCompositeLength(Clip->GetPlayLength());
    Montage->PostEditChange();
    FAssetRegistryModule::AssetCreated(Montage);
    if (!Save(Montage))
        return nullptr;
    ++Changed;
    Say(FString::Printf(TEXT("made %s from %s, %.2fs"), *Name, *Clip->GetName(), Clip->GetPlayLength()));
    return Montage;
}

bool WirePlayer(UClass* Strike, UClass* Heavy, UAnimMontage* HeavyReaction, int32& Changed)
{
    UBlueprint* Player = Load<UBlueprint>(PlayerPath);
    UVTGPlayerPresentationComponent* Component = Player ? Presentation(Player) : nullptr;
    if (!Component || !Strike || !Heavy)
        return false;
    TArray<FString> Did;
    if (!Component->HitWeights.Contains(Strike))
    {
        Component->HitWeights.Add(Strike, EVTGHitWeight::Normal);
        Did.Add(TEXT("Strike = normal"));
    }
    if (!Component->HitWeights.Contains(Heavy))
    {
        Component->HitWeights.Add(Heavy, EVTGHitWeight::Heavy);
        Did.Add(TEXT("HeavyStrike = heavy"));
    }
    if (HeavyReaction && !Component->HitReactHeavy)
    {
        Component->HitReactHeavy = HeavyReaction;
        Did.Add(TEXT("heavy reaction montage"));
    }
    // Mercy frames a hair longer than the stun, as the other rows have.
    if (HeavyReaction && FMath::IsNearlyEqual(Component->HeavyHit.Stun, OldHeavyStun, .005f))
    {
        Component->HeavyHit.Stun = HeavyStun;
        Component->HeavyHit.Invincible = FMath::Max(Component->HeavyHit.Invincible, Component->HeavyHit.Stun + .02f);
        Did.Add(FString::Printf(TEXT("heavy stun %.2fs"), Component->HeavyHit.Stun));
    }
    if (Did.IsEmpty())
        return true;
    Backup(Player);
    Component->Modify();
    if (!Compile(Player) || !Save(Player))
        return false;
    ++Changed;
    Say(TEXT("player: ") + FString::Join(Did, TEXT(", ")));
    return true;
}

bool WireHumans(UClass* Strike, int32& Changed)
{
    UBlueprint* Human = Load<UBlueprint>(HumanHits);
    UEdGraphPin* Pin = Human ? HumanDamagePin(Human) : nullptr;
    if (!Pin || !Strike)
    {
        Say(TEXT("BROKEN: could not find the human hit's Apply Point Damage"));
        return false;
    }
    if (Pin->DefaultObject == Strike)
        return true;
    // Only the toolkit default (or nothing) is replaced; any other choice someone made stays.
    if (Pin->DefaultObject && Pin->DefaultObject->GetPathName() != ToolkitDamage)
    {
        Say(FString::Printf(TEXT("human hits deal %s - left alone"), *GetNameSafe(Pin->DefaultObject)));
        return true;
    }
    Backup(Human);
    Pin->GetSchema()->TrySetDefaultObject(*Pin, Strike);
    if (!Compile(Human) || !Save(Human))
        return false;
    ++Changed;
    Say(TEXT("human hits now deal Strike (普通击)"));
    return true;
}

void AddWindow(UAnimMontage* Montage, float Start, float End)
{
    int32 TrackIndex = Montage->AnimNotifyTracks.IndexOfByPredicate([](const FAnimNotifyTrack& T) { return T.TrackName == Track; });
    if (TrackIndex == INDEX_NONE)
        TrackIndex = Montage->AnimNotifyTracks.Add(FAnimNotifyTrack(Track, FLinearColor::White));
    auto* Bar = NewObject<UVTGInterruptibleNotify>(Montage, NAME_None, RF_Transactional);
    FAnimNotifyEvent Event;
    Event.NotifyStateClass = Bar;
    Event.NotifyName = FName(*Bar->GetNotifyName_Implementation());
    Event.TrackIndex = TrackIndex;
    Event.Guid = FGuid::NewGuid();
    Event.Link(Montage, Start);
    Event.SetDuration(End - Start);
    Event.EndLink.Link(Montage, End);
    Montage->Notifies.Add(Event);
}

bool PresetWindows(int32& Changed)
{
    for (UAnimMontage* Montage : AttackMontages())
    {
        if (UVTGInterruptibleNotify::HasAny(Montage))
            continue; // someone's already - theirs
        float From, To;
        if (!StrikeSpan(Montage, From, To))
        {
            Say(FString::Printf(TEXT("%s has no Hit VFX bar - left always interruptible"), *Montage->GetName()));
            continue;
        }
        const float Length = Montage->GetPlayLength();
        Backup(Montage);
        Montage->Modify();
        // Wind-up: everything before the blow. Recovery: everything after it.
        if (From > .02f)
            AddWindow(Montage, 0.f, From);
        if (To < Length - .02f)
            AddWindow(Montage, To, Length);
        Montage->SortNotifies();
        Montage->RefreshCacheData();
        Montage->PostEditChange();
        if (!Save(Montage))
            return false;
        ++Changed;
        Say(FString::Printf(TEXT("%s windows:%s"), *Montage->GetName(), *Windows(Montage)));
    }
    return true;
}

bool GiveEggPosture(UDataTable* Table, int32& Changed)
{
    UBlueprint* Egg = Load<UBlueprint>(EggPath);
    if (!Egg || !Egg->SimpleConstructionScript || !Egg->GeneratedClass)
        return false;
    for (UActorComponent* Template : VTGInstanceOverrides::EffectiveTemplates(Egg->GeneratedClass))
        if (Cast<UVTGPostureComponent>(Template))
            return true;
    Backup(Egg);
    Egg->Modify();
    // Row Egg has no bar to break (Break None), so this adds nothing but the interrupt rule and the attack warning.
    USCS_Node* Node = Egg->SimpleConstructionScript->CreateNode(UVTGPostureComponent::StaticClass(), TEXT("Posture"));
    auto* Template = CastChecked<UVTGPostureComponent>(Node->ComponentTemplate);
    Template->EnemyType.DataTable = Table;
    Template->EnemyType.RowName = TEXT("Egg");
    Egg->SimpleConstructionScript->AddNode(Node);
    if (!Compile(Egg) || !Save(Egg))
        return false;
    ++Changed;
    Say(TEXT("BP_SeaMonster_Egg: Posture component on row Egg"));
    return true;
}

bool PresetEnemies(int32& Changed)
{
    auto* Table = Load<UDataTable>(EnemyTable);
    if (!Table || Table->RowStruct != FVTGEnemyTypeRow::StaticStruct() || !GiveEggPosture(Table, Changed))
        return false;
    const FString Marker = FPaths::ProjectDir() / EnemyMarker;
    const bool bWritten = IFileManager::Get().FileExists(*Marker);
    if (bWritten && !bEnemyWindowsOnly)
    {
        Say(TEXT("enemy presets were written before - table cells and enemy windows are yours now, left alone "
                 "(-EnemyWindows presets montages that still have none)"));
        return true;
    }
    if (!bWritten)
    {
    Backup(Table);
    Table->Modify();
    for (const FStartRule& Rule : StartRules)
        if (auto* Row = Table->FindRow<FVTGEnemyTypeRow>(Rule.Row, TEXT("VTGInterrupt"), false))
        {
            Row->InterruptWhileArmored = Rule.WhileArmored;
            Row->Interrupt = Rule.Bare;
            Say(FString::Printf(TEXT("row %s: crust up=%s, bare=%s"), Rule.Row, *RuleName(Rule.WhileArmored), *RuleName(Rule.Bare)));
        }
    Table->MarkPackageDirty();
    if (!Save(Table))
        return false;
    ++Changed;
    }
    TArray<UAnimMontage*> Done;
    for (const auto& Enemy : Enemies())
        for (UAnimMontage* Montage : EnemyAttacks(Enemy.Key))
        {
            if (Done.Contains(Montage) || UVTGInterruptibleNotify::HasAny(Montage))
                continue;
            Done.Add(Montage);
            const float Length = Montage->GetPlayLength();
            const float From = UVTGPostureComponent::HitWindowStart(Montage);
            const float To = UVTGPostureComponent::HitWindowEnd(Montage);
            Backup(Montage);
            Montage->Modify();
            // Wind-up and recovery can be cut (by whatever the row allows); the blow itself cannot.
            if (From > .02f)
                AddWindow(Montage, 0.f, From);
            if (To < Length - .02f)
                AddWindow(Montage, To, Length);
            Montage->SortNotifies();
            Montage->RefreshCacheData();
            Montage->PostEditChange();
            if (!Save(Montage))
                return false;
            ++Changed;
            Say(FString::Printf(TEXT("%s (%s) windows:%s"), *Montage->GetName(), *Enemy.Key->GetName(), *Windows(Montage)));
        }
    FFileHelper::SaveStringToFile(TEXT("Starting interrupt cells and enemy montage windows written by -run=VTGInterrupt -Apply.\nDeleting this file lets -Apply write the starting cells again, over yours. For a new enemy attack, -EnemyWindows is enough.\n"),
                                  *Marker);
    return true;
}

// ---- the sewer boss (Eyed Broodnest) ---------------------------------------------------------------
//
// Its three moves, by what they are: the gas is something she stands in (light, the toolkit's poison type
// already is), the acid is a blow (普通击), the headbutt knocks the sense out of her (重击 - shove, long
// stun, dazed screen). Only a move still on the toolkit's own types is switched: a type somebody picked
// by hand is theirs.

const TCHAR* SewerPhases = TEXT("/Game/Characters/Monster/SeaMonsterBoss/DT_SeaMonster_Phases");
const FName SewerBossPhase(TEXT("SeaMonster_P1"));
const TCHAR* ToolkitTypesFolder = TEXT("/Game/AI/BossAIToolkit/Blueprints/DamageTypes/");

/** Each of the boss's moves and the damage type it deals now; with bWrite, AcidSpit and Headbutt are switched first. */
bool ArmSewerBoss(UClass* Strike, UClass* Heavy, int32& Changed, bool bWrite = true, TMap<FString, const UObject*>* Dealt = nullptr)
{
    auto* Table = Load<UDataTable>(SewerPhases);
    uint8* Row = Table ? Table->FindRowUnchecked(SewerBossPhase) : nullptr;
    if (!Row || !Strike || !Heavy)
    {
        Say(FString::Printf(TEXT("sewer boss: no %s row in %s"), *SewerBossPhase.ToString(), SewerPhases));
        return false;
    }
    // The toolkit's structs are Blueprint structs: their fields carry a GUID suffix, so match the authored name.
    auto FieldOf = [](const UStruct* Struct, const TCHAR* Name) -> FProperty*
    {
        for (TFieldIterator<FProperty> It(Struct); It; ++It)
            if (It->GetAuthoredName() == Name || It->GetName() == Name)
                return *It;
        return nullptr;
    };
    const auto* List = CastField<FArrayProperty>(FieldOf(Table->RowStruct, TEXT("Abilities")));
    const auto* Item = List ? CastField<FStructProperty>(List->Inner) : nullptr;
    if (!Item)
    {
        Say(TEXT("sewer boss: no Abilities array on the phase row"));
        return false;
    }
    const FProperty* NameField = FieldOf(Item->Struct, TEXT("AbilityName"));
    const auto* DamageField = CastField<FStructProperty>(FieldOf(Item->Struct, TEXT("Damage")));
    const auto* TypeField = DamageField ? CastField<FObjectPropertyBase>(FieldOf(DamageField->Struct, TEXT("DamageType"))) : nullptr;
    if (!NameField || !TypeField)
    {
        Say(TEXT("sewer boss: ability / damage type fields not found"));
        return false;
    }
    TArray<FString> Did;
    FScriptArrayHelper Abilities(List, List->ContainerPtrToValuePtr<void>(Row));
    for (int32 Index = 0; Index < Abilities.Num(); ++Index)
    {
        void* Entry = Abilities.GetRawPtr(Index);
        FString Name;
        NameField->ExportTextItem_InContainer(Name, Entry, nullptr, nullptr, PPF_None);
        void* Damage = DamageField->ContainerPtrToValuePtr<void>(Entry);
        const UObject* Was = TypeField->GetObjectPropertyValue_InContainer(Damage);
        if (Dealt)
            Dealt->Add(Name, Was);
        UClass* Want = Name == TEXT("AcidSpit") ? Strike : Name == TEXT("Headbutt") ? Heavy : nullptr;
        if (!bWrite || !Want)
            continue;
        if (Was == Want || (Was && !Was->GetPathName().StartsWith(ToolkitTypesFolder)))
            continue;
        if (Dealt)
            Dealt->Add(Name, Want);
        if (Did.IsEmpty())
        {
            Backup(Table);
            Table->Modify();
        }
        TypeField->SetObjectPropertyValue_InContainer(Damage, Want);
        Did.Add(FString::Printf(TEXT("%s %s -> %s"), *Name, *GetNameSafe(Was), *Want->GetName()));
    }
    if (Did.IsEmpty())
        return true;
    if (!Save(Table))
        return false;
    ++Changed;
    Say(TEXT("sewer boss: ") + FString::Join(Did, TEXT(", ")));
    return true;
}

int32 Apply()
{
    int32 Changed = 0;
    UClass* Toolkit = LoadObject<UClass>(nullptr, ToolkitDamage);
    UClass* Strike = EnsureType(StrikeName, Toolkit, Changed);
    UClass* Heavy = EnsureType(HeavyName, Strike, Changed);
    UAnimMontage* HeavyReaction = EnsureHeavyMontage(Changed);
    const bool bOk = Strike && Heavy && WirePlayer(Strike, Heavy, HeavyReaction, Changed) && WireHumans(Strike, Changed) &&
                     PresetWindows(Changed) && PresetEnemies(Changed) && ArmSewerBoss(Strike, Heavy, Changed);
    Say(FString::Printf(TEXT("apply: %d asset(s) changed, %s"), Changed, bOk ? TEXT("ok") : TEXT("FAILED")));
    return bOk ? 0 : 1;
}

// ---- test -----------------------------------------------------------------------------------------

/** Is some moment of [From, To] outside every window? Checks the idea, not the user's tuned edges. */
bool ArmouredSomewhere(const UAnimMontage* Montage, float From, float To)
{
    for (int32 Step = 0; Step <= 40; ++Step)
        if (!UVTGInterruptibleNotify::IsInterruptibleAt(Montage, FMath::Lerp(From, To, Step / 40.f)))
            return true;
    return false;
}

int32 Test()
{
    int32 Failures = 0;
    auto Expect = [&](bool bOk, const FString& What)
    {
        Failures += bOk ? 0 : 1;
        Say(FString::Printf(TEXT("TEST %s: %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), *What));
    };
    UBlueprint* Player = Load<UBlueprint>(PlayerPath);
    UVTGPlayerPresentationComponent* Component = Player ? Presentation(Player) : nullptr;
    UClass* Strike = TypeClass(StrikeName);
    UClass* Heavy = TypeClass(HeavyName);
    Expect(Component && Strike && Heavy, TEXT("the two damage types exist and she has a hit table"));
    if (!Component || !Strike || !Heavy)
        return 1;
    Expect(Strike->IsChildOf(LoadObject<UClass>(nullptr, ToolkitDamage)),
           TEXT("Strike derives from the toolkit's damage type, so her damage graph does not score it 0"));
    Expect(Component->ResolveHitWeight(Strike) == EVTGHitWeight::Normal, TEXT("Strike lands as a normal hit"));
    Expect(Component->ResolveHitWeight(Heavy) == EVTGHitWeight::Heavy, TEXT("HeavyStrike lands as a heavy hit"));
    Expect(Component->ResolveHitWeight(LoadObject<UClass>(nullptr, ToolkitDamage)) == EVTGHitWeight::Light,
           TEXT("the toolkit default stays light (gas and hazards do not start interrupting)"));
    Expect(Component->NormalHit.Stun > 0.f && Component->HeavyHit.Stun > Component->NormalHit.Stun,
           TEXT("a normal hit stuns, a heavy one stuns longer"));
    Expect(Component->HeavyHit.Invincible >= Component->HeavyHit.Stun, TEXT("heavy mercy frames cover the heavy stun"));
    Expect(Component->HeavyHit.bLockMovement && !Component->NormalHit.bLockMovement,
           TEXT("only a heavy hit also stops her walking"));
    Expect(Component->HitReactHeavy && Component->HitReactHeavy->SlotAnimTracks[0].SlotName == FAnimSlotGroup::DefaultSlotName,
           TEXT("the heavy reaction is on DefaultSlot, so it cuts the swing"));
    if (UBlueprint* Human = Load<UBlueprint>(HumanHits))
        if (UEdGraphPin* Pin = HumanDamagePin(Human))
            Expect(Pin->DefaultObject && Cast<UClass>(Pin->DefaultObject)->IsChildOf(Strike), TEXT("human enemies deal Strike"));
    for (UAnimMontage* Montage : AttackMontages())
    {
        float From, To;
        if (!StrikeSpan(Montage, From, To) || !UVTGInterruptibleNotify::HasAny(Montage))
            continue;
        Expect(ArmouredSomewhere(Montage, From, To),
               FString::Printf(TEXT("%s: part of the strike (%.2f-%.2f) cannot be cut"), *Montage->GetName(), From, To));
    }
    // Enemies: the rule, the table, the windows.
    using R = EVTGInterruptBy;
    Expect(UVTGPostureComponent::InterruptAllows(R::Anything, false) && UVTGPostureComponent::InterruptAllows(R::Finisher, true) &&
               !UVTGPostureComponent::InterruptAllows(R::Finisher, false) && !UVTGPostureComponent::InterruptAllows(R::Nothing, true),
           TEXT("the three cells: any hit / finisher only / nothing"));
    if (const auto* Table = Load<UDataTable>(EnemyTable))
    {
        auto Cell = [&](const TCHAR* Row) { return Table->FindRow<FVTGEnemyTypeRow>(Row, TEXT("VTGInterrupt"), false); };
        if (const auto* Leech = Cell(TEXT("AbyssLeech")))
            Expect(Leech->MaxArmor > 0.f && !UVTGPostureComponent::InterruptAllows(Leech->InterruptWhileArmored, true),
                   TEXT("leech: with the crust up even a finisher does not stop its attack"));
        if (const auto* Human = Cell(TEXT("Human")))
            Expect(UVTGPostureComponent::InterruptAllows(Human->Interrupt, false), TEXT("humans: any hit can cut a wind-up"));
    }
    bool bEggHasPosture = false;
    for (const auto& Enemy : Enemies())
    {
        bEggHasPosture |= Enemy.Value && Enemy.Key->GetName() == TEXT("BP_SeaMonster_Egg");
        for (UAnimMontage* Montage : EnemyAttacks(Enemy.Key))
        {
            if (!UVTGInterruptibleNotify::HasAny(Montage))
                continue;
            const float From = UVTGPostureComponent::HitWindowStart(Montage), To = UVTGPostureComponent::HitWindowEnd(Montage);
            Expect(ArmouredSomewhere(Montage, From, To),
                   FString::Printf(TEXT("%s: the blow itself cannot be cut"), *Montage->GetName()));
        }
    }
    Expect(bEggHasPosture, TEXT("the egg carries a Posture component, so it reads its row too"));
    // The sewer boss: gas light, acid normal, headbutt heavy - and a heavy hit dazes her.
    {
        int32 Unused = 0;
        TMap<FString, const UObject*> Dealt;
        ArmSewerBoss(Strike, Heavy, Unused, false, &Dealt);
        auto WeightOf = [&](const TCHAR* Move)
        {
            const UObject* const* Type = Dealt.Find(Move);
            const UClass* Class = Type ? Cast<UClass>(*Type) : nullptr;
            return Class ? Component->ResolveHitWeight(const_cast<UClass*>(Class)) : EVTGHitWeight::Light;
        };
        Expect(Dealt.Contains(TEXT("Toxic Gas")) && WeightOf(TEXT("Toxic Gas")) == EVTGHitWeight::Light, TEXT("sewer boss: Toxic Gas is a light hit"));
        Expect(WeightOf(TEXT("AcidSpit")) == EVTGHitWeight::Normal, TEXT("sewer boss: AcidSpit is a normal hit"));
        Expect(WeightOf(TEXT("Headbutt")) == EVTGHitWeight::Heavy, TEXT("sewer boss: Headbutt is a heavy hit"));
    }
    Expect(Component->HeavyHit.Daze > 0.f && Component->NormalHit.Daze == 0.f && Component->LightHit.Daze == 0.f,
           TEXT("only a heavy hit dazes her (black and white, out of focus)"));
    // The rule itself, with no windows: never armoured, which is how everything behaved before.
    Expect(UVTGInterruptibleNotify::IsInterruptibleAt(Component->HitReactFront, .1f),
           TEXT("a montage with no windows can always be interrupted"));
    Say(FString::Printf(TEXT("TEST failures=%d"), Failures));
    return Failures ? 2 : 0;
}
} // namespace VTGInterrupt

UVTGInterruptCommandlet::UVTGInterruptCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UVTGInterruptCommandlet::Main(const FString& Params)
{
    using namespace VTGInterrupt;
    bEnemyWindowsOnly = FParse::Param(*Params, TEXT("EnemyWindows"));
    if (FParse::Param(*Params, TEXT("Apply")) || bEnemyWindowsOnly)
    {
        if (const int32 Bad = Apply())
            return Bad;
        Inspect();
        return Test();
    }
    if (FParse::Param(*Params, TEXT("Test")))
        return Test();
    Inspect();
    return 0;
}
