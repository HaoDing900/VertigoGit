#include "VTGAbyssLeechCommandlet.h"

#include "AnimGraphNode_Root.h"
#include "AnimGraphNode_SequencePlayer.h"
#include "AnimGraphNode_Slot.h"
#include "Animation/AnimBlueprint.h"
#include "Animation/AnimMontage.h"
#include "AssetToolsModule.h"
#include "Audio/VTGEnemyAudioComponent.h"
#include "BehaviorTree/BehaviorTree.h"
#include "Combat/VTGCombatPresentation.h"
#include "Combat/VTGSewerBossPresentation.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "EdGraph/EdGraph.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/InheritableComponentHandler.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/SkeletalMesh.h"
#include "Factories/AnimBlueprintFactory.h"
#include "GameFramework/Character.h"
#include "IAssetTools.h"
#include "UI/VTGEnemyHealthBarComponent.h"
#include "UI/VTGEnemyIdentityComponent.h"
#include "Components/SphereComponent.h"
#include "NiagaraSystem.h"
#include "VTGManualLocalization.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Combat/VTGComboTree.h"
#include "Combat/VTGPosture.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ProgressBar.h"
#include "Engine/Blueprint.h"
#include "Engine/DataTable.h"
#include "HAL/FileManager.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/CompilerResultsLog.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Blueprint/WidgetTree.h"
#include "UObject/SavePackage.h"
#include "WidgetBlueprint.h"

namespace VTGAbyssLeech
{
const FString Root = TEXT("/Game/Characters/Monster/AbyssLeech/");
const TCHAR* HealthBarPath = TEXT("/Game/Widget/EnemyHealthBar/WBP_EnemyHealthBar");
const TCHAR* EnemyTypesPath = TEXT("/Game/Characters/DT_EnemyTypes");
const TCHAR* DamageNotifyPath = TEXT("/Game/AI/BossAIToolkit/Blueprints/Notifies/Notify_Damage.Notify_Damage_C");
const FName LeechRow(TEXT("AbyssLeech"));
const FName BehaviorVariable(TEXT("Boss Behavior"));
// A soft object path needs the object name after the dot, or it silently resolves to nothing.
/** The stun: both breaks play it. */
const FString StunMontagePath = Root + TEXT("Montages/AM_AbyssLeech_YieldNRecover.AM_AbyssLeech_YieldNRecover");
/** The idle placeholder an earlier pass put on the row, replaced wherever it is still found. */
const FString OldArmorBreakMontagePath = Root + TEXT("Montages/AM_AbyssLeech_ArmorBreak.AM_AbyssLeech_ArmorBreak");
/** Placeholder break lengths an earlier pass wrote; replaced by the stun's own length where still found. */
constexpr float OldBreakSeconds = 2.2f;
constexpr float OldArmorBreakSeconds = 2.5f;

/** The two weapons, and what each is worth against a crust: the whole of "the hammer is the stance weapon". */
struct FWeaponArmor
{
    const TCHAR* Path;
    float PostureScale, DamageScale;
};
const FWeaponArmor Weapons[] = {
    // Fists on a calcified shell do almost nothing - the user's call: not "slower", near enough to useless.
    {TEXT("/Game/Characters/Sa/Anm/Combat/DA_ComboTree_Unarmed"), .05f, .05f},
    // The hammer is what a shell is for.
    {TEXT("/Game/Characters/Sa/Anm/Sa_Hammer/DA_ComboTree_Hammer"), 2.5f, .5f},
};

/**
 * Placeholder posture per attack TYPE (not per move - a move's posture comes from its type), so the
 * hammer out-staggers fists on bare flesh as well as on a shell. Fists were nearly twice as fast at
 * posture as the hammer, which is the teaching loop backwards.
 *
 * What this does NOT fix: the hammer's damage per second, which is still a shade above the fists'
 * (47.97 vs 43.46). "Lower DPS, higher damage per hit, easy to punish" is animation timing, and the
 * timings are the user's - see Docs/Combat/AbyssLeech.zh-CN.md.
 */
const TMap<FName, float> TypePosture = {{TEXT("HammerLight"), 35.f}, {TEXT("HammerHeavy"), 80.f}};

/**
 * Each montage to build: the animation it comes from, the share of its length the hit window covers,
 * and a play rate.
 *
 * The rate is a placeholder and it is the one number here that is certainly wrong. The source
 * animations run 7.24s (swing), 4.76s (shrink-shoot), 5.16s (detect) and 7.96s (idle) - a seven-second
 * swing cannot be fought, so each is scaled to something testable: roughly a 1.6s attack, a 2s notice,
 * and a shatter about as long as the row's ArmorBreakSeconds. One field per montage (RateScale) to put
 * back, or trim the animations and set it to 1. Where the hit window sits inside the montage is the
 * user's to drag; these are only defaults so there is a window at all.
 */
struct FMontagePlan
{
    const TCHAR* Animation; // under Animation/
    const TCHAR* Montage;
    float WindowStart, WindowEnd; // shares of the play length; both 0 = no hit window (not an attack)
    /**
     * The rate a new montage is made with, and the placeholder rate an earlier pass gave it. Once a
     * montage exists its rate is the user's: it is only changed when it still holds that old
     * placeholder, so a rate tuned by hand is never overwritten. (The placeholders were 2.5-4.5x on
     * 25 fps animations, which is what made the attacks twitch.)
     */
    float Rate;
    float OldRate;
    /** Death: the seconds at which the body goes limp, and the bone it goes limp from. 0 = none. */
    float RagdollAt = 0.f;
    const TCHAR* RagdollFrom = nullptr;
};
const FMontagePlan Montages[] = {
    {TEXT("ANM_AbyssLeech_AttackSwing"), TEXT("AM_AbyssLeech_AttackSwing"), .45f, .65f, 1.f, 4.5f},
    {TEXT("ANM_AbyssLeech_Attack_ShrinkShoot"), TEXT("AM_AbyssLeech_ShrinkShoot"), .5f, .7f, 1.f, 3.f},
    {TEXT("ANM_AbyssLeech_Detect"), TEXT("AM_AbyssLeech_Detect"), 0.f, 0.f, 1.f, 2.5f},
    // The idle placeholder for the shatter. No longer used - the row points at YieldNRecover - and kept
    // only so nothing that still names it breaks; delete it once nothing does.
    {TEXT("ANM_AbyssLeech_idle"), TEXT("AM_AbyssLeech_ArmorBreak"), 0.f, 0.f, 1.f, 3.2f},
    // Hit reactions, one per side: 0.2s the blow lands, 0.5s it starts to recover.
    {TEXT("Hit/ANM_AbyssLeech_Hit_Fwd"), TEXT("AM_AbyssLeech_Hit_Fwd"), 0.f, 0.f, 1.f, 1.f},
    {TEXT("Hit/ANM_AbyssLeech_Hit_Bwd"), TEXT("AM_AbyssLeech_Hit_Bwd"), 0.f, 0.f, 1.f, 1.f},
    {TEXT("Hit/ANM_AbyssLeech_Hit_L"), TEXT("AM_AbyssLeech_Hit_L"), 0.f, 0.f, 1.f, 1.f},
    {TEXT("Hit/ANM_AbyssLeech_Hit_R"), TEXT("AM_AbyssLeech_Hit_R"), 0.f, 0.f, 1.f, 1.f},
    // Yield and recover: the stun, for both breaks - the shell coming off and the posture bar emptying.
    // It sags until 4.17s, then gets back up.
    {TEXT("Hit/ANM_AbyssLeech_YieldNRecover"), TEXT("AM_AbyssLeech_YieldNRecover"), 0.f, 0.f, 1.f, 1.f},
    // And death is the same sag, cut at 1.8s where everything from the body up goes limp.
    {TEXT("Hit/ANM_AbyssLeech_YieldNRecover"), TEXT("AM_AbyssLeech_Death"), 0.f, 0.f, 1.f, 1.f, 1.8f, TEXT("Body")},
};

template <class T> T* Load(const FString& Path)
{
    return LoadObject<T>(nullptr, *Path);
}

/** A Blueprint's generated class, by its _C path: what an ability or a parent is named by. */
UClass* ClassOf(const TCHAR* Path)
{
    return LoadObject<UClass>(nullptr, Path);
}

void Backup(UObject* Object)
{
    if (!Object)
        return;
    const FString File = FPackageName::LongPackageNameToFilename(Object->GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension());
    const FString To = FPaths::ProjectDir() / TEXT("Scripts/AbyssLeech/Backup") / (Object->GetName() + TEXT(".uasset"));
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(To), true);
    if (IFileManager::Get().FileExists(*File) && !IFileManager::Get().FileExists(*To))
        IFileManager::Get().Copy(*To, *File);
}

bool Save(UObject* Object)
{
    UPackage* Package = Object->GetOutermost();
    Package->FullyLoad();
    ResetLoaders(Package);
    Package->MarkPackageDirty();
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    Args.SaveFlags = SAVE_NoError;
    const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
    if (UPackage::SavePackage(Package, nullptr, *File, Args))
        return true;
    UE_LOG(LogTemp, Error, TEXT("LEECH could not save %s"), *File);
    return false;
}

bool Compile(UBlueprint* Blueprint)
{
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FCompilerResultsLog Log;
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipSave, &Log);
    if (Log.NumErrors == 0)
        return true;
    UE_LOG(LogTemp, Error, TEXT("LEECH %s failed to compile (%d errors)"), *Blueprint->GetName(), Log.NumErrors);
    return false;
}

// ---- inspect ------------------------------------------------------------------------------------

/**
 * Every settable property of a struct or class, with its type: what the Blueprint pass may write.
 * Nested structs are walked too, because the toolkit keeps an attack's whole definition in a struct
 * inside a struct inside a row, and the names are what the Apply pass has to be written against.
 */
void Fields(const UStruct* Struct, const FString& What, int32 Depth = 0)
{
    if (!Struct)
    {
        UE_LOG(LogTemp, Warning, TEXT("LEECH inspect: %s is missing"), *What);
        return;
    }
    const FString Indent = FString::ChrN(Depth * 2, ' ');
    UE_LOG(LogTemp, Display, TEXT("LEECH inspect: %s%s (%s)"), *Indent, *What, *Struct->GetName());
    for (TFieldIterator<FProperty> It(Struct); It; ++It)
    {
        UE_LOG(LogTemp, Display, TEXT("LEECH   %s  %s : %s"), *Indent, *It->GetName(), *It->GetCPPType());
        if (Depth >= 2)
        {
            continue;
        }
        const FProperty* Inner = *It;
        if (const auto* Array = CastField<FArrayProperty>(Inner))
        {
            Inner = Array->Inner;
        }
        if (const auto* AsStruct = CastField<FStructProperty>(Inner))
        {
            Fields(AsStruct->Struct, It->GetName(), Depth + 1);
        }
    }
}

