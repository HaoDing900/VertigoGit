#include "VTGEyedNestCommandlet.h"
#include "VTGMontageHitboxPreview.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimNotifies/AnimNotify_PlaySound.h"
#include "Components/ShapeComponent.h"
#include "Components/SphereComponent.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Combat/VTGCombatPresentation.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/DataTable.h"
#include "Engine/InheritableComponentHandler.h"
#include "Engine/Level.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/World.h"
#include "FileHelpers.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "NiagaraSystem.h"
#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace VTGEyedNest
{
const TCHAR* PhasesPath = TEXT("/Game/Characters/Monster/SeaMonsterBoss/DT_SeaMonster_Phases");
const TCHAR* GasMontagePath = TEXT("/Game/Characters/Monster/SeaMonsterBoss/Montages/AM_EggProducer_ToxicGas");
const FName BossRow(TEXT("SeaMonster_P1"));
const FString GasName(TEXT("Toxic Gas"));

/** 2026-12-08: 75% of the 645.37 cm it had (user: the AOE was too big). */
constexpr double GasRadius = 484.03;
/** The values -Apply may replace: the ones this tool knows were there before. Anything else is someone's tuning. */
constexpr double KnownOldRadii[] = {645.368112};

void Say(const FString& Line) { UE_LOG(LogTemp, Display, TEXT("EYEDNEST %s"), *Line); }

FProperty* FieldOf(const UStruct* Struct, const TCHAR* Name)
{
    // Boss AI Toolkit structs are Blueprint structs: field names carry a GUID suffix, the authored name does not.
    for (TFieldIterator<FProperty> It(Struct); It; ++It)
        if (It->GetAuthoredName() == Name || It->GetName() == Name)
            return *It;
    return nullptr;
}

/** The Toxic Gas entry's Modifier (X = radius for an area ability), or null. */
FVector* GasModifier(UDataTable* Table)
{
    uint8* Row = Table ? Table->FindRowUnchecked(BossRow) : nullptr;
    const auto* List = Row ? CastField<FArrayProperty>(FieldOf(Table->RowStruct, TEXT("Abilities"))) : nullptr;
    const auto* Item = List ? CastField<FStructProperty>(List->Inner) : nullptr;
    const FProperty* NameField = Item ? FieldOf(Item->Struct, TEXT("AbilityName")) : nullptr;
    const auto* ModifierField = Item ? CastField<FStructProperty>(FieldOf(Item->Struct, TEXT("Modifier"))) : nullptr;
    if (!NameField || !ModifierField || ModifierField->Struct != TBaseStructure<FVector>::Get())
        return nullptr;
    FScriptArrayHelper Abilities(List, List->ContainerPtrToValuePtr<void>(Row));
    for (int32 Index = 0; Index < Abilities.Num(); ++Index)
    {
        void* Entry = Abilities.GetRawPtr(Index);
        FString Name;
        NameField->ExportTextItem_InContainer(Name, Entry, nullptr, nullptr, PPF_None);
        if (Name.TrimQuotes() == GasName)
            return ModifierField->ContainerPtrToValuePtr<FVector>(Entry);
    }
    return nullptr;
}

void ReportNotify(double Radius)
{
    const auto* Montage = LoadObject<UAnimMontage>(nullptr, GasMontagePath);
    if (!Montage)
        return Say(TEXT("no AM_EggProducer_ToxicGas"));
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
        if (const auto* FX = Cast<UVTGAttackEffectNotify>(Event.Notify))
        {
            const double Visual = FX->EffectReferenceRadius > 0.f ? FX->EffectScale * Radius / FX->EffectReferenceRadius : FX->EffectScale;
            Say(FString::Printf(TEXT("gas notify at %.2fs: EffectScale %.3f, EffectReferenceRadius %.2f -> cloud scale %.3f (%s), "
                                     "lingering smoke %s (damage radius = ability radius %.1f)"),
                                Event.GetTime(), FX->EffectScale, FX->EffectReferenceRadius, Visual,
                                FX->EffectReferenceRadius > 0.f ? TEXT("follows the radius") : TEXT("FIXED - does not follow the radius"),
                                FX->bPersistentSmokeDamage ? TEXT("on") : TEXT("off"), Radius));
        }
}

int32 Run(bool bApply)
{
    auto* Table = LoadObject<UDataTable>(nullptr, PhasesPath);
    FVector* Modifier = GasModifier(Table);
    if (!Modifier)
    {
        Say(TEXT("Toxic Gas entry / Modifier not found in DT_SeaMonster_Phases"));
        return 1;
    }
    Say(FString::Printf(TEXT("Toxic Gas radius (Modifier.X) %.2f"), Modifier->X));
    if (bApply && !FMath::IsNearlyEqual(Modifier->X, GasRadius, .01))
    {
        bool bKnown = false;
        for (double Old : KnownOldRadii)
            bKnown |= FMath::IsNearlyEqual(Modifier->X, Old, .01);
        if (!bKnown)
        {
            Say(TEXT("radius was changed by hand since - left alone"));
        }
        else
        {
            UPackage* Package = Table->GetOutermost();
            const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
            const FString Backup = FPaths::ProjectDir() / TEXT("Scripts/EyedNest/Backup") / FPaths::GetCleanFilename(File);
            IFileManager::Get().MakeDirectory(*FPaths::GetPath(Backup), true);
            if (!IFileManager::Get().FileExists(*Backup))
                IFileManager::Get().Copy(*Backup, *File);
            Table->Modify();
            const double Was = Modifier->X;
            Modifier->X = GasRadius;
            Package->MarkPackageDirty();
            FSavePackageArgs Args;
            Args.TopLevelFlags = RF_Public | RF_Standalone;
            Args.SaveFlags = SAVE_NoError;
            if (!UPackage::SavePackage(Package, Table, *File, Args))
            {
                Say(TEXT("save FAILED"));
                return 2;
            }
            Say(FString::Printf(TEXT("Toxic Gas radius %.2f -> %.2f"), Was, GasRadius));
        }
    }
    ReportNotify(Modifier->X);
    return 0;
}

// ---- Moves: acid spit warning, goo rain before the eggs ---------------------------------------------

const TCHAR* AcidMontagePath = TEXT("/Game/Characters/Monster/SeaMonsterBoss/Montages/AM_EggProducer_AcidSpit");
const TCHAR* EggsMontagePath = TEXT("/Game/Characters/Monster/SeaMonsterBoss/Montages/AM_EggProducer_SpawnEggs");
const TCHAR* GooRainPath = TEXT("/Game/EnvArt/ScifiJungle/Effects/NS_GooRain.NS_GooRain");
const TCHAR* WarningEffectPath = TEXT("/Game/Resource/VFX/Basic_VFX/Niagara/NS_Basic_Impact_Red.NS_Basic_Impact_Red");
/** The rain starts as the boss winds up to lay and keeps falling until a little after the eggs are out. */
constexpr float RainStart = .05f;
constexpr float RainAfterEggs = .4f;
const TCHAR* HeadbuttMontagePath = TEXT("/Game/Characters/Monster/SeaMonsterBoss/Montages/AM_EggProducer_Headbutt");
const TCHAR* AuraPath = TEXT("/Game/VFX/VFX_EnemyAttack/VFX_AcidSpit/NS_AuraFX_Acid.NS_AuraFX_Acid");
const TCHAR* SplashPath = TEXT("/Game/VFX/VFX_EnemyAttack/VFX_AcidSpit/NS_AcidSplash_Med1.NS_AcidSplash_Med1");
/** "A few frames after the warning starts." */
constexpr float AuraFramesAfterWarning = 3.f;
/** Middle of the body - the bone the boss already plays its own hit effect on. */
const FName AuraSocket(TEXT("spine_003"));
int32 Headbutt(bool bWrite);
/** 2026-12-09: the user's reworked headbutt - a coil back, then the head whips one full circle round the body. */
const TCHAR* OldHeadbuttAnimPath = TEXT("/Game/Characters/Monster/EggProducer/ANM/EggProducer_attack.EggProducer_attack");
const TCHAR* NewHeadbuttAnimPath = TEXT("/Game/Characters/Monster/EggProducer/ANM/EggProducer_attack_headbuttUpdate.EggProducer_attack_headbuttUpdate");
/**
 * Measured on the new animation (head bone spine_006 sampled every frame at 24 fps): wound back at frames 18-19,
 * the whip starts at frame 19 (0.79s) and has swept 360 degrees round the body by frame 26.5 (1.10s), then slows.
 * The head's two hitboxes ride the head, so the damage window is the whole circle - every side gets hit, which
 * matches a boss that never turns. The old animation's lunge was 0.85-1.06.
 */
constexpr float NewHitStart = 19.f / 24.f, NewHitEnd = 26.5f / 24.f;
int32 HeadbuttAnim(bool bWrite);
/**
 * 2026-12-09, measured in game (VTG.Reach Boss_SeaMonster head): the head hitboxes hang off bones scaled 100x,
 * so the 85 / 75 cm spheres were 85 / 75 METRES - the headbutt hit anywhere in the room. With absolute scale they
 * are the 85 / 75 cm they were authored as. The whip sweeps the head from 148 deg back-left, across the left and
 * the front, to 53 deg front-right, 130-160 cm out; in front its edge is ~215 cm from the boss's centre. So it may
 * only be chosen with Sa in front (toolkit "Front" = within 45 deg) and close enough for that edge to reach her.
 */
constexpr double HeadbuttMaxDistance = 240.0, HeadbuttOldMaxDistance = 420.0;
const FString HeadbuttName(TEXT("Headbutt"));
int32 HeadbuttReach(bool bWrite);

// Shared with the Combat Lab section below.
bool SaveAsset(UObject* Asset);
void BackupFile(const FString& File);
USCS_Node* InheritedNode(const UBlueprint* Blueprint, TFunctionRef<bool(const UClass*)> Test);
UActorComponent* Template(UBlueprint* Blueprint, USCS_Node* Node, bool bWrite);

/** Start of the first toolkit notify-state window of that class name (Notify_Damage, Notify_Execute), or -1. */
float FirstWindow(const UAnimMontage* Montage, const TCHAR* ClassPrefix)
{
    float Best = -1.f;
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
        if (Event.NotifyStateClass && Event.NotifyStateClass->GetClass()->GetName().StartsWith(ClassPrefix))
            Best = Best < 0.f ? Event.GetTriggerTime() : FMath::Min(Best, Event.GetTriggerTime());
    return Best;
}

void ReportMontage(const UAnimMontage* Montage)
{
    FString Line = FString::Printf(TEXT("%s (%.2fs):"), *Montage->GetName(), Montage->GetPlayLength());
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
    {
        const UObject* What = Event.NotifyStateClass ? static_cast<const UObject*>(Event.NotifyStateClass) : Event.Notify;
        FString Asset;
        if (const auto* Sound = Cast<UAnimNotify_PlaySound>(Event.Notify))
            Asset = TEXT(" ") + GetNameSafe(Sound->Sound);
        else if (const auto* FX = Cast<UVTGAttackEffectNotify>(Event.Notify))
            Asset = TEXT(" ") + GetNameSafe(FX->Effect);
        Line += FString::Printf(TEXT(" [%s%s %.2f%s]"), What ? *What->GetClass()->GetName() : TEXT("?"), *Asset, Event.GetTriggerTime(),
                                Event.NotifyStateClass ? *FString::Printf(TEXT("-%.2f"), Event.GetEndTriggerTime()) : TEXT(""));
    }
    for (const FSlotAnimationTrack& Slot : Montage->SlotAnimTracks)
        for (const FAnimSegment& Segment : Slot.AnimTrack.AnimSegments)
            Line += FString::Printf(TEXT(" {%s: %s}"), *Slot.SlotName.ToString(), *GetNameSafe(Segment.GetAnimReference()));
    Say(Line);
}

bool SaveMontage(UAnimMontage* Montage)
{
    BackupFile(FPackageName::LongPackageNameToFilename(Montage->GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension()));
    Montage->SortNotifies();
    Montage->RefreshCacheData();
    Montage->PostEditChange();
    Montage->MarkPackageDirty();
    return SaveAsset(Montage);
}

FAnimNotifyEvent& AddEvent(UAnimMontage* Montage, float Time)
{
    int32 Track = Montage->AnimNotifyTracks.IndexOfByPredicate([](const FAnimNotifyTrack& T) { return T.TrackName == TEXT("VTG"); });
    if (Track == INDEX_NONE)
        Track = Montage->AnimNotifyTracks.Add(FAnimNotifyTrack(TEXT("VTG"), FLinearColor::White));
    FAnimNotifyEvent& Event = Montage->Notifies.AddDefaulted_GetRef();
    Event.TrackIndex = Track;
    Event.Guid = FGuid::NewGuid();
    Event.Link(Montage, Time);
    return Event;
}

int32 Moves(bool bWrite)
{
    auto* Acid = LoadObject<UAnimMontage>(nullptr, AcidMontagePath);
    auto* Eggs = LoadObject<UAnimMontage>(nullptr, EggsMontagePath);
    auto* Rain = LoadObject<UNiagaraSystem>(nullptr, GooRainPath);
    if (!Acid || !Eggs || !Rain)
        return Say(TEXT("acid / eggs montage or NS_GooRain missing")), 1;

    // 1. Acid spit: a warning over its head from the start of the move until the spit leaves its mouth.
    bool bHasWarning = false;
    for (const FAnimNotifyEvent& Event : Acid->Notifies)
        bHasWarning |= Cast<UVTGAttackWarningNotify>(Event.NotifyStateClass) != nullptr;
    const float Spit = FirstWindow(Acid, TEXT("Notify_Damage"));
    if (!bHasWarning && bWrite && Spit > .05f)
    {
        Acid->Modify();
        FAnimNotifyEvent& Event = AddEvent(Acid, 0.f);
        auto* Warning = NewObject<UVTGAttackWarningNotify>(Acid, NAME_None, RF_Transactional);
        Event.NotifyStateClass = Warning;
        Event.NotifyName = TEXT("Attack Warning");
        Event.SetDuration(Spit);
        Event.EndLink.Link(Acid, Spit);
        if (!SaveMontage(Acid))
            return Say(TEXT("save FAILED: acid montage")), 2;
        Say(FString::Printf(TEXT("acid spit: Attack Warning 0.00-%.2f added"), Spit));
    }

    // 2. Laying eggs: goo rain around Sa while it winds up. The system loops; the notify stops it spawning
    //    after ActiveSeconds and the drops already falling finish, so the asset itself is left as it is.
    // The boss hovers, so the rain is dropped to the floor under it (2026-12-08: under the boss, not at Sa).
    const float Laid = FirstWindow(Eggs, TEXT("Notify_Execute"));
    bool bHasRain = false;
    for (const FAnimNotifyEvent& Event : Eggs->Notifies)
        if (auto* FX = Cast<UVTGAttackEffectNotify>(Event.Notify); FX && FX->Effect == Rain)
        {
            bHasRain = true;
            // The first version played it at Sa. Moved only while it is still exactly as this tool made it.
            const bool bAsMade = FMath::IsNearlyEqual(Event.GetTriggerTime(), RainStart, .01f) &&
                                 FMath::IsNearlyEqual(FX->ActiveSeconds, Laid - RainStart + RainAfterEggs, .01f);
            if (bWrite && bAsMade && !FX->bOnGround)
            {
                Eggs->Modify();
                FX->Modify();
                FX->bOnGround = true;
                if (!SaveMontage(Eggs))
                    return Say(TEXT("save FAILED: eggs montage")), 2;
                Say(TEXT("spawn eggs: goo rain moved to the floor under the boss"));
            }
        }
    if (!bHasRain && bWrite && Laid > RainStart)
    {
        Eggs->Modify();
        FAnimNotifyEvent& Event = AddEvent(Eggs, RainStart);
        auto* FX = NewObject<UVTGAttackEffectNotify>(Eggs, NAME_None, RF_Transactional);
        FX->Effect = Rain;
        FX->bOnGround = true;
        FX->ActiveSeconds = Laid - RainStart + RainAfterEggs;
        Event.Notify = FX;
        Event.NotifyName = TEXT("VTGAttackEffect");
        if (!SaveMontage(Eggs))
            return Say(TEXT("save FAILED: eggs montage")), 2;
        Say(FString::Printf(TEXT("spawn eggs: goo rain under the boss from %.2fs for %.2fs"), RainStart, FX->ActiveSeconds));
    }

    // 3. The boss had no warning effect at all, so no notify could show. Only marked moves warn (the acid spit).
    if (auto* Boss = LoadObject<UBlueprint>(nullptr, TEXT("/Game/Characters/Monster/SeaMonsterBoss/BP_Boss_SeaMonster_L3Sewer")))
    {
        USCS_Node* Node = InheritedNode(Boss, [](const UClass* C) { return C->IsChildOf(UVTGEnemyFeedbackComponent::StaticClass()); });
        const bool bOwn = Node && Boss->SimpleConstructionScript && Boss->SimpleConstructionScript->GetAllNodes().Contains(Node);
        auto* Feedback = Cast<UVTGEnemyFeedbackComponent>(bOwn ? Node->ComponentTemplate.Get() : Template(Boss, Node, bWrite));
        if (Feedback && bWrite && !Feedback->WarningEffect)
        {
            BackupFile(FPackageName::LongPackageNameToFilename(Boss->GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension()));
            Feedback->Modify();
            Feedback->WarningEffect = LoadObject<UNiagaraSystem>(nullptr, WarningEffectPath);
            Feedback->bWarnOnlyWhereMarked = true;
            FBlueprintEditorUtils::MarkBlueprintAsModified(Boss);
            FKismetEditorUtilities::CompileBlueprint(Boss, EBlueprintCompileOptions::SkipSave);
            if (!SaveAsset(Boss))
                return Say(TEXT("save FAILED: sewer boss")), 2;
            Say(TEXT("sewer boss: WarningEffect NS_Basic_Impact_Red, only on marked moves"));
        }
        if (Feedback)
            Say(FString::Printf(TEXT("sewer boss warning: %s, only marked %d"), *GetNameSafe(Feedback->WarningEffect), Feedback->bWarnOnlyWhereMarked));
    }
    if (const int32 Result = HeadbuttAnim(bWrite))
        return Result;
    if (const int32 Result = HeadbuttReach(bWrite))
        return Result;
    if (const int32 Result = Headbutt(bWrite))
        return Result;
    ReportMontage(Acid);
    ReportMontage(Eggs);
    ReportMontage(LoadObject<UAnimMontage>(nullptr, HeadbuttMontagePath));
    Say(TEXT("montage editor preview: ") + VTGMontageHitboxPreview::Describe(LoadObject<UAnimMontage>(nullptr, HeadbuttMontagePath)));
    return 0;
}

/**
 * Headbutt (2026-12-09, the user's call - its damage is high and it read as nothing): a warning over its head
 * from the start of the move to the hit; a few frames into that warning an acid aura round the boss that lasts
 * until the hit is over; and the acid splash on its head (already there, it played early in the wind-up) moved
 * to two frames before the hit. Done once - after that the times are the editor's (user-tuned-timings rule).
 */
int32 Headbutt(bool bWrite)
{
    auto* Montage = LoadObject<UAnimMontage>(nullptr, HeadbuttMontagePath);
    auto* Aura = LoadObject<UNiagaraSystem>(nullptr, AuraPath);
    auto* Splash = LoadObject<UNiagaraSystem>(nullptr, SplashPath);
    if (!Montage || !Aura || !Splash)
        return Say(TEXT("headbutt montage, NS_AuraFX_Acid or NS_AcidSplash_Med1 missing")), 1;
    const float Frame = 1.f / FMath::Max(1.f, float(Montage->GetSamplingFrameRate().AsDecimal()));
    // The hit can be several damage windows back to back: first start, last end.
    float HitStart = -1.f, HitEnd = -1.f;
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
        if (Event.NotifyStateClass && Event.NotifyStateClass->GetClass()->GetName().StartsWith(TEXT("Notify_Damage")))
        {
            if (HitStart < 0.f || Event.GetTriggerTime() < HitStart)
            {
                HitStart = Event.GetTriggerTime();
            }
            HitEnd = FMath::Max(HitEnd, Event.GetEndTriggerTime());
        }
    bool bHasWarning = false, bHasAura = false;
    FAnimNotifyEvent* SplashEvent = nullptr;
    for (FAnimNotifyEvent& Event : Montage->Notifies)
    {
        bHasWarning |= Cast<UVTGAttackWarningNotify>(Event.NotifyStateClass) != nullptr;
        if (const auto* FX = Cast<UVTGAttackEffectNotify>(Event.Notify))
        {
            bHasAura |= FX->Effect == Aura;
            SplashEvent = FX->Effect == Splash ? &Event : SplashEvent;
        }
    }
    Say(FString::Printf(TEXT("headbutt: %.0f fps, hit %.2f-%.2f, warning %d, aura %d, splash at %.2f"), 1.f / Frame, HitStart, HitEnd,
                        bHasWarning, bHasAura, SplashEvent ? SplashEvent->GetTriggerTime() : -1.f));
    // 2026-12-09, second pass: the aura rides on the body (the boss's own hit-effect bone), not at its feet.
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
        if (auto* FX = Cast<UVTGAttackEffectNotify>(Event.Notify); bWrite && FX && FX->Effect == Aura && FX->SocketName.IsNone())
        {
            Montage->Modify();
            FX->Modify();
            FX->SocketName = AuraSocket;
            FX->bFollowSocket = true;
            if (!SaveMontage(Montage))
                return Say(TEXT("save FAILED: headbutt montage")), 2;
            Say(TEXT("headbutt: acid aura now rides on spine_003"));
        }
    if (!bWrite || HitStart < 4.f * Frame || (bHasWarning && bHasAura))
        return 0;

    Montage->Modify();
    const float WarnStart = 0.f, AuraStart = WarnStart + AuraFramesAfterWarning * Frame, SplashAt = HitStart - 2.f * Frame;
    if (!bHasWarning)
    {
        FAnimNotifyEvent& Event = AddEvent(Montage, WarnStart);
        Event.NotifyStateClass = NewObject<UVTGAttackWarningNotify>(Montage, NAME_None, RF_Transactional);
        Event.NotifyName = TEXT("Attack Warning");
        Event.SetDuration(HitStart - WarnStart);
        Event.EndLink.Link(Montage, HitStart);
    }
    if (!bHasAura)
    {
        auto* FX = NewObject<UVTGAttackEffectNotify>(Montage, NAME_None, RF_Transactional);
        FX->Effect = Aura;
        FX->SocketName = AuraSocket;
        FX->bFollowSocket = true;
        FX->ActiveSeconds = FMath::Max(HitEnd, HitStart) - AuraStart;
        FAnimNotifyEvent& Event = AddEvent(Montage, AuraStart); // may reallocate: SplashEvent is found again below
        Event.Notify = FX;
        Event.NotifyName = TEXT("VTGAttackEffect");
        for (FAnimNotifyEvent& Other : Montage->Notifies)
            if (const auto* Old = Cast<UVTGAttackEffectNotify>(Other.Notify); Old && Old->Effect == Splash)
                Other.Link(Montage, SplashAt);
    }
    if (!SaveMontage(Montage))
        return Say(TEXT("save FAILED: headbutt montage")), 2;
    Say(FString::Printf(TEXT("headbutt: warning %.2f-%.2f, acid aura from %.2f for %.2fs, splash moved to %.2f"), WarnStart, HitStart,
                        AuraStart, FMath::Max(HitEnd, HitStart) - AuraStart, SplashAt));
    return 0;
}

/**
 * Puts the user's new headbutt animation into AM_EggProducer_Headbutt and moves everything that was timed to the
 * old lunge onto the new whip: damage window, the warning and the first interruptible window (both end at the hit),
 * the splash (2 frames before it), the aura (lasts to the end of it), and the swing/slam sounds (same offsets from
 * the hit start as before). The roar, the aura start and the late interruptible window stay where they are.
 * Done once: it only acts while the montage still plays the old animation.
 */
int32 HeadbuttAnim(bool bWrite)
{
    auto* Montage = LoadObject<UAnimMontage>(nullptr, HeadbuttMontagePath);
    auto* Old = LoadObject<UAnimSequenceBase>(nullptr, OldHeadbuttAnimPath);
    auto* New = LoadObject<UAnimSequenceBase>(nullptr, NewHeadbuttAnimPath);
    auto* Aura = LoadObject<UNiagaraSystem>(nullptr, AuraPath);
    auto* Splash = LoadObject<UNiagaraSystem>(nullptr, SplashPath);
    if (!Montage || !New || !Old)
        return Say(TEXT("headbutt: montage, old or new animation missing - animation left as it is")), 0;
    TArray<FAnimSegment*> Segments;
    for (FSlotAnimationTrack& Slot : Montage->SlotAnimTracks)
        for (FAnimSegment& Segment : Slot.AnimTrack.AnimSegments)
            if (Segment.GetAnimReference() == Old)
                Segments.Add(&Segment);
    if (Segments.IsEmpty())
        return 0;
    const float Frame = 1.f / FMath::Max(1.f, float(Montage->GetSamplingFrameRate().AsDecimal()));
    if (!FMath::IsNearlyEqual(Old->GetPlayLength(), New->GetPlayLength(), Frame * .5f))
        return Say(FString::Printf(TEXT("headbutt: new animation is %.2fs, old %.2fs - not swapped (times would all shift)"),
                                   New->GetPlayLength(), Old->GetPlayLength())), 1;
    TArray<FAnimNotifyEvent*> Damage;
    for (FAnimNotifyEvent& Event : Montage->Notifies)
        if (Event.NotifyStateClass && Event.NotifyStateClass->GetClass()->GetName().StartsWith(TEXT("Notify_Damage")))
            Damage.Add(&Event);
    if (Damage.Num() != 1)
        return Say(FString::Printf(TEXT("headbutt: %d damage windows, expected 1 - not swapped"), Damage.Num())), 1;
    const float OldStart = Damage[0]->GetTriggerTime(), OldEnd = Damage[0]->GetEndTriggerTime();
    if (!bWrite)
        return Say(FString::Printf(TEXT("headbutt: would play %s, hit %.2f-%.2f -> %.2f-%.2f"), *New->GetName(), OldStart, OldEnd,
                                   NewHitStart, NewHitEnd)), 0;

    BackupFile(FPackageName::LongPackageNameToFilename(Montage->GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension()));
    Montage->Modify();
    for (FAnimSegment* Segment : Segments)
    {
        Segment->SetAnimReference(New);
        Segment->AnimStartTime = 0.f;
        Segment->AnimEndTime = New->GetPlayLength();
    }
    const auto Near = [](float A, float B) { return FMath::IsNearlyEqual(A, B, .02f); };
    for (FAnimNotifyEvent& Event : Montage->Notifies)
    {
        float Start = Event.GetTriggerTime();
        float End = Event.NotifyStateClass ? Event.GetEndTriggerTime() : Start;
        const FString Class = Event.NotifyStateClass ? Event.NotifyStateClass->GetClass()->GetName() : FString();
        if (&Event == Damage[0])
            Start = NewHitStart, End = NewHitEnd;
        else if ((Cast<UVTGAttackWarningNotify>(Event.NotifyStateClass) || Class == TEXT("VTGInterruptibleNotify")) && Near(End, OldStart))
            End = NewHitStart;
        else if (auto* FX = Cast<UVTGAttackEffectNotify>(Event.Notify))
        {
            FX->Modify();
            if (FX->Effect == Splash && Near(Start, OldStart - 2.f * Frame))
                Start = NewHitStart - 2.f * Frame;
            else if (FX->Effect == Aura && Near(Start + FX->ActiveSeconds, OldEnd))
                FX->ActiveSeconds = NewHitEnd - Start;
        }
        else if (Cast<UAnimNotify_PlaySound>(Event.Notify) && Start > OldStart - .01f && Start < OldEnd)
            Start += NewHitStart - OldStart;
        Event.Link(Montage, Start); // re-linked either way: the old links point at the old animation
        if (Event.NotifyStateClass)
        {
            Event.SetDuration(End - Start);
            Event.EndLink.Link(Montage, End);
        }
    }
    if (!SaveMontage(Montage))
        return Say(TEXT("save FAILED: headbutt montage")), 2;
    Say(FString::Printf(TEXT("headbutt: now plays %s, hit %.2f-%.2f -> %.2f-%.2f, effects and sounds moved with it"), *New->GetName(),
                        OldStart, OldEnd, NewHitStart, NewHitEnd));
    return 0;
}

/** Hitboxes to the size they were authored at, and the headbutt only chosen when it can land (see HeadbuttMaxDistance). */
int32 HeadbuttReach(bool bWrite)
{
    // 1. The sewer boss's own "head" shapes (the Combat Lab child inherits them).
    auto* Boss = LoadObject<UBlueprint>(nullptr, TEXT("/Game/Characters/Monster/SeaMonsterBoss/BP_Boss_SeaMonster_L3Sewer"));
    if (!Boss || !Boss->SimpleConstructionScript)
        return Say(TEXT("no sewer boss Blueprint")), 1;
    TArray<UShapeComponent*> Shapes;
    for (USCS_Node* Node : Boss->SimpleConstructionScript->GetAllNodes())
        if (auto* Shape = Node ? Cast<UShapeComponent>(Node->ComponentTemplate) : nullptr; Shape && Shape->ComponentTags.Contains(TEXT("head")))
        {
            Shapes.Add(Shape);
            Say(FString::Printf(TEXT("head hitbox %s on %s: radius %.0f, absolute scale %d"), *Node->GetVariableName().ToString(),
                                *Node->AttachToName.ToString(), Shape->IsA<USphereComponent>() ? CastChecked<USphereComponent>(Shape)->GetUnscaledSphereRadius() : -1.f, Shape->IsUsingAbsoluteScale()));
        }
    if (Shapes.IsEmpty())
        return Say(TEXT("sewer boss has no \"head\" hitboxes")), 1;
    if (bWrite && Shapes.ContainsByPredicate([](const UShapeComponent* S) { return !S->IsUsingAbsoluteScale(); }))
    {
        BackupFile(FPackageName::LongPackageNameToFilename(Boss->GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension()));
        for (UShapeComponent* Shape : Shapes)
        {
            Shape->Modify();
            Shape->SetUsingAbsoluteScale(true);
        }
        FBlueprintEditorUtils::MarkBlueprintAsModified(Boss);
        FKismetEditorUtilities::CompileBlueprint(Boss, EBlueprintCompileOptions::SkipSave);
        if (!SaveAsset(Boss))
            return Say(TEXT("save FAILED: sewer boss")), 2;
        Say(TEXT("head hitboxes: absolute scale (were 100x through the bones)"));
    }

    // 2. When the toolkit may pick it: distance and direction from the phase table's Targeting.
    auto* Table = LoadObject<UDataTable>(nullptr, PhasesPath);
    uint8* Row = Table ? Table->FindRowUnchecked(BossRow) : nullptr;
    const auto* List = Row ? CastField<FArrayProperty>(FieldOf(Table->RowStruct, TEXT("Abilities"))) : nullptr;
    const auto* Item = List ? CastField<FStructProperty>(List->Inner) : nullptr;
    const FProperty* NameField = Item ? FieldOf(Item->Struct, TEXT("AbilityName")) : nullptr;
    const auto* TargetingField = Item ? CastField<FStructProperty>(FieldOf(Item->Struct, TEXT("Targeting"))) : nullptr;
    FProperty* MaxField = TargetingField ? FieldOf(TargetingField->Struct, TEXT("MaxDistance")) : nullptr;
    FProperty* DirectionField = TargetingField ? FieldOf(TargetingField->Struct, TEXT("DirectionCondition")) : nullptr;
    auto* MaxNumber = CastField<FNumericProperty>(MaxField);
    const UEnum* Directions = nullptr;
    if (const auto* AsByte = CastField<FByteProperty>(DirectionField))
        Directions = AsByte->Enum;
    else if (const auto* AsEnum = CastField<FEnumProperty>(DirectionField))
        Directions = AsEnum->GetEnum();
    if (!NameField || !MaxNumber || !Directions)
        return Say(TEXT("headbutt Targeting fields not found in DT_SeaMonster_Phases")), 1;
    const int64 Front = Directions->GetValueByNameString(TEXT("NewEnumerator1"));
    if (Directions->GetDisplayNameTextByValue(Front).ToString() != TEXT("Front"))
        return Say(TEXT("E_DirectionConditions value 1 is no longer Front - not written")), 1;

    FScriptArrayHelper Abilities(List, List->ContainerPtrToValuePtr<void>(Row));
    for (int32 Index = 0; Index < Abilities.Num(); ++Index)
    {
        void* Entry = Abilities.GetRawPtr(Index);
        FString Name;
        NameField->ExportTextItem_InContainer(Name, Entry, nullptr, nullptr, PPF_None);
        if (Name.TrimQuotes() != HeadbuttName)
            continue;
        void* Targeting = TargetingField->ContainerPtrToValuePtr<void>(Entry);
        void* Max = MaxNumber->ContainerPtrToValuePtr<void>(Targeting);
        uint8* Direction = DirectionField->ContainerPtrToValuePtr<uint8>(Targeting);
        const double MaxNow = MaxNumber->IsFloatingPoint() ? MaxNumber->GetFloatingPointPropertyValue(Max) : double(MaxNumber->GetSignedIntPropertyValue(Max));
        Say(FString::Printf(TEXT("headbutt targeting: up to %.0f cm, direction %s"), MaxNow,
                            *Directions->GetDisplayNameTextByValue(*Direction).ToString()));
        // Only the values this tool knows were there before; anything else is someone's tuning.
        if (!bWrite || !FMath::IsNearlyEqual(MaxNow, HeadbuttOldMaxDistance, .5) || *Direction != 0)
            return 0;
        BackupFile(FPackageName::LongPackageNameToFilename(Table->GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension()));
        Table->Modify();
        MaxNumber->SetFloatingPointPropertyValue(Max, HeadbuttMaxDistance);
        *Direction = uint8(Front);
        Table->MarkPackageDirty();
        if (!SaveAsset(Table))
            return Say(TEXT("save FAILED: phases table")), 2;
        Say(FString::Printf(TEXT("headbutt targeting: up to %.0f cm, only with Sa in front"), HeadbuttMaxDistance));
        return 0;
    }
    return Say(TEXT("no Headbutt entry in DT_SeaMonster_Phases")), 1;
}

// ---- Combat Lab copy -------------------------------------------------------------------------------

const TCHAR* SewerBossPath = TEXT("/Game/Characters/Monster/SeaMonsterBoss/BP_Boss_SeaMonster_L3Sewer");
const TCHAR* LabBossPath = TEXT("/Game/Characters/Monster/SeaMonsterBoss/BP_Boss_SeaMonster_CombatLab");
const TCHAR* LabMapPath = TEXT("/Game/ThirdPerson/Maps/CombatLab/CombatLab1");
/** E_CombatTrigger: 0 After Spawn, 1 On Sight, 2 Take Damage. Checked by display name before writing. */
constexpr uint8 OnSight = 1;

bool SaveAsset(UObject* Asset)
{
    UPackage* Package = Asset->GetOutermost();
    const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    Args.SaveFlags = SAVE_NoError;
    return UPackage::SavePackage(Package, Asset, *File, Args);
}

void BackupFile(const FString& File)
{
    const FString Copy = FPaths::ProjectDir() / TEXT("Scripts/EyedNest/Backup") / FPaths::GetCleanFilename(File);
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Copy), true);
    if (!IFileManager::Get().FileExists(*Copy))
        IFileManager::Get().Copy(*Copy, *File);
}

