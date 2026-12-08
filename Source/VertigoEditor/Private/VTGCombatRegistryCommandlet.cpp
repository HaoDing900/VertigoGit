#include "VTGCombatRegistryCommandlet.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Combat/VTGAttackDirector.h"
#include "Combat/VTGActionWindowNotify.h"
#include "Combat/VTGComboTree.h"
#include "VTGComboList.h"
#include "Combat/VTGCombatComponent.h"
#include "Combat/VTGCombatPresentation.h"
#include "Combat/VTGDamageTypes.h"
#include "Combat/VTGHitEffectNotify.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/DataTable.h"
#include "GameFramework/DamageType.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/UObjectIterator.h"
#include "UObject/UnrealType.h"
#include "VTGInstanceOverrides.h"

namespace VTGCombatRegistry
{
/** Where the generated file lands, relative to the project. */
const TCHAR* OutputPath = TEXT("Docs/Combat/Registry.generated.md");

/** Enemy Blueprints are found by the project's own naming, so a new one needs no list entry. */
const TCHAR* EnemyPrefixes[] = {TEXT("BP_Enm"), TEXT("BP_Boss"), TEXT("BP_SeaMonster"), TEXT("BP_Enemy")};

/** The player, read as a Blueprint because her component template is what the game runs. */
const TCHAR* PlayerBlueprint = TEXT("/Game/ThirdPerson/Blueprints/BP_Player_Sa.BP_Player_Sa");

/** Montage folders that hold the player's attack modules, in the order they should read. */
struct FModuleFolder
{
    const TCHAR* Label;
    const TCHAR* Path;
};
const FModuleFolder Modules[] = {
    {TEXT("Unarmed (FistFight + Kick)"), TEXT("/Game/Characters/Sa/Anm/Combat")},
    {TEXT("Hammer"), TEXT("/Game/Characters/Sa/Anm/Sa_Hammer")},
    {TEXT("Dodge"), TEXT("/Game/Characters/Sa/Anm/Dodge")},
    {TEXT("Get hit"), TEXT("/Game/Characters/Sa/Anm/GetHit")},
};

IAssetRegistry& Registry()
{
    return FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
}

/** Everything a markdown table cell must survive: pipes split columns, newlines end rows. */
FString Cell(FString Text)
{
    Text.ReplaceInline(TEXT("|"), TEXT("\\|"));
    Text.ReplaceInline(TEXT("\r"), TEXT(""));
    Text.ReplaceInline(TEXT("\n"), TEXT(" "));
    return Text.TrimStartAndEnd();
}

/** The first sentence of a property's tooltip - enough to say what a knob is for in a table row. */
FString Gist(const FProperty* Property)
{
    FString Tip = Property->GetToolTipText().ToString();
    Tip.ReplaceInline(TEXT("\r"), TEXT(""));
    int32 Break = INDEX_NONE;
    if (Tip.FindChar(TEXT('\n'), Break))
        Tip = Tip.Left(Break);
    // A tooltip often opens with the whole design argument; the first sentence is the summary.
    if (Tip.FindChar(TEXT('.'), Break) && Break > 12)
        Tip = Tip.Left(Break + 1);
    return Cell(Tip);
}

/** ExportTextItem handles every property type, so no per-type printing has to be kept in step. */
FString Value(const FProperty* Property, const void* Container)
{
    FString Text;
    Property->ExportTextItem_Direct(Text, Property->ContainerPtrToValuePtr<void>(Container), nullptr, nullptr,
                                    PPF_None);
    // Object and class values print as full paths; the leaf name is what a reader needs.
    if (Property->IsA(FObjectPropertyBase::StaticClass()) && Text.Contains(TEXT(".")))
    {
        FString Left;
        Text.Split(TEXT("."), &Left, &Text, ESearchCase::IgnoreCase, ESearchDir::FromEnd);
        Text.RemoveFromEnd(TEXT("'"));
    }
    return Cell(Text);
}

/** True for the properties worth tabulating: an author can set it and it is not a transient cache. */
bool IsKnob(const FProperty* Property)
{
    return Property->HasAnyPropertyFlags(CPF_Edit) && !Property->HasAnyPropertyFlags(CPF_Transient);
}

/**
 * Which of an enemy's components hold knobs worth printing.
 *
 * Our own VTG components, plus the Boss AI Toolkit's behaviour component - that one is not ours but
 * it owns AttackPower, which every toolkit ability multiplies to get its damage, so leaving it out
 * made the registry unable to answer "how much does the AOE hit for".
 */
bool IsInterestingComponent(const UActorComponent* Component)
{
    const FString Name = Component->GetClass()->GetName();
    return Name.StartsWith(TEXT("VTG")) || Name.StartsWith(TEXT("BPC_Boss_Behavior"));
}

/**
 * Blueprint struct fields carry a GUID suffix (`Cooldown_23_7AB8...`), so they can only be found by
 * prefix. A renamed field stops matching and prints as empty rather than as a wrong value.
 */
const FProperty* FindByPrefix(const UStruct* Struct, const TCHAR* Prefix)
{
    if (!Struct)
        return nullptr;
    for (TFieldIterator<FProperty> It(Struct); It; ++It)
        if (It->GetName().StartsWith(Prefix))
            return *It;
    return nullptr;
}

/** A field's value as text, or "—" when the field is missing. */
FString ByPrefix(const UStruct* Struct, const void* Container, const TCHAR* Prefix)
{
    const FProperty* Property = FindByPrefix(Struct, Prefix);
    return Property ? Value(Property, Container) : FString(TEXT("—"));
}

/** Step into a nested Blueprint struct found by prefix, then read one of ITS fields by prefix. */
FString ByPrefix2(const UStruct* Struct, const void* Container, const TCHAR* Outer, const TCHAR* Inner)
{
    const auto* Nested = CastField<FStructProperty>(FindByPrefix(Struct, Outer));
    if (!Nested)
        return TEXT("—");
    return ByPrefix(Nested->Struct, Nested->ContainerPtrToValuePtr<void>(Container), Inner);
}

/**
 * One table per Category, so the generated file reads in the same groups as the editor's own
 * details panel. Grouping is the metadata the knob already carries - nothing to maintain here.
 *
 * Live is the component template on the Blueprint, which is what the game actually runs; the class
 * default is printed beside it only where the two differ. That column is the whole reason this is
 * generated rather than typed: a Blueprint that overrides a knob silently takes ownership of it,
 * and from then on the number in the C++ header is a number nothing reads.
 */
void WriteKnobs(FString& Out, const UObject* Live, const UClass* Only, const FString& Heading)
{
    if (!Live)
        return;
    const UObject* Defaults = Live->GetClass()->GetDefaultObject();
    const bool bIsTemplate = Live != Defaults;
    TMap<FString, TArray<const FProperty*>> ByCategory;
    TArray<FString> Order;
    for (TFieldIterator<FProperty> It(Live->GetClass()); It; ++It)
    {
        if (!IsKnob(*It) || (Only && It->GetOwnerClass() != Only))
            continue;
        const FString Category = It->GetMetaData(TEXT("Category"));
        if (Category == TEXT("Combat|Hit Table"))
            continue; // Laid out as its own table in section 4.
        if (!ByCategory.Contains(Category))
            Order.Add(Category);
        ByCategory.FindOrAdd(Category).Add(*It);
    }
    if (Order.IsEmpty())
        return;
    if (!Heading.IsEmpty())
        Out += FString::Printf(TEXT("\n%s\n"), *Heading);
    for (const FString& Category : Order)
    {
        Out += FString::Printf(TEXT("\n*%s*\n\n| 参数 | 生效值 | 谁定的 | 说明 |\n|---|---|---|---|\n"),
                               Category.IsEmpty() ? TEXT("(ungrouped)") : *Category);
        for (const FProperty* Property : ByCategory[Category])
        {
            const FString Now = Value(Property, Live);
            const FString Default = Value(Property, Defaults);
            const bool bOverridden = bIsTemplate && Now != Default;
            Out += FString::Printf(TEXT("| `%s` | `%s` | %s | %s |\n"), *Property->GetName(), *Now,
                                   bOverridden ? *FString::Printf(TEXT("**蓝图**（C++ 默认 `%s`）"), *Default)
                                               : TEXT("C++ 默认"),
                                   *Gist(Property));
        }
    }
}

/** Blueprint assets under /Game, from tags only - nothing is loaded to answer this. */
void AllBlueprints(TArray<FAssetData>& Out)
{
    FARFilter Filter;
    Filter.ClassPaths.Add(UBlueprint::StaticClass()->GetClassPathName());
    Filter.PackagePaths.Add(TEXT("/Game"));
    Filter.bRecursivePaths = true;
    Registry().GetAssets(Filter, Out);
    Out.Sort([](const FAssetData& A, const FAssetData& B) { return A.AssetName.LexicalLess(B.AssetName); });
}

/**
 * Every component template on a Blueprint, its parents' included - as THIS Blueprint sets them: an
 * inherited component the child overrides reads the child's numbers, not the parent's.
 */
void ComponentTemplates(const UBlueprint* Blueprint, TArray<UActorComponent*>& Out)
{
    for (UActorComponent* Template : VTGInstanceOverrides::EffectiveTemplates(Blueprint->GeneratedClass))
        Out.AddUnique(Template);
}

/**
 * The Boss AI Toolkit ships its own sample bosses, game modes and controllers under /Game/AI, and
 * MonsterAi_Kit does the same under /Game/Resource. They match the naming but they are reference
 * material, not this game's enemies, and listing them buries the four that matter.
 */
bool IsReferenceContent(const FString& Path)
{
    return Path.StartsWith(TEXT("/Game/AI/BossAIToolkit")) || Path.StartsWith(TEXT("/Game/Resource"));
}

bool LooksLikeEnemy(const FAssetData& Asset)
{
    if (IsReferenceContent(Asset.PackageName.ToString()))
        return false;
    // A game mode and a controller are not enemies, whatever they are called.
    const FString Parent = Asset.GetTagValueRef<FString>(FBlueprintTags::NativeParentClassPath);
    if (!Parent.Contains(TEXT("Pawn")) && !Parent.Contains(TEXT("Character")))
        return false;
    const FString Name = Asset.AssetName.ToString();
    for (const TCHAR* Prefix : EnemyPrefixes)
        if (Name.StartsWith(Prefix))
            return true;
    return false;
}

/** The player's own component template, which is what the game runs. Null falls back to the CDO. */
UActorComponent* FindTemplate(const TCHAR* BlueprintPath, const UClass* ComponentClass)
{
    auto* Blueprint = LoadObject<UBlueprint>(nullptr, BlueprintPath);
    if (!Blueprint)
        return nullptr;
    TArray<UActorComponent*> Templates;
    ComponentTemplates(Blueprint, Templates);
    for (UActorComponent* Component : Templates)
        if (Component->GetClass() == ComponentClass)
            return Component;
    return nullptr;
}

// ---- the sections ---------------------------------------------------------------------------

void Preamble(FString& Out)
{
    Out += TEXT("# 战斗注册表（自动生成，别手改）\n\n");
    Out += TEXT("`-run=VTGCombatRegistry` 从**资产本身**读出来的。手改这个文件没有意义，");
    Out += TEXT("下次生成就被盖掉。\n\n");
    Out += TEXT("**要改数值**：在编辑器里改资产 → 重跑生成 → 提交。没有需要同步的文档。\n\n");
    Out += TEXT("**要追溯历史**：`git log -p Docs/Combat/Registry.generated.md`。");
    Out += TEXT("每一次调参都是这一个文件上的一个 diff，不用谁去写变更日志。\n\n");
    Out += TEXT("**规则、为什么、怎么扩展**不在这里，在 [CombatLevelNote.md](../CombatLevelNote.md)。\n\n");
    Out += TEXT("发现方式是**按约定**而不是按名单，所以新增的东西会自己出现在这里：\n\n");
    Out += TEXT("| 收录什么 | 靠什么找到 | 没出现在这里说明 |\n|---|---|---|\n");
    Out += TEXT("| 敌人 | Blueprint 名字以 `BP_Enm` / `BP_Boss` / `BP_SeaMonster` / `BP_Enemy` 开头 ");
    Out += TEXT("| 命名没跟上约定 |\n");
    Out += TEXT("| 敌人的旋钮 | 它身上任何类名以 `VTG` 开头的组件 | 那个敌人的行为写在蓝图里，不在组件里 |\n");
    Out += TEXT("| 伤害类型（受击表） | 继承 `UDamageType` 的蓝图或 C++ 类 | — |\n");
    Out += TEXT("| 玩家招式 | 攻击模组文件夹里的 `*_Montage` | montage 不在那几个文件夹下 |\n");
    Out += TEXT("| 连招树 | 任何 `UVTGComboTree` 资产 | — |\n");
    Out += TEXT("| 玩家旋钮 | 对组件做反射，按 Category 分组 | 属性没标 `EditAnywhere` |\n\n");
    Out += TEXT("---\n");
}

void PlayerSection(FString& Out)
{
    Out += TEXT("\n## 1. 玩家手感旋钮\n\n");
    Out += TEXT("`UVTGPlayerPresentationComponent`，在 `BP_Player_Sa` 上。");
    Out += TEXT("**改这些不用编译**（组件 Class Defaults）。\n");
    const UActorComponent* Live = FindTemplate(PlayerBlueprint, UVTGPlayerPresentationComponent::StaticClass());
    if (!Live)
    {
        Out += TEXT("\n> **读不到 `BP_Player_Sa` 上的组件模板**，下面是 C++ 默认值。");
        Out += TEXT("组件被改名或移除了，这一节就不再代表游戏里跑的值。\n");
    }
    WriteKnobs(Out, Live ? (const UObject*)Live : UVTGPlayerPresentationComponent::StaticClass()->GetDefaultObject(),
               UVTGPlayerPresentationComponent::StaticClass(), TEXT(""));
    Out += TEXT("\n> 被打的手感（击退、镜头、硬直、受击无敌）不在这里，按档列在第 4 节的受击表。\n");
    Out += TEXT("\n### 连招控制 `UVTGCombatComponent`（组件名 `Combat`）\n\n");
    Out += TEXT("缓冲、四种窗口、连招树的选择。**时机不在这里** —— 在 montage 的窗口条上，见第 5 节。\n");
    const UActorComponent* Combat = FindTemplate(PlayerBlueprint, UVTGCombatComponent::StaticClass());
    if (!Combat)
        Out += TEXT("\n> **`BP_Player_Sa` 上还没有 `Combat` 组件**（`-run=VTGCombo -Apply` 会加上），下面是 C++ 默认值。\n");
    WriteKnobs(Out, Combat ? (const UObject*)Combat : UVTGCombatComponent::StaticClass()->GetDefaultObject(),
               UVTGCombatComponent::StaticClass(), TEXT(""));
}

void DirectorSection(FString& Out)
{
    Out += TEXT("\n---\n\n## 2. 攻击并发（项目设置 → Game → Attack Concurrency）\n\n");
    Out += TEXT("`UVTGCombatSettings`，`config` 存盘，**改这些不用编译**。");
    Out += TEXT("它只决定「谁能出手」，不碰任何单个敌人的行为。\n");
    WriteKnobs(Out, UVTGCombatSettings::StaticClass()->GetDefaultObject(), UVTGCombatSettings::StaticClass(),
               TEXT(""));
}

void EnemySection(FString& Out)
{
    Out += TEXT("\n---\n\n## 3. 敌人与它们的旋钮\n\n");
    Out += TEXT("不含 `/Game/AI/BossAIToolkit` 和 `/Game/Resource` 下的样例 —— ");
    Out += TEXT("那些是工具箱自带的参考素材，不是这个游戏的敌人。\n\n");
    TArray<FAssetData> Assets;
    AllBlueprints(Assets);
    FString Summary = TEXT("| 敌人 | 父类 | VTG 组件 | 路径 |\n|---|---|---|---|\n");
    FString Knobs;
    int32 Found = 0;
    for (const FAssetData& Asset : Assets)
    {
        if (!LooksLikeEnemy(Asset))
            continue;
        auto* Blueprint = Cast<UBlueprint>(Asset.GetAsset());
        if (!Blueprint || !Blueprint->GeneratedClass)
            continue;
        TArray<UActorComponent*> Templates;
        ComponentTemplates(Blueprint, Templates);
        TArray<UActorComponent*> Ours;
        for (UActorComponent* Component : Templates)
            if (IsInterestingComponent(Component))
                Ours.Add(Component);
        ++Found;
        const FString Name = Asset.AssetName.ToString();
        FString Names;
        for (const UActorComponent* Component : Ours)
            Names += (Names.IsEmpty() ? TEXT("") : TEXT(", ")) + FString::Printf(TEXT("`%s`"),
                                                                                *Component->GetClass()->GetName());
        Summary += FString::Printf(TEXT("| %s | `%s` | %s | `%s` |\n"),
                                   Ours.IsEmpty() ? *Name : *FString::Printf(TEXT("[%s](#%s)"), *Name, *Name.ToLower()),
                                   *GetNameSafe(Blueprint->ParentClass), Names.IsEmpty() ? TEXT("—") : *Names,
                                   *Asset.PackageName.ToString());
        // Only the ones with knobs get a section; the rest would be identical empty paragraphs.
        if (Ours.IsEmpty())
            continue;
        Knobs += FString::Printf(TEXT("\n### %s\n"), *Name);
        for (const UActorComponent* Component : Ours)
            WriteKnobs(Knobs, Component, Component->GetClass(),
                       FString::Printf(TEXT("**组件 `%s`**"), *Component->GetClass()->GetName()));
    }
    Out += FString::Printf(TEXT("按命名约定找到 **%d** 个。「VTG 组件」为 `—` 的，"), Found);
    Out += TEXT("战斗行为全在蓝图或行为树里，没有可在这里列出的 C++ 旋钮。\n\n");
    Out += Summary;
    Out += Knobs;
}

void DamageSection(FString& Out)
{
    Out += TEXT("\n---\n\n## 4. 受击表：主角被打的三档\n\n");
    Out += TEXT("手感**看伤害类型，不看伤害量**（伤害量只管扣血）。");
    Out += TEXT("改数值 / 给新攻击归档：`BP_Player_Sa` → `VTGPlayerPresentation` 组件 → **Combat | Hit Table**。\n\n");
    // Read off the Blueprint's own component, not the class default: the table is authored there.
    const UActorComponent* Live = FindTemplate(PlayerBlueprint, UVTGPlayerPresentationComponent::StaticClass());
    const auto* Presentation = Cast<UVTGPlayerPresentationComponent>(
        Live ? (const UObject*)Live : UVTGPlayerPresentationComponent::StaticClass()->GetDefaultObject());
    if (!Presentation)
        return;

    Out += TEXT("| 档 | 击退 cm | 硬直 s（0 = 不播受击、不打断） | 受击无敌 s | 镜头 FOV 冲击 | 镜头拉近 cm | 震屏 |\n");
    Out += TEXT("|---|---|---|---|---|---|---|\n");
    const TPair<const TCHAR*, EVTGHitWeight> Weights[] = {{TEXT("**重击** `HeavyHit`"), EVTGHitWeight::Heavy},
                                                          {TEXT("**普通击** `NormalHit`"), EVTGHitWeight::Normal},
                                                          {TEXT("**轻击** `LightHit`"), EVTGHitWeight::Light}};
    for (const auto& Each : Weights)
    {
        const FVTGHitWeightRow& Row = Presentation->GetHitRow(Each.Value);
        Out += FString::Printf(TEXT("| %s | %.0f | %.2f | %.2f | %.2f | %.0f | %s x%.2f |\n"), Each.Key, Row.Knockback,
                               Row.Stun, Row.Invincible, Row.CameraPunch, Row.CameraPull,
                               Row.Shake ? *Row.Shake->GetName() : TEXT("（无）"), Row.ShakeScale);
    }

    Out += TEXT("\n每个伤害类型落在哪一档（`HitWeights` 里的条目覆盖它和它的子类；");
    Out += TEXT("没有条目的：继承 `UVTGImpactDamageType` 算普通击，其余算轻击）：\n\n");
    Out += TEXT("| 伤害类型 | 哪来的 | 档 | 依据 |\n|---|---|---|---|\n");
    auto Row = [&](UClass* Type, const FString& Name, const TCHAR* From)
    {
        const EVTGHitWeight Weight = Presentation->ResolveHitWeight(Type);
        const TCHAR* Label = Weight == EVTGHitWeight::Heavy ? TEXT("**重击**")
                           : Weight == EVTGHitWeight::Normal ? TEXT("**普通击**") : TEXT("轻击");
        FString Why = TEXT("默认");
        for (UClass* Step = Type; Step; Step = Step->GetSuperClass())
            if (Presentation->HitWeights.Contains(TSubclassOf<UDamageType>(Step)))
            {
                Why = Step == Type ? TEXT("表里登记") : FString::Printf(TEXT("跟随 `%s`"), *Step->GetName());
                break;
            }
        Out += FString::Printf(TEXT("| `%s` | %s | %s | %s |\n"), *Name, From, Label, *Why);
    };
    for (TObjectIterator<UClass> It; It; ++It)
    {
        if (!It->IsChildOf(UDamageType::StaticClass()) || It->HasAnyClassFlags(CLASS_Abstract))
            continue;
        if (It->GetClass()->IsChildOf(UBlueprintGeneratedClass::StaticClass()))
            continue; // Blueprint ones are listed below from the registry, loaded or not.
        Row(*It, It->GetName(), TEXT("C++"));
    }
    TArray<FAssetData> Assets;
    AllBlueprints(Assets);
    for (const FAssetData& Asset : Assets)
    {
        const FString Parent = Asset.GetTagValueRef<FString>(FBlueprintTags::NativeParentClassPath);
        if (!Parent.Contains(TEXT("DamageType")))
            continue;
        const FString Name = Asset.AssetName.ToString();
        UClass* Type = LoadClass<UDamageType>(nullptr, *(Asset.GetObjectPathString() + TEXT("_C")));
        if (Type)
            Row(Type, Name + TEXT("_C"), TEXT("蓝图"));
    }
    Out += TEXT("\n> **坑**：Sa 的 `Event Point Damage` 把伤害类型 Cast 到工具箱的 `BI_DamageType` 接口，");
    Out += TEXT("**Cast 失败的分支赋值字面量 0**。所以一个纯 C++ 伤害类型打在她身上是 0 血。");
    Out += TEXT("新伤害类型必须是**蓝图**且继承 `BP_DamageType_Default`，再到受击表里归档。\n");
}

/** "@0.30" for a window that runs to the end of the montage, "@0.30-0.80" when it closes earlier. */
FString WindowCell(const UAnimMontage* Montage, EVTGActionWindow Window)
{
    float Start = 0.f, End = 0.f;
    if (!Montage || !UVTGActionWindowNotify::FindWindow(Montage, Window, Start, End))
        return TEXT("**（没有）**");
    return End >= Montage->GetPlayLength() - .01f ? FString::Printf(TEXT("@%.2f"), Start)
                                                  : FString::Printf(TEXT("@%.2f-%.2f"), Start, End);
}

/**
 * Which joint the move's hit is measured from: the Socket of its "6 Hit VFX" bar, which is also the
 * centre UVTGCombatComponent::GetAttackCenter searches around. Resolved at runtime on the weapon's
 * own mesh first, so `Head` is each hammer's own head and not a guess on the skeleton.
 */
FString CenterCell(const UAnimMontage* Montage)
{
    if (!Montage)
        return TEXT("—");
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
        if (const auto* Bar = Cast<UVTGHitEffectNotify>(Event.NotifyStateClass))
            return Bar->Socket.IsNone() ? TEXT("胸口") : FString::Printf(TEXT("`%s`"), *Bar->Socket.ToString());
    return TEXT("**（没有）**");
}

/** Every combo tree, found by class: a new style's tree shows up here without a list entry. */
void TreeTables(FString& Out)
{
    FARFilter Filter;
    Filter.ClassPaths.Add(UVTGComboTree::StaticClass()->GetClassPathName());
    TArray<FAssetData> Assets;
    Registry().GetAssets(Filter, Assets);
    Assets.Sort([](const FAssetData& A, const FAssetData& B) { return A.AssetName.LexicalLess(B.AssetName); });
    Out += TEXT("\n### 连招树\n\n");
    Out += TEXT("改连招 = 改这个资产（`Moves` 默认规则、`Overrides` 特例、`AttackTypes` 伤害）；下面每张表都是从它读出来的。");
    Out += TEXT("`下一招` 里没有某个键 = 那个键接不上（播完后摇）；没有自己键的 = 终段。");
    Out += TEXT("窗口时间是 montage 秒（未除 RateScale），`@x` = 从 x 开到结尾。\n");
    Out += TEXT("\n一招「能打到什么」分三处，各有唯一来源：**威力**（伤害/顿帧/失衡/范围）在 `AttackTypes`；");
    Out += TEXT("**时机**（Buffer/Attack/Dodge/Move 窗口）在 montage 的 notify 条上；");
    Out += TEXT("**命中中心**是 montage 上 `6 Hit VFX` 条的 Socket——运行时先在武器自己的 mesh 上找这个 socket，");
    Out += TEXT("所以锤子的 `Head` 是每把锤子自己的锤头，换 mesh 不用改数。");
    Out += TEXT("范围写 0 = 这招还没调过，沿用蓝图 `FindMeleeTargets` 原本的半径。\n");
    if (Assets.IsEmpty())
        Out += TEXT("\n> **还没有连招树资产**（`-run=VTGCombo -Apply` 会建）。\n");
    for (const FAssetData& Asset : Assets)
    {
        const auto* Tree = Cast<UVTGComboTree>(Asset.GetAsset());
        if (!Tree)
            continue;
        FString Openers;
        for (FName Id : Tree->Openers)
            Openers += (Openers.IsEmpty() ? TEXT("") : TEXT(", ")) + FString::Printf(TEXT("`%s`"), *Id.ToString());
        Out += FString::Printf(TEXT("\n#### %s\n\n`%s` —— 起手 %s\n\n"), *Asset.AssetName.ToString(),
                               *Asset.PackageName.ToString(), *Openers);
        Out += TEXT("| Id | 键 | Montage | 攻击类型 | 命中中心 | 下一招 | Buffer | Attack | Dodge | Move |\n|---|---|---|---|---|---|---|---|---|---|\n");
        for (const FVTGComboMove& Move : Tree->Moves)
        {
            FString Next;
            for (FName Id : Move.Next)
                Next += (Next.IsEmpty() ? TEXT("") : TEXT(", ")) + Id.ToString();
            Out += FString::Printf(TEXT("| `%s` | %s | `%s`%s | %s | %s | %s%s | %s | %s | %s | %s |\n"), *Move.Id.ToString(),
                                   *FString::Chr(VTGCombat::LetterOf(Move.Input)), *GetNameSafe(Move.Montage),
                                   FMath::IsNearlyEqual(Move.PlayRate, 1.f) ? TEXT("") : *FString::Printf(TEXT(" ×%.2f"), Move.PlayRate),
                                   *Move.AttackType.ToString(), *CenterCell(Move.Montage), Next.IsEmpty() ? TEXT("—") : *Next,
                                   Tree->IsFinisher(Move.Id) ? TEXT("（终段）") : TEXT(""),
                                   *WindowCell(Move.Montage, EVTGActionWindow::Buffer),
                                   *WindowCell(Move.Montage, EVTGActionWindow::Attack),
                                   *WindowCell(Move.Montage, EVTGActionWindow::Dodge),
                                   *WindowCell(Move.Montage, EVTGActionWindow::Move));
        }
        Out += TEXT("\n攻击类型（伤害跟着**动画**走：哪个 move 拥有那个 montage，就用它的类型）：\n\n");
        Out += TEXT("| 类型 | 伤害 | 顿帧 s | 失衡 | 范围 cm | 来源 |\n|---|---|---|---|---|---|\n");
        for (const FVTGAttackType& Type : Tree->AttackTypes)
            Out += FString::Printf(TEXT("| `%s` | %.1f | %.2f | %.1f | %s | %s |\n"), *Type.Name.ToString(), Type.Damage, Type.HitStop, Type.Posture,
                                   // 0 不是「打不到」，是「这招还没调过范围」：蓝图 FindMeleeTargets 原来的半径照旧。
                                   Type.Radius > 0.f ? *FString::Printf(TEXT("%.0f"), Type.Radius) : TEXT("沿用蓝图"),
                                   Type.BaseType.IsNone() ? TEXT("手填")
                                                          : *FString::Printf(TEXT("= `%s` 伤害×%.2g 失衡×%.2g"), *Type.BaseType.ToString(),
                                                                             Type.DamageScale, Type.PostureScale));
        const FVTGChargeSettings& Charge = Tree->Charge;
        Out += Charge.bEnabled
                   ? FString::Printf(TEXT("\n蓄力（`Charge`，按住 LMB）：开。按住 %.2fs 起算蓄力，再 %.2fs 蓄满；右键攻击期间%s。只有蓄满松手才出 `C` 招。\n"),
                                     Charge.HoldThreshold, Charge.FullChargeTime,
                                     Charge.bChargeDuringRightAttack ? TEXT("**继续蓄**") : TEXT("**清零**，自己的攻击到 Attack 条之前不计时"))
                   : FString(TEXT("\n蓄力（`Charge`）：关。\n"));
        Out += FString::Printf(TEXT("\n重复递减：%s。缓冲有效时间：%s。\n"),
                               Tree->bRepetitionDecay ? *FString::Printf(TEXT("同一个圈前 %d 圈全额，之后每圈 ×%.2f，最低 ×%.2f"),
                                                                         Tree->FreeLaps, Tree->DecayPerLap, Tree->DecayFloor)
                                                      : TEXT("关"),
                               Tree->BufferSeconds > 0.f ? *FString::Printf(TEXT("%.2fs"), Tree->BufferSeconds) : TEXT("关（只看 Buffer 条）"));
        Out += TEXT("\n特例（Overrides，从连段开头完整匹配）：\n\n");
        if (Tree->Overrides.IsEmpty())
            Out += TEXT("（没有）\n");
        else
        {
            Out += TEXT("| 输入 | 启用 | 禁止 | 算作 | 播放 | 类型 | 备注 |\n|---|---|---|---|---|---|---|\n");
            for (const FVTGComboOverride& Override : Tree->Overrides)
                Out += FString::Printf(TEXT("| `%s` | %s | %s | %s | %s | %s | %s |\n"), *Override.Inputs,
                                       Override.bEnabled ? TEXT("✅") : TEXT("—"), Override.bBlock ? TEXT("⛔") : TEXT(""),
                                       Override.Move.IsNone() ? TEXT("（默认）") : *Override.Move.ToString(),
                                       Override.Montage ? *GetNameSafe(Override.Montage) : TEXT("（默认）"),
                                       Override.AttackType.IsNone() ? TEXT("") : *Override.AttackType.ToString(), *Cell(Override.Note));
        }
        // The combo list: every legal sequence up to five presses, through the game's own resolver.
        const TArray<VTGComboList::FRow> Rows = VTGComboList::All(*Tree, 5);
        Out += FString::Printf(TEXT("\n**连招清单**（全部合法的 1–5 次输入，共 %d 条；`*` = 这一下被特例改过；更长的用 "
                                    "`-run=VTGCombo -Resolve=LLLRRLLL` 查）：\n\n"), Rows.Num());
        Out += VTGComboList::Table(Rows);
        for (const FString& Problem : Tree->Validate())
            Out += FString::Printf(TEXT("\n> ⚠️ %s\n"), *Cell(Problem));
        for (const FString& Warning : Tree->Warnings())
            Out += FString::Printf(TEXT("\n> 💡 %s\n"), *Cell(Warning));
    }
}

/** What the montage itself says about cancels and combos - the authored truth, not a guess. */
void MontageSection(FString& Out)
{
    Out += TEXT("\n---\n\n## 5. 玩家招式与 montage 上的窗口\n\n");
    Out += TEXT("连招、取消、预输入都是**在 montage 上用 notify 画出来的**，不是蓝图里的数字。");
    Out += TEXT("所以这张表就是「这一招现在到底授权了什么」—— 空的 Windows 列 = 那一招还没被作者标过。\n");
    TreeTables(Out);
    for (const FModuleFolder& Module : Modules)
    {
        FARFilter Filter;
        Filter.ClassPaths.Add(UAnimMontage::StaticClass()->GetClassPathName());
        Filter.PackagePaths.Add(FName(Module.Path));
        Filter.bRecursivePaths = true;
        TArray<FAssetData> Assets;
        Registry().GetAssets(Filter, Assets);
        Assets.Sort([](const FAssetData& A, const FAssetData& B) { return A.AssetName.LexicalLess(B.AssetName); });
        Out += FString::Printf(TEXT("\n### %s\n\n`%s` —— %d 个 montage\n\n"), Module.Label, Module.Path,
                               Assets.Num());
        if (Assets.IsEmpty())
            continue;
        Out += TEXT("| Montage | 长度 | slot | notify 窗口 |\n|---|---|---|---|\n");
        for (const FAssetData& Asset : Assets)
        {
            auto* Montage = Cast<UAnimMontage>(Asset.GetAsset());
            if (!Montage)
                continue;
            FString Slots;
            for (const FSlotAnimationTrack& Track : Montage->SlotAnimTracks)
                Slots += (Slots.IsEmpty() ? TEXT("") : TEXT(", ")) + Track.SlotName.ToString();
            FString Windows;
            for (const FAnimNotifyEvent& Event : Montage->Notifies)
            {
                const UObject* Kind = Event.NotifyStateClass ? (const UObject*)Event.NotifyStateClass
                                                             : (const UObject*)Event.Notify;
                FString Label = Kind ? Kind->GetClass()->GetName() : Event.NotifyName.ToString();
                Label.RemoveFromStart(TEXT("AnimNotify_"));
                Label.RemoveFromStart(TEXT("AnimNotifyState_"));
                if (const auto* Bar = Cast<UVTGActionWindowNotify>(Event.NotifyStateClass))
                    Label = TEXT("**") + StaticEnum<EVTGActionWindow>()->GetNameStringByValue(int64(Bar->Window)) + TEXT("**");
                Windows += FString::Printf(TEXT("%s%s @%.2f%s"), Windows.IsEmpty() ? TEXT("") : TEXT("<br>"), *Label,
                                           Event.GetTriggerTime(),
                                           Event.GetDuration() > 0.f
                                               ? *FString::Printf(TEXT("+%.2f"), Event.GetDuration())
                                               : TEXT(""));
            }
            Out += FString::Printf(TEXT("| `%s` | %.2fs | %s | %s |\n"), *Asset.AssetName.ToString(),
                                   Montage->GetPlayLength(), Slots.IsEmpty() ? TEXT("—") : *Cell(Slots),
                                   Windows.IsEmpty() ? TEXT("**（没有）**") : *Windows);
        }
    }
    Out += TEXT("\n> **同一个 slot group 只允许一个 montage** —— Sequencer 和 `NE_PlayMontage_Start` 会互踢。\n");
}

/**
 * The Boss AI Toolkit's phase tables, which is where an enemy's abilities actually live: range,
 * damage, cooldown and duration are all rows here rather than knobs on a component.
 *
 * Found by row struct rather than by a list of table paths, so a new boss's table shows up on its
 * own. Damage is a MULTIPLIER on the boss's AttackPower, so the resolved number is printed too -
 * that multiplication is the single most confusing thing about tuning a toolkit ability.
 */
void PhaseTableSection(FString& Out)
{
    Out += TEXT("\n---\n\n## 6. Boss 技能表（工具箱相位表）\n\n");
    Out += TEXT("**敌人的每一招都在这里**，不在组件上：范围、伤害、冷却、持续全是表里的字段。\n\n");
    Out += TEXT("**伤害是乘数，不是定值** —— 实际伤害 = 该 Boss 的 `AttackPower` × `DamageMultiplier`。");
    Out += TEXT("`AttackPower` 在它的 `Boss Behavior` 组件上（第 3 节逐个列了）。\n\n");
    // Resolved against the AttackPower of each enemy that uses the table - read off that enemy's own
    // Behavior component, not the toolkit's generic default, which no enemy of ours keeps.
    // A bare multiplier tells a reader nothing about how hard the attack actually hits.
    TMap<const UDataTable*, TArray<TPair<FString, double>>> Users;
    {
        TArray<FAssetData> Enemies;
        AllBlueprints(Enemies);
        for (const FAssetData& Asset : Enemies)
        {
            if (!LooksLikeEnemy(Asset))
                continue;
            const auto* Blueprint = Cast<UBlueprint>(Asset.GetAsset());
            if (!Blueprint || !Blueprint->GeneratedClass)
                continue;
            TArray<UActorComponent*> Templates;
            ComponentTemplates(Blueprint, Templates);
            for (const UActorComponent* Component : Templates)
            {
                if (!Component->GetClass()->GetName().StartsWith(TEXT("BPC_Boss_Behavior")))
                    continue;
                const auto* Table = CastField<FObjectPropertyBase>(FindByPrefix(Component->GetClass(), TEXT("PhasesTable")));
                const auto* Power = CastField<FNumericProperty>(FindByPrefix(Component->GetClass(), TEXT("AttackPower")));
                const auto* Used = Table ? Cast<UDataTable>(Table->GetObjectPropertyValue_InContainer(Component)) : nullptr;
                if (Used && Power)
                    Users.FindOrAdd(Used).Add(
                        {Asset.AssetName.ToString(),
                         Power->GetFloatingPointPropertyValue(Power->ContainerPtrToValuePtr<void>(Component))});
            }
        }
    }
    Out += TEXT("「实际伤害」一列按**用这张表的那个敌人自己的** `AttackPower` 乘出来；几个敌人共用一张表就各列一个。\n\n");
    Out += TEXT("`Modifier` 是一个 FVector，**含义由 ability 类决定**");
    Out += TEXT("（对 `BP_Ability_Area` 这种范围技，X 就是半径）。改完开 hitbox 叠加层看红圈验证。\n");

    FARFilter Filter;
    Filter.ClassPaths.Add(UDataTable::StaticClass()->GetClassPathName());
    Filter.PackagePaths.Add(TEXT("/Game"));
    Filter.bRecursivePaths = true;
    TArray<FAssetData> Assets;
    Registry().GetAssets(Filter, Assets);
    Assets.Sort([](const FAssetData& A, const FAssetData& B) { return A.AssetName.LexicalLess(B.AssetName); });

    int32 Tables = 0;
    for (const FAssetData& Asset : Assets)
    {
        if (IsReferenceContent(Asset.PackageName.ToString()))
            continue; // The toolkit's own DT_SamplePhases is reference material.
        auto* Table = Cast<UDataTable>(Asset.GetAsset());
        const UScriptStruct* Row = Table ? Table->GetRowStruct() : nullptr;
        if (!Row || !Row->GetName().Contains(TEXT("BossPhaseDesign")))
            continue;
        ++Tables;
        Out += FString::Printf(TEXT("\n### %s\n\n`%s`\n"), *Asset.AssetName.ToString(),
                               *Asset.PackageName.ToString());
        for (const TPair<FName, uint8*>& Each : Table->GetRowMap())
        {
            const uint8* RowData = Each.Value;
            Out += FString::Printf(TEXT("\n**相位 `%s`** —— %s\n"), *Each.Key.ToString(),
                                   *ByPrefix(Row, RowData, TEXT("PhaseName_")));
            const auto* List = CastField<FArrayProperty>(FindByPrefix(Row, TEXT("Abilities_")));
            if (!List)
            {
                Out += TEXT("\n（这张表的 `Abilities` 字段改名了，读不到。）\n");
                continue;
            }
            FScriptArrayHelper Items(List, List->ContainerPtrToValuePtr<void>(RowData));
            const auto* Ability = CastField<FStructProperty>(List->Inner);
            if (!Ability || Items.Num() == 0)
            {
                Out += TEXT("\n（这个相位没有技能。）\n");
                continue;
            }
            Out += TEXT("\n| 招式 | ability 类 | 伤害乘数 | **实际伤害** | 射程 Min/Max | `Modifier` | 持续 ")
                   TEXT("| 冷却 | 起手延迟 |\n");
            Out += TEXT("|---|---|---|---|---|---|---|---|---|\n");
            for (int32 Index = 0; Index < Items.Num(); ++Index)
            {
                const uint8* One = Items.GetRawPtr(Index);
                const UStruct* Fields = Ability->Struct;
                const FString Multiplier = ByPrefix2(Fields, One, TEXT("Damage_"), TEXT("DamageMultiplier_"));
                FString Resolved;
                for (const TPair<FString, double>& User : Users.FindRef(Table))
                {
                    const double Hit = User.Value * FCString::Atod(*Multiplier);
                    Resolved += FString::Printf(TEXT("%s%s"), Resolved.IsEmpty() ? TEXT("") : TEXT("<br>"),
                                                Hit > 0. ? *FString::Printf(TEXT("**%.4g**（`%s`）"), Hit, *User.Key)
                                                         : TEXT("不造成伤害"));
                }
                if (Resolved.IsEmpty())
                    Resolved = TEXT("—（没有敌人用这张表）");
                Out += FString::Printf(
                    TEXT("| **%s** | `%s` | `%s` | %s | %s / %s | `%s` | %s | %s | %s |\n"),
                    *ByPrefix(Fields, One, TEXT("AbilityName_")), *ByPrefix(Fields, One, TEXT("AbilityClass_")),
                    *Multiplier, *Resolved,
                    *ByPrefix2(Fields, One, TEXT("Targeting_"), TEXT("MinDistance_")),
                    *ByPrefix2(Fields, One, TEXT("Targeting_"), TEXT("MaxDistance_")),
                    *ByPrefix(Fields, One, TEXT("Modifier_")), *ByPrefix(Fields, One, TEXT("Duration_")),
                    *ByPrefix(Fields, One, TEXT("Cooldown_")),
                    *ByPrefix2(Fields, One, TEXT("Visuals_"), TEXT("EffectDelay_")));
            }
            Out += TEXT("\n每招的伤害类型 / 受击类型 / 击飞力 / CC 以及 DoT（`Damage.Duration` 与 ");
            Out += TEXT("`Damage.PerTickMultiplier`）也在同一行里，上面的表没全列 —— ");
            Out += TEXT("在编辑器里展开那一行看。\n");
        }
    }
    if (Tables == 0)
        Out += TEXT("\n（没找到行结构为 `F_BossPhaseDesign` 的 DataTable。）\n");
}

void AbilitySection(FString& Out)
{
    Out += TEXT("\n---\n\n## 7. Boss AI Toolkit 的技能蓝图\n\n");
    Out += TEXT("上面那张表里 `ability 类` 一列指向的就是这些。");
    Out += TEXT("每施放一次 spawn 一个技能 actor、结束就销毁，所以 **actor 寿命 == 这一招**。");
    Out += TEXT("屏幕外预警就是靠这一点挂在 `BP_BossAbility_Base` 上的，26 个子类自动覆盖。\n\n");
    FARFilter Filter;
    Filter.ClassPaths.Add(UBlueprint::StaticClass()->GetClassPathName());
    Filter.PackagePaths.Add(TEXT("/Game/AI/BossAIToolkit/Blueprints/Abilities"));
    Filter.bRecursivePaths = true;
    TArray<FAssetData> Assets;
    Registry().GetAssets(Filter, Assets);
    Assets.Sort([](const FAssetData& A, const FAssetData& B) { return A.AssetName.LexicalLess(B.AssetName); });
    Out += FString::Printf(TEXT("共 **%d** 个：\n\n"), Assets.Num());
    for (const FAssetData& Asset : Assets)
        Out += FString::Printf(TEXT("- `%s`\n"), *Asset.AssetName.ToString());
}

} // namespace VTGCombatRegistry

UVTGCombatRegistryCommandlet::UVTGCombatRegistryCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UVTGCombatRegistryCommandlet::Main(const FString& Params)
{
    using namespace VTGCombatRegistry;
    Registry().SearchAllAssets(true);

    FString Out;
    Preamble(Out);
    PlayerSection(Out);
    DirectorSection(Out);
    EnemySection(Out);
    DamageSection(Out);
    MontageSection(Out);
    PhaseTableSection(Out);
    AbilitySection(Out);

    if (Params.Contains(TEXT("-Print")))
    {
        UE_LOG(LogTemp, Display, TEXT("REGISTRY\n%s"), *Out);
        return 0;
    }
    const FString Path = FPaths::ProjectDir() / OutputPath;
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
    // No BOM: the repo's other docs have none, and a BOM shows up as a diff on the first line.
    if (!FFileHelper::SaveStringToFile(Out, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
    {
        UE_LOG(LogTemp, Error, TEXT("REGISTRY could not write %s"), *Path);
        return 1;
    }
    UE_LOG(LogTemp, Display, TEXT("REGISTRY wrote %s (%d characters)"), *Path, Out.Len());
    return 0;
}