UActorComponent* Effective(const UBlueprint* Blueprint, const FName Variable);

/**
 * What the leech's own Blueprints actually ship. Worth its own block because the details panel's values
 * are not where a child Blueprint keeps them: an inherited component's overridden defaults live in the
 * leaf's component handler, so reading the component you can see in the parent tells you nothing.
 */
void InspectLeeches()
{
    for (const TCHAR* Name : {TEXT("ABP_AbyssLeech"), TEXT("DT_Enm_AbyssLeech_Phases"), TEXT("BP_Enm_AbyssLeech"),
                              TEXT("BP_Enm_AbyssLeech_Crust")})
        UE_LOG(LogTemp, Display, TEXT("LEECH inspect: %s %s"), Name, Load<UObject>(Root + Name) ? TEXT("ok") : TEXT("not built yet"));
    if (const auto* Table = Load<UDataTable>(Root + TEXT("DT_Enm_AbyssLeech_Phases")))
        UE_LOG(LogTemp, Display, TEXT("LEECH inspect: DT_Enm_AbyssLeech_Phases =\n%s"), *Table->GetTableAsJSON());
    for (const TCHAR* Which : {TEXT("BP_Enm_AbyssLeech"), TEXT("BP_Enm_AbyssLeech_Crust")})
    {
        const auto* Blueprint = Load<UBlueprint>(Root + Which);
        if (!Blueprint)
            continue;
        for (const FName Variable : {BehaviorVariable, FName(TEXT("Posture")), FName(TEXT("Anchor"))})
        {
            const UActorComponent* Component = Effective(Blueprint, Variable);
            if (!Component)
            {
                UE_LOG(LogTemp, Warning, TEXT("LEECH inspect: %s has no %s"), Which, *Variable.ToString());
                continue;
            }
            FString Values;
            for (TFieldIterator<FProperty> It(Component->GetClass()); It; ++It)
            {
                if (!It->HasAnyPropertyFlags(CPF_Edit) || It->HasAnyPropertyFlags(CPF_Transient))
                    continue;
                FString Text;
                It->ExportTextItem_InContainer(Text, Component, nullptr, nullptr, PPF_None);
                if (Text.Len() > 90)
                    Text = Text.Left(90) + TEXT("...");
                Values += FString::Printf(TEXT("\n  %s = %s"), *It->GetName(), *Text);
            }
            UE_LOG(LogTemp, Display, TEXT("LEECH inspect: %s / %s (%s)%s"), Which, *Variable.ToString(),
                   *Component->GetName(), *Values);
        }
    }
}

void Inspect()
{
    // The leech's own assets, and its bones - the hit regions are named after them.
    for (const TCHAR* Name : {TEXT("AbyssLeech"), TEXT("AbyssLeech_Acontia"), TEXT("AbyssLeech_Crust"), TEXT("AbyssLeech_Skeleton")})
        UE_LOG(LogTemp, Display, TEXT("LEECH inspect: %s%s %s"), *Root, Name, Load<UObject>(Root + Name) ? TEXT("ok") : TEXT("MISSING"));
    if (const auto* Skeleton = Load<USkeleton>(Root + TEXT("AbyssLeech_Skeleton")))
    {
        FString Bones;
        for (const FMeshBoneInfo& Bone : Skeleton->GetReferenceSkeleton().GetRefBoneInfo())
            Bones += Bone.Name.ToString() + TEXT(" ");
        UE_LOG(LogTemp, Display, TEXT("LEECH inspect: bones %s"), *Bones);
    }
    for (const FMontagePlan& Plan : Montages)
    {
        const auto* Animation = Load<UAnimSequence>(Root + TEXT("Animation/") + Plan.Animation);
        UE_LOG(LogTemp, Display, TEXT("LEECH inspect: %s %s"), Plan.Animation,
               Animation ? *FString::Printf(TEXT("%.3fs"), Animation->GetPlayLength()) : TEXT("MISSING"));
        // What the montage actually ended up with: rate, length, and every notify window on it. This is
        // the one thing worth reading after an -Apply, because a hit window is what makes an attack an attack.
        const auto* Montage = Load<UAnimMontage>(Root + TEXT("Montages/") + Plan.Montage);
        if (!Montage)
        {
            UE_LOG(LogTemp, Display, TEXT("LEECH inspect:   %s not built yet"), Plan.Montage);
            continue;
        }
        FString Windows;
        for (const FAnimNotifyEvent& Event : Montage->Notifies)
            Windows += FString::Printf(TEXT("[%s %.3f +%.3f] "),
                                       Event.NotifyStateClass ? *Event.NotifyStateClass->GetClass()->GetName() : TEXT("instant"),
                                       Event.GetTriggerTime(), Event.GetDuration());
        UE_LOG(LogTemp, Display, TEXT("LEECH inspect:   %s rate %.2g, %.3fs, notifies: %s"), Plan.Montage, Montage->RateScale,
               Montage->GetPlayLength(), Windows.IsEmpty() ? TEXT("none") : *Windows);
    }

    // The toolkit's own names. Everything the leech's Blueprint has to fill in lives in one of these.
    const auto* Phases = Load<UDataTable>(TEXT("/Game/Characters/Monster/SeaMonsterBoss/DT_SeaMonster_Phases"));
    Fields(Phases ? Phases->RowStruct : nullptr, TEXT("phases table row struct"));
    // And one filled-in row of it. A working stationary boss is a better specification of what a phase
    // has to say than any field list: the Apply pass writes the leech's row in the shape of this one.
    if (Phases)
    {
        UE_LOG(LogTemp, Display, TEXT("LEECH inspect: DT_SeaMonster_Phases =\n%s"), *Phases->GetTableAsJSON());
    }
    if (const auto* Behavior = Load<UBlueprint>(TEXT("/Game/AI/BossAIToolkit/Blueprints/BPC_Boss_Behavior")))
        Fields(Behavior->GeneratedClass, TEXT("BPC_Boss_Behavior"));
    for (const TCHAR* Ability : {TEXT("BP_BossAbility_Base"), TEXT("Damage/BP_Ability_Hitbox"), TEXT("Damage/BP_Ability_Area")})
        if (const auto* Blueprint = Load<UBlueprint>(FString(TEXT("/Game/AI/BossAIToolkit/Blueprints/Abilities/")) + Ability))
            Fields(Blueprint->GeneratedClass, Ability);

    // And ours, so the row the Apply pass writes can be checked against what the component reads.
    Fields(FVTGEnemyTypeRow::StaticStruct(), TEXT("DT_EnemyTypes row"));
    if (const auto* Table = Load<UDataTable>(EnemyTypesPath))
    {
        FString Rows;
        for (const FName& Name : Table->GetRowNames())
            Rows += Name.ToString() + TEXT(" ");
        UE_LOG(LogTemp, Display, TEXT("LEECH inspect: DT_EnemyTypes rows %s"), *Rows);
    }
    InspectLeeches();
}

// ---- apply --------------------------------------------------------------------------------------

/**
 * The armour bar, in the same rect as the posture bar: only ever one of the two is up, so the shell
 * coming off reads as the bar changing colour rather than as a second bar appearing.
 */
bool ArmorBar(int32& Changed)
{
    auto* Widget = Load<UWidgetBlueprint>(HealthBarPath);
    if (!Widget)
    {
        UE_LOG(LogTemp, Error, TEXT("LEECH %s is missing"), HealthBarPath);
        return false;
    }
    if (Widget->WidgetTree->FindWidget(UVTGPostureComponent::ArmorBarWidgetName))
        return true;
    auto* Posture = Cast<UProgressBar>(Widget->WidgetTree->FindWidget(UVTGPostureComponent::BarWidgetName));
    auto* Slot = Posture ? Cast<UCanvasPanelSlot>(Posture->Slot) : nullptr;
    auto* Canvas = Slot ? Cast<UCanvasPanel>(Slot->Parent) : nullptr;
    if (!Canvas)
    {
        UE_LOG(LogTemp, Error, TEXT("LEECH %s: no %s on a canvas - run -run=VTGPosture -Apply first"), HealthBarPath,
               *UVTGPostureComponent::BarWidgetName.ToString());
        return false;
    }
    Backup(Widget);
    Widget->Modify();
    auto* Bar = Widget->WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), UVTGPostureComponent::ArmorBarWidgetName);
    Bar->SetWidgetStyle(Posture->GetWidgetStyle());
    // Blue, and a touch more solid than the posture bar: a shell is a harder thing than composure.
    Bar->SetFillColorAndOpacity(FLinearColor(.35f, .68f, 1.f, .85f));
    Bar->SetPercent(1.f);
    Bar->SetVisibility(ESlateVisibility::Collapsed);
    Cast<UCanvasPanelSlot>(Canvas->AddChildToCanvas(Bar))->SetLayout(Slot->GetLayout());
    if (!Compile(Widget) || !Save(Widget))
        return false;
    ++Changed;
    UE_LOG(LogTemp, Display, TEXT("LEECH %s: added %s over the posture bar"), HealthBarPath,
           *UVTGPostureComponent::ArmorBarWidgetName.ToString());
    return true;
}

/**
 * One row for both forms. Which individuals wear a shell is the Blueprint's bStartArmored, so there is
 * one place to retune the creature rather than two that drift apart.
 */
/** How long a montage really plays, at its own rate. 0 when it does not exist. */
float PlaySeconds(const FString& Path)
{
    auto* Montage = Load<UAnimMontage>(Path);
    // A montage made earlier in this same run does not report its length until it has been loaded from
    // disk; its sections still know it.
    const float Length = Montage ? FMath::Max(Montage->GetPlayLength(), Montage->CalculateSequenceLength()) : 0.f;
    return Montage ? Length / FMath::Max(KINDA_SMALL_NUMBER, Montage->RateScale) : 0.f;
}