/** The inherited SCS node (declared anywhere up the chain) whose component passes Test. */
USCS_Node* InheritedNode(const UBlueprint* Blueprint, TFunctionRef<bool(const UClass*)> Test)
{
    for (const UClass* Class = Blueprint->GeneratedClass; Class; Class = Class->GetSuperClass())
        if (const auto* Owner = Cast<UBlueprint>(Class->ClassGeneratedBy); Owner && Owner->SimpleConstructionScript)
            for (USCS_Node* Node : Owner->SimpleConstructionScript->GetAllNodes())
                if (Node && Node->ComponentClass && Test(Node->ComponentClass))
                    return Node;
    return nullptr;
}

/** This Blueprint's own override of an inherited component (made if missing when bWrite), else what it inherits. */
UActorComponent* Template(UBlueprint* Blueprint, USCS_Node* Node, bool bWrite)
{
    if (!Node)
        return nullptr;
    if (!bWrite)
        return Node->GetActualComponentTemplate(CastChecked<UBlueprintGeneratedClass>(Blueprint->GeneratedClass));
    auto* Handler = Blueprint->GetInheritableComponentHandler(true);
    const FComponentKey Key(Node);
    UActorComponent* Override = Handler->GetOverridenComponentTemplate(Key);
    return Override ? Override : Handler->CreateOverridenComponentTemplate(Key);
}

