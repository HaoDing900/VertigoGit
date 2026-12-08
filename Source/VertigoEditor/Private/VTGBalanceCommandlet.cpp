#include "VTGBalanceCommandlet.h"

#include "Animation/AnimMontage.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Combat/VTGActionWindowNotify.h"
#include "Combat/VTGComboTree.h"
#include "Combat/VTGAttackDirector.h"
#include "Combat/VTGPosture.h"
#include "Combat/VTGStateCue.h"
#include "Combat/VTGCombatPresentation.h"
#include "VTGInterruptCommandlet.h"
#include "EdGraph/EdGraph.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/DataTable.h"
#include "Engine/Level.h"
#include "Engine/LevelStreaming.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/FileManager.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "K2Node_CallFunction.h"
#include "K2Node_FunctionResult.h"
#include "K2Node_VariableSet.h"
#include "UObject/EnumProperty.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/UnrealType.h"
#include "VTGComboList.h"
#include "VTGInstanceOverrides.h"

namespace VTGBalance
{
const TCHAR* OutputPath = TEXT("Docs/Combat/Balance.generated.md");
const TCHAR* PlayerBlueprint = TEXT("/Game/ThirdPerson/Blueprints/BP_Player_Sa.BP_Player_Sa");
const TCHAR* EnemyPrefixes[] = {TEXT("BP_Enm"), TEXT("BP_Boss"), TEXT("BP_SeaMonster"), TEXT("BP_Enemy")};

/** Where a placed enemy is read from: VTGInstanceOverrides::Maps(). A fight in a new map needs a line there. */

/** Where Posture could be driven from, if anything drives it. Loading every Blueprint is not worth it. */
const TCHAR* PostureSearchPaths[] = {TEXT("/Game/AI/BossAIToolkit"), TEXT("/Game/Characters"),
                                     TEXT("/Game/ThirdPerson/Blueprints")};

/** Day 3's targets, printed as pass/fail so the sheet answers the question instead of posing it. */
constexpr double TTKMin = 8., TTKMax = 15.;
constexpr double LightMin = 8., LightMax = 12., HeavyMin = 4., HeavyMax = 6.;

IAssetRegistry& Registry()
{
    return FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
}

FString Cell(FString Text)
{
    Text.ReplaceInline(TEXT("|"), TEXT("\\|"));
    Text.ReplaceInline(TEXT("\r"), TEXT(""));
    Text.ReplaceInline(TEXT("\n"), TEXT(" "));
    return Text.TrimStartAndEnd();
}

/** Blueprint struct fields carry a GUID suffix, so they can only be found by prefix. */
const FProperty* ByPrefix(const UStruct* Struct, const TCHAR* Prefix)
{
    if (!Struct)
        return nullptr;
    for (TFieldIterator<FProperty> It(Struct); It; ++It)
        if (It->GetName().StartsWith(Prefix))
            return *It;
    return nullptr;
}

/** A numeric field by prefix. False (and Out untouched) when the field is gone or not a number. */
bool Num(const UStruct* Struct, const void* Container, const TCHAR* Prefix, double& Out)
{
    const auto* Property = CastField<FNumericProperty>(ByPrefix(Struct, Prefix));
    if (!Property || !Container)
        return false;
    const void* Value = Property->ContainerPtrToValuePtr<void>(Container);
    Out = Property->IsInteger() ? double(Property->GetSignedIntPropertyValue(Value))
                                : Property->GetFloatingPointPropertyValue(Value);
    return true;
}

/**
 * A variable on an actor or component, by EXACT name. Unlike struct fields these carry no GUID
 * suffix, and a prefix would be wrong: "Health" would also match "HealthVisDistance".
 */
const FProperty* Exact(const UObject* Object, const TCHAR* Name)
{
    return Object ? FindFProperty<FProperty>(Object->GetClass(), Name) : nullptr;
}

bool NumOn(const UObject* Object, const TCHAR* Name, double& Out)
{
    const auto* Property = CastField<FNumericProperty>(Exact(Object, Name));
    if (!Property)
        return false;
    const void* Value = Property->ContainerPtrToValuePtr<void>(Object);
    Out = Property->IsInteger() ? double(Property->GetSignedIntPropertyValue(Value))
                                : Property->GetFloatingPointPropertyValue(Value);
    return true;
}

/** How Maybe prints a number. Printf only takes literal formats, so the choice is an enum, not a string. */
enum class EFmt
{
    G4, // 4 significant digits: health, damage, power
    G3, // 3 significant digits: multipliers, hit stop
    F1,
    F2,
};

/** A number formatted the way a tuner reads it, and a dash when it could not be read at all. */
FString Maybe(bool bHave, double Value, EFmt Fmt = EFmt::G4)
{
    if (!bHave)
        return TEXT("-");
    switch (Fmt)
    {
    case EFmt::G3:
        return FString::Printf(TEXT("%.3g"), Value);
    case EFmt::F1:
        return FString::Printf(TEXT("%.1f"), Value);
    case EFmt::F2:
        return FString::Printf(TEXT("%.2f"), Value);
    default:
        return FString::Printf(TEXT("%.4g"), Value);
    }
}

// ---- Sa -------------------------------------------------------------------------------------

/** The player's authored max health. Everything here that says "how many hits" divides by it. */
double PlayerMaxHealth(FString& OutHow)
{
    auto* Blueprint = LoadObject<UBlueprint>(nullptr, PlayerBlueprint);
    UObject* Defaults =
        Blueprint && Blueprint->GeneratedClass ? Blueprint->GeneratedClass->GetDefaultObject() : nullptr;
    double Max = 0.;
    if (NumOn(Defaults, TEXT("MaxHealth_Normal"), Max) && Max > 0.)
    {
        OutHow = FString::Printf(TEXT("`BP_Player_Sa` 的 `MaxHealth_Normal` = **%.4g**"), Max);
        return Max;
    }
    OutHow = TEXT("**读不到 `MaxHealth_Normal`**，下面一律按 100 算（蛋的 `PlayerMaxHealthProperty` 也是这么回退的）");
    return 100.;
}

/** When this montage's damage lands, in montage seconds. The toolkit's notify is the authored truth. */
bool DamageTime(const UAnimMontage* Montage, double& Out)
{
    if (!Montage)
        return false;
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
    {
        const UObject* Kind =
            Event.NotifyStateClass ? (const UObject*)Event.NotifyStateClass : (const UObject*)Event.Notify;
        const FString Name = Kind ? Kind->GetClass()->GetName() : Event.NotifyName.ToString();
        if (Name.Contains(TEXT("Notify_Damage")))
        {
            Out = Event.GetTriggerTime();
            return true;
        }
    }
    return false;
}

/** When the next press may take over. No bar = this move plays out, so the chain ends here. */
bool AttackOpen(const UAnimMontage* Montage, double& Out)
{
    float Start = 0.f, End = 0.f;
    if (!Montage || !UVTGActionWindowNotify::FindWindow(Montage, EVTGActionWindow::Attack, Start, End))
        return false;
    Out = Start;
    return true;
}

/**
 * When the player may start over: the Move bar, where a push on the stick ends the move and hands
 * back control. No Move bar = the montage plays to its end.
 */
double RestartAt(const UAnimMontage* Montage)
{
    float Start = 0.f, End = 0.f;
    if (Montage && UVTGActionWindowNotify::FindWindow(Montage, EVTGActionWindow::Move, Start, End))
        return Start;
    return Montage ? Montage->GetPlayLength() : 0.;
}

/**
 * One chain, timed the way it actually plays: each press takes over when the one before opens its
 * Attack bar, and lands its damage at its own Notify_Damage.
 *
 * Two lengths, because they answer different questions. "To the last hit" is how long the enemy is
 * under pressure. "Until Sa can start over" adds the recovery up to the last move's Move bar - and
 * only that one is a fair divisor for damage per second: a single jab lands in 0.18 s, but Sa cannot
 * throw the next jab 0.18 s later. Dividing by the first number made one tap look like the best
 * attack in the game.
 */
struct FChain
{
    FString Inputs;
    double Damage = 0.;
    double LastHit = 0.;
    double Restart = 0.;
    double PerSecond = 0.; // Damage / Restart: what Sa sustains repeating this chain with a move-cancel
    double Posture = 0.;
    double PosturePerSecond = 0.; // Posture / Restart, same rule
    bool bFinisher = false;
    bool bTimed = true; // every step had a damage notify, and every non-last step an Attack bar
};

bool TimeChain(const UVTGComboTree& Tree, const FString& Inputs, FChain& Out)
{
    const TArray<FVTGComboStep> Steps = Tree.ResolveSequence(Inputs);
    if (Steps.Num() != Inputs.Len() || Steps.IsEmpty())
        return false;
    Out.Inputs = Inputs;
    double Start = 0.;
    for (int32 Index = 0; Index < Steps.Num(); ++Index)
    {
        const FVTGComboStep& Step = Steps[Index];
        const double Rate = Step.PlayRate > 0. ? Step.PlayRate : 1.;
        double Hit = 0.;
        if (DamageTime(Step.Montage, Hit))
            Out.LastHit = Start + Hit / Rate;
        else
            Out.bTimed = false;
        if (Step.Type)
        {
            Out.Damage += double(Step.Type->Damage) * double(Step.Scale);
            Out.Posture += double(Step.Type->Posture) * double(Step.Scale);
        }
        if (Index + 1 == Steps.Num())
        {
            Out.Restart = Start + RestartAt(Step.Montage) / Rate;
            break;
        }
        double Open = 0.;
        if (AttackOpen(Step.Montage, Open))
            Start += Open / Rate;
        else
            Out.bTimed = false;
    }
    Out.bFinisher = Tree.IsFinisher(Steps.Last().Move->Id);
    Out.PerSecond = Out.Restart > 0. ? Out.Damage / Out.Restart : 0.;
    Out.PosturePerSecond = Out.Restart > 0. ? Out.Posture / Out.Restart : 0.;
    return true;
}

/**
 * Every legal chain, timed, hardest-per-second first: that is the TTK this sheet uses.
 * Charge presses (C) are left out: a C is a button held for HoldThreshold + FullChargeTime, which
 * these timings - press on each Attack bar - cannot express, so they would come out impossibly fast.
 */
TArray<FChain> Chains(const UVTGComboTree& Tree)
{
    TArray<FChain> Out;
    for (const VTGComboList::FRow& Row : VTGComboList::All(Tree, 5))
    {
        if (Row.Inputs.Contains(TEXT("C")))
            continue;
        FChain Chain;
        if (TimeChain(Tree, Row.Inputs, Chain))
            Out.Add(MoveTemp(Chain));
    }
    Out.Sort([](const FChain& A, const FChain& B) { return A.PerSecond > B.PerSecond; });
    return Out;
}

void PlayerSection(FString& Out, double SaHP, const FString& How, TArray<FChain>& OutUnarmed)
{
    Out += TEXT("\n---\n\n## 1. Sa：血量与每秒输出\n\n");
    Out += How + TEXT("。\n\n");
    Out += TEXT("**每一招的伤害跟着动画走**，时间也是：接招时刻 = 上一招的 `Attack` 条开口，");
    Out += TEXT("命中时刻 = 这一招的 `Notify_Damage`。\n\n");
    Out += TEXT("两个时长，回答的问题不一样：\n\n");
    Out += TEXT("- **到最后一击**：敌人被压制多久。\n");
    Out += TEXT("- **到能重新起手**：再加上最后一招到 `Move` 条为止的收招。**每秒输出只能除这个**，");
    Out += TEXT("不然单按一下会显得是全游戏最强的招 —— 一拳 0.18 秒打中，但下一拳不可能 0.18 秒后就出。\n");

    FARFilter Filter;
    Filter.ClassPaths.Add(UVTGComboTree::StaticClass()->GetClassPathName());
    TArray<FAssetData> Assets;
    Registry().GetAssets(Filter, Assets);
    Assets.Sort([](const FAssetData& A, const FAssetData& B) { return A.AssetName.LexicalLess(B.AssetName); });

    for (const FAssetData& Asset : Assets)
    {
        const auto* Tree = Cast<UVTGComboTree>(Asset.GetAsset());
        if (!Tree)
            continue;
        Out += FString::Printf(TEXT("\n### %s\n\n"), *Asset.AssetName.ToString());
        Out += TEXT("| 招式 | 类型 | 伤害 | 顿帧 s | 失衡 | 判定 @s | Attack 条 @s |\n|---|---|---|---|---|---|---|\n");
        for (const FVTGComboMove& Move : Tree->Moves)
        {
            const FVTGAttackType* Type = Tree->FindType(Move.AttackType);
            double Hit = 0., Open = 0.;
            const bool bHit = DamageTime(Move.Montage, Hit);
            const bool bOpen = AttackOpen(Move.Montage, Open);
            Out += FString::Printf(TEXT("| `%s` | %s | %s | %s | %s | %s | %s |\n"), *Move.Id.ToString(), *Move.AttackType.ToString(),
                                   *Maybe(Type != nullptr, Type ? Type->Damage : 0.),
                                   *Maybe(Type != nullptr, Type ? Type->HitStop : 0., EFmt::G3),
                                   *Maybe(Type != nullptr, Type ? Type->Posture : 0.),
                                   *Maybe(bHit, Hit, EFmt::F2), *Maybe(bOpen, Open, EFmt::F2));
        }
        const TArray<FChain> All = Chains(*Tree);
        if (Asset.AssetName.ToString().Contains(TEXT("Unarmed")))
            OutUnarmed = All;
        Out += TEXT("\n**持续每秒输出前 8 的连段**（重复打这一套、中间用移动收招；`!` = 有一步缺判定或缺条，时间不完整）：\n\n");
        Out += TEXT("| 连段 | 总伤害 | 到最后一击 s | 到能重新起手 s | **持续每秒** | 终段 |\n|---|---|---|---|---|---|\n");
        for (int32 Index = 0; Index < All.Num() && Index < 8; ++Index)
            Out += FString::Printf(TEXT("| `%s`%s | %.4g | %.2f | %.2f | **%.4g** | %s |\n"), *All[Index].Inputs,
                                   All[Index].bTimed ? TEXT("") : TEXT(" !"), All[Index].Damage, All[Index].LastHit,
                                   All[Index].Restart, All[Index].PerSecond, All[Index].bFinisher ? TEXT("是") : TEXT(""));
        if (All.Num())
            Out += FString::Printf(TEXT("\n下面的 TTK 都按 **%.4g 每秒**（`%s`）算：理想的不停手，不含靠近、空挥和闪避。")
                                       TEXT("实战只会更慢。\n"),
                                   All[0].PerSecond, *All[0].Inputs);
    }
}

// ---- enemies --------------------------------------------------------------------------------

/** The enum an enum property (or an array of one) uses: how the toolkit's HitType is found without a path. */
const UEnum* EnumOf(const FProperty* Property)
{
    if (const auto* Array = CastField<FArrayProperty>(Property))
        Property = Array->Inner;
    if (const auto* Byte = CastField<FByteProperty>(Property))
        return Byte->Enum;
    if (const auto* Enum = CastField<FEnumProperty>(Property))
        return Enum->GetEnum();
    return nullptr;
}

/** "Heavy (NewEnumerator2)": a Blueprint enum's raw names mean nothing until the display name is beside them. */
FString EnumLabel(const UEnum* Enum, int64 Value)
{
    if (!Enum)
        return FString::Printf(TEXT("%lld"), Value);
    const FString Raw = Enum->GetNameStringByValue(Value);
    const FString Display = Enum->GetDisplayNameTextByValue(Value).ToString();
    return Display.IsEmpty() || Display == Raw ? Raw : FString::Printf(TEXT("%s（%s）"), *Display, *Raw);
}

int64 EnumValueAt(const FProperty* Property, const void* Value)
{
    if (const auto* Byte = CastField<FByteProperty>(Property))
        return Byte->GetSignedIntPropertyValue(Value);
    if (const auto* Enum = CastField<FEnumProperty>(Property))
        return Enum->GetUnderlyingProperty()->GetSignedIntPropertyValue(Value);
    return 0;
}

/** An enum array as readable labels; an empty array is said out loud, because empty is the finding. */
FString EnumArray(const UObject* Object, const TCHAR* Name)
{
    const auto* Array = CastField<FArrayProperty>(Exact(Object, Name));
    if (!Array)
        return TEXT("-");
    FScriptArrayHelper Items(Array, Array->ContainerPtrToValuePtr<void>(Object));
    if (Items.Num() == 0)
        return TEXT("**空**");
    FString Out;
    for (int32 Index = 0; Index < Items.Num(); ++Index)
        Out += (Out.IsEmpty() ? TEXT("") : TEXT(", ")) +
               EnumLabel(EnumOf(Array), EnumValueAt(Array->Inner, Items.GetRawPtr(Index)));
    return Out;
}

/** Every object a property holds, however it nests (a struct of four directions, an array, ...). */
void Objects(const FProperty* Property, const void* Value, TArray<FString>& Out)
{
    if (const auto* Object = CastField<FObjectPropertyBase>(Property))
    {
        if (const UObject* Held = Object->GetObjectPropertyValue(Value))
            Out.Add(Held->GetName());
    }
    else if (const auto* Struct = CastField<FStructProperty>(Property))
    {
        for (TFieldIterator<FProperty> It(Struct->Struct); It; ++It)
            Objects(*It, It->ContainerPtrToValuePtr<void>(Value), Out);
    }
    else if (const auto* Array = CastField<FArrayProperty>(Property))
    {
        FScriptArrayHelper Items(Array, Value);
        for (int32 Index = 0; Index < Items.Num(); ++Index)
            Objects(Array->Inner, Items.GetRawPtr(Index), Out);
    }
}

/** "AM_GotHit ×4": a list said in one cell, in first-seen order. */
FString Tally(const TArray<FString>& Names)
{
    if (Names.IsEmpty())
        return TEXT("**空**");
    TMap<FString, int32> Count;
    TArray<FString> Order;
    for (const FString& Name : Names)
    {
        if (!Count.Contains(Name))
            Order.Add(Name);
        ++Count.FindOrAdd(Name);
    }
    FString Out;
    for (const FString& Name : Order)
        Out += (Out.IsEmpty() ? TEXT("") : TEXT(", ")) +
               (Count[Name] > 1 ? FString::Printf(TEXT("%s ×%d"), *Name, Count[Name]) : Name);
    return Out;
}

/** One enemy as it will actually run: a class default, or a particular one placed in a map. */
struct FEnemy
{
    FString Name;  // the Blueprint's name, the same for its default and every placed copy
    FString Where; // "类默认", or the map it stands in
    bool bPlaced = false;
    UActorComponent* Behavior = nullptr;
    UActorComponent* EggCharge = nullptr;
    double Health = 0., MaxHealth = 0., Power = 0., Posture = 0., MaxPosture = 0., Stun = 0.;
    bool bHealth = false, bPower = false, bPosture = false;
    FString InterruptedBy, HitReacts;
    UDataTable* Phases = nullptr;
    TArray<FString> PhaseIds;
};

bool IsReferenceContent(const FString& Path)
{
    return Path.StartsWith(TEXT("/Game/AI/BossAIToolkit")) || Path.StartsWith(TEXT("/Game/Resource"));
}

bool LooksLikeEnemy(const FAssetData& Asset)
{
    if (IsReferenceContent(Asset.PackageName.ToString()))
        return false;
    const FString Parent = Asset.GetTagValueRef<FString>(FBlueprintTags::NativeParentClassPath);
    if (!Parent.Contains(TEXT("Pawn")) && !Parent.Contains(TEXT("Character")))
        return false;
    const FString Name = Asset.AssetName.ToString();
    for (const TCHAR* Prefix : EnemyPrefixes)
        if (Name.StartsWith(Prefix))
            return true;
    return false;
}

bool IsBehavior(const UActorComponent* Component)
{
    return Component && Component->GetClass()->GetName().StartsWith(TEXT("BPC_Boss_Behavior"));
}

bool IsEggCharge(const UActorComponent* Component)
{
    return Component && Component->GetClass()->GetName().Contains(TEXT("EggCharge"));
}

/** Read everything the sheet needs off one behaviour component (and the egg's own charge component). */
void ReadKnobs(FEnemy& Enemy)
{
    const UObject* B = Enemy.Behavior;
    Enemy.bHealth = NumOn(B, TEXT("MaxHealth"), Enemy.MaxHealth);
    NumOn(B, TEXT("Health"), Enemy.Health);
    Enemy.bPower = NumOn(B, TEXT("AttackPower"), Enemy.Power);
    Enemy.bPosture = NumOn(B, TEXT("MaxPosture"), Enemy.MaxPosture);
    NumOn(B, TEXT("Posture"), Enemy.Posture);
    NumOn(B, TEXT("StunDuration"), Enemy.Stun);
    Enemy.InterruptedBy = EnumArray(B, TEXT("InterruptedBy"));
    if (const auto* Table = CastField<FObjectPropertyBase>(Exact(B, TEXT("PhasesTable"))))
        Enemy.Phases = Cast<UDataTable>(Table->GetObjectPropertyValue_InContainer(B));
    // Phases is an array of a Blueprint struct whose one interesting field is the row name.
    if (const auto* List = CastField<FArrayProperty>(Exact(B, TEXT("Phases"))))
        if (const auto* Item = CastField<FStructProperty>(List->Inner))
        {
            FScriptArrayHelper Items(List, List->ContainerPtrToValuePtr<void>(B));
            for (int32 Index = 0; Index < Items.Num(); ++Index)
                if (const FProperty* Id = ByPrefix(Item->Struct, TEXT("PhaseID")))
                {
                    FString Text;
                    Id->ExportTextItem_Direct(Text, Id->ContainerPtrToValuePtr<void>(Items.GetRawPtr(Index)), nullptr,
                                              nullptr, PPF_None);
                    Text.ReplaceInline(TEXT("\""), TEXT(""));
                    if (!Text.IsEmpty())
                        Enemy.PhaseIds.AddUnique(Text);
                }
        }
    // Hit reactions can sit on the component or on the phase row - the sewer's live on the row, and
    // the component's own list is empty, so reading only one of them says "no hit reacts" falsely.
    TArray<FString> Reacts;
    if (const FProperty* Own = Exact(B, TEXT("HitReacts")))
        Objects(Own, Own->ContainerPtrToValuePtr<void>(B), Reacts);
    if (Enemy.Phases)
        if (const FProperty* Field = ByPrefix(Enemy.Phases->GetRowStruct(), TEXT("HitReacts")))
            for (const TPair<FName, uint8*>& Each : Enemy.Phases->GetRowMap())
                if (Enemy.PhaseIds.IsEmpty() || Enemy.PhaseIds.Contains(Each.Key.ToString()))
                    Objects(Field, Field->ContainerPtrToValuePtr<void>(Each.Value), Reacts);
    Enemy.HitReacts = Tally(Reacts);
}

void CollectFromClass(UClass* Class, const FString& Name, TArray<FEnemy>& Out)
{
    if (!Class)
        return;
    FEnemy Enemy;
    Enemy.Name = Name;
    Enemy.Where = TEXT("类默认");
    // The effective templates: a child Blueprint that overrides an inherited component's numbers
    // shows ITS numbers here, not the parent's.
    for (UActorComponent* Template : VTGInstanceOverrides::EffectiveTemplates(Class))
    {
        if (IsBehavior(Template) && !Enemy.Behavior)
            Enemy.Behavior = Template;
        if (IsEggCharge(Template) && !Enemy.EggCharge)
            Enemy.EggCharge = Template;
    }
    if (!Enemy.Behavior && !Enemy.EggCharge)
        return;
    ReadKnobs(Enemy);
    Out.Add(MoveTemp(Enemy));
}

/** Placed enemies, streamed sublevels included - the sewer's eggs are not all in the persistent level. */
void CollectFromMap(const FString& MapPath, const TArray<UClass*>& EnemyClasses, TArray<FEnemy>& Out)
{
    const TArray<ULevel*> Levels = VTGInstanceOverrides::LevelsOf(MapPath);
    if (Levels.IsEmpty())
    {
        UE_LOG(LogTemp, Warning, TEXT("BALANCE missing map %s"), *MapPath);
        return;
    }
    const FString Map = FPaths::GetBaseFilename(MapPath);
    for (const ULevel* Level : Levels)
        for (AActor* Actor : Level->Actors)
        {
            if (!Actor)
                continue;
            bool bEnemy = false;
            for (const UClass* Class : EnemyClasses)
                bEnemy |= Actor->GetClass()->IsChildOf(Class);
            if (!bEnemy)
                continue;
            FEnemy Enemy;
            Enemy.Name = Actor->GetClass()->GetName();
            Enemy.Name.RemoveFromEnd(TEXT("_C"));
            Enemy.Where = Map;
            Enemy.bPlaced = true;
            for (UActorComponent* Component : Actor->GetComponents())
            {
                if (IsBehavior(Component) && !Enemy.Behavior)
                    Enemy.Behavior = Component;
                if (IsEggCharge(Component) && !Enemy.EggCharge)
                    Enemy.EggCharge = Component;
            }
            if (!Enemy.Behavior && !Enemy.EggCharge)
                continue;
            ReadKnobs(Enemy);
            Out.Add(MoveTemp(Enemy));
        }
}

/** One ability's resolved damage against this enemy's own AttackPower. */
struct FHit
{
    FString Name;
    double Damage = 0.;
    double Multiplier = 0.;
};

TArray<FHit> Abilities(const FEnemy& Enemy)
{
    TArray<FHit> Out;
    if (!Enemy.Phases || !Enemy.bPower)
        return Out;
    const UScriptStruct* Row = Enemy.Phases->GetRowStruct();
    const auto* List = CastField<FArrayProperty>(ByPrefix(Row, TEXT("Abilities_")));
    const auto* Ability = List ? CastField<FStructProperty>(List->Inner) : nullptr;
    if (!Ability)
        return Out;
    for (const TPair<FName, uint8*>& Each : Enemy.Phases->GetRowMap())
    {
        // Only the phases this enemy actually runs; one table can hold several enemies' phases.
        if (Enemy.PhaseIds.Num() && !Enemy.PhaseIds.Contains(Each.Key.ToString()))
            continue;
        FScriptArrayHelper Items(List, List->ContainerPtrToValuePtr<void>(Each.Value));
        for (int32 Index = 0; Index < Items.Num(); ++Index)
        {
            const uint8* One = Items.GetRawPtr(Index);
            FHit Hit;
            if (const FProperty* Name = ByPrefix(Ability->Struct, TEXT("AbilityName_")))
            {
                Name->ExportTextItem_Direct(Hit.Name, Name->ContainerPtrToValuePtr<void>(One), nullptr, nullptr,
                                            PPF_None);
                Hit.Name = Cell(Hit.Name.Replace(TEXT("\""), TEXT("")));
            }
            const auto* Damage = CastField<FStructProperty>(ByPrefix(Ability->Struct, TEXT("Damage_")));
            if (Damage && Num(Damage->Struct, Damage->ContainerPtrToValuePtr<void>(One), TEXT("DamageMultiplier_"),
                              Hit.Multiplier))
                Hit.Damage = Hit.Multiplier * Enemy.Power;
            Out.Add(MoveTemp(Hit));
        }
    }
    return Out;
}

/** The egg's ram is not an ability: it is a share of Sa's max health, read off its own component. */
void EggHits(const FEnemy& Enemy, double SaHP, TArray<FHit>& Out)
{
    double Percent = 0.;
    if (NumOn(Enemy.EggCharge, TEXT("ImpactHealthPercent"), Percent) && Percent > 0.)
        Out.Add({TEXT("冲撞（组件，不是技能）"), Percent * SaHP, 0.});
    if (NumOn(Enemy.EggCharge, TEXT("GasHealthPercent"), Percent) && Percent > 0.)
        Out.Add({TEXT("毒气（组件，不是技能）"), Percent * SaHP, 0.});
}

FString Verdict(double Value, double Min, double Max)
{
    if (Value <= 0.)
        return TEXT("-");
    return Value < Min ? TEXT("偏快") : Value > Max ? TEXT("偏慢") : TEXT("达标");
}

/** Enemies with the same values read as one row: nine identical eggs are one finding, not nine. */
struct FGroup
{
    FEnemy First;
    TArray<FString> Where;
};

FString Signature(const FEnemy& E)
{
    return FString::Printf(TEXT("%s|%d|%g|%g|%g|%g|%s|%s|%s|%s"), *E.Name, E.bPlaced ? 1 : 0, E.MaxHealth, E.Power,
                           E.MaxPosture, E.Stun, *E.InterruptedBy, *E.HitReacts, *GetPathNameSafe(E.Phases),
                           *FString::Join(E.PhaseIds, TEXT(",")));
}

TArray<FGroup> Group(const TArray<FEnemy>& Enemies)
{
    TArray<FGroup> Out;
    TMap<FString, int32> Index;
    for (const FEnemy& Enemy : Enemies)
    {
        const FString Key = Signature(Enemy);
        if (const int32* Found = Index.Find(Key))
        {
            Out[*Found].Where.Add(Enemy.Where);
            continue;
        }
        Index.Add(Key, Out.Num());
        FGroup& New = Out.AddDefaulted_GetRef();
        New.First = Enemy;
        New.Where.Add(Enemy.Where);
    }
    return Out;
}

/** "`L_SewerUnderApartment` ×9, `CombatLab1` ×5" for placed copies; "类默认" for the Blueprint itself. */
FString WhereLabel(const FGroup& Group)
{
    if (!Group.First.bPlaced)
        return TEXT("类默认");
    TArray<FString> Quoted;
    for (const FString& Map : Group.Where)
        Quoted.Add(FString::Printf(TEXT("`%s`"), *Map));
    return Tally(Quoted);
}

void EnemySection(FString& Out, double SaHP, double PerSecond)
{
    TArray<FAssetData> Blueprints;
    FARFilter Filter;
    Filter.ClassPaths.Add(UBlueprint::StaticClass()->GetClassPathName());
    Filter.PackagePaths.Add(TEXT("/Game"));
    Filter.bRecursivePaths = true;
    Registry().GetAssets(Filter, Blueprints);
    Blueprints.Sort([](const FAssetData& A, const FAssetData& B) { return A.AssetName.LexicalLess(B.AssetName); });

    TArray<UClass*> Classes;
    TArray<FEnemy> Enemies;
    for (const FAssetData& Asset : Blueprints)
    {
        if (!LooksLikeEnemy(Asset))
            continue;
        if (UClass* Class = LoadClass<AActor>(nullptr, *(Asset.GetObjectPathString() + TEXT("_C"))))
        {
            Classes.Add(Class);
            CollectFromClass(Class, Asset.AssetName.ToString(), Enemies);
        }
    }
    for (const FString& Map : VTGInstanceOverrides::Maps())
        CollectFromMap(Map, Classes, Enemies);
    const TArray<FGroup> Groups = Group(Enemies);
    TSet<FString> Placed;
    for (const FGroup& Each : Groups)
        if (Each.First.bPlaced)
            Placed.Add(Each.First.Name);

    Out += TEXT("\n---\n\n## 2. 敌人数值：蓝图里的 vs 地图里摆着的\n\n");
    Out += TEXT("**两行应该一样。** 蓝图里的值就是游戏里跑的；对不上说明地图实例改了数，见第 6 节。");
    Out += TEXT("子蓝图改过的组件数值按子蓝图自己的读（不是父蓝图的）。\n\n");
    Out += TEXT("数值完全相同的实例合成一行，`×N` 是个数。\n\n");
    Out += TEXT("| 敌人 | 在哪 | HP | 攻击力 | MaxPosture | 架势破后自我硬直 s | `InterruptedBy`（蓝图里填的；挂了 Posture 组件的敌人运行时被第 7 节的格子覆盖） | 受击动画 |\n");
    Out += TEXT("|---|---|---|---|---|---|---|---|\n");
    for (const FGroup& Each : Groups)
    {
        const FEnemy& E = Each.First;
        Out += FString::Printf(TEXT("| `%s` | %s | %s | %s | %s | %s | %s | %s |\n"), *E.Name, *WhereLabel(Each),
                               *Maybe(E.bHealth, E.MaxHealth), *Maybe(E.bPower, E.Power),
                               *Maybe(E.bPosture, E.MaxPosture), *Maybe(E.bPosture, E.Stun), *E.InterruptedBy,
                               *E.HitReacts);
    }
    if (Groups.IsEmpty())
        Out += TEXT("| （一个都没找到：命名约定或地图路径变了） | | | | | | | |\n");

    Out += TEXT("\n---\n\n## 3. TTK 与 TTD（只算地图里真的摆着的）\n\n");
    Out += FString::Printf(TEXT("TTK = 这个敌人的 HP / Sa 的持续每秒输出 **%.4g**（第 1 节，理想不停手）。"), PerSecond);
    Out += FString::Printf(TEXT("TTD = Sa 的 %.4g 点血 / 这一招的伤害。\n\n"), SaHP);
    Out += FString::Printf(TEXT("目标：TTK **%.0f-%.0f 秒**，轻击 **%.0f-%.0f 次**致死，重击 **%.0f-%.0f 次**致死。"),
                           TTKMin, TTKMax, LightMin, LightMax, HeavyMin, HeavyMax);
    Out += TEXT("一招算轻还是算重是设计决定，所以两列都印。\n");
    for (const FGroup& Each : Groups)
    {
        const FEnemy& E = Each.First;
        if (!E.bPlaced)
            continue;
        TArray<FHit> Hits = Abilities(E);
        EggHits(E, SaHP, Hits);
        const double TTK = PerSecond > 0. && E.bHealth ? E.MaxHealth / PerSecond : 0.;
        Out += FString::Printf(TEXT("\n### `%s` —— %s\n\n"), *E.Name, *WhereLabel(Each));
        Out += FString::Printf(TEXT("HP %s → **TTK %s 秒**（%s）\n\n"), *Maybe(E.bHealth, E.MaxHealth),
                               *Maybe(TTK > 0., TTK, EFmt::F1), *Verdict(TTK, TTKMin, TTKMax));
        if (Hits.IsEmpty())
        {
            Out += TEXT("读不到任何会造成伤害的招（没有相位表，或者表里的字段改名了）。\n");
            continue;
        }
        Out += TEXT("| 它的招 | 乘数 | **实际伤害** | 打死 Sa 要几下 | 当轻击 | 当重击 |\n|---|---|---|---|---|---|\n");
        for (const FHit& Hit : Hits)
        {
            const double Count = Hit.Damage > 0. ? SaHP / Hit.Damage : 0.;
            Out += FString::Printf(TEXT("| **%s** | %s | **%s** | %s | %s | %s |\n"), *Hit.Name,
                                   *Maybe(Hit.Multiplier > 0., Hit.Multiplier, EFmt::G3),
                                   *Maybe(Hit.Damage > 0., Hit.Damage), *Maybe(Count > 0., Count, EFmt::F1),
                                   *Verdict(Count, LightMin, LightMax), *Verdict(Count, HeavyMin, HeavyMax));
        }
    }
    FString Unplaced;
    for (const FGroup& Each : Groups)
        if (!Each.First.bPlaced && !Placed.Contains(Each.First.Name))
            Unplaced += (Unplaced.IsEmpty() ? TEXT("") : TEXT("、")) + FString::Printf(TEXT("`%s`"), *Each.First.Name);
    if (!Unplaced.IsEmpty())
        Out += FString::Printf(TEXT("\n> 没摆在这三张图里的：%s。只有类默认值，按它算出的 TTK/TTD 没有意义，不列。\n"),
                               *Unplaced);
}

// ---- reading Blueprint graphs ---------------------------------------------------------------

/** Saved copies of old Blueprints are not the game, and one of them does not even compile. */
bool IsBackup(const FAssetData& Asset)
{
    return Asset.PackageName.ToString().Contains(TEXT("/BackUp/"), ESearchCase::IgnoreCase);
}

/** The Blueprints the graph questions below are asked of, loaded once. */
TArray<UBlueprint*> Scope()
{
    TArray<FAssetData> Assets;
    FARFilter Filter;
    Filter.ClassPaths.Add(UBlueprint::StaticClass()->GetClassPathName());
    for (const TCHAR* Path : PostureSearchPaths)
        Filter.PackagePaths.Add(FName(Path));
    Filter.bRecursivePaths = true;
    Registry().GetAssets(Filter, Assets);
    Assets.Sort([](const FAssetData& A, const FAssetData& B) { return A.AssetName.LexicalLess(B.AssetName); });
    TArray<UBlueprint*> Out;
    for (const FAssetData& Asset : Assets)
        if (!IsBackup(Asset))
            if (auto* Blueprint = Cast<UBlueprint>(Asset.GetAsset()))
                Out.Add(Blueprint);
    return Out;
}

TArray<UEdGraph*> GraphsOf(const UBlueprint* Blueprint)
{
    TArray<UEdGraph*> Graphs;
    Graphs.Append(Blueprint->UbergraphPages);
    Graphs.Append(Blueprint->FunctionGraphs);
    Graphs.Append(Blueprint->MacroGraphs);
    // Interface functions with a return value live here, not in FunctionGraphs - GetStaggerInfo among them.
    for (const FBPInterfaceDescription& Interface : Blueprint->ImplementedInterfaces)
        Graphs.Append(Interface.Graphs);
    Graphs.RemoveAll([](const UEdGraph* Graph) { return Graph == nullptr; });
    return Graphs;
}

FString Title(const UEdGraphNode* Node)
{
    return Cell(Node->GetNodeTitle(ENodeTitleType::ListView).ToString());
}

bool IsPure(const UEdGraphNode* Node)
{
    for (const UEdGraphPin* Pin : Node->Pins)
        if (Pin->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec)
            return false;
    return true;
}

/**
 * A node's inputs as one line: "`Amount` = `10`", or "接线 ← ..." for a wire. A wire from a PURE
 * node (a Select, a Break) is followed one more step, because that node is the value - "comes from
 * Select" alone hides the very numbers it selects between.
 */
FString Inputs(const UEdGraphNode* Node, int32 Depth = 1)
{
    FString Out;
    for (const UEdGraphPin* Pin : Node->Pins)
    {
        // A wired target says WHO is asked - for an interface call that is the whole question.
        if (Pin->Direction != EGPD_Input || Pin->bHidden || Pin->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec ||
            (Pin->PinName == UEdGraphSchema_K2::PN_Self && Pin->LinkedTo.IsEmpty()))
            continue;
        FString Value;
        if (Pin->LinkedTo.Num())
        {
            const UEdGraphPin* From = Pin->LinkedTo[0];
            const UEdGraphNode* Source = From->GetOwningNode();
            Value = FString::Printf(TEXT("接线 ← %s · %s"), *Title(Source), *From->PinName.ToString());
            if (Depth > 0 && IsPure(Source))
                Value += FString::Printf(TEXT("〔%s〕"), *Inputs(Source, Depth - 1));
        }
        else
            Value = FString::Printf(TEXT("`%s`"), Pin->GetDefaultAsString().IsEmpty() ? TEXT("（空）")
                                                                                     : *Cell(Pin->GetDefaultAsString()));
        Out += FString::Printf(TEXT("%s`%s` = %s"), Out.IsEmpty() ? TEXT("") : TEXT("；"), *Pin->PinName.ToString(),
                               *Value);
    }
    return Out.IsEmpty() ? TEXT("（无参数）") : Out;
}

/** Every call to a function whose name contains Needle, across the scope, with what it is given. */
FString CallsTo(const TArray<UBlueprint*>& Blueprints, const TCHAR* Needle)
{
    FString Rows;
    for (const UBlueprint* Blueprint : Blueprints)
        for (const UEdGraph* Graph : GraphsOf(Blueprint))
            for (const UEdGraphNode* Node : Graph->Nodes)
                if (const auto* Call = Cast<UK2Node_CallFunction>(Node);
                    Call && Call->FunctionReference.GetMemberName().ToString().Contains(Needle))
                    Rows += FString::Printf(TEXT("| `%s` · `%s` | `%s` | %s |\n"), *Blueprint->GetName(), *Graph->GetName(),
                                            *Call->FunctionReference.GetMemberName().ToString(), *Inputs(Call));
    return Rows;
}

// ---- is Posture driven by anything? ---------------------------------------------------------

/**
 * Every enemy carries Posture / MaxPosture / StunDuration, which is a stagger meter. If nothing
 * writes it, it is dead weight; if something does, a second interrupt system built beside it would
 * be two systems for one idea. Who assigns it, and who calls DecreasePosture with what, is the
 * whole answer.
 */
void PostureSection(FString& Out, const TArray<UBlueprint*>& Blueprints)
{
    Out += TEXT("\n---\n\n## 4. 工具箱自带的架势条（已退役，失衡看第 7 节）\n\n");
    Out += TEXT("工具箱敌人身上都有 `Posture` / `MaxPosture` / `StunDuration`。**我们不用它**：失衡走我们自己的组件（第 7 节）。");
    Out += TEXT("一个敌人身上可以有两根我们的条（失衡 + 外甲），但那两根都是 `UVTGPostureComponent` 的，和工具箱这一套没有关系。");
    Out += TEXT("这一节证明它的唯一入口是 `GetStaggerInfo` 回的 `PostureDamage`，而 Sa 回 0（第 5 节），所以它不会动。\n\n");

    FString Writes;
    for (const UBlueprint* Blueprint : Blueprints)
        for (const UEdGraph* Graph : GraphsOf(Blueprint))
            for (const UEdGraphNode* Node : Graph->Nodes)
                if (const auto* Set = Cast<UK2Node_VariableSet>(Node);
                    Set && Set->GetVarName().ToString().Contains(TEXT("Posture")))
                    Writes += FString::Printf(TEXT("| `%s` · `%s` | `%s` | %s |\n"), *Blueprint->GetName(),
                                              *Graph->GetName(), *Set->GetVarName().ToString(), *Inputs(Set));
    const FString Calls = CallsTo(Blueprints, TEXT("Posture"));
    if (Writes.IsEmpty() && Calls.IsEmpty())
    {
        Out += TEXT("**一处赋值、一处调用都没有**。所以 `Posture` 是**死的** —— 只是工具箱带来的一组没人读的数。\n");
    }
    else
    {
        if (!Writes.IsEmpty())
            Out += TEXT("**谁给它赋值、赋的是什么**：\n\n| 在哪 | 变量 | 赋的值 |\n|---|---|---|\n") + Writes + TEXT("\n");
        if (!Calls.IsEmpty())
            Out += TEXT("**谁调用架势相关的函数、传了什么**（接线来自纯节点时多展开一层，所以 `Select` 选的是哪几个数也看得到）：\n\n")
                   TEXT("| 在哪 | 函数 | 参数 |\n|---|---|---|\n") +
                   Calls + TEXT("\n");
        Out += TEXT("图是活的，但唯一的入口是上表里 `DecreasePosture` 的 `Amount` = `GetStaggerInfo` 的 `PostureDamage`。Sa 回 0，所以这根条永远满着。");
        Out += TEXT("**不要让 Sa 回非 0**：那会多出一根谁都不管的条。要给敌人加第二根条（外甲），用第 7 节的 Armor 列。\n");
    }
    Out += FString::Printf(TEXT("\n> 扫了 `/Game/AI/BossAIToolkit`、`/Game/Characters`、`/Game/ThirdPerson/Blueprints` 下的 %d 个蓝图"),
                           Blueprints.Num());
    Out += TEXT("（跳过 `BackUp` 文件夹），只看蓝图节点。\n");
}

// ---- HitType: the impact level the toolkit already has --------------------------------------

/** One pin default as a label: an empty enum pin means the first entry, which is easy to forget. */
FString PinEnumLabel(const UEnum* Enum, const UEdGraphPin* Pin)
{
    if (Pin->LinkedTo.Num())
        return FString::Printf(TEXT("接线 ← %s"), *Title(Pin->LinkedTo[0]->GetOwningNode()));
    if (Pin->DefaultValue.IsEmpty())
        return EnumLabel(Enum, Enum->GetValueByIndex(0)) + TEXT("（引脚留空 = 第 0 项）");
    const int64 Value = Enum->GetValueByNameString(Pin->DefaultValue);
    return Value == INDEX_NONE ? FString::Printf(TEXT("`%s`"), *Pin->DefaultValue) : EnumLabel(Enum, Value);
}

/**
 * Every HitType or posture/stagger number on an object, however deep in its structs:
 * "`StaggerInfo.HitType` = Light". Blueprint struct members print by their authored name, not the
 * GUID-suffixed one.
 */
void StaggerFields(const UStruct* Struct, const void* Container, const UEnum* Enum, const FString& Prefix,
                   TArray<FString>& Out)
{
    for (TFieldIterator<FProperty> It(Struct); It; ++It)
    {
        const FString Path = Prefix.IsEmpty() ? It->GetAuthoredName() : Prefix + TEXT(".") + It->GetAuthoredName();
        const void* Value = It->ContainerPtrToValuePtr<void>(Container);
        if (EnumOf(*It) == Enum && !It->IsA<FArrayProperty>())
            Out.Add(FString::Printf(TEXT("`%s` = %s"), *Path, *EnumLabel(Enum, EnumValueAt(*It, Value))));
        else if (const auto* Number = CastField<FNumericProperty>(*It);
                 Number && !Number->IsEnum() && (Path.Contains(TEXT("Posture")) || Path.Contains(TEXT("Stagger"))))
            Out.Add(FString::Printf(TEXT("`%s` = %.4g"), *Path,
                                    Number->IsInteger() ? double(Number->GetSignedIntPropertyValue(Value))
                                                        : Number->GetFloatingPointPropertyValue(Value)));
        else if (const auto* Inner = CastField<FStructProperty>(*It))
            StaggerFields(Inner->Struct, Value, Enum, Path, Out);
    }
}

/**
 * Whether an enemy can be interrupted mid-ability is "is this hit's HitType in InterruptedBy". So the
 * facts that decide it are what HitTypes exist, which one Sa's attacks carry, and where the boss's
 * damage entry point reads it from.
 */
void HitTypeSection(FString& Out, const TArray<UBlueprint*>& Blueprints)
{
    Out += TEXT("\n---\n\n## 5. HitType：工具箱自带的「冲击等级」\n\n");
    Out += TEXT("敌人**技能期间**能不能被打断 = 这一下的 HitType 在不在它的 `InterruptedBy` 里（挂了 Posture 组件的敌人，这个数组由第 7 节的格子和窗口每帧写入）。");
    Out += TEXT("所以要知道三件事：HitType 有哪几档、Sa 的攻击带的是哪一档、Boss 受伤的入口从哪读它。\n\n");
    const UClass* Behavior =
        LoadObject<UClass>(nullptr, TEXT("/Game/AI/BossAIToolkit/Blueprints/BPC_Boss_Behavior.BPC_Boss_Behavior_C"));
    const UEnum* Enum = Behavior ? EnumOf(FindFProperty<FProperty>(Behavior, TEXT("InterruptedBy"))) : nullptr;
    if (!Enum)
    {
        Out += TEXT("读不到：`BPC_Boss_Behavior.InterruptedBy` 改名了，或者不再是枚举数组。\n");
        return;
    }
    Out += FString::Printf(TEXT("枚举 `%s`：\n\n| 值 | 名字 |\n|---|---|\n"), *Enum->GetName());
    for (int32 Index = 0; Index < Enum->NumEnums() - 1; ++Index)
        Out += FString::Printf(TEXT("| %lld | %s |\n"), Enum->GetValueByIndex(Index),
                               *EnumLabel(Enum, Enum->GetValueByIndex(Index)));

    // 1. Which damage type Sa's hits apply. The toolkit reads HitType and posture off that class.
    FString Applies;
    if (auto* Sa = LoadObject<UBlueprint>(nullptr, PlayerBlueprint))
    {
        const TArray<UBlueprint*> Only{Sa};
        for (const TCHAR* Function : {TEXT("ApplyPointDamage"), TEXT("ApplyRadialDamage"), TEXT("ApplyDamage")})
            Applies += CallsTo(Only, Function);
    }
    Out += TEXT("\n**Sa 打敌人用的是哪个伤害类型**（她蓝图里所有施加伤害的调用，看 `DamageTypeClass`）：\n\n");
    Out += Applies.IsEmpty() ? FString(TEXT("（没有找到 `Apply*Damage` 调用）\n"))
                             : TEXT("| 在哪 | 函数 | 参数 |\n|---|---|---|\n") + Applies;

    // 2. What each damage type says about HitType and posture: its own fields however deep in a
    //    struct, and what its Get Stagger Info returns when it computes the answer in a graph.
    FString Types;
    TArray<FAssetData> Assets;
    FARFilter Filter;
    Filter.ClassPaths.Add(UBlueprint::StaticClass()->GetClassPathName());
    Filter.PackagePaths.Add(TEXT("/Game"));
    Filter.bRecursivePaths = true;
    Registry().GetAssets(Filter, Assets);
    Assets.Sort([](const FAssetData& A, const FAssetData& B) { return A.AssetName.LexicalLess(B.AssetName); });
    for (const FAssetData& Asset : Assets)
    {
        if (IsBackup(Asset) ||
            !Asset.GetTagValueRef<FString>(FBlueprintTags::NativeParentClassPath).Contains(TEXT("DamageType")))
            continue;
        auto* TypeBlueprint = Cast<UBlueprint>(Asset.GetAsset());
        const UClass* Type = TypeBlueprint ? TypeBlueprint->GeneratedClass.Get() : nullptr;
        if (!Type)
            continue;
        TArray<FString> Fields;
        StaggerFields(Type, Type->GetDefaultObject(), Enum, FString(), Fields);
        for (const UEdGraph* Graph : GraphsOf(TypeBlueprint))
            if (Graph->GetName().Contains(TEXT("Stagger")))
                for (const UEdGraphNode* Node : Graph->Nodes)
                    if (Node->IsA<UK2Node_FunctionResult>())
                        Fields.Add(FString::Printf(TEXT("`%s` 返回：%s"), *Graph->GetName(), *Inputs(Node)));
        Types += FString::Printf(TEXT("| `%s` | %s |\n"), *Asset.AssetName.ToString(),
                                 Fields.IsEmpty() ? TEXT("（没有 HitType / 架势字段）") : *FString::Join(Fields, TEXT("<br>")));
    }
    Out += TEXT("\n**每个伤害类型带着什么**（HitType 和架势伤害挂在伤害类型上，敌人受伤时用 `Get Stagger Info` 读）：\n\n");
    Out += TEXT("| 伤害类型 | HitType / 架势 |\n|---|---|\n") + Types;

    // 3. Where the toolkit reads it, and where hit reactions are decided.
    const FString Reads = CallsTo(Blueprints, TEXT("Stagger")) + CallsTo(Blueprints, TEXT("HitReact"));
    Out += TEXT("\n**工具箱在哪读它**（所有对 `*Stagger*`、`*HitReact*` 的调用）：\n\n");
    Out += Reads.IsEmpty() ? FString(TEXT("（没有找到）\n")) : TEXT("| 在哪 | 函数 | 参数 |\n|---|---|---|\n") + Reads;

    // 3b. GetStaggerInfo is an interface call: whatever it is sent to answers it, or - if that
    //     actor does not implement it - the caller gets the zero value (Light, 0 posture).
    FString Answers;
    for (const UBlueprint* Blueprint : Blueprints)
        for (const UEdGraph* Graph : GraphsOf(Blueprint))
            if (Graph->GetName().Contains(TEXT("GetStaggerInfo")))
                for (const UEdGraphNode* Node : Graph->Nodes)
                    if (Node && Node->IsA<UK2Node_FunctionResult>())
                        Answers += FString::Printf(TEXT("| `%s` | %s |\n"), *Blueprint->GetName(), *Inputs(Node, 2));
    Out += TEXT("\n**谁回答 `GetStaggerInfo`**（`BI_Ability` 接口；没实现的 actor 被问到时回的是零值 = Light、架势 0）：\n\n");
    Out += Answers.IsEmpty() ? FString(TEXT("（没有蓝图实现它）\n")) : TEXT("| 蓝图 | 返回 |\n|---|---|\n") + Answers;

    // 4. The variable PlayHitReact is handed is assigned somewhere: that assignment is where an
    //    attack's impact level has to arrive for any of this to change.
    FString Sets;
    for (const UBlueprint* Blueprint : Blueprints)
        for (const UEdGraph* Graph : GraphsOf(Blueprint))
            for (const UEdGraphNode* Node : Graph->Nodes)
                if (const auto* Set = Cast<UK2Node_VariableSet>(Node);
                    Set && Set->GetVarName().ToString().Contains(TEXT("HitType")))
                    Sets += FString::Printf(TEXT("| `%s` · `%s` | `%s` | %s |\n"), *Blueprint->GetName(), *Graph->GetName(),
                                            *Set->GetVarName().ToString(), *Inputs(Set, 2));
    Out += TEXT("\n**HitType 变量在哪被赋值**（攻击的冲击等级要改变任何事，都得在这里进来）：\n\n");
    Out += Sets.IsEmpty() ? FString(TEXT("（没有找到）\n")) : TEXT("| 在哪 | 变量 | 赋的值 |\n|---|---|---|\n") + Sets;
}

// ---- our posture ----------------------------------------------------------------------------

/** What one enemy Blueprint's health is: BP_AI_Base's CurrentHealth, or the toolkit Behavior's MaxHealth. */
bool EnemyHealth(UClass* Class, double& Out)
{
    if (NumOn(Class->GetDefaultObject(), *UVTGPostureComponent::KitAIHealth.ToString(), Out))
        return true;
    for (UActorComponent* Template : VTGInstanceOverrides::EffectiveTemplates(Class))
        if (Template->GetClass()->FindFunctionByName(UVTGPostureComponent::KitToolkitPlaying) &&
            (NumOn(Template, TEXT("MaxHealth"), Out) || NumOn(Template, *UVTGPostureComponent::KitToolkitHealth.ToString(), Out)))
            return true;
    return false;
}

void OurPostureSection(FString& Out, const TArray<UBlueprint*>& Blueprints)
{
    Out += TEXT("\n---\n\n## 7. 失衡：我们自己的那根条\n\n");
    Out += TEXT("规则和公式见 [Posture.md](Posture.md)。数字住四处，每个只有一份：\n\n");
    Out += TEXT("- **Sa 每一下打多少**：连招树 `AttackTypes` 的 `Posture`（第 1 节的「失衡」列）。\n");
    Out += TEXT("- **情况加成**：项目设置 → Game → Vertigo Combat → Posture。\n");
    Out += TEXT("- **敌人这边**（条、回复、破架、格挡、还手、受击动画）：`/Game/Characters/DT_EnemyTypes`，一行一种敌人；敌人蓝图的 `Posture` 组件只选行名。\n\n");
    const UVTGCombatSettings* Settings = GetDefault<UVTGCombatSettings>();
    Out += FString::Printf(TEXT("情况加成：**反击**（敌人正在出招时打中）×%.3g；**完美闪避后的第一下**（%.3g 秒内）×%.3g。")
                               TEXT("下面的秒数都不含加成：理想的不停手、不反击。\n\n"),
                           Settings->CounterPostureMultiplier, Settings->PerfectDodgeFollowUpSeconds, Settings->PerfectDodgePostureMultiplier);

    // Fastest posture per tree: not necessarily the fastest damage chain.
    TArray<TPair<FString, FChain>> Best;
    FARFilter Filter;
    Filter.ClassPaths.Add(UVTGComboTree::StaticClass()->GetClassPathName());
    TArray<FAssetData> Trees;
    Registry().GetAssets(Filter, Trees);
    Trees.Sort([](const FAssetData& A, const FAssetData& B) { return A.AssetName.LexicalLess(B.AssetName); });
    for (const FAssetData& Asset : Trees)
        if (const auto* Tree = Cast<UVTGComboTree>(Asset.GetAsset()))
        {
            TArray<FChain> All = Chains(*Tree);
            All.Sort([](const FChain& A, const FChain& B) { return A.PosturePerSecond > B.PosturePerSecond; });
            if (All.Num() && All[0].PosturePerSecond > 0.)
            {
                Best.Add({Asset.AssetName.ToString().Replace(TEXT("DA_ComboTree_"), TEXT("")), All[0]});
                Out += FString::Printf(TEXT("`%s` 压失衡最快的连段：`%s`%s，一套 %.4g 失衡 / %.2f s = **每秒 %.4g**。\n\n"), *Asset.AssetName.ToString(),
                                       *All[0].Inputs, All[0].bTimed ? TEXT("") : TEXT(" !"), All[0].Posture, All[0].Restart,
                                       All[0].PosturePerSecond);
            }
        }

    const UDataTable* Table = LoadObject<UDataTable>(nullptr, TEXT("/Game/Characters/DT_EnemyTypes"));
    if (!Table || Table->RowStruct != FVTGEnemyTypeRow::StaticStruct())
    {
        Out += TEXT("**`DT_EnemyTypes` 还没建**：跑 `-run=VTGPosture -Apply`。\n");
        return;
    }

    // Who carries which row.
    TMap<FName, TArray<FString>> Users;
    TArray<TPair<UBlueprint*, const UVTGPostureComponent*>> Carriers;
    for (UBlueprint* Blueprint : Blueprints)
        if (Blueprint && Blueprint->GeneratedClass)
            for (UActorComponent* Template : VTGInstanceOverrides::EffectiveTemplates(Blueprint->GeneratedClass))
                if (const auto* Posture = Cast<UVTGPostureComponent>(Template))
                {
                    Users.FindOrAdd(Posture->EnemyType.RowName).Add(FString::Printf(TEXT("`%s`"), *Blueprint->GetName()));
                    Carriers.Add({Blueprint, Posture});
                }

    Out += TEXT("**敌人类型**（`DT_EnemyTypes`）。破架秒数 = 条长 / 那套连段的每秒失衡；一直压着打，回复永远等不到开始。\n\n");
    Out += TEXT("| 类型 | 条长 | 停手几秒开始回 | 每秒回 | 破了 | 持续 s | 显示条 |");
    for (const TPair<FString, FChain>& Each : Best)
        Out += FString::Printf(TEXT(" %s 破架 s |"), *Each.Key);
    Out += TEXT(" 谁用 |\n|---|---|---|---|---|---|---|");
    for (int32 Index = 0; Index < Best.Num(); ++Index)
        Out += TEXT("---|");
    Out += TEXT("---|\n");
    Table->ForeachRow<FVTGEnemyTypeRow>(TEXT("Balance"), [&](const FName& Name, const FVTGEnemyTypeRow& Row) {
        const bool bOff = Row.Break == EVTGPostureBreak::None;
        Out += FString::Printf(TEXT("| `%s` | %.4g | %.3g | %.4g | %s | %s | %s |"), *Name.ToString(), Row.MaxPosture, Row.RegenDelay,
                               Row.RegenPerSecond, *UEnum::GetDisplayValueAsText(Row.Break).ToString(),
                               bOff ? TEXT("—") : *FString::Printf(TEXT("%.3g"), Row.BreakSeconds),
                               bOff ? TEXT("—") : (Row.bShowPostureBar ? TEXT("是") : TEXT("否")));
        for (const TPair<FString, FChain>& Each : Best)
            Out += bOff ? FString(TEXT(" — |")) : FString::Printf(TEXT(" **%.2f** |"), Row.MaxPosture / Each.Value.PosturePerSecond);
        const TArray<FString>* Who = Users.Find(Name);
        Out += FString::Printf(TEXT(" %s |\n"), Who ? *FString::Join(*Who, TEXT(", ")) : TEXT("（没有敌人用）"));
    });

    Out += TEXT("\n**每个挂了失衡的敌人：先破架还是先打死**（都按空手最快的连段算）。破架时间比 TTK 还长，这只敌人就等于没有失衡。\n\n");
    if (Carriers.IsEmpty())
    {
        Out += TEXT("**没有敌人挂 `Posture` 组件。**\n");
        return;
    }
    const FChain* Unarmed = nullptr;
    for (const TPair<FString, FChain>& Each : Best)
        if (Each.Key == TEXT("Unarmed"))
            Unarmed = &Each.Value;
    Out += TEXT("| 敌人 | 类型 | HP | 空手 TTK s | 空手破架 s | 先 |\n|---|---|---|---|---|---|\n");
    for (const TPair<UBlueprint*, const UVTGPostureComponent*>& Each : Carriers)
    {
        const FVTGEnemyTypeRow* Row = Each.Value->GetEnemyType();
        double HP = 0.;
        const bool bHP = EnemyHealth(Each.Key->GeneratedClass, HP);
        const double DamageRate = Unarmed && Unarmed->Restart > 0. ? Unarmed->Damage / Unarmed->Restart : 0.;
        const double TTK = bHP && DamageRate > 0. ? HP / DamageRate : 0.;
        const double Break = Row && Unarmed && Unarmed->PosturePerSecond > 0. ? Row->MaxPosture / Unarmed->PosturePerSecond : 0.;
        const TCHAR* First = !bHP || !Row ? TEXT("?") : (Break < TTK ? TEXT("破架") : TEXT("**先死**"));
        Out += FString::Printf(TEXT("| `%s` | `%s` | %s | %s | %s | %s |\n"), *Each.Key->GetName(), *Each.Value->EnemyType.RowName.ToString(),
                               *Maybe(bHP, HP), *Maybe(TTK > 0., TTK, EFmt::F2), *Maybe(Break > 0., Break, EFmt::F2), First);
    }
    Out += TEXT("\n注：这里的空手 TTK 用的是**压失衡最快那套**的伤害，所以可能和第 3 节（按伤害最快那套）略有不同。\n");

    // Guard and counter: the rows' Guard columns, and what each weapon lets through a raised guard.
    Out += TEXT("\n**格挡与还手**（`DT_EnemyTypes` 的 Guard 列）。一串里挨够「几下后举手」，就举手格挡：正面打来的不掉血（按武器漏一点）、");
    Out += TEXT("不受击，但失衡照扣还乘倍数。举手的姿势出现后过了「举手多久还手」，失衡还没空，就还手。");
    Out += TEXT("还手起手到拳头生效那一刻是霸体：挨打不停、照吃失衡（还算反击加成）。霸体秒数 = 还手动画里第一个 `ANS_HitCollision` 的开始 / 动画速率。\n\n");
    Out += TEXT("| 类型 | 几下后举手 | 一串的最大间隔 s | 举手多久还手 s | 格挡失衡 × | 收尾技打格挡 × | 还手动画 | 霸体 s |\n|---|---|---|---|---|---|---|---|\n");
    Table->ForeachRow<FVTGEnemyTypeRow>(TEXT("Balance"), [&Out](const FName& Name, const FVTGEnemyTypeRow& Row) {
        if (Row.GuardAfterHits <= 0 || Row.Break == EVTGPostureBreak::None)
        {
            Out += FString::Printf(TEXT("| `%s` | 不格挡 | | | | | | |\n"), *Name.ToString());
            return;
        }
        const UAnimMontage* Counter = Row.CounterMontage.LoadSynchronous();
        const float Rate = Counter && Counter->RateScale > 0.f ? Counter->RateScale : 1.f;
        Out += FString::Printf(TEXT("| `%s` | %d | %.3g | %.3g | %.3g | %.3g | %s | %s |\n"), *Name.ToString(), Row.GuardAfterHits, Row.GuardHitGap,
                               Row.GuardSeconds, Row.GuardPostureMultiplier, Row.GuardFinisherPostureMultiplier,
                               Counter ? *FString::Printf(TEXT("`%s`"), *Counter->GetName()) : TEXT("（没有：只格挡不还手）"),
                               Counter ? *FString::Printf(TEXT("%.2f"), UVTGPostureComponent::HitWindowStart(Counter) / Rate) : TEXT("—"));
    });
    Out += TEXT("\n挡住时漏过去多少伤害，看 Sa 手里的武器（连招树的 `GuardDamageScale`）：");
    TArray<FString> Weapons;
    for (const FAssetData& Asset : Trees)
        if (const auto* Tree = Cast<UVTGComboTree>(Asset.GetAsset()))
            Weapons.Add(FString::Printf(TEXT("`%s` %.0f%%"), *Asset.AssetName.ToString(), Tree->GuardDamageScale * 100.f));
    Out += FString::Join(Weapons, TEXT("，")) + TEXT("。\n");

    // The crust: a second bar in front of the posture bar, and what each weapon is worth against it.
    Out += TEXT("\n**外甲**（`DT_EnemyTypes` 的 Armor 列）。有甲的个体（敌人蓝图 `Posture` 组件上的 `bStartArmored`）先掉这根蓝条：");
    Out += TEXT("它**永不回复**，空了外甲就永久脱落、敌人张开一段时间，之后按同一行的无甲数值继续打。");
    Out += TEXT("有甲期间默认不受击。两种形态共用一行，所以调一次就两边都变。\n\n");
    Out += TEXT("| 类型 | 甲条 | 破甲张开 s | 有甲不受击 | 破甲动画 |");
    for (const TPair<FString, FChain>& Each : Best)
        Out += FString::Printf(TEXT(" %s 破甲 s |"), *Each.Key);
    Out += TEXT("\n|---|---|---|---|---|");
    for (int32 Index = 0; Index < Best.Num(); ++Index)
        Out += TEXT("---|");
    Out += TEXT("\n");
    // Each weapon's ArmorPostureScale, keyed the way Best is.
    TMap<FString, float> ArmorScale;
    for (const FAssetData& Asset : Trees)
        if (const auto* Tree = Cast<UVTGComboTree>(Asset.GetAsset()))
            ArmorScale.Add(Asset.AssetName.ToString().Replace(TEXT("DA_ComboTree_"), TEXT("")), Tree->ArmorPostureScale);
    bool bAnyArmor = false;
    Table->ForeachRow<FVTGEnemyTypeRow>(TEXT("Balance"), [&](const FName& Name, const FVTGEnemyTypeRow& Row) {
        if (Row.MaxArmor <= 0.f)
            return;
        bAnyArmor = true;
        const UAnimMontage* Shatter = Row.ArmorBreakMontage.LoadSynchronous();
        Out += FString::Printf(TEXT("| `%s` | %.4g | %.3g | %s | %s |"), *Name.ToString(), Row.MaxArmor, Row.ArmorBreakSeconds,
                               Row.bArmorBlocksHitReact ? TEXT("是") : TEXT("否"),
                               Shatter ? *FString::Printf(TEXT("`%s`"), *Shatter->GetName()) : TEXT("（没有：张开着不动）"));
        for (const TPair<FString, FChain>& Each : Best)
        {
            const float* Scale = ArmorScale.Find(Each.Key);
            const double Rate = Each.Value.PosturePerSecond * (Scale ? *Scale : 1.f);
            Out += Rate > 0. ? FString::Printf(TEXT(" **%.2f** |"), Row.MaxArmor / Rate) : FString(TEXT(" 打不动 |"));
        }
        Out += TEXT("\n");
    });
    if (!bAnyArmor)
        Out += TEXT("| （没有一行有甲） | | | | |");
    for (int32 Index = 0; !bAnyArmor && Index < Best.Num(); ++Index)
        Out += TEXT(" |");
    if (!bAnyArmor)
        Out += TEXT("\n");
    Out += TEXT("\n每把武器对外甲的两个数（连招树的 `ArmorPostureScale` / `ArmorDamageScale`）：**失衡倍数**决定上面那几列，**伤害倍数**决定有甲时能打进去多少血。\n\n");
    Out += TEXT("| 武器 | 打甲失衡 × | 打甲伤害 × |\n|---|---|---|\n");
    for (const FAssetData& Asset : Trees)
        if (const auto* Tree = Cast<UVTGComboTree>(Asset.GetAsset()))
            Out += FString::Printf(TEXT("| `%s` | %.3g | %.0f%% |\n"), *Asset.AssetName.ToString(), Tree->ArmorPostureScale,
                                   Tree->ArmorDamageScale * 100.f);

    // Interrupts: who (the row's cells) and when (the montage's windows). Rules: Docs/Combat/EnemyInterrupt.zh-CN.md.
    auto Cell = [](EVTGInterruptBy Rule) -> const TCHAR*
    {
        switch (Rule)
        {
        case EVTGInterruptBy::Anything: return TEXT("任何一下");
        case EVTGInterruptBy::Finisher: return TEXT("**只有收尾技**");
        default: return TEXT("**打不断**");
        }
    };
    Out += TEXT("\n**敌人出招时能不能被打断**（`DT_EnemyTypes` 的 Interrupt 两列 + 招式 montage 上的 `VTG Interruptible`）。");
    Out += TEXT("窗口里按格子算，窗口外（出手那一段）什么都打不断；没窗口的 montage 整段按格子。");
    Out += TEXT("工具箱敌人蓝图里的 `InterruptedBy` 运行时被这两样覆盖，填了也不算。");
    Out += TEXT("格子只管「打断」：人类的出招霸体、举手格挡、还手照常叠在上面，任何一个说不行就不行。\n\n");
    Out += TEXT("| 类型 | 有甲时 | 没甲 / 破甲后 | 用它的敌人 |\n|---|---|---|---|\n");
    Table->ForeachRow<FVTGEnemyTypeRow>(TEXT("Balance"), [&](const FName& Name, const FVTGEnemyTypeRow& Row) {
        const TArray<FString>* Who = Users.Find(Name);
        Out += FString::Printf(TEXT("| `%s` | %s | %s | %s |\n"), *Name.ToString(), Row.MaxArmor > 0.f ? Cell(Row.InterruptWhileArmored) : TEXT("（没甲）"),
                               Cell(Row.Interrupt), Who ? *FString::Join(*Who, TEXT(" ")) : TEXT("（没人用）"));
    });
    TArray<UAnimMontage*> Attacks;
    TMap<UAnimMontage*, TArray<FString>> AttackUsers;
    for (const auto& Carrier : Carriers)
        for (UAnimMontage* Montage : VTGInterrupt::EnemyAttacks(Carrier.Key))
        {
            Attacks.AddUnique(Montage);
            AttackUsers.FindOrAdd(Montage).AddUnique(FString::Printf(TEXT("`%s`"), *Carrier.Key->GetName()));
        }
    Out += TEXT("\n| 招式 montage | 谁用 | 长 s | 出手 s | 可打断窗口 s |\n|---|---|---|---|---|\n");
    for (UAnimMontage* Montage : Attacks)
    {
        TArray<FString> Windows;
        for (const FAnimNotifyEvent& Event : Montage->Notifies)
            if (Cast<UVTGInterruptibleNotify>(Event.NotifyStateClass))
                Windows.Add(FString::Printf(TEXT("%.2f–%.2f"), Event.GetTriggerTime(), Event.GetEndTriggerTime()));
        Out += FString::Printf(TEXT("| `%s` | %s | %.2f | %.2f–%.2f | %s |\n"), *Montage->GetName(), *FString::Join(AttackUsers[Montage], TEXT(" ")),
                               Montage->GetPlayLength(), UVTGPostureComponent::HitWindowStart(Montage),
                               UVTGPostureComponent::HitWindowEnd(Montage),
                               Windows.IsEmpty() ? TEXT("（没窗口：整段按格子）") : *FString::Join(Windows, TEXT("，")));
    }
    if (Attacks.IsEmpty())
        Out += TEXT("| （没找到敌人招式） | | | | |\n");

    // What each kind looks like when hit / broken. Rules: Docs/Combat/HitEffects.zh-CN.md.
    auto Cue = [](const FDataTableRowHandle& H, const TCHAR* IfEmpty) -> FString
    {
        if (!H.DataTable || H.RowName.IsNone())
            return IfEmpty;
        return UVTGStateCues::HasContent(H) ? FString::Printf(TEXT("`%s`"), *H.RowName.ToString())
                                            : FString::Printf(TEXT("`%s`（这一行是空的）"), *H.RowName.ToString());
    };
    Out += TEXT("\n**被打、破架、破甲时的样子**（`DT_EnemyTypes` 的 Hit Effect 两列 + `BreakCue` / `ArmorBreakCue`）。");
    Out += TEXT("受击特效是 `DT_HitEffects` 的一行，在 Sa 每一下打中的位置播；收尾技换成同名 `.Large` 那一行（那一行有内容时）。");
    Out += TEXT("受击特效空着 = 用敌人 `Combat Feedback` 组件上的 `HitEffect`（旧做法）。破架空着 = `DefaultGlassBreak`。\n\n");
    Out += TEXT("| 类型 | 受击 | 有甲时受击 | 破架 | 破甲 |\n|---|---|---|---|---|\n");
    Table->ForeachRow<FVTGEnemyTypeRow>(TEXT("Balance"), [&](const FName& Name, const FVTGEnemyTypeRow& Row) {
        const bool bArmor = Row.MaxArmor > 0.f;
        const bool bBreaks = Row.Break != EVTGPostureBreak::None;
        const FString Hit = Cue(Row.HitEffect, TEXT("（Combat Feedback 的）"));
        const FString Armored = bArmor ? Cue(Row.HitEffectWhileArmored, TEXT("同受击")) : FString(TEXT("（没甲）"));
        const FString Break = bBreaks ? Cue(Row.BreakCue, TEXT("`DefaultGlassBreak`（默认）")) : FString(TEXT("（不会破架）"));
        const FString Shatter = bArmor ? Cue(Row.ArmorBreakCue, TEXT("（没声没特效）")) : FString(TEXT("（没甲）"));
        Out += FString::Printf(TEXT("| `%s` | %s | %s | %s | %s |\n"), *Name.ToString(), *Hit, *Armored, *Break, *Shatter);
    });
    if (const UDataTable* Hits = LoadObject<UDataTable>(nullptr, TEXT("/Game/Characters/DT_HitEffects")))
    {
        Out += TEXT("\n| 受击分类（`DT_HitEffects` 的行） | 特效 | 声音 | 大小 | 停止发射 s |\n|---|---|---|---|---|\n");
        Hits->ForeachRow<FVTGHitEffectRow>(TEXT("Balance"), [&](const FName& Name, const FVTGHitEffectRow& Row) {
            const FString Effect = Row.Effect.IsNull() ? FString(TEXT("（空）")) : FString::Printf(TEXT("`%s`"), *Row.Effect.GetAssetName());
            const FString Sound = Row.Sound.IsNull() ? FString(TEXT("—")) : FString::Printf(TEXT("`%s`"), *Row.Sound.GetAssetName());
            const FString Stop = Row.Seconds > 0.f ? FString::Printf(TEXT("%.2f"), Row.Seconds) : FString(TEXT("自己结束"));
            Out += FString::Printf(TEXT("| `%s` | %s | %s | %.2f | %s |\n"), *Name.ToString(), *Effect, *Sound, Row.EffectScale, *Stop);
        });
    }
}

int32 Run()
{
    FString Out = TEXT("# 平衡真值表（自动生成，别手改）\n\n");
    Out += TEXT("**这张表回答：现在的数到底是多少、按这些数打起来要多久、以及「打断」现在由什么决定。**\n\n");
    Out += TEXT("重跑（先关编辑器）：\n\n```\n-run=VTGBalance\n```\n\n");
    Out += TEXT("和 [Registry.generated.md](Registry.generated.md) 的分工：");
    Out += TEXT("生成表印**蓝图里的值**，并逐个旋钮解释它管什么；这张表把这些值和地图里摆着的实例对一遍，");
    Out += TEXT("并把它们乘开、除开，算成 TTK 和 TTD。两张表都不手写。\n");

    FString How;
    const double SaHP = PlayerMaxHealth(How);
    TArray<FChain> Unarmed;
    PlayerSection(Out, SaHP, How, Unarmed);
    const double PerSecond = Unarmed.Num() ? Unarmed[0].PerSecond : 0.;
    EnemySection(Out, SaHP, PerSecond);
    const TArray<UBlueprint*> Blueprints = Scope();
    PostureSection(Out, Blueprints);
    HitTypeSection(Out, Blueprints);

    Out += TEXT("\n---\n\n## 6. 地图实例覆盖（应该是空的）\n\n");
    Out += TEXT("规矩：**战斗数值写在蓝图里，不在地图里的实例上改。** 这样打开蓝图看到的就是游戏里跑的。");
    Out += TEXT("下面每一行都是地图偷偷改掉的一个数：蓝图里写一个，游戏里跑另一个，而且以后改蓝图它也不跟着变。\n\n");
    Out += TEXT("修法：数值写进蓝图，再在地图里那个实例的属性上右键 → Reset to Default。");
    Out += TEXT("只看数值：实例上的名字、Stage 这类是「摆在哪、哪一段醒来」，本来就该每个实例不同。\n\n");
    Out += VTGInstanceOverrides::Table(VTGInstanceOverrides::Collect());
    OurPostureSection(Out, Blueprints);

    const FString Path = FPaths::ProjectDir() / OutputPath;
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
    if (!FFileHelper::SaveStringToFile(Out, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
    {
        UE_LOG(LogTemp, Error, TEXT("BALANCE could not write %s"), *Path);
        return 1;
    }
    UE_LOG(LogTemp, Display, TEXT("BALANCE wrote %s (Sa max health %.4g, sustained %.4g per second)"), *Path, SaHP,
           PerSecond);
    return 0;
}
} // namespace VTGBalance

UVTGBalanceCommandlet::UVTGBalanceCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UVTGBalanceCommandlet::Main(const FString& Params)
{
    return VTGBalance::Run();
}