bool EnemyRow(int32& Changed)
{
    auto* Table = Load<UDataTable>(EnemyTypesPath);
    if (!Table || Table->RowStruct != FVTGEnemyTypeRow::StaticStruct())
    {
        UE_LOG(LogTemp, Error, TEXT("LEECH %s is missing or has the wrong row struct"), EnemyTypesPath);
        return false;
    }
    // A break lasts exactly as long as the stun animation: shorter and its AI starts again while it is still
    // sagging (and the next attack cuts the get-up short), longer and it stands there after getting up.
    const float Stun = PlaySeconds(StunMontagePath);
    const TSoftObjectPtr<UAnimMontage> StunMontage{FSoftObjectPath(StunMontagePath)};
    if (auto* Have = const_cast<FVTGEnemyTypeRow*>(Table->FindRow<FVTGEnemyTypeRow>(LeechRow, TEXT("Leech"), false)))
    {
        // The row is the user's to tune from here on. -Apply only fills what is empty and replaces values
        // that are still exactly an earlier pass's placeholder - anything changed by hand is left alone.
        TArray<FString> Did;
        const bool bHaveStun = Stun > 0.f;
        if (bHaveStun && (Have->ArmorBreakMontage.IsNull() || Have->ArmorBreakMontage.ToSoftObjectPath() == FSoftObjectPath(OldArmorBreakMontagePath)))
            Did.Add(TEXT("ArmorBreakMontage")), Have->ArmorBreakMontage = StunMontage;
        if (bHaveStun && Have->BreakMontage.IsNull())
            Did.Add(TEXT("BreakMontage")), Have->BreakMontage = StunMontage;
        if (bHaveStun && FMath::IsNearlyEqual(Have->BreakSeconds, OldBreakSeconds))
            Did.Add(TEXT("BreakSeconds")), Have->BreakSeconds = Stun;
        if (bHaveStun && FMath::IsNearlyEqual(Have->ArmorBreakSeconds, OldArmorBreakSeconds))
            Did.Add(TEXT("ArmorBreakSeconds")), Have->ArmorBreakSeconds = Stun;
        if (Did.IsEmpty())
            return true;
        Backup(Table);
        Table->Modify();
        Table->PostEditChange();
        if (!Save(Table))
            return false;
        ++Changed;
        UE_LOG(LogTemp, Display, TEXT("LEECH %s: row %s - %s (stun %.2fs)"), EnemyTypesPath, *LeechRow.ToString(),
               *FString::Join(Did, TEXT(", ")), Stun);
        return true;
    }
    Backup(Table);
    Table->Modify();
    FVTGEnemyTypeRow Row;
    // Flesh: a short bar, so the bare leech teaches "press it, it breaks, hit it" in one go.
    Row.MaxPosture = 55.f;
    Row.RegenDelay = 1.2f;
    Row.RegenPerSecond = 35.f;
    Row.Break = EVTGPostureBreak::FreeHits;
    Row.BreakSeconds = Stun > 0.f ? Stun : OldBreakSeconds;
    Row.BreakMontage = StunMontage;
    Row.bShowPostureBar = true;
    // It is not a person: it does not guard, does not counter, and its swing can be interrupted. The
    // whole of its defence is the shell.
    Row.GuardAfterHits = 0;
    Row.bAttackArmor = false;
    Row.PoiseAfterReactions = 0;
    // Shell: long, and it never comes back. Hammer-vs-fists is the weapon scales, not this number; this
    // one is only how long the shell phase lasts. At the hammer's rate x its ArmorPostureScale that is
    // about four seconds, which is long enough to be a phase and short enough not to be a chore.
    Row.MaxArmor = 420.f;
    Row.ArmorBreakSeconds = Stun > 0.f ? Stun : OldArmorBreakSeconds;
    Row.bArmorBlocksHitReact = true;
    Row.bShowArmorBar = true;
    Row.ArmorBreakMontage = StunMontage;
    Table->AddRow(LeechRow, Row);
    Table->PostEditChange();
    if (!Save(Table))
        return false;
    ++Changed;
    UE_LOG(LogTemp, Display, TEXT("LEECH %s: added row %s (posture %.0f, armour %.0f)"), EnemyTypesPath, *LeechRow.ToString(), Row.MaxPosture,
           Row.MaxArmor);
    return true;
}

/** Each weapon's two numbers against a crust, and the hammer's posture per move. */
bool WeaponScales(int32& Changed)
{
    bool bOk = true;
    for (const FWeaponArmor& Weapon : Weapons)
    {
        auto* Tree = Load<UVTGComboTree>(Weapon.Path);
        if (!Tree)
        {
            UE_LOG(LogTemp, Error, TEXT("LEECH %s is missing"), Weapon.Path);
            bOk = false;
            continue;
        }
        bool bDirty = false;
        if (!FMath::IsNearlyEqual(Tree->ArmorPostureScale, Weapon.PostureScale) ||
            !FMath::IsNearlyEqual(Tree->ArmorDamageScale, Weapon.DamageScale))
        {
            Backup(Tree);
            Tree->Modify();
            Tree->ArmorPostureScale = Weapon.PostureScale;
            Tree->ArmorDamageScale = Weapon.DamageScale;
            bDirty = true;
        }
        // The hammer's posture per move, so it out-staggers fists on bare flesh as well as on a shell.
        // Only the hammer moves: R01 and R02 are her right hand and belong to both trees.
        for (FVTGAttackType& Type : Tree->AttackTypes)
            if (const float* Want = TypePosture.Find(Type.Name); Want && !FMath::IsNearlyEqual(Type.Posture, *Want))
            {
                Backup(Tree);
                Tree->Modify();
                UE_LOG(LogTemp, Display, TEXT("LEECH %s: %s posture %.0f -> %.0f"), *Tree->GetName(), *Type.Name.ToString(), Type.Posture,
                       *Want);
                Type.Posture = *Want;
                bDirty = true;
            }
        if (!bDirty)
            continue;
        Tree->PostEditChange();
        if (!Save(Tree))
        {
            bOk = false;
            continue;
        }
        ++Changed;
        UE_LOG(LogTemp, Display, TEXT("LEECH %s: against a shell posture x%.2g, %.0f%% damage through"), *Tree->GetName(),
               Weapon.PostureScale, Weapon.DamageScale * 100.f);
    }
    return bOk;
}

/**
 * The leech's montages, each with the toolkit's own Notify_Damage over its active frames.
 *
 * That notify state is what BOTH the toolkit's damage trace and our posture system read: the toolkit
 * opens the hitbox on it, and UVTGPostureComponent::HitWindowStart finds the attack's first blow by it.
 * So dragging its two edges in the montage editor is the whole of tuning anticipation, active and recovery.
 */
bool BuildMontages(int32& Changed)
{
    UClass* Notify = LoadClass<UAnimNotifyState>(nullptr, DamageNotifyPath);
    if (!Notify)
    {
        UE_LOG(LogTemp, Error, TEXT("LEECH %s is missing"), DamageNotifyPath);
        return false;
    }
    bool bOk = true;
    for (const FMontagePlan& Plan : Montages)
    {
        auto* Animation = Load<UAnimSequence>(Root + TEXT("Animation/") + Plan.Animation);
        if (!Animation)
        {
            UE_LOG(LogTemp, Error, TEXT("LEECH animation %s is missing"), Plan.Animation);
            bOk = false;
            continue;
        }
        const FString Path = Root + TEXT("Montages/") + Plan.Montage;
        auto* Montage = Load<UAnimMontage>(Path);
        bool bNew = false;
        if (!Montage)
        {
            auto* Dynamic = UAnimMontage::CreateSlotAnimationAsDynamicMontage(Animation, TEXT("DefaultSlot"), .1f, .1f, 1.f, 1);
            if (!Dynamic)
            {
                UE_LOG(LogTemp, Error, TEXT("LEECH could not make a montage from %s"), Plan.Animation);
                bOk = false;
                continue;
            }
            Montage = DuplicateObject<UAnimMontage>(Dynamic, CreatePackage(*Path), *FString(Plan.Montage));
            Montage->SetFlags(RF_Public | RF_Standalone);
            FAssetRegistryModule::AssetCreated(Montage);
            bNew = true;
        }
        Backup(Montage);
        bool bDirty = bNew;
        if (bNew ? !FMath::IsNearlyEqual(Montage->RateScale, Plan.Rate) : FMath::IsNearlyEqual(Montage->RateScale, Plan.OldRate) &&
                                                                              !FMath::IsNearlyEqual(Plan.OldRate, Plan.Rate))
        {
            Montage->Modify();
            Montage->RateScale = Plan.Rate;
            bDirty = true;
        }
        // The animation's length, not the montage's: a montage built this way does not report its own
        // length until it has been through a full load, and a notify linked at 0 for 0 is a dead window.
        const float Length = Animation->GetPlayLength();
        // A window has to be inside the montage and have some length to it. One that starts at the end or
        // runs past it is what you get from linking a notify before the montage knows how long it is, and
        // it is not a hit window at all - drop it so a real one can go in.
        if (Montage->Notifies.RemoveAll([Notify, Length](const FAnimNotifyEvent& Event) {
                return Event.NotifyStateClass && Event.NotifyStateClass->IsA(Notify) &&
                       (Event.GetDuration() < .01f || Event.GetTriggerTime() + Event.GetDuration() > Length + KINDA_SMALL_NUMBER);
            }) > 0)
        {
            Montage->Modify();
            bDirty = true;
        }
        const bool bHasWindow = Montage->Notifies.ContainsByPredicate(
            [Notify](const FAnimNotifyEvent& Event) { return Event.NotifyStateClass && Event.NotifyStateClass->IsA(Notify); });
        if (Plan.WindowEnd > Plan.WindowStart && !bHasWindow)
        {
            Montage->Modify();
            // Notify times are montage seconds, which the play rate then scales along with the animation.
            FAnimNotifyEvent& Event = Montage->Notifies.AddDefaulted_GetRef();
            Event.NotifyStateClass = NewObject<UAnimNotifyState>(Montage, Notify);
            Event.NotifyName = FName(TEXT("Damage"));
            Event.Guid = FGuid::NewGuid();
            Event.Link(Montage, Plan.WindowStart * Length);
            Event.SetDuration((Plan.WindowEnd - Plan.WindowStart) * Length);
            Montage->SortNotifies();
            bDirty = true;
            UE_LOG(LogTemp, Display, TEXT("LEECH %s: hit window %.2f - %.2fs of %.2fs (%.2f - %.2fs at rate %.2g)"), Plan.Montage,
                   Plan.WindowStart * Length, Plan.WindowEnd * Length, Length, Plan.WindowStart * Length / Plan.Rate,
                   Plan.WindowEnd * Length / Plan.Rate, Plan.Rate);
        }
        // Death: the instant the body is handed to physics, from one bone down.
        if (Plan.RagdollAt > 0.f && !Montage->Notifies.ContainsByPredicate([](const FAnimNotifyEvent& Event) {
                return Event.Notify && Event.Notify->IsA<UVTGEggRagdollNotify>();
            }))
        {
            Montage->Modify();
            auto* Ragdoll = NewObject<UVTGEggRagdollNotify>(Montage);
            Ragdoll->FromBone = Plan.RagdollFrom ? FName(Plan.RagdollFrom) : NAME_None;
            FAnimNotifyEvent& Event = Montage->Notifies.AddDefaulted_GetRef();
            Event.Notify = Ragdoll;
            Event.NotifyName = FName(TEXT("Ragdoll"));
            Event.Guid = FGuid::NewGuid();
            Event.Link(Montage, FMath::Min(Plan.RagdollAt, Length));
            Montage->SortNotifies();
            bDirty = true;
        }
        if (!bDirty)
            continue;
        Montage->PostEditChange();
        if (!Save(Montage))
        {
            bOk = false;
            continue;
        }
        ++Changed;
        UE_LOG(LogTemp, Display, TEXT("LEECH %s %s: %.2fs animation, %.2fs played at rate %.2g"),
               bNew ? TEXT("made") : TEXT("fixed"), *Path, Length, Length / Plan.Rate, Plan.Rate);
    }
    return bOk;
}