FByteProperty* TriggerField(const UActorComponent* Behavior)
{
    return Behavior ? FindFProperty<FByteProperty>(Behavior->GetClass(), TEXT("CombatTrigger")) : nullptr;
}

/**
 * BP_Boss_SeaMonster_CombatLab: a child of the sewer boss for the test map. The sewer boss starts unhittable and
 * waits for "Take Damage", because the level script (UVTGSewerEncounterComponent::StartBossEncounter) opens the
 * fight; CombatLab has no such script, so there it never fights. The child differs in exactly three things:
 * starts the fight On Sight, is hittable from the start, and its death does not end the sewer fight
 * (FinishSewerCombat would write L3SewerBossDefeated into the save). Everything else is inherited.
 */
int32 Lab(bool bWrite)
{
    auto* Parent = LoadObject<UBlueprint>(nullptr, SewerBossPath);
    if (!Parent)
        return Say(TEXT("no sewer boss Blueprint")), 1;
    auto* Child = LoadObject<UBlueprint>(nullptr, LabBossPath);
    if (!Child && bWrite)
    {
        UPackage* Package = CreatePackage(LabBossPath);
        Child = FKismetEditorUtilities::CreateBlueprint(Parent->GeneratedClass, Package, FName(FPaths::GetBaseFilename(LabBossPath)), BPTYPE_Normal,
                                                        UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
        FAssetRegistryModule::AssetCreated(Child);
        Say(TEXT("created BP_Boss_SeaMonster_CombatLab"));
    }
    if (!Child)
        return Say(TEXT("no BP_Boss_SeaMonster_CombatLab yet (add -Lab -Apply to make it)")), 0;
    if (Child->ParentClass != Parent->GeneratedClass)
        return Say(TEXT("BP_Boss_SeaMonster_CombatLab is not a child of the sewer boss - left alone")), 1;

    USCS_Node* BehaviorNode = InheritedNode(Child, [](const UClass* C) { return FindFProperty<FByteProperty>(C, TEXT("CombatTrigger")) != nullptr; });
    USCS_Node* FeedbackNode = InheritedNode(Child, [](const UClass* C) { return C->IsChildOf(UVTGEnemyFeedbackComponent::StaticClass()); });
    UActorComponent* Behavior = Template(Child, BehaviorNode, bWrite);
    auto* Feedback = Cast<UVTGEnemyFeedbackComponent>(Template(Child, FeedbackNode, bWrite));
    FByteProperty* Trigger = TriggerField(Behavior);
    if (!Trigger || !Feedback)
        return Say(TEXT("boss behaviour / enemy feedback component not found")), 1;
    if (!Trigger->Enum || Trigger->Enum->GetDisplayNameTextByValue(OnSight).ToString() != TEXT("On Sight"))
        return Say(TEXT("E_CombatTrigger value 1 is no longer On Sight - not written")), 1;
    auto* Default = CastChecked<AActor>(Child->GeneratedClass->GetDefaultObject());

    if (bWrite)
    {
        Behavior->Modify();
        Trigger->SetPropertyValue_InContainer(Behavior, OnSight);
        Feedback->Modify();
        Feedback->bEndsSewerCombatOnDeath = false;
        FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Child);
        FKismetEditorUtilities::CompileBlueprint(Child, EBlueprintCompileOptions::SkipSave);
        Default = CastChecked<AActor>(Child->GeneratedClass->GetDefaultObject());
        Default->SetCanBeDamaged(true);
        Child->MarkPackageDirty();
        if (!SaveAsset(Child))
            return Say(TEXT("save FAILED: BP_Boss_SeaMonster_CombatLab")), 2;
        Behavior = Template(Child, BehaviorNode, false);
        Feedback = Cast<UVTGEnemyFeedbackComponent>(Template(Child, FeedbackNode, false));
    }
    const uint8 Now = Trigger->GetPropertyValue_InContainer(Behavior);
    Say(FString::Printf(TEXT("lab boss: CombatTrigger %s, hittable %d, ends sewer fight on death %d"),
                        *Trigger->Enum->GetDisplayNameTextByValue(Now).ToString(), Default->CanBeDamaged(), Feedback->bEndsSewerCombatOnDeath));

    // The placed boss in CombatLab1: still the sewer one -> replace it with the lab one, same place and name.
    UWorld* World = UEditorLoadingAndSavingUtils::LoadMap(LabMapPath);
    if (!World)
        return Say(TEXT("could not load CombatLab1")), 1;
    TArray<AActor*> Sewer, Lab;
    for (AActor* Actor : World->PersistentLevel->Actors)
        if (Actor && Actor->GetClass() == Parent->GeneratedClass)
            Sewer.Add(Actor);
        else if (Actor && Actor->GetClass() == Child->GeneratedClass)
            Lab.Add(Actor);
    Say(FString::Printf(TEXT("CombatLab1: %d sewer boss(es), %d lab boss(es)"), Sewer.Num(), Lab.Num()));
    if (!bWrite || Sewer.IsEmpty())
        return 0;
    BackupFile(FPackageName::LongPackageNameToFilename(LabMapPath, FPackageName::GetMapPackageExtension()));
    for (AActor* Old : Sewer)
    {
        FActorSpawnParameters Spawn;
        Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        AActor* New = World->SpawnActor(Child->GeneratedClass, &Old->GetActorTransform(), Spawn);
        if (!New)
            return Say(TEXT("spawn FAILED")), 2;
        const FString Label = Old->GetActorLabel();
        const FName Folder = Old->GetFolderPath();
        UActorComponent* OldBehavior = Old->FindComponentByClass(Behavior->GetClass());
        Say(FString::Printf(TEXT("replacing %s (it had CombatTrigger %d, hittable %d)"), *Label,
                            OldBehavior ? int32(Trigger->GetPropertyValue_InContainer(OldBehavior)) : -1, Old->CanBeDamaged()));
        World->EditorDestroyActor(Old, true);
        New->SetActorLabel(Label.Replace(TEXT("L3Sewer"), TEXT("CombatLab")));
        New->SetFolderPath(Folder);
    }
    if (!UEditorLoadingAndSavingUtils::SaveMap(World, LabMapPath))
        return Say(TEXT("save FAILED: CombatLab1")), 2;
    Say(TEXT("CombatLab1 saved"));
    return 0;
}
} // namespace VTGEyedNest

int32 UVTGEyedNestCommandlet::Main(const FString& Params)
{
    const bool bApply = FParse::Param(*Params, TEXT("Apply"));
    if (FParse::Param(*Params, TEXT("Lab")))
        return VTGEyedNest::Lab(bApply);
    if (const int32 Result = VTGEyedNest::Run(bApply))
        return Result;
    return VTGEyedNest::Moves(bApply);
}