// ---- apply: the leech's blueprints ---------------------------------------------------------------

const TCHAR* EggPath = TEXT("/Game/Characters/Monster/SeaMonsterBoss/BP_SeaMonster_Egg");
const TCHAR* EggPhasesPath = TEXT("/Game/Characters/Monster/SeaMonsterBoss/DT_SeaMonster_Phases");
const TCHAR* StationaryTreePath = TEXT("/Game/Characters/Monster/SeaMonsterBoss/BT_BossAI_Stationary");
const TCHAR* BossBasePath = TEXT("/Game/AI/BossAIToolkit/Blueprints/BP_Boss_Base");
const TCHAR* HitboxAbilityPath = TEXT("/Game/AI/BossAIToolkit/Blueprints/Abilities/Damage/BP_Ability_Hitbox.BP_Ability_Hitbox_C");
const TCHAR* AreaAbilityPath = TEXT("/Game/AI/BossAIToolkit/Blueprints/Abilities/Damage/BP_Ability_Area.BP_Ability_Area_C");
const FName LeechPhaseRow(TEXT("AbyssLeech_P1"));

/**
 * A user-defined struct's fields carry a mangled suffix (PhaseName_2_A64382AF...), so nothing can be
 * looked up by the name you see in the editor. Match on the authored part instead: that is the name the
 * user typed, and it is stable across everything but a rename.
 */
FProperty* Field(const UStruct* Struct, const TCHAR* Authored)
{
    if (!Struct)
    {
        return nullptr;
    }
    const FString Prefix = FString(Authored) + TEXT("_");
    for (TFieldIterator<FProperty> It(Struct); It; ++It)
    {
        const FString Name = It->GetName();
        if (Name == Authored || Name.StartsWith(Prefix))
        {
            return *It;
        }
    }
    return nullptr;
}

template <class PropertyType, class ValueType> bool SetField(const UStruct* Struct, void* Data, const TCHAR* Authored, const ValueType& Value)
{
    auto* Property = CastField<PropertyType>(Field(Struct, Authored));
    if (!Property)
    {
        UE_LOG(LogTemp, Warning, TEXT("LEECH apply: %s has no %s"), *Struct->GetName(), Authored);
        return false;
    }
    Property->SetPropertyValue_InContainer(Data, Value);
    return true;
}

/** A number, whichever width the field happens to be: user structs are double, C++ ones are float. */
bool SetNumber(const UStruct* Struct, void* Data, const TCHAR* Authored, double Value)
{
    FProperty* Property = Field(Struct, Authored);
    if (const auto* AsDouble = CastField<FDoubleProperty>(Property))
    {
        AsDouble->SetPropertyValue_InContainer(Data, Value);
        return true;
    }
    if (const auto* AsFloat = CastField<FFloatProperty>(Property))
    {
        AsFloat->SetPropertyValue_InContainer(Data, static_cast<float>(Value));
        return true;
    }
    UE_LOG(LogTemp, Warning, TEXT("LEECH apply: %s has no number %s"), *Struct->GetName(), Authored);
    return false;
}

bool SetAsset(const UStruct* Struct, void* Data, const TCHAR* Authored, UObject* Value)
{
    const auto* Property = CastField<FObjectPropertyBase>(Field(Struct, Authored));
    if (!Property)
    {
        UE_LOG(LogTemp, Warning, TEXT("LEECH apply: %s has no object %s"), *Struct->GetName(), Authored);
        return false;
    }
    Property->SetObjectPropertyValue(Property->ContainerPtrToValuePtr<void>(Data), Value);
    return true;
}

/** The address of a struct inside a struct, so the nested fields can be reached the same way. */
void* Nested(const UStruct* Struct, void* Data, const TCHAR* Authored, const UStruct*& OutStruct)
{
    const auto* Property = CastField<FStructProperty>(Field(Struct, Authored));
    OutStruct = Property ? Property->Struct : nullptr;
    return Property ? Property->ContainerPtrToValuePtr<void>(Data) : nullptr;
}

/** The SCS node that declares a component, wherever up the Blueprint chain it was added. */
USCS_Node* DeclaringNode(const UBlueprint* Blueprint, const FName Variable)
{
    for (const UClass* Class = Blueprint->GeneratedClass; Class; Class = Class->GetSuperClass())
    {
        if (const auto* Owner = Cast<UBlueprint>(Class->ClassGeneratedBy))
        {
            if (!Owner->SimpleConstructionScript)
            {
                continue;
            }
            for (USCS_Node* Node : Owner->SimpleConstructionScript->GetAllNodes())
            {
                if (Node && Node->GetVariableName() == Variable)
                {
                    return Node;
                }
            }
        }
    }
    return nullptr;
}

/**
 * The template a Blueprint actually ships for an inherited component: its own override if it has one,
 * else the nearest parent's. Reading the declaring node's template instead would give the toolkit's
 * untouched defaults - the trap written up in Balance's "the numbers in the Blueprint are the truth".
 */
UActorComponent* Effective(const UBlueprint* Blueprint, const FName Variable)
{
    USCS_Node* Node = DeclaringNode(Blueprint, Variable);
    if (!Node)
    {
        return nullptr;
    }
    const FComponentKey Key(Node);
    for (const UClass* Class = Blueprint->GeneratedClass; Class; Class = Class->GetSuperClass())
    {
        if (auto* Owner = Cast<UBlueprint>(Class->ClassGeneratedBy))
        {
            if (const auto* Handler = Owner->GetInheritableComponentHandler(false))
            {
                if (UActorComponent* Override = Handler->GetOverridenComponentTemplate(Key))
                {
                    return Override;
                }
            }
        }
    }
    return Node->ComponentTemplate;
}

/** This Blueprint's own copy of an inherited component's defaults, made if it has none yet. */
UActorComponent* Overridden(UBlueprint* Blueprint, const FName Variable)
{
    USCS_Node* Node = DeclaringNode(Blueprint, Variable);
    auto* Handler = Node ? Blueprint->GetInheritableComponentHandler(true) : nullptr;
    if (!Handler)
    {
        return nullptr;
    }
    const FComponentKey Key(Node);
    if (UActorComponent* Already = Handler->GetOverridenComponentTemplate(Key))
    {
        return Already;
    }
    return Handler->CreateOverridenComponentTemplate(Key);
}

/** Add a component to a Blueprint, attached to a scene component of its own if one is given. */
UActorComponent* AddComponent(UBlueprint* Blueprint, UClass* Class, const FName Name, USceneComponent* AttachTo = nullptr)
{
    if (USCS_Node* Existing = DeclaringNode(Blueprint, Name))
    {
        return Existing->ComponentTemplate;
    }
    USCS_Node* Node = Blueprint->SimpleConstructionScript->CreateNode(Class, Name);
    Blueprint->SimpleConstructionScript->AddNode(Node);
    if (AttachTo)
    {
        Node->SetParent(AttachTo);
    }
    return Node->ComponentTemplate;
}

/**
 * The leech's animation Blueprint: the idle pose through a DefaultSlot, which is the whole of it.
 * The slot is not decoration - without one in the graph a montage has nowhere to play, so the toolkit's
 * attacks would animate nothing. It derives from UVTGAnchoredBossAnimInstance so an upper-body aim can
 * be added later the way the sewer boss did it, without rebuilding the asset.
 */
UAnimBlueprint* BuildAnimBlueprint(int32& Changed)
{
    const FString Path = Root + TEXT("ABP_AbyssLeech");
    if (auto* Existing = Load<UAnimBlueprint>(Path))
    {
        return Existing;
    }
    auto* Skeleton = Load<USkeleton>(Root + TEXT("AbyssLeech_Skeleton"));
    auto* Idle = Load<UAnimSequence>(Root + TEXT("Animation/ANM_AbyssLeech_idle"));
    if (!Skeleton || !Idle)
    {
        UE_LOG(LogTemp, Error, TEXT("LEECH apply: no skeleton or idle animation, cannot build the animation Blueprint"));
        return nullptr;
    }

    auto* Factory = NewObject<UAnimBlueprintFactory>();
    Factory->TargetSkeleton = Skeleton;
    Factory->ParentClass = UVTGAnchoredBossAnimInstance::StaticClass();
    IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
    auto* Anim = Cast<UAnimBlueprint>(
        Tools.CreateAsset(TEXT("ABP_AbyssLeech"), Root.LeftChop(1), UAnimBlueprint::StaticClass(), Factory));
    if (!Anim)
    {
        UE_LOG(LogTemp, Error, TEXT("LEECH apply: could not create ABP_AbyssLeech"));
        return nullptr;
    }

    UEdGraph* Graph = nullptr;
    for (UEdGraph* Candidate : Anim->FunctionGraphs)
    {
        if (Candidate && Candidate->GetFName() == TEXT("AnimGraph"))
        {
            Graph = Candidate;
        }
    }
    UAnimGraphNode_Root* Output = nullptr;
    if (Graph)
    {
        for (UEdGraphNode* Node : Graph->Nodes)
        {
            if (auto* AsRoot = Cast<UAnimGraphNode_Root>(Node))
            {
                Output = AsRoot;
            }
        }
    }
    if (!Output)
    {
        UE_LOG(LogTemp, Error, TEXT("LEECH apply: ABP_AbyssLeech has no output pose node"));
        return nullptr;
    }

    UAnimGraphNode_SequencePlayer* Player = nullptr;
    {
        FGraphNodeCreator<UAnimGraphNode_SequencePlayer> Maker(*Graph);
        Player = Maker.CreateNode();
        Player->Node.SetSequence(Idle);
        Player->Node.SetLoopAnimation(true);
        Player->NodePosX = Output->NodePosX - 700;
        Player->NodePosY = Output->NodePosY;
        Maker.Finalize();
    }
    UAnimGraphNode_Slot* Slot = nullptr;
    {
        FGraphNodeCreator<UAnimGraphNode_Slot> Maker(*Graph);
        Slot = Maker.CreateNode();
        Slot->Node.SlotName = TEXT("DefaultSlot");
        Slot->NodePosX = Output->NodePosX - 330;
        Slot->NodePosY = Output->NodePosY;
        Maker.Finalize();
    }

    UEdGraphPin* FromIdle = Player->FindPin(TEXT("Pose"), EGPD_Output);
    UEdGraphPin* IntoSlot = Slot->FindPin(TEXT("Source"), EGPD_Input);
    UEdGraphPin* FromSlot = Slot->FindPin(TEXT("Pose"), EGPD_Output);
    UEdGraphPin* IntoOutput = Output->FindPin(TEXT("Result"), EGPD_Input);
    if (!FromIdle || !IntoSlot || !FromSlot || !IntoOutput)
    {
        UE_LOG(LogTemp, Error, TEXT("LEECH apply: animation graph pins not where expected (idle %d slot in %d slot out %d output %d)"),
               FromIdle != nullptr, IntoSlot != nullptr, FromSlot != nullptr, IntoOutput != nullptr);
        return nullptr;
    }
    FromIdle->MakeLinkTo(IntoSlot);
    FromSlot->MakeLinkTo(IntoOutput);

    Compile(Anim);
    Save(Anim);
    ++Changed;
    UE_LOG(LogTemp, Display, TEXT("LEECH apply: built ABP_AbyssLeech (idle -> DefaultSlot)"));
    return Anim;
}

/**
 * The phases table: one phase, two attacks. Every row is built by copying a working one off the sea
 * monster and patching what differs, because a phase has forty-odd fields and only six of them are the
 * leech's - the rest are what makes a stationary toolkit boss work at all, and guessing them is how you
 * get an enemy that stands there.
 */
UDataTable* BuildPhases(int32& Changed)
{
    const FString Path = Root + TEXT("DT_Enm_AbyssLeech_Phases");
    if (auto* Existing = Load<UDataTable>(Path))
    {
        return Existing;
    }
    const auto* Source = Load<UDataTable>(EggPhasesPath);
    if (!Source || !Source->RowStruct)
    {
        UE_LOG(LogTemp, Error, TEXT("LEECH apply: no DT_SeaMonster_Phases to copy a phase from"));
        return nullptr;
    }
    const uint8* Melee = Source->FindRowUnchecked(TEXT("SeaMonster_P1"));
    const uint8* Ranged = Source->FindRowUnchecked(TEXT("SeaMonsterEgg_P1"));
    if (!Melee || !Ranged)
    {
        UE_LOG(LogTemp, Error, TEXT("LEECH apply: DT_SeaMonster_Phases is missing the rows to copy"));
        return nullptr;
    }

    UPackage* Package = CreatePackage(*Path);
    auto* Table = NewObject<UDataTable>(Package, UDataTable::StaticClass(), FName(TEXT("DT_Enm_AbyssLeech_Phases")),
                                       RF_Public | RF_Standalone);
    Table->RowStruct = Source->RowStruct;
    const UScriptStruct* RowStruct = Source->RowStruct;

    // Start from the egg's phase: stationary, one area attack, no dodges.
    uint8* Row = static_cast<uint8*>(FMemory::Malloc(RowStruct->GetStructureSize()));
    RowStruct->InitializeStruct(Row);
    RowStruct->CopyScriptStruct(Row, Ranged);

    SetField<FNameProperty>(RowStruct, Row, TEXT("PhaseName"), FName(TEXT("Abyss Leech")));
    const UStruct* IntroStruct = nullptr;
    if (void* Intro = Nested(RowStruct, Row, TEXT("Intro"), IntroStruct))
    {
        // The detect animation is the phase intro: it plays once, when the leech notices her.
        SetAsset(IntroStruct, Intro, TEXT("IntroAnim"), Load<UAnimMontage>(Root + TEXT("Montages/AM_AbyssLeech_Detect")));
        SetAsset(IntroStruct, Intro, TEXT("IntroParticle"), nullptr);
        SetAsset(IntroStruct, Intro, TEXT("Sequence"), nullptr);
    }
    // No hit reactions yet - the four montages do not exist. Clearing them is deliberate: a reaction
    // borrowed off another creature reads as a bug, and while the crust is on there is no reaction anyway.
    const UStruct* ReactStruct = nullptr;
    if (void* Reacts = Nested(RowStruct, Row, TEXT("HitReacts"), ReactStruct))
    {
        for (const TCHAR* Which : {TEXT("HeadShot"), TEXT("FrontHit"), TEXT("BackHit"), TEXT("LeftHit"), TEXT("RightHit"), TEXT("BlockHit")})
        {
            SetAsset(ReactStruct, Reacts, Which, nullptr);
        }
        SetField<FNameProperty>(ReactStruct, Reacts, TEXT("HeadBone"), FName(NAME_None));
    }

    const auto* AbilityArray = CastField<FArrayProperty>(Field(RowStruct, TEXT("Abilities")));
    const auto* AbilityStruct = AbilityArray ? CastField<FStructProperty>(AbilityArray->Inner) : nullptr;
    if (!AbilityStruct)
    {
        UE_LOG(LogTemp, Error, TEXT("LEECH apply: the phase row has no Abilities array"));
        RowStruct->DestroyStruct(Row);
        FMemory::Free(Row);
        return nullptr;
    }
    // Two attacks, each copied off the sea monster attack of the same shape: the headbutt is a hitbox on
    // a bone, the gas burst is a ring on the ground. Then only the leech's six fields are written.
    FScriptArrayHelper Mine(AbilityArray, AbilityArray->ContainerPtrToValuePtr<void>(Row));
    FScriptArrayHelper Melees(AbilityArray, AbilityArray->ContainerPtrToValuePtr<void>(const_cast<uint8*>(Melee)));
    FScriptArrayHelper Rangeds(AbilityArray, AbilityArray->ContainerPtrToValuePtr<void>(const_cast<uint8*>(Ranged)));
    if (Melees.Num() == 0 || Rangeds.Num() == 0)
    {
        UE_LOG(LogTemp, Error, TEXT("LEECH apply: the sea monster rows have no attacks to copy"));
        RowStruct->DestroyStruct(Row);
        FMemory::Free(Row);
        return nullptr;
    }
    Mine.Resize(2);
    // The headbutt is the melee row's last attack, the gas burst is the egg row's only one.
    AbilityStruct->Struct->CopyScriptStruct(Mine.GetRawPtr(0), Melees.GetRawPtr(Melees.Num() - 1));
    AbilityStruct->Struct->CopyScriptStruct(Mine.GetRawPtr(1), Rangeds.GetRawPtr(0));

    const UStruct* Ability = AbilityStruct->Struct;
    {
        void* Swing = Mine.GetRawPtr(0);
        SetField<FNameProperty>(Ability, Swing, TEXT("AbilityName"), FName(TEXT("Tentacle Swing")));
        SetAsset(Ability, Swing, TEXT("AbilityClass"), ClassOf(HitboxAbilityPath));
        SetField<FNameProperty>(Ability, Swing, TEXT("ComponentTag"), FName(TEXT("Tip")));
        SetNumber(Ability, Swing, TEXT("Duration"), 1.6);
        SetNumber(Ability, Swing, TEXT("Cooldown"), 4.0);
        const UStruct* Damage = nullptr;
        if (void* Hit = Nested(Ability, Swing, TEXT("Damage"), Damage))
        {
            SetNumber(Damage, Hit, TEXT("DamageMultiplier"), 1.0);
        }
        const UStruct* Targeting = nullptr;
        if (void* Reach = Nested(Ability, Swing, TEXT("Targeting"), Targeting))
        {
            SetNumber(Targeting, Reach, TEXT("MinDistance"), 0.0);
            SetNumber(Targeting, Reach, TEXT("MaxDistance"), 420.0);
        }
        const UStruct* Visuals = nullptr;
        if (void* Look = Nested(Ability, Swing, TEXT("Visuals"), Visuals))
        {
            SetAsset(Visuals, Look, TEXT("AnimMontage"), Load<UAnimMontage>(Root + TEXT("Montages/AM_AbyssLeech_AttackSwing")));
            SetAsset(Visuals, Look, TEXT("ParticleEffects"), nullptr);
            SetAsset(Visuals, Look, TEXT("SpawnClass"), nullptr);
            SetNumber(Visuals, Look, TEXT("EffectDelay"), 0.0);
        }
    }
    {
        void* Shoot = Mine.GetRawPtr(1);
        SetField<FNameProperty>(Ability, Shoot, TEXT("AbilityName"), FName(TEXT("Shrink Shoot")));
        SetAsset(Ability, Shoot, TEXT("AbilityClass"), ClassOf(AreaAbilityPath));
        SetField<FNameProperty>(Ability, Shoot, TEXT("ComponentTag"), FName(TEXT("TentacleRoot")));
        SetNumber(Ability, Shoot, TEXT("Duration"), 1.6);
        SetNumber(Ability, Shoot, TEXT("Cooldown"), 7.0);
        const UStruct* Damage = nullptr;
        if (void* Hit = Nested(Ability, Shoot, TEXT("Damage"), Damage))
        {
            SetNumber(Damage, Hit, TEXT("DamageMultiplier"), 0.6);
        }
        const UStruct* Targeting = nullptr;
        if (void* Reach = Nested(Ability, Shoot, TEXT("Targeting"), Targeting))
        {
            SetNumber(Targeting, Reach, TEXT("MinDistance"), 0.0);
            SetNumber(Targeting, Reach, TEXT("MaxDistance"), 230.0);  // = the radius: past it the shot cannot reach
        }
        // One ring around the tentacles, not six balls on their ends: Modifier.X is the radius. 230 = just past the
        // furthest tentacle tip (226 at 1.80s, measured with -run=VTGLeechReach).
        if (const auto* Modifier = CastField<FStructProperty>(Field(Ability, TEXT("Modifier"))))
        {
            *Modifier->ContainerPtrToValuePtr<FVector>(Shoot) = FVector(230.0, 1.0, 1.0);
        }
        const UStruct* Visuals = nullptr;
        if (void* Look = Nested(Ability, Shoot, TEXT("Visuals"), Visuals))
        {
            SetAsset(Visuals, Look, TEXT("AnimMontage"), Load<UAnimMontage>(Root + TEXT("Montages/AM_AbyssLeech_ShrinkShoot")));
            SetNumber(Visuals, Look, TEXT("EffectDelay"), 0.79);  // where the hit window opens, at this rate
            SetField<FBoolProperty>(Visuals, Look, TEXT("ForceShowTelegraph"), true);
        }
    }

    Table->AddRow(LeechPhaseRow, *reinterpret_cast<FTableRowBase*>(Row));
    RowStruct->DestroyStruct(Row);
    FMemory::Free(Row);

    FAssetRegistryModule::AssetCreated(Table);
    Save(Table);
    ++Changed;
    UE_LOG(LogTemp, Display, TEXT("LEECH apply: built DT_Enm_AbyssLeech_Phases (%d attacks)"), 2);
    return Table;
}

/** The toolkit's settings that make a boss stationary rather than a walker: taken off a working one. */
const TCHAR* BehaviorFromEgg[] = {
    TEXT("Phases"),        TEXT("MinAbilityInterval"), TEXT("MaxAbilityInterval"), TEXT("RotateBeforeMoving"),
    TEXT("OrientToMovement"), TEXT("AbilityRotationRate"), TEXT("ShowHealthBar"), TEXT("CanBlock"),
    TEXT("CanDodge"),      TEXT("InterruptedBy"),      TEXT("DodgeConditions"),    TEXT("TargetTags_Enemy"),
    TEXT("TargetTags_Friendly"), TEXT("TargetSearchRadius"), TEXT("InitialState"), TEXT("InitialMoveSpeed"),
    TEXT("CombatMoveSpeed"), TEXT("StrafeMoveSpeed"),  TEXT("WanderDistance"),     TEXT("CombatTrigger"),
    TEXT("AutoResetDistance"), TEXT("InitialRotationRate"), TEXT("CombatRotationRate"), TEXT("UseAimOffset"),
    TEXT("UseHitboxBlocker"), TEXT("BlockerTag"),       TEXT("AIStorageClass"),     TEXT("PatrolType"),
};

/**
 * One of the two leeches. The naked one is a child of the toolkit's BP_Boss_Base; the crust is a child
 * of the naked one, so tuning the creature once tunes both forms. Everything here is either a component
 * the leech needs or a field whose value is the leech's; the rest is inherited on purpose.
 */
UBlueprint* BuildLeech(const bool bCrust, UDataTable* Phases, UAnimBlueprint* Anim, int32& Changed)
{
    const TCHAR* Name = bCrust ? TEXT("BP_Enm_AbyssLeech_Crust") : TEXT("BP_Enm_AbyssLeech");
    const FString Path = Root + Name;
    if (auto* Existing = Load<UBlueprint>(Path))
    {
        return Existing;
    }
    UClass* Parent = bCrust ? ClassOf(*(Root + TEXT("BP_Enm_AbyssLeech.BP_Enm_AbyssLeech_C")))
                            : ClassOf(TEXT("/Game/AI/BossAIToolkit/Blueprints/BP_Boss_Base.BP_Boss_Base_C"));
    if (!Parent)
    {
        UE_LOG(LogTemp, Error, TEXT("LEECH apply: no parent class for %s"), Name);
        return nullptr;
    }

    UPackage* Package = CreatePackage(*Path);
    auto* Blueprint = FKismetEditorUtilities::CreateBlueprint(Parent, Package, FName(Name), BPTYPE_Normal,
                                                             UBlueprint::StaticClass(),
                                                             UBlueprintGeneratedClass::StaticClass());
    if (!Blueprint)
    {
        UE_LOG(LogTemp, Error, TEXT("LEECH apply: could not create %s"), Name);
        return nullptr;
    }
    FAssetRegistryModule::AssetCreated(Blueprint);

    auto* Mesh = Load<USkeletalMesh>(Root + TEXT("AbyssLeech"));
    auto* Crust = Load<USkeletalMesh>(Root + TEXT("AbyssLeech_Crust"));
    auto* Acontia = Load<USkeletalMesh>(Root + TEXT("AbyssLeech_Acontia"));

    // Compile once so the generated class and its inherited components exist to be written to.
    Compile(Blueprint);
    auto* Defaults = Cast<ACharacter>(Blueprint->GeneratedClass->GetDefaultObject());
    USkeletalMeshComponent* Body = Defaults ? Defaults->GetMesh() : nullptr;
    if (!Defaults || !Body)
    {
        UE_LOG(LogTemp, Error, TEXT("LEECH apply: %s is not a Character"), Name);
        return nullptr;
    }

    if (!bCrust)
    {
        // The naked leech owns the body, the capsule and the animation Blueprint; the crust inherits them.
        Body->SetSkeletalMeshAsset(Mesh);
        if (Anim)
        {
            Body->SetAnimInstanceClass(Anim->GeneratedClass);
        }
        if (Mesh)
        {
            // A capsule shaped like the creature, so her swings land on it and it does not float. The
            // numbers come from the mesh, not from taste: tune them in the Blueprint, not here.
            const FVector Extent = Mesh->GetImportedBounds().BoxExtent;
            const float Half = FMath::Max(40.f, static_cast<float>(Extent.Z));
            const float Radius = FMath::Max(30.f, static_cast<float>(FMath::Max(Extent.X, Extent.Y)));
            Defaults->GetCapsuleComponent()->SetCapsuleSize(Radius, Half, false);
            Body->SetRelativeLocation(FVector(0.f, 0.f, -Half));
        }

        AddComponent(Blueprint, UVTGEnemyHealthBarComponent::StaticClass(), TEXT("HealthBar"));
        AddComponent(Blueprint, UVTGEnemyAudioComponent::StaticClass(), TEXT("EnemyAudio"));
        AddComponent(Blueprint, UVTGEnemyFeedbackComponent::StaticClass(), TEXT("CombatFeedback"));
        AddComponent(Blueprint, UVTGEnemyIdentityComponent::StaticClass(), TEXT("EnemyIdentity"));

        // It cannot change its coordinates - that is the creature. Rotation is left to the AI so it can
        // still turn to face her: see Docs/Combat/AbyssLeech.zh-CN.md, "why it can stick to the ground".
        if (auto* Anchor = Cast<UVTGAnchoredBossComponent>(
                AddComponent(Blueprint, UVTGAnchoredBossComponent::StaticClass(), TEXT("Anchor"))))
        {
            Anchor->bAnchorRotation = false;
        }
        if (auto* Posture = Cast<UVTGPostureComponent>(
                AddComponent(Blueprint, UVTGPostureComponent::StaticClass(), TEXT("Posture"))))
        {
            Posture->EnemyType.DataTable = Load<UDataTable>(EnemyTypesPath);
            Posture->EnemyType.RowName = LeechRow;
        }
        // Decoration, and nothing else: no collision, so it is not something a swing can hit.
        if (auto* Frill = Cast<USkeletalMeshComponent>(
                AddComponent(Blueprint, USkeletalMeshComponent::StaticClass(), TEXT("Acontia"), Body)))
        {
            Frill->SetSkeletalMeshAsset(Acontia);
            Frill->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Frill->SetGenerateOverlapEvents(false);
        }

        // The toolkit half: a stationary boss's settings copied off the sea monster egg, then the
        // leech's own four - its tree, its phases, its health, its reach.
        const auto* Egg = Load<UBlueprint>(EggPath);
        auto* Behavior = Overridden(Blueprint, BehaviorVariable);
        const auto* Source = Egg ? Effective(Egg, BehaviorVariable) : nullptr;
        if (Behavior && Source && Behavior->GetClass() == Source->GetClass())
        {
            for (const TCHAR* Which : BehaviorFromEgg)
            {
                if (FProperty* Property = Field(Behavior->GetClass(), Which))
                {
                    Property->CopyCompleteValue_InContainer(Behavior, Source);
                }
            }
        }
        if (Behavior)
        {
            const UClass* Class = Behavior->GetClass();
            SetField<FNameProperty>(Class, Behavior, TEXT("BossName"), FName(TEXT("Abyss Leech")));
            SetNumber(Class, Behavior, TEXT("MaxHealth"), 900.0);
            SetNumber(Class, Behavior, TEXT("Health"), 900.0);
            SetNumber(Class, Behavior, TEXT("AttackPower"), 40.0);
            SetNumber(Class, Behavior, TEXT("TargetSearchRadius"), 2500.0);
            SetAsset(Class, Behavior, TEXT("PhasesTable"), Phases);
            SetAsset(Class, Behavior, TEXT("BehaviorTree"), Load<UBehaviorTree>(StationaryTreePath));
            SetField<FBoolProperty>(Class, Behavior, TEXT("ShowTelegraphs"), true);
            SetField<FBoolProperty>(Class, Behavior, TEXT("CircleStrafe"), false);
            SetField<FBoolProperty>(Class, Behavior, TEXT("UseDeathAnim"), false);
            SetAsset(Class, Behavior, TEXT("DeathAnim"), nullptr);
            // The one phase this table has. Without the name matching, the boss starts with no abilities.
            if (const auto* List = CastField<FArrayProperty>(Field(Class, TEXT("Phases"))))
            {
                FScriptArrayHelper Items(List, List->ContainerPtrToValuePtr<void>(Behavior));
                if (const auto* Item = CastField<FStructProperty>(List->Inner))
                {
                    if (Items.Num() == 0)
                    {
                        Items.AddValue();
                    }
                    SetField<FNameProperty>(Item->Struct, Items.GetRawPtr(0), TEXT("PhaseID"), LeechPhaseRow);
                }
            }
        }
    }
    else
    {
        // The crust is the naked leech plus a shell: one more mesh, and the armour switched on.
        if (auto* Shell = Cast<USkeletalMeshComponent>(
                AddComponent(Blueprint, USkeletalMeshComponent::StaticClass(), TEXT("Crust"), Body)))
        {
            Shell->SetSkeletalMeshAsset(Crust);
        }
        if (auto* Posture = Cast<UVTGPostureComponent>(Overridden(Blueprint, TEXT("Posture"))))
        {
            Posture->bStartArmored = true;
            Posture->CrustComponents = {TEXT("Crust")};
        }
    }

    Compile(Blueprint);
    Save(Blueprint);
    ++Changed;
    UE_LOG(LogTemp, Display, TEXT("LEECH apply: built %s"), Name);
    return Blueprint;
}


// ---- apply: repairs to the leech as it already exists --------------------------------------------
//
// The leech's assets belong to the user once they exist (Base Goo was added by hand), so nothing below
// rebuilds them. Each step fills a gap or replaces a value that is still exactly what an earlier pass
// wrote, and leaves anything else alone.

const TCHAR* EnemyBarWidgetPath = TEXT("/Game/Widget/EnemyHealthBar/WBP_EnemyHealthBar.WBP_EnemyHealthBar_C");
const TCHAR* WarningEffectPath = TEXT("/Game/Resource/VFX/Basic_VFX/Niagara/NS_Basic_Impact_Red.NS_Basic_Impact_Red");
const TCHAR* SewerBossPath = TEXT("/Game/Characters/Monster/SeaMonsterBoss/BP_Boss_SeaMonster_L3Sewer");
const TCHAR* LeechTextNamespace = TEXT("VTG.Enemy");
const TCHAR* LeechNameKey = TEXT("AbyssLeech.DisplayName");
const TCHAR* LeechNameEnglish = TEXT("Abyss Leech");
const TCHAR* LeechNameChinese = TEXT("渊蛭");
const FName SwingTag(TEXT("Tip"));
constexpr double OldAttackDuration = 1.6;

/**
 * The toolkit's Hitbox ability does not trace a bone: it looks for components on the boss carrying the
 * ability's ComponentTag and switches their collision on for the attack. No such component is the "no
 * hitbox" error. Two spheres share the tag, so the whole top of the stalk hits - the tip and the segment
 * below it - the same way the sea monster's head and neck share "head".
 */
struct FHitboxPlan
{
    const TCHAR* Name;
    const TCHAR* Bone;
    float Radius;
};
const FHitboxPlan Hitboxes[] = {{TEXT("TipHitbox"), TEXT("Tip"), 40.f}, {TEXT("NeckHitbox"), TEXT("Body_005"), 45.f}};

/** The sea monster's own hitbox, so ours collide the way the toolkit expects. */
const USphereComponent* ReferenceHitbox()
{
    const auto* Sewer = Load<UBlueprint>(SewerBossPath);
    const USCS_Node* Node = Sewer ? DeclaringNode(Sewer, TEXT("HeadHitbox")) : nullptr;
    return Node ? Cast<USphereComponent>(Node->ComponentTemplate) : nullptr;
}

/** A component this Blueprint declares itself (not an inherited one): its template, or null. */
template <class T> T* Own(UBlueprint* Blueprint, const TCHAR* Name)
{
    USCS_Node* Node = DeclaringNode(Blueprint, Name);
    return Node && Node->GetSCS() == Blueprint->SimpleConstructionScript ? Cast<T>(Node->ComponentTemplate) : nullptr;
}

/** The phases row: the four reactions, the ring's centre, and the attacks' real lengths. */
const TCHAR* StrikeDamagePath = TEXT("/Game/Blueprints/Combat/DamageTypes/BP_DamageType_Strike.BP_DamageType_Strike_C");
const TCHAR* ToolkitDamagePath = TEXT("/Game/AI/BossAIToolkit/Blueprints/DamageTypes/BP_DamageType_Default.BP_DamageType_Default_C");

bool RepairPhases(int32& Changed)
{
    auto* Table = Load<UDataTable>(Root + TEXT("DT_Enm_AbyssLeech_Phases"));
    uint8* Row = Table ? Table->FindRowUnchecked(LeechPhaseRow) : nullptr;
    if (!Row)
        return true; // BuildPhases reports a missing table
    const UScriptStruct* RowStruct = Table->RowStruct;
    TArray<FString> Did;

    // Front/Back/Left/Right: the toolkit picks one by the side the blow came from.
    const UStruct* ReactStruct = nullptr;
    if (void* Reacts = Nested(RowStruct, Row, TEXT("HitReacts"), ReactStruct))
    {
        const TPair<const TCHAR*, const TCHAR*> Sides[] = {{TEXT("FrontHit"), TEXT("AM_AbyssLeech_Hit_Fwd")},
                                                           {TEXT("BackHit"), TEXT("AM_AbyssLeech_Hit_Bwd")},
                                                           {TEXT("LeftHit"), TEXT("AM_AbyssLeech_Hit_L")},
                                                           {TEXT("RightHit"), TEXT("AM_AbyssLeech_Hit_R")}};
        for (const auto& Side : Sides)
        {
            const auto* Property = CastField<FObjectPropertyBase>(Field(ReactStruct, Side.Key));
            auto* Montage = Load<UAnimMontage>(Root + TEXT("Montages/") + Side.Value);
            if (Property && Montage && !Property->GetObjectPropertyValue_InContainer(Reacts))
            {
                Property->SetObjectPropertyValue_InContainer(Reacts, Montage);
                Did.Add(Side.Key);
            }
        }
    }

    const auto* List = CastField<FArrayProperty>(Field(RowStruct, TEXT("Abilities")));
    const auto* Item = List ? CastField<FStructProperty>(List->Inner) : nullptr;
    if (Item)
    {
        FScriptArrayHelper Abilities(List, List->ContainerPtrToValuePtr<void>(Row));
        const UStruct* Ability = Item->Struct;
        const FNameProperty* NameField = CastField<FNameProperty>(Field(Ability, TEXT("AbilityName")));
        const FNameProperty* TagField = CastField<FNameProperty>(Field(Ability, TEXT("ComponentTag")));
        const FDoubleProperty* DurationField = CastField<FDoubleProperty>(Field(Ability, TEXT("Duration")));
        for (int32 Index = 0; NameField && TagField && DurationField && Index < Abilities.Num(); ++Index)
        {
            void* Entry = Abilities.GetRawPtr(Index);
            const FName Name = NameField->GetPropertyValue_InContainer(Entry);
            const TCHAR* Montage = Name == TEXT("Tentacle Swing") ? TEXT("AM_AbyssLeech_AttackSwing")
                                   : Name == TEXT("Shrink Shoot") ? TEXT("AM_AbyssLeech_ShrinkShoot")
                                                                  : nullptr;
            if (!Montage)
                continue;
            // Both attacks are normal hits (普通击): they stop Sa's swing and shove her. The toolkit's own
            // damage type is filed as light - no stun - which is how a hammer could swing through them.
            // Strike is made by -run=VTGInterrupt -Apply; until it exists this waits.
            const UStruct* DamageStruct = nullptr;
            if (void* Damage = Nested(Ability, Entry, TEXT("Damage"), DamageStruct))
                if (const auto* TypeField = CastField<FObjectPropertyBase>(Field(DamageStruct, TEXT("DamageType"))))
                    if (UClass* Strike = LoadObject<UClass>(nullptr, StrikeDamagePath, nullptr, LOAD_NoWarn | LOAD_Quiet))
                    {
                        const UObject* Was = TypeField->GetObjectPropertyValue_InContainer(Damage);
                        if (Was != Strike && (!Was || Was->GetPathName() == ToolkitDamagePath))
                        {
                            TypeField->SetObjectPropertyValue_InContainer(Damage, Strike);
                            Did.Add(Name.ToString() + TEXT(" deals Strike"));
                        }
                    }
            // The area ability centres on the boss when the tag is empty - which, for a creature that cannot
            // leave its spot, is exactly the base of the tentacles. A tag would make it look for a component.
            if (Name == TEXT("Shrink Shoot") && TagField->GetPropertyValue_InContainer(Entry) == TEXT("TentacleRoot"))
            {
                TagField->SetPropertyValue_InContainer(Entry, NAME_None);
                Did.Add(TEXT("Shrink Shoot centre"));
            }
            // How long the ability holds the turn: the montage's real length, now it plays at its real speed.
            const float Seconds = PlaySeconds(Root + TEXT("Montages/") + Montage);
            if (Seconds > 0.f && FMath::IsNearlyEqual(DurationField->GetPropertyValue_InContainer(Entry), OldAttackDuration, .001))
            {
                DurationField->SetPropertyValue_InContainer(Entry, Seconds);
                Did.Add(Name.ToString() + TEXT(" duration"));
            }
        }
    }
    if (Did.IsEmpty())
        return true;
    Backup(Table);
    Table->Modify();
    Table->PostEditChange();
    if (!Save(Table))
        return false;
    ++Changed;
    UE_LOG(LogTemp, Display, TEXT("LEECH DT_Enm_AbyssLeech_Phases: %s"), *FString::Join(Did, TEXT(", ")));
    return true;
}

/** The leech's name as the localisation panel sees it: one key, English source, Chinese translation. */
bool LocalizeName(UBlueprint* Blueprint)
{
    FString Error;
    const bool bOk = VTGManualLocalization::GatherAssetAndSave(Blueprint, Error) &&
                     VTGManualLocalization::ApproveDisplayText(LeechTextNamespace, LeechNameKey, Error) &&
                     VTGManualLocalization::SetTranslation(LeechTextNamespace, LeechNameKey, TEXT("en-US"), LeechNameEnglish, Error) &&
                     VTGManualLocalization::SetTranslation(LeechTextNamespace, LeechNameKey, TEXT("zh-Hans"), LeechNameChinese, Error) &&
                     VTGManualLocalization::Compile(Error);
    if (!bOk)
    {
        UE_LOG(LogTemp, Error, TEXT("LEECH name localisation: %s"), *Error);
    }
    else
    {
        UE_LOG(LogTemp, Display, TEXT("LEECH name localised: %s / %s"), LeechNameEnglish, LeechNameChinese);
    }
    return bOk;
}

/** The naked leech (the crust inherits all of this). */
bool RepairLeech(int32& Changed)
{
    auto* Blueprint = Load<UBlueprint>(Root + TEXT("BP_Enm_AbyssLeech"));
    auto* Defaults = Blueprint ? Cast<ACharacter>(Blueprint->GeneratedClass->GetDefaultObject()) : nullptr;
    if (!Defaults)
        return true; // BuildLeech reports a missing Blueprint
    USkeletalMeshComponent* Body = Defaults->GetMesh();
    TArray<FString> Did;
    bool bNamed = false;

    // The bar and the stance bar are one widget; without its class the component draws nothing at all.
    if (auto* Bar = Own<UVTGEnemyHealthBarComponent>(Blueprint, TEXT("HealthBar")); Bar && !Bar->GetWidgetClass())
    {
        Bar->SetWidgetClass(ClassOf(EnemyBarWidgetPath));
        Did.Add(TEXT("health bar widget"));
    }

    if (auto* Feedback = Own<UVTGEnemyFeedbackComponent>(Blueprint, TEXT("CombatFeedback")))
    {
        const auto* Egg = Load<UBlueprint>(EggPath);
        const auto* EggFeedback = Egg ? Cast<UVTGEnemyFeedbackComponent>(Effective(Egg, TEXT("CombatFeedback"))) : nullptr;
        if (Feedback->DisplayName.IsEmpty())
        {
            Feedback->DisplayName = FText::ChangeKey(LeechTextNamespace, LeechNameKey, FText::FromString(LeechNameEnglish));
            Did.Add(TEXT("name"));
            bNamed = true;
        }
        // The same cyan blood and burst as the egg: they are the same family of creature.
        if (!Feedback->HitEffect && EggFeedback)
            Feedback->HitEffect = EggFeedback->HitEffect, Did.Add(TEXT("hit effect"));
        if (!Feedback->DeathEffect && EggFeedback)
            Feedback->DeathEffect = EggFeedback->DeathEffect, Did.Add(TEXT("death effect"));
        // And the egg's alarm over its head, at the egg's height above the capsule.
        if (!Feedback->WarningEffect)
        {
            Feedback->WarningEffect = Load<UNiagaraSystem>(WarningEffectPath);
            Feedback->WarningHeight = 15.f;
            Did.Add(TEXT("attack warning"));
        }
    }

    const USphereComponent* Reference = ReferenceHitbox();
    for (const FHitboxPlan& Plan : Hitboxes)
    {
        if (DeclaringNode(Blueprint, Plan.Name))
            continue;
        auto* Sphere = Cast<USphereComponent>(AddComponent(Blueprint, USphereComponent::StaticClass(), Plan.Name, Body));
        if (!Sphere)
            continue;
        DeclaringNode(Blueprint, Plan.Name)->AttachToName = Plan.Bone;
        if (Reference)
            Sphere->BodyInstance.CopyBodyInstancePropertiesFrom(&Reference->BodyInstance);
        Sphere->SetSphereRadius(Plan.Radius, false);
        Sphere->ComponentTags.AddUnique(SwingTag);
        Sphere->SetGenerateOverlapEvents(Reference ? Reference->GetGenerateOverlapEvents() : true);
        Sphere->SetHiddenInGame(true);
        Did.Add(FString::Printf(TEXT("%s on %s"), Plan.Name, Plan.Bone));
    }

    // Death: the sag, then limp from the body up. Only when death is still the "none" an earlier pass set.
    if (UActorComponent* Behavior = Overridden(Blueprint, BehaviorVariable))
    {
        const UClass* Class = Behavior->GetClass();
        const auto* UseDeath = CastField<FBoolProperty>(Field(Class, TEXT("UseDeathAnim")));
        const auto* DeathAnim = CastField<FObjectPropertyBase>(Field(Class, TEXT("DeathAnim")));
        auto* Death = Load<UAnimMontage>(Root + TEXT("Montages/AM_AbyssLeech_Death"));
        if (UseDeath && DeathAnim && Death && !UseDeath->GetPropertyValue_InContainer(Behavior) &&
            !DeathAnim->GetObjectPropertyValue_InContainer(Behavior))
        {
            UseDeath->SetPropertyValue_InContainer(Behavior, true);
            DeathAnim->SetObjectPropertyValue_InContainer(Behavior, Death);
            Did.Add(TEXT("death animation"));
        }
    }

    // Per-instance variation: Base Goo turns a little differently on each leech, and the frill
    // is sometimes left off. Only components that exist are named, so a renamed Base Goo is just skipped.
    if (auto* Anchor = Own<UVTGAnchoredBossComponent>(Blueprint, TEXT("Anchor")))
    {
        // Only the goo turns. The frill was turned too at first and looked wrong (2026-12-07) - it only
        // comes and goes now. An Acontia entry left over from that first default is taken back out.
        if (Anchor->YawJitterComponents.Remove(TEXT("Acontia")) > 0)
            Did.Add(TEXT("frill no longer turns"));
        if (Anchor->YawJitterComponents.IsEmpty() && DeclaringNode(Blueprint, TEXT("BaseGoo_AbyssLeech")))
        {
            Anchor->YawJitterComponents.Add(TEXT("BaseGoo_AbyssLeech"));
            Did.Add(TEXT("yaw variation"));
        }
        if (Anchor->OptionalComponents.IsEmpty() && DeclaringNode(Blueprint, TEXT("Acontia")))
        {
            Anchor->OptionalComponents.Add(TEXT("Acontia"));
            Did.Add(TEXT("optional frill"));
        }
    }

    if (Did.IsEmpty())
        return true;
    Backup(Blueprint);
    FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
    if (!Compile(Blueprint) || !Save(Blueprint))
        return false;
    ++Changed;
    UE_LOG(LogTemp, Display, TEXT("LEECH BP_Enm_AbyssLeech: %s"), *FString::Join(Did, TEXT(", ")));
    // The crust inherits all of it, but its own generated class has to be rebuilt to see the new parts.
    if (auto* Crust = Load<UBlueprint>(Root + TEXT("BP_Enm_AbyssLeech_Crust")))
        if (Compile(Crust))
            Save(Crust);
    return !bNamed || LocalizeName(Blueprint);
}

/** The leech's Blueprint half: its animation Blueprint, its phases, the two forms, then the repairs. */
bool BuildBlueprints(int32& Changed)
{
    UAnimBlueprint* Anim = BuildAnimBlueprint(Changed);
    UDataTable* Phases = BuildPhases(Changed);
    UBlueprint* Naked = BuildLeech(false, Phases, Anim, Changed);
    if (!Naked || !BuildLeech(true, Phases, Anim, Changed))
    {
        return false;
    }
    return RepairPhases(Changed) && RepairLeech(Changed);
}

int32 Apply()
{
    int32 Changed = 0;
    const bool bOk = ArmorBar(Changed) && BuildMontages(Changed) && EnemyRow(Changed) && WeaponScales(Changed)
                     && BuildBlueprints(Changed);
    UE_LOG(LogTemp, Display, TEXT("LEECH apply: %d asset(s) changed, %s"), Changed, bOk ? TEXT("ok") : TEXT("WITH ERRORS"));
    return bOk ? 0 : 1;
}

/**
 * Death goes limp at once: Use Death Anim off on both leeches, so the toolkit's OnDeath takes its
 * ragdoll branch instead of playing AM_AbyssLeech_Death first. Death Anim stays filled, so ticking the
 * box again brings the animation back, and -Apply (which only fills an empty Death Anim) leaves it alone.
 */
int32 DeathRagdoll()
{
    int32 Failed = 0;
    for (const TCHAR* Name : {TEXT("BP_Enm_AbyssLeech"), TEXT("BP_Enm_AbyssLeech_Crust")})
    {
        auto* Blueprint = Load<UBlueprint>(Root + Name);
        UActorComponent* Behavior = Blueprint ? Overridden(Blueprint, BehaviorVariable) : nullptr;
        const auto* UseDeath = Behavior ? CastField<FBoolProperty>(Field(Behavior->GetClass(), TEXT("UseDeathAnim"))) : nullptr;
        if (!UseDeath)
        {
            UE_LOG(LogTemp, Error, TEXT("LEECH death ragdoll: %s has no Boss Behavior with Use Death Anim"), Name);
            ++Failed;
            continue;
        }
        if (!UseDeath->GetPropertyValue_InContainer(Behavior))
        {
            UE_LOG(LogTemp, Display, TEXT("LEECH death ragdoll: %s already off"), Name);
            continue;
        }
        Backup(Blueprint);
        Behavior->Modify();
        UseDeath->SetPropertyValue_InContainer(Behavior, false);
        FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
        const bool bOk = Compile(Blueprint) && Save(Blueprint);
        Failed += bOk ? 0 : 1;
        UE_LOG(LogTemp, Display, TEXT("LEECH death ragdoll: %s Use Death Anim off%s"), Name, bOk ? TEXT("") : TEXT(" - SAVE FAILED"));
    }
    return Failed ? 1 : 0;
}

/** Throw the row away so the next -Apply writes the commandlet's placeholders again. Nothing else. */
int32 Reset()
{
    auto* Table = Load<UDataTable>(EnemyTypesPath);
    if (!Table || !Table->FindRow<FVTGEnemyTypeRow>(LeechRow, TEXT("Leech"), false))
        return 0;
    Backup(Table);
    Table->Modify();
    Table->RemoveRow(LeechRow);
    Table->PostEditChange();
    if (!Save(Table))
        return 1;
    UE_LOG(LogTemp, Display, TEXT("LEECH reset: removed row %s - run -Apply to write it again"), *LeechRow.ToString());
    return 0;
}
} // namespace VTGAbyssLeech

UVTGAbyssLeechCommandlet::UVTGAbyssLeechCommandlet()
{
    LogToConsole = true;
}

int32 UVTGAbyssLeechCommandlet::Main(const FString& Params)
{
    if (Params.Contains(TEXT("-Reset")))
        return VTGAbyssLeech::Reset();
    if (Params.Contains(TEXT("-DeathRagdoll")))
        return VTGAbyssLeech::DeathRagdoll();
    if (Params.Contains(TEXT("-Apply")))
        return VTGAbyssLeech::Apply();
    VTGAbyssLeech::Inspect();
    return 0;
}
