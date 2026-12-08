#include "VTGComboCommandlet.h"
#include "VTGComboRegression.h"
#include "VTGComboList.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "Combat/VTGActionWindowNotify.h"
#include "Combat/VTGHitEffectNotify.h"
#include "NiagaraSystem.h"
#include "Combat/VTGComboTree.h"
#include "Combat/VTGCombatComponent.h"
#include "Combat/VTGCombatPresentation.h"
#include "Combat/VTGCombatStatics.h"
#include "Combat/VTGChargeHoldNotify.h"
#include "Combat/VTGFistWindComponent.h"
#include "Combat/VTGStateCue.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Factories/AnimMontageFactory.h"
#include "HAL/FileManager.h"
#include "Rendering/PositionVertexBuffer.h"
#include "StaticMeshResources.h"
#include "UI/VTGActionHUD.h"
#include "IAssetTools.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "K2Node_CallFunction.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_Knot.h"
#include "K2Node_Self.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/SavePackage.h"
#include "UObject/UnrealType.h"

extern int32 VTGRunComboRegression();

namespace VTGCombo
{
using namespace VTGComboAssets;

const FString Marker = TEXT("VTG combo v2");

// =================================================================================================
//  The trees, as first authored. After -Apply they live in the assets; edit those, not this.
// =================================================================================================

struct FMoveSpec
{
    const TCHAR* Id;
    EVTGAttackInput Input;
    const TCHAR* Montage;
    TArray<FName> Next;
    /** Where the Attack window opens when this pass first authors it, in montage seconds; < 0 = by rule. */
    float AttackAt = -1.f;
    /** A heavy finisher: gets the heavy impact effect. */
    bool bHeavy = false;
    /** Attack type, by name in the tree's AttackTypes. */
    const TCHAR* Type = TEXT("");
    /** The Next list this move had before the v3 rules; a tree still holding it untouched is moved to Next. */
    TArray<FName> Was;
    /**
     * The joint the impact bar reads as the striking point, when the animation cannot say it: a weapon
     * strikes with a socket on the weapon's own mesh, which no skeleton knows about. Empty = work it
     * out from the animation (a fist, a foot).
     */
    const TCHAR* HitJoint = nullptr;
};
const TCHAR* Kick = TEXT("/Game/Characters/Sa/Anm/Combat/Kick/KickCombo/");
const TCHAR* Hammer = TEXT("/Game/Characters/Sa/Anm/Sa_Hammer/Combo/");
/** Montages shared with another tree are written absolute; everything else hangs off its tree's root. */
FString MontagePath(const TCHAR* Root, const TCHAR* Spec)
{
    return Spec && *Spec == TEXT('/') ? FString(Spec) : FString(Root) + Spec;
}
/** The socket on a hammer's own static mesh that its head sits on. One name for every hammer. */
const TCHAR* HammerHeadSocket = TEXT("Head");

/**
 * L is three moves deep, R two. Each press goes one level deeper in its own column; R02 is the kick
 * finisher, so R after any punch lands there. L03 and R02 are finishers: the next press starts over.
 */
TArray<FMoveSpec> UnarmedMoves()
{
    const EVTGAttackInput L = EVTGAttackInput::Left, R = EVTGAttackInput::Right;
    return {
        // Same button moves its own chain on; the other button starts its chain from the first move.
        // A finisher (L03, R02) cannot be cancelled by its own button.
        {TEXT("L01"), L, TEXT("FistFight/ANM_Sa_FightFist09_Inplace_Montage"), {TEXT("L02"), TEXT("R01")}, -1.f, false,
         TEXT("LeftLight"), {TEXT("L02"), TEXT("R02")}},
        {TEXT("L02"), L, TEXT("FistFight/ANM_Sa_FistFight0"), {TEXT("L03"), TEXT("R01")}, -1.f, false, TEXT("LeftLight"),
         {TEXT("L03"), TEXT("R02")}},
        {TEXT("L03"), L, TEXT("FistFight/ANM_Sa_FightFist03_Inplace1_Montage"), {TEXT("R01")}, -1.f, true, TEXT("LeftHeavy"), {}},
        {TEXT("R01"), R, TEXT("Kick/KickCombo/Combat_Sa_Kick_Combo02_1_Inplace_Montage"), {TEXT("R02"), TEXT("L01")}, .38f,
         false, TEXT("RightLight"), {TEXT("R02"), TEXT("L02")}},
        {TEXT("R02"), R, TEXT("Kick/KickCombo/Combat_Sa_Kick_Combo02_2_Inplace_Montage"), {TEXT("L01")}, -1.f, true,
         TEXT("RightHeavy"), {}},
    };
}
/**
 * The hammer replaces her fists, not her feet: the left button swings it, the right button is the
 * same kick she throws bare-handed, playing the same two montages. So the kick's timing is authored
 * once (on those montages) and read by both trees, while what a kick costs an enemy is a row in each
 * tree - the same name in both, two rows, because a tree answers for its own weapon on its own.
 *
 * The chain crosses: a swing can be taken over by a kick and a kick by a swing, exactly as the punch
 * and the kick already do. H03 and R02 are finishers, each the end of its own button.
 */
TArray<FMoveSpec> HammerMoves()
{
    const EVTGAttackInput L = EVTGAttackInput::Left, R = EVTGAttackInput::Right;
    return {
        {TEXT("H01"), L, TEXT("Hammer_Attack_2Combo_1_Root_Montage"), {TEXT("H02"), TEXT("R01")}, -1.f, false,
         TEXT("HammerLight"), {TEXT("H02")}, HammerHeadSocket},
        {TEXT("H02"), L, TEXT("Hammer_Attack_2Combo_2_Root_Montage"), {TEXT("H03"), TEXT("R01")}, -1.f, false,
         TEXT("HammerLight"), {TEXT("H03")}, HammerHeadSocket},
        {TEXT("H03"), L, TEXT("Hammer_Attack_Infinite_1_Montage"), {TEXT("R01")}, -1.f, true, TEXT("HammerHeavy"), {},
         HammerHeadSocket},
        {TEXT("R01"), R, TEXT("/Game/Characters/Sa/Anm/Combat/Kick/KickCombo/Combat_Sa_Kick_Combo02_1_Inplace_Montage"),
         {TEXT("R02"), TEXT("H01")}, .38f, false, TEXT("RightLight"), {}},
        {TEXT("R02"), R, TEXT("/Game/Characters/Sa/Anm/Combat/Kick/KickCombo/Combat_Sa_Kick_Combo02_2_Inplace_Montage"),
         {TEXT("H01")}, -1.f, true, TEXT("RightHeavy"), {}},
    };
}
/** The right-button kick combo; each sequence gets a montage next to it. */
const TCHAR* KickSequences[] = {TEXT("Combat_Sa_Kick_Combo02_1_Inplace"), TEXT("Combat_Sa_Kick_Combo02_2_Inplace")};
/** The punch montage the kicks copy their damage notify and blend times from. */
const TCHAR* ReferencePunch = TEXT("/Game/Characters/Sa/Anm/Combat/FistFight/ANM_Sa_FightFist09_Inplace_Montage");
/**
 * On a dodge montage the Dodge bar is also the re-dodge lock: no new dodge until the old one reaches
 * the bar. First authored at this fraction of the montage - well after the i-frames, so dodges cannot
 * be chained into permanent invincibility. Drag it by hand from there.
 */
constexpr float RedodgeFraction = .75f;

// =================================================================================================
//  Small helpers
// =================================================================================================

FString Report;
void Say(const FString& Line)
{
    UE_LOG(LogTemp, Display, TEXT("COMBO %s"), *Line);
    Report += Line + TEXT("\n");
}

template <class T> T* Load(const FString& Path)
{
    const FString Object = Path.Contains(TEXT(".")) ? Path : Path + TEXT(".") + FPackageName::GetShortName(Path);
    return LoadObject<T>(nullptr, *Object);
}

void Backup(UObject* Object)
{
    const FString File = FPackageName::LongPackageNameToFilename(Object->GetOutermost()->GetName(),
                                                                FPackageName::GetAssetPackageExtension());
    const FString To = FPaths::ProjectDir() / TEXT("Scripts/Combo/Backup") / FPaths::GetCleanFilename(File);
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(To), true);
    // The first backup wins: it is the state before this pass ever ran, which is the one worth keeping.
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
    const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
    const bool bSaved = UPackage::SavePackage(Package, Object, *File, Args);
    Say(FString::Printf(TEXT("%s %s"), bSaved ? TEXT("saved") : TEXT("COULD NOT SAVE"), *Package->GetName()));
    return bSaved;
}

FString ClassOf(const FAnimNotifyEvent& Event)
{
    const UObject* Kind = Event.NotifyStateClass ? (const UObject*)Event.NotifyStateClass : (const UObject*)Event.Notify;
    return Kind ? Kind->GetClass()->GetName() : Event.NotifyName.ToString();
}

const FAnimNotifyEvent* FindEvent(const UAnimMontage* Montage, const TCHAR* ClassName)
{
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
        if (ClassOf(Event) == ClassName)
            return &Event;
    return nullptr;
}

const FAnimNotifyEvent* FindIFrames(const UAnimMontage* Montage)
{
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
        if (Cast<UVTGDodgeInvincibleNotify>(Event.NotifyStateClass))
            return &Event;
    return nullptr;
}

void DumpMontage(const UAnimMontage* Montage)
{
    if (!Montage)
        return;
    Say(FString::Printf(TEXT("  montage %s length=%.3f rate=%.2f"), *Montage->GetName(), Montage->GetPlayLength(),
                        Montage->RateScale));
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
    {
        FString Label = ClassOf(Event);
        if (const auto* Bar = Cast<UVTGActionWindowNotify>(Event.NotifyStateClass))
            Label = Bar->GetNotifyName_Implementation();
        Say(FString::Printf(TEXT("      %-28s %.3f -> %.3f"), *Label, Event.GetTriggerTime(), Event.GetEndTriggerTime()));
    }
}

// =================================================================================================
//  Kick montages
// =================================================================================================

/**
 * When the kick lands: the frame the striking foot is furthest from the pelvis, in component space.
 * An estimate to start from, not a measurement - the damage bar is meant to be dragged by hand.
 */
float EstimateStrike(UAnimSequence* Sequence)
{
    const float Length = Sequence->GetPlayLength();
    const USkeleton* Skeleton = Sequence->GetSkeleton();
    if (!Skeleton)
        return Length * .4f;
    const FReferenceSkeleton& Bones = Skeleton->GetReferenceSkeleton();
    const int32 Pelvis = Bones.FindBoneIndex(TEXT("Pelvis"));
    const int32 Feet[] = {Bones.FindBoneIndex(TEXT("ball_l")), Bones.FindBoneIndex(TEXT("ball_r"))};
    if (Pelvis == INDEX_NONE || Feet[0] == INDEX_NONE || Feet[1] == INDEX_NONE)
        return Length * .4f;
    auto ComponentSpace = [&](int32 Bone, double Time)
    {
        FTransform Total = FTransform::Identity;
        for (int32 Each = Bone; Each != INDEX_NONE; Each = Bones.GetParentIndex(Each))
        {
            FTransform Local;
            Sequence->GetBoneTransform(Local, FSkeletonPoseBoneIndex(Each), Time, false);
            Total = Total * Local;
        }
        return Total.GetLocation();
    };
    float Best = Length * .4f, Reach = -1.f;
    // Skip the wind-up and the recovery: the reach that matters is the one in the middle of the move.
    for (float Time = Length * .15f; Time <= Length * .8f; Time += 1.f / 60.f)
        for (int32 Foot : Feet)
        {
            const float Distance = FVector::Dist(ComponentSpace(Foot, Time), ComponentSpace(Pelvis, Time));
            if (Distance > Reach)
            {
                Reach = Distance;
                Best = Time;
            }
        }
    return Best;
}

UAnimMontage* EnsureKickMontage(const TCHAR* SequenceName, bool bApply)
{
    const FString Path = FString(Kick) + SequenceName + TEXT("_Montage");
    if (auto* Existing = Load<UAnimMontage>(Path))
        return Existing;
    auto* Sequence = Load<UAnimSequence>(FString(Kick) + SequenceName);
    if (!Sequence)
    {
        Say(FString::Printf(TEXT("MISSING kick sequence %s%s"), Kick, SequenceName));
        return nullptr;
    }
    if (!bApply)
    {
        Say(FString::Printf(TEXT("would create %s"), *Path));
        return nullptr;
    }
    auto* Factory = NewObject<UAnimMontageFactory>();
    Factory->SourceAnimation = Sequence;
    IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
    auto* Montage = Cast<UAnimMontage>(Tools.CreateAsset(FPackageName::GetShortName(Path),
                                                         FPackageName::GetLongPackagePath(Path),
                                                         UAnimMontage::StaticClass(), Factory));
    if (!Montage)
    {
        Say(FString::Printf(TEXT("COULD NOT create %s"), *Path));
        return nullptr;
    }
    // Same feel at the seams as the punches they chain with.
    auto* Punch = Load<UAnimMontage>(ReferencePunch);
    if (Punch)
    {
        Montage->BlendIn = Punch->BlendIn;
        Montage->BlendOut = Punch->BlendOut;
        Montage->BlendOutTriggerTime = Punch->BlendOutTriggerTime;
    }
    // The hit: a copy of the punch's own damage window (the Boss AI Toolkit's Notify_Damage), moved
    // to where the foot is furthest out. DealPunchDmg is called when it opens.
    const FAnimNotifyEvent* Damage = Punch ? FindEvent(Punch, TEXT("Notify_Damage_C")) : nullptr;
    if (Damage)
    {
        const float Strike = EstimateStrike(Sequence);
        FAnimNotifyEvent Copy = *Damage;
        Copy.NotifyStateClass = DuplicateObject(Damage->NotifyStateClass.Get(), Montage);
        Copy.Notify = nullptr;
        Copy.Guid = FGuid::NewGuid();
        Copy.TrackIndex = 0;
        const float Start = FMath::Max(0.f, Strike - .05f);
        const float End = FMath::Min(Montage->GetPlayLength(), Strike + .07f);
        Copy.Link(Montage, Start);
        Copy.SetDuration(End - Start);
        Copy.EndLink.Link(Montage, End);
        Montage->Notifies.Add(Copy);
        Say(FString::Printf(TEXT("%s: damage window %.3f -> %.3f (estimated strike %.3f; drag it if it is off)"),
                            *Montage->GetName(), Start, End, Strike));
    }
    else
    {
        Say(FString::Printf(TEXT("%s: NO damage window - the reference punch has no Notify_Damage to copy"),
                            *Montage->GetName()));
    }
    Montage->SortNotifies();
    Montage->PostEditChange();
    Save(Montage);
    return Montage;
}

// =================================================================================================
//  Windows
// =================================================================================================

FName TrackName(EVTGActionWindow Window)
{
    switch (Window)
    {
    case EVTGActionWindow::Buffer:
        return TEXT("1 Buffer");
    case EVTGActionWindow::Attack:
        return TEXT("2 Attack");
    case EVTGActionWindow::Dodge:
        return TEXT("3 Dodge");
    default:
        return TEXT("4 Move");
    }
}

int32 EnsureTrack(UAnimMontage* Montage, FName Name)
{
#if WITH_EDITORONLY_DATA
    for (int32 Index = 0; Index < Montage->AnimNotifyTracks.Num(); ++Index)
        if (Montage->AnimNotifyTracks[Index].TrackName == Name)
            return Index;
    return Montage->AnimNotifyTracks.Add(FAnimNotifyTrack(Name, FLinearColor::White));
#else
    return 0;
#endif
}

void AddWindow(UAnimMontage* Montage, EVTGActionWindow Window, float Start, float End)
{
    Start = FMath::Clamp(Start, 0.f, Montage->GetPlayLength());
    End = FMath::Clamp(End, Start + .01f, Montage->GetPlayLength());
    auto* Bar = NewObject<UVTGActionWindowNotify>(Montage, NAME_None, RF_Transactional);
    Bar->Window = Window;
    Bar->PostEditChange(); // picks the bar colour for its kind
    FAnimNotifyEvent Event;
    Event.NotifyStateClass = Bar;
    Event.NotifyName = FName(*Bar->GetNotifyName_Implementation());
    Event.TrackIndex = EnsureTrack(Montage, TrackName(Window));
    Event.Guid = FGuid::NewGuid();
    Event.Link(Montage, Start);
    Event.SetDuration(End - Start);
    Event.EndLink.Link(Montage, End);
    Montage->Notifies.Add(Event);
}

/**
 * The first authoring of a montage's four windows, from what the montage already says:
 *   attack moves - Buffer from the hit, Attack where the old ANS_ComboWindow opened (so the rhythm she
 *                  has now is kept), Dodge once the hit is over, Move a little after Attack;
 *   dodges       - Buffer from the i-frames, Attack and Move where the existing Dodge bar opens.
 * Only kinds the montage is missing are added, so a bar someone dragged by hand is never moved.
 */
bool AuthorWindows(UAnimMontage* Montage, bool bApply, bool bReset, float AttackAt = -1.f)
{
    if (!Montage)
        return false;
    const float Length = Montage->GetPlayLength();
    TMap<EVTGActionWindow, TPair<float, float>> Wanted;
    TArray<EVTGActionWindow> Stale; // bars still at an old generated default, safe to re-place
    if (const FAnimNotifyEvent* IFrames = FindIFrames(Montage))
    {
        const float Recovery = IFrames->GetEndTriggerTime();
        const float Redodge = FMath::Max(Recovery, Length * RedodgeFraction);
        Wanted.Add(EVTGActionWindow::Buffer, MakeTuple(IFrames->GetTriggerTime(), Length));
        Wanted.Add(EVTGActionWindow::Attack, MakeTuple(Recovery, Length));
        Wanted.Add(EVTGActionWindow::Dodge, MakeTuple(Redodge, Length));
        Wanted.Add(EVTGActionWindow::Move, MakeTuple(Recovery, Length));
        // The first version put the Dodge bar where the i-frames end, which let dodges chain end to end.
        float Start = 0.f, End = 0.f;
        if (UVTGActionWindowNotify::FindWindow(Montage, EVTGActionWindow::Dodge, Start, End) &&
            FMath::IsNearlyEqual(Start, Recovery, .002f) && !FMath::IsNearlyEqual(Start, Redodge, .002f))
            Stale.Add(EVTGActionWindow::Dodge);
    }
    else
    {
        const FAnimNotifyEvent* Hit = FindEvent(Montage, TEXT("Notify_Damage_C"));
        const FAnimNotifyEvent* Combo = FindEvent(Montage, TEXT("ANS_ComboWindow_C"));
        const float HitStart = Hit ? Hit->GetTriggerTime() : Length * .25f;
        const float HitEnd = Hit ? Hit->GetEndTriggerTime() : Length * .35f;
        float AttackStart = AttackAt >= 0.f ? AttackAt : Combo ? Combo->GetTriggerTime() : HitEnd + .05f;
        // Re-deriving after the merge: the Attack bar itself is now where the combo window was.
        float Ignored = 0.f;
        if (!Combo && AttackAt < 0.f)
            UVTGActionWindowNotify::FindWindow(Montage, EVTGActionWindow::Attack, AttackStart, Ignored);
        Wanted.Add(EVTGActionWindow::Buffer, MakeTuple(FMath::Min(HitStart, AttackStart), Length));
        Wanted.Add(EVTGActionWindow::Attack, MakeTuple(AttackStart, Length));
        Wanted.Add(EVTGActionWindow::Dodge, MakeTuple(HitEnd, Length));
        Wanted.Add(EVTGActionWindow::Move, MakeTuple(FMath::Min(AttackStart + .2f, Length - .05f), Length));
        if (!Hit)
            Say(FString::Printf(TEXT("%s: no Notify_Damage - windows guessed from the length"), *Montage->GetName()));
    }

    TArray<EVTGActionWindow> Missing;
    for (const auto& Pair : Wanted)
    {
        float Start = 0.f, End = 0.f;
        if (bReset || Stale.Contains(Pair.Key) || !UVTGActionWindowNotify::FindWindow(Montage, Pair.Key, Start, End))
            Missing.Add(Pair.Key);
    }
    const bool bHasComboWindow = FindEvent(Montage, TEXT("ANS_ComboWindow_C")) != nullptr;
    if (Missing.IsEmpty() && !bHasComboWindow)
        return true;
    if (!bApply)
    {
        Say(FString::Printf(TEXT("%s: would add %d window(s)%s"), *Montage->GetName(), Missing.Num(),
                            bHasComboWindow ? TEXT(" and merge ANS_ComboWindow") : TEXT("")));
        return true;
    }
    Backup(Montage);
    Montage->Modify();
    // Never two bars of one kind: a reset clears the kinds it is about to write; a merge removes the
    // Blueprint combo window whose timing the Attack bar has now taken over.
    Montage->Notifies.RemoveAll(
        [&](const FAnimNotifyEvent& Event)
        {
            const auto* Bar = Cast<UVTGActionWindowNotify>(Event.NotifyStateClass);
            return (Bar && Missing.Contains(Bar->Window)) || ClassOf(Event) == TEXT("ANS_ComboWindow_C");
        });
    for (EVTGActionWindow Window : Missing)
        AddWindow(Montage, Window, Wanted[Window].Key, Wanted[Window].Value);
    Montage->SortNotifies();
#if WITH_EDITOR
    Montage->RefreshCacheData();
#endif
    Montage->PostEditChange();
    return Save(Montage);
}

// =================================================================================================
//  Effects: swing trail and impact
// =================================================================================================

const TCHAR* TrailSystem = TEXT("/Game/VFX/SlashTrail_SoftTofu/Niagara/NS_Trail_SaHit1.NS_Trail_SaHit1");
const TCHAR* HitSystems[] = {TEXT("/Game/VFX/SlashTrail_SoftTofu/Niagara/Sa_Hit1.Sa_Hit1"),   // hits 1 and 2
                             TEXT("/Game/VFX/SlashTrail_SoftTofu/Niagara/Sa_Hit2.Sa_Hit2")};  // hit 3 on
/** The engine's own "Timed Niagara Effect" notify state: attaches to a socket while the bar is open. */
const TCHAR* TimedNiagaraClass = TEXT("/Script/NiagaraAnimNotifies.AnimNotifyState_TimedNiagaraEffect");
/** How the trail first sits around the strike, in seconds: it draws the swing in and lingers a moment. */
constexpr float TrailLead = .18f, TrailTail = .06f;
/** How the impact bar first sits around the damage bar: a little early, and late enough for a slow trace. */
constexpr float HitLead = .05f, HitTail = .15f;

/**
 * Which joint lands the blow: of the hands and feet, the one moving fastest relative to the pelvis
 * just before Strike (montage seconds). Read from the animation, so a punch gets its fist and a kick
 * its foot without a table to keep in step.
 */
FName StrikingJoint(const UAnimMontage* Montage, float Strike)
{
    if (!Montage || Montage->SlotAnimTracks.IsEmpty() || Montage->SlotAnimTracks[0].AnimTrack.AnimSegments.IsEmpty())
        return NAME_None;
    const FAnimSegment& Segment = Montage->SlotAnimTracks[0].AnimTrack.AnimSegments[0];
    auto* Sequence = Cast<UAnimSequence>(Segment.GetAnimReference());
    const USkeleton* Skeleton = Sequence ? Sequence->GetSkeleton() : nullptr;
    if (!Skeleton)
        return NAME_None;
    const FReferenceSkeleton& Bones = Skeleton->GetReferenceSkeleton();
    auto Find = [&](const TArray<const TCHAR*>& Names)
    {
        for (const TCHAR* Name : Names)
            for (int32 Index = 0; Index < Bones.GetNum(); ++Index)
                if (Bones.GetBoneName(Index).ToString().Equals(Name, ESearchCase::IgnoreCase))
                    return Index;
        return int32(INDEX_NONE);
    };
    // Sa_Rig3 has no pelvis bone; the lowest spine joint is the body to measure the limbs against.
    const int32 Pelvis = Find({TEXT("pelvis"), TEXT("hips"), TEXT("spine_01_x"), TEXT("spine_01"), TEXT("root")});
    const int32 Joints[] = {Find({TEXT("hand_l")}), Find({TEXT("hand_r")}), Find({TEXT("foot_l"), TEXT("ball_l")}),
                            Find({TEXT("foot_r"), TEXT("ball_r")})};
    auto ComponentSpace = [&](int32 Bone, float MontageTime)
    {
        const double Time = Segment.ConvertTrackPosToAnimPos(MontageTime);
        FTransform Total = FTransform::Identity;
        for (int32 Each = Bone; Each != INDEX_NONE; Each = Bones.GetParentIndex(Each))
        {
            FTransform Local;
            Sequence->GetBoneTransform(Local, FSkeletonPoseBoneIndex(Each), Time, false);
            Total = Total * Local;
        }
        return Total.GetLocation();
    };
    int32 Best = INDEX_NONE;
    float Fastest = -1.f;
    const float Step = 1.f / 60.f;
    for (int32 Joint : Joints)
    {
        if (Joint == INDEX_NONE || Pelvis == INDEX_NONE)
            continue;
        float Travel = 0.f;
        for (float Time = FMath::Max(Step, Strike - .12f); Time <= Strike; Time += Step)
            Travel += FVector::Dist(ComponentSpace(Joint, Time) - ComponentSpace(Pelvis, Time),
                                    ComponentSpace(Joint, Time - Step) - ComponentSpace(Pelvis, Time - Step));
        if (Travel > Fastest)
        {
            Fastest = Travel;
            Best = Joint;
        }
    }
    return Best == INDEX_NONE ? NAME_None : Bones.GetBoneName(Best);
}

void AddBar(UAnimMontage* Montage, UAnimNotifyState* State, FName Track, float Start, float End)
{
    Start = FMath::Clamp(Start, 0.f, Montage->GetPlayLength());
    End = FMath::Clamp(End, Start + .01f, Montage->GetPlayLength());
    FAnimNotifyEvent Event;
    Event.NotifyStateClass = State;
    Event.NotifyName = FName(*State->GetNotifyName());
    Event.TrackIndex = EnsureTrack(Montage, Track);
    Event.Guid = FGuid::NewGuid();
    Event.Link(Montage, Start);
    Event.SetDuration(End - Start);
    Event.EndLink.Link(Montage, End);
    Montage->Notifies.Add(Event);
}

template <typename T> void SetByName(UObject* Object, const TCHAR* Name, const T& Value)
{
    if (FProperty* Property = Object->GetClass()->FindPropertyByName(Name))
        *Property->ContainerPtrToValuePtr<T>(Object) = Value;
    else
        Say(FString::Printf(TEXT("  %s has no property %s"), *Object->GetClass()->GetName(), Name));
}

/** The joint a timed Niagara bar is attached to. */
FName TrailSocket(const FAnimNotifyEvent& Event)
{
    UAnimNotifyState* State = Event.NotifyStateClass;
    const FProperty* Property = State ? State->GetClass()->FindPropertyByName(TEXT("SocketName")) : nullptr;
    return Property ? *Property->ContainerPtrToValuePtr<FName>(State) : NAME_None;
}

bool IsOurTrail(const FAnimNotifyEvent& Event, const UNiagaraSystem* Trail)
{
    const UAnimNotifyState* State = Event.NotifyStateClass;
    if (!State || State->GetClass()->GetPathName() != TimedNiagaraClass)
        return false;
    const FProperty* Property = State->GetClass()->FindPropertyByName(TEXT("Template"));
    return Property && *Property->ContainerPtrToValuePtr<UNiagaraSystem*>(const_cast<UAnimNotifyState*>(State)) == Trail;
}

/**
 * The swing trail on the striking joint, from the swing into the hit (every swing, hit or miss), and
 * the impact bar around the damage window (only a hit that lands plays it). Each is added only if the
 * montage does not have one yet, so a bar dragged by hand stays where it was put.
 */
/**
 * HitJoint overrides where the blow is struck from, for a weapon whose striking point is a socket on
 * the weapon's own mesh. The trail is left on the animation's own joint either way: it is attached to
 * the skeleton by the engine's notify, which knows nothing about what she is carrying.
 */
bool AuthorEffects(UAnimMontage* Montage, bool bHeavy, bool bApply, bool bReset, FName HitJoint = NAME_None)
{
    if (!Montage)
        return false;
    auto* Trail = LoadObject<UNiagaraSystem>(nullptr, TrailSystem);
    auto* Impact = LoadObject<UNiagaraSystem>(nullptr, HitSystems[bHeavy ? 1 : 0]);
    UClass* Timed = LoadClass<UAnimNotifyState>(nullptr, TimedNiagaraClass);
    if (!Trail || !Impact || !Timed)
    {
        Say(FString::Printf(TEXT("%s: MISSING trail=%d impact=%d timed-niagara=%d"), *Montage->GetName(), Trail != nullptr,
                            Impact != nullptr, Timed != nullptr));
        return false;
    }
    const FAnimNotifyEvent* Damage = FindEvent(Montage, TEXT("Notify_Damage_C"));
    const float Length = Montage->GetPlayLength();
    const float Strike = Damage ? Damage->GetTriggerTime() : Length * .3f;
    const float StrikeEnd = Damage ? Damage->GetEndTriggerTime() : Strike + .1f;
    // A trail on no joint at all is the first pass's miss (it looked for bones this rig does not have): redo it.
    const bool bHasTrail = Montage->Notifies.ContainsByPredicate(
        [&](const FAnimNotifyEvent& E) { return IsOurTrail(E, Trail) && !TrailSocket(E).IsNone(); });
    const bool bHasImpact = Montage->Notifies.ContainsByPredicate([](const FAnimNotifyEvent& E) { return Cast<UVTGHitEffectNotify>(E.NotifyStateClass) != nullptr; });
    if (bHasTrail && bHasImpact && !bReset)
        return true;
    const FName Joint = StrikingJoint(Montage, Strike);
    const FName Strikes = HitJoint.IsNone() ? Joint : HitJoint;
    if (!bApply)
    {
        Say(FString::Printf(TEXT("%s: would add%s%s on %s (trail %s)"), *Montage->GetName(),
                            bHasTrail && !bReset ? TEXT("") : TEXT(" trail"), bHasImpact && !bReset ? TEXT("") : TEXT(" impact"),
                            *Strikes.ToString(), *Joint.ToString()));
        return true;
    }
    Backup(Montage);
    Montage->Modify();
    Montage->Notifies.RemoveAll(
        [&](const FAnimNotifyEvent& E)
        {
            return (IsOurTrail(E, Trail) && (bReset || TrailSocket(E).IsNone())) ||
                   (bReset && Cast<UVTGHitEffectNotify>(E.NotifyStateClass));
        });
    if (bReset || !bHasTrail)
    {
        auto* State = NewObject<UAnimNotifyState>(Montage, Timed, NAME_None, RF_Transactional);
        SetByName<UNiagaraSystem*>(State, TEXT("Template"), Trail);
        SetByName<FName>(State, TEXT("SocketName"), Joint);
        SetByName<bool>(State, TEXT("bDestroyAtEnd"), false); // let the ribbon fade instead of popping
        AddBar(Montage, State, TEXT("5 Trail"), Strike - TrailLead, Strike + TrailTail);
    }
    for (FAnimNotifyEvent& Event : Montage->Notifies)
        if (auto* Existing = Cast<UVTGHitEffectNotify>(Event.NotifyStateClass); Existing && Existing->Socket.IsNone())
            Existing->Socket = Strikes;
    if (bReset || !bHasImpact)
    {
        auto* Bar = NewObject<UVTGHitEffectNotify>(Montage, NAME_None, RF_Transactional);
        Bar->System = Impact;
        Bar->Socket = Strikes;
        AddBar(Montage, Bar, TEXT("6 Hit VFX"), Strike - HitLead, StrikeEnd + HitTail);
    }
    Montage->SortNotifies();
#if WITH_EDITOR
    Montage->RefreshCacheData();
#endif
    Montage->PostEditChange();
    Say(FString::Printf(TEXT("%s: trail %.2f-%.2f on %s and %s on %s"), *Montage->GetName(), FMath::Max(0.f, Strike - TrailLead),
                        Strike + TrailTail, *Joint.ToString(), *Impact->GetName(), *Strikes.ToString()));
    return Save(Montage);
}

// =================================================================================================
//  Trees, input
// =================================================================================================

UVTGComboTree* EnsureTree(const TCHAR* Path, const TCHAR* Root, const TArray<FMoveSpec>& Specs,
                          const TArray<FName>& Openers, bool bApply, bool bReset)
{
    auto* Tree = Load<UVTGComboTree>(Path);
    if (Tree && !bReset)
        return Tree;
    if (!bApply)
    {
        Say(FString::Printf(TEXT("would %s %s"), Tree ? TEXT("rebuild") : TEXT("create"), Path));
        return Tree;
    }
    if (!Tree)
    {
        UPackage* Package = CreatePackage(Path);
        Tree = NewObject<UVTGComboTree>(Package, *FPackageName::GetShortName(Path), RF_Public | RF_Standalone);
        FAssetRegistryModule::AssetCreated(Tree);
    }
    else
    {
        Backup(Tree);
    }
    Tree->Modify();
    Tree->Openers = Openers;
    Tree->Moves.Reset();
    for (const FMoveSpec& Spec : Specs)
    {
        FVTGComboMove& Move = Tree->Moves.AddDefaulted_GetRef();
        Move.Id = Spec.Id;
        Move.Input = Spec.Input;
        Move.Montage = Load<UAnimMontage>(MontagePath(Root, Spec.Montage));
        Move.Next = Spec.Next;
        Move.AttackType = Spec.Type;
        if (!Move.Montage)
            Say(FString::Printf(TEXT("%s: MISSING montage %s"), Spec.Id, *MontagePath(Root, Spec.Montage)));
    }
    Save(Tree);
    return Tree;
}

UInputAction* EnsureRightAction(bool bApply)
{
    if (auto* Existing = Load<UInputAction>(RightAction))
        return Existing;
    if (!bApply)
    {
        Say(FString::Printf(TEXT("would create %s"), RightAction));
        return nullptr;
    }
    UPackage* Package = CreatePackage(RightAction);
    auto* Action = NewObject<UInputAction>(Package, *FPackageName::GetShortName(RightAction), RF_Public | RF_Standalone);
    Action->ValueType = EInputActionValueType::Boolean;
    FAssetRegistryModule::AssetCreated(Action);
    Save(Action);
    return Action;
}

void EnsureRightMouse(UInputAction* Action, bool bApply)
{
    auto* Context = Load<UInputMappingContext>(InputContext);
    if (!Context || !Action)
    {
        Say(FString::Printf(TEXT("MISSING %s"), Context ? RightAction : InputContext));
        return;
    }
    for (const FEnhancedActionKeyMapping& Mapping : Context->GetMappings())
        if (Mapping.Action == Action && Mapping.Key == EKeys::RightMouseButton)
            return;
    if (!bApply)
    {
        Say(TEXT("would map RightMouseButton -> IA_AttackRight"));
        return;
    }
    Backup(Context);
    Context->Modify();
    Context->MapKey(Action, EKeys::RightMouseButton);
    Save(Context);
}

// =================================================================================================
//  The Blueprint
// =================================================================================================

FString Describe(UEdGraphNode* Node)
{
    FString Extra;
    if (auto* Call = Cast<UK2Node_CallFunction>(Node))
        Extra = TEXT(" -> ") + Call->FunctionReference.GetMemberName().ToString();
    else if (auto* Set = Cast<UK2Node_VariableSet>(Node))
        Extra = TEXT(" -> ") + Set->GetVarName().ToString();
    else if (auto* Get = Cast<UK2Node_VariableGet>(Node))
        Extra = TEXT(" <- ") + Get->GetVarName().ToString();
    return FString::Printf(TEXT("%s | %s%s"), *Node->GetName(), *Node->GetClass()->GetName(), *Extra);
}

void DumpFrom(UEdGraphNode* Entry, const FString& Label, int32 Limit = 60, bool bWithSources = false)
{
    Say(FString::Printf(TEXT("==== %s ===="), *Label));
    TSet<UEdGraphNode*> Seen;
    TArray<UEdGraphNode*> Queue{Entry};
    while (Queue.Num() && Seen.Num() < Limit)
    {
        UEdGraphNode* Node = Queue[0];
        Queue.RemoveAt(0);
        if (Seen.Contains(Node))
            continue;
        Seen.Add(Node);
        Say(TEXT("node ") + Describe(Node));
        for (UEdGraphPin* Pin : Node->Pins)
        {
            FString Links;
            for (UEdGraphPin* Linked : Pin->LinkedTo)
            {
                Links += FString::Printf(TEXT("%s.%s "), *Linked->GetOwningNode()->GetName(), *Linked->PinName.ToString());
                if (Pin->Direction == EGPD_Output && Pin->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec)
                    Queue.Add(Linked->GetOwningNode());
                // The values feeding it too (pure nodes: array literals, selects), to read numbers off.
                if (bWithSources && Pin->Direction == EGPD_Input && Pin->PinType.PinCategory != UEdGraphSchema_K2::PC_Exec)
                    Queue.Add(Linked->GetOwningNode());
            }
            if (Links.IsEmpty() && Pin->DefaultValue.IsEmpty() && !Pin->DefaultObject)
                continue;
            Say(FString::Printf(TEXT("     %s %s = %s"), Pin->Direction == EGPD_Input ? TEXT("in ") : TEXT("out"),
                                *Pin->PinName.ToString(),
                                Links.IsEmpty() ? *(Pin->DefaultObject ? GetNameSafe(Pin->DefaultObject) : Pin->DefaultValue)
                                                : *Links));
        }
    }
}

TArray<UEdGraph*> Graphs(UBlueprint* Blueprint)
{
    TArray<UEdGraph*> All;
    All.Append(Blueprint->UbergraphPages);
    All.Append(Blueprint->FunctionGraphs);
    return All;
}

UK2Node_CustomEvent* FindEventNode(UBlueprint* Blueprint, FName Name)
{
    for (UEdGraph* Graph : Graphs(Blueprint))
        for (UEdGraphNode* Node : Graph->Nodes)
            if (auto* Event = Cast<UK2Node_CustomEvent>(Node); Event && Event->CustomFunctionName == Name)
                return Event;
    return nullptr;
}

/** Enhanced Input event nodes, found by class name so this module needs no InputBlueprintNodes dependency. */
TArray<UEdGraphNode*> InputEvents(UBlueprint* Blueprint, const TCHAR* ActionPath)
{
    TArray<UEdGraphNode*> Found;
    const UObject* Wanted = Load<UInputAction>(ActionPath);
    for (UEdGraph* Graph : Graphs(Blueprint))
        for (UEdGraphNode* Node : Graph->Nodes)
            if (Node->GetClass()->GetName() == TEXT("K2Node_EnhancedInputAction"))
                if (auto* Property = FindFProperty<FObjectPropertyBase>(Node->GetClass(), TEXT("InputAction")))
                    if (Property->GetObjectPropertyValue_InContainer(Node) == Wanted)
                        Found.Add(Node);
    return Found;
}

TArray<UEdGraphNode*> ReachableFrom(UEdGraphNode* Entry, int32 Limit = 80)
{
    TArray<UEdGraphNode*> Order;
    TSet<UEdGraphNode*> Seen;
    TArray<UEdGraphNode*> Queue{Entry};
    while (Queue.Num() && Seen.Num() < Limit)
    {
        UEdGraphNode* Node = Queue.Pop();
        if (Seen.Contains(Node))
            continue;
        Seen.Add(Node);
        Order.Add(Node);
        for (UEdGraphPin* Pin : Node->Pins)
            if (Pin->Direction == EGPD_Output && Pin->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec)
                for (UEdGraphPin* Linked : Pin->LinkedTo)
                    Queue.Add(Linked->GetOwningNode());
    }
    return Order;
}

bool CallsFunction(UEdGraphNode* Node, FName Name)
{
    auto* Call = Cast<UK2Node_CallFunction>(Node);
    return Call && Call->FunctionReference.GetMemberName() == Name;
}

bool IsRequest(UEdGraphNode* Node, const TCHAR* Action)
{
    if (!CallsFunction(Node, TEXT("RequestCombatAction")))
        return false;
    const UEdGraphPin* Pin = Node->FindPin(TEXT("Action"));
    return Pin && Pin->DefaultValue == Action;
}

/** What the old attack path does at the two places it decides to swing: call ExcuteCombo, or remember the press. */
TArray<UEdGraphNode*> AttackSites(UBlueprint* Blueprint)
{
    TArray<UEdGraphNode*> Sites;
    for (UEdGraph* Graph : Graphs(Blueprint))
        for (UEdGraphNode* Node : Graph->Nodes)
        {
            if (CallsFunction(Node, TEXT("ExcuteCombo")))
                Sites.Add(Node);
            else if (auto* Set = Cast<UK2Node_VariableSet>(Node); Set && Set->GetVarName() == TEXT("SaveAttack"))
                if (const UEdGraphPin* Value = Set->FindPin(TEXT("SaveAttack"));
                    Value && Value->LinkedTo.IsEmpty() && Value->DefaultValue.Equals(TEXT("true"), ESearchCase::IgnoreCase))
                    Sites.Add(Node);
        }
    return Sites;
}

TArray<UEdGraphNode*> DodgeSites(UBlueprint* Blueprint)
{
    TArray<UEdGraphNode*> Sites;
    for (UEdGraphNode* Entry : InputEvents(Blueprint, DodgeAction))
        for (UEdGraphNode* Node : ReachableFrom(Entry))
            if (CallsFunction(Node, TEXT("DodgeSystem")))
                Sites.AddUnique(Node);
    return Sites;
}

int32 CountRequests(UBlueprint* Blueprint, const TCHAR* Action)
{
    int32 Count = 0;
    for (UEdGraph* Graph : Graphs(Blueprint))
        for (UEdGraphNode* Node : Graph->Nodes)
            Count += IsRequest(Node, Action);
    return Count;
}

int32 Inspect()
{
    auto* Blueprint = Load<UBlueprint>(PlayerBlueprint);
    if (!Blueprint)
    {
        Say(TEXT("MISSING BP_Player_Sa"));
        return 1;
    }
    for (const TCHAR* Name : {TEXT("Punch"), TEXT("ExcuteCombo"), TEXT("ResetCombo"), TEXT("EndAttackSafely"),
                              TEXT("DodgeSystem"), TEXT("DealPunchDmg")})
        if (UK2Node_CustomEvent* Event = FindEventNode(Blueprint, Name))
            DumpFrom(Event, FString(TEXT("event ")) + Name, FCString::Strcmp(Name, TEXT("DealPunchDmg")) ? 60 : 160,
                     FCString::Strcmp(Name, TEXT("DealPunchDmg")) == 0);
        else
            Say(FString::Printf(TEXT("no event %s"), Name));
    // Everything that still reads the chain position: what moving damage onto attack types has to replace.
    Say(TEXT("==== readers of ComboIndex ===="));
    for (UEdGraph* Graph : Graphs(Blueprint))
        for (UEdGraphNode* Node : Graph->Nodes)
            if (auto* Get = Cast<UK2Node_VariableGet>(Node); Get && Get->GetVarName() == TEXT("ComboIndex"))
                for (UEdGraphPin* Pin : Node->Pins)
                    for (UEdGraphPin* Linked : Pin->LinkedTo)
                        Say(FString::Printf(TEXT("%s: %s -> %s.%s"), *Graph->GetName(), *Node->GetName(),
                                            *Describe(Linked->GetOwningNode()), *Linked->PinName.ToString()));
    for (const TCHAR* Action : {DodgeAction, TEXT("/Game/ThirdPerson/Input/Actions/IA_Fire")})
        for (UEdGraphNode* Entry : InputEvents(Blueprint, Action))
            DumpFrom(Entry, FString(TEXT("input ")) + FPackageName::GetShortName(Action));
    Say(TEXT("==== sites -Apply would route through VTGCombatComponent ===="));
    for (UEdGraphNode* Node : AttackSites(Blueprint))
        Say(TEXT("attack ") + Describe(Node));
    for (UEdGraphNode* Node : DodgeSites(Blueprint))
        Say(TEXT("dodge  ") + Describe(Node));
    Say(FString::Printf(TEXT("already routed: attack=%d dodge=%d"), CountRequests(Blueprint, TEXT("AttackLeft")),
                        CountRequests(Blueprint, TEXT("Dodge"))));
    Say(TEXT("==== montages ===="));
    for (const FMoveSpec& Spec : UnarmedMoves())
        DumpMontage(Load<UAnimMontage>(FString(TEXT("/Game/Characters/Sa/Anm/Combat/")) + Spec.Montage));
    for (const FMoveSpec& Spec : HammerMoves())
        DumpMontage(Load<UAnimMontage>(FString(Hammer) + Spec.Montage));
    for (const TCHAR* Path : DodgeMontages)
        DumpMontage(Load<UAnimMontage>(Path));
    return 0;
}

/** Swap one node for RequestCombatAction(Action), keeping every exec link in and out. */
void RouteThrough(UBlueprint* Blueprint, UEdGraphNode* Old, const TCHAR* Action)
{
    UEdGraph* Graph = Old->GetGraph();
    const UEdGraphSchema_K2* Schema = GetDefault<UEdGraphSchema_K2>();
    auto* Request = NewObject<UK2Node_CallFunction>(Graph);
    Graph->AddNode(Request, false, false);
    Request->CreateNewGuid();
    Request->PostPlacedNewNode();
    Request->SetFromFunction(UVTGCombatStatics::StaticClass()->FindFunctionByName(TEXT("RequestCombatAction")));
    Request->AllocateDefaultPins();
    Request->NodePosX = Old->NodePosX;
    Request->NodePosY = Old->NodePosY;
    Request->NodeComment = Marker + TEXT(": ") + Action + TEXT(" goes through VTGCombatComponent (buffer, windows, combo tree)");
    Request->bCommentBubbleVisible = true;
    UEdGraphPin* ActionPin = Request->FindPinChecked(TEXT("Action"));
    Schema->TrySetDefaultValue(*ActionPin, Action);
    checkf(ActionPin->DefaultValue == Action, TEXT("RequestCombatAction would not take Action=%s"), Action);

    auto* Self = NewObject<UK2Node_Self>(Graph);
    Graph->AddNode(Self, false, false);
    Self->CreateNewGuid();
    Self->PostPlacedNewNode();
    Self->AllocateDefaultPins();
    Self->NodePosX = Request->NodePosX - 160;
    Self->NodePosY = Request->NodePosY + 80;
    check(Schema->TryCreateConnection(Self->FindPinChecked(UEdGraphSchema_K2::PN_Self), Request->FindPinChecked(TEXT("Actor"))));

    UEdGraphPin* OldIn = Old->FindPinChecked(UEdGraphSchema_K2::PN_Execute);
    UEdGraphPin* OldOut = Old->FindPin(UEdGraphSchema_K2::PN_Then);
    const TArray<UEdGraphPin*> Before = OldIn->LinkedTo;
    const TArray<UEdGraphPin*> After = OldOut ? OldOut->LinkedTo : TArray<UEdGraphPin*>();
    Old->BreakAllNodeLinks();
    for (UEdGraphPin* Pin : Before)
        check(Schema->TryCreateConnection(Pin, Request->FindPinChecked(UEdGraphSchema_K2::PN_Execute)));
    for (UEdGraphPin* Pin : After)
        check(Schema->TryCreateConnection(Request->FindPinChecked(UEdGraphSchema_K2::PN_Then), Pin));
    FBlueprintEditorUtils::RemoveNode(Blueprint, Old, true);
}

/** A site is only safe to swap if nothing but execution flows out of it. */
bool OnlyExecOut(UEdGraphNode* Node)
{
    for (UEdGraphPin* Pin : Node->Pins)
        if (Pin->Direction == EGPD_Output && Pin->PinType.PinCategory != UEdGraphSchema_K2::PC_Exec && !Pin->LinkedTo.IsEmpty())
            return false;
    return true;
}

int32 WirePlayer(UVTGComboTree* Unarmed, UVTGComboTree* Hammered, UInputAction* Right, bool bApply)
{
    auto* Blueprint = Load<UBlueprint>(PlayerBlueprint);
    if (!Blueprint)
    {
        Say(TEXT("MISSING BP_Player_Sa"));
        return 10;
    }
    const TArray<UEdGraphNode*> Attacks = AttackSites(Blueprint);
    const TArray<UEdGraphNode*> Dodges = DodgeSites(Blueprint);
    const int32 RoutedAttacks = CountRequests(Blueprint, TEXT("AttackLeft"));
    const int32 RoutedDodges = CountRequests(Blueprint, TEXT("Dodge"));
    USCS_Node* Node = Blueprint->SimpleConstructionScript->FindSCSNode(TEXT("Combat"));
    Say(FString::Printf(TEXT("player: component=%d attack sites=%d (routed %d) dodge sites=%d (routed %d)"), Node != nullptr,
                        Attacks.Num(), RoutedAttacks, Dodges.Num(), RoutedDodges));

    // Refuse rather than guess: every swap below assumes the shape Inspect reports.
    bool bShapeOK = true;
    if (Attacks.IsEmpty() && RoutedAttacks == 0)
    {
        Say(TEXT("REFUSED: no ExcuteCombo call or SaveAttack=true found to route; run -Inspect and send Saved/VTGCombo/Inspect.txt"));
        bShapeOK = false;
    }
    if (Dodges.IsEmpty() && RoutedDodges == 0)
    {
        Say(TEXT("REFUSED: IA_Dodge does not reach a DodgeSystem call; run -Inspect and send Saved/VTGCombo/Inspect.txt"));
        bShapeOK = false;
    }
    for (UEdGraphNode* Site : Attacks)
        if (!OnlyExecOut(Site))
        {
            Say(TEXT("REFUSED: data flows out of ") + Describe(Site));
            bShapeOK = false;
        }
    if (!bShapeOK)
        return 11;
    const auto* Existing = Node ? Cast<UVTGCombatComponent>(Node->ComponentTemplate) : nullptr;
    const bool bDone = Existing && Existing->DefaultTree && Existing->RightAttackAction && Attacks.IsEmpty() && Dodges.IsEmpty();
    if (!bApply || bDone)
    {
        if (!bDone)
            Say(TEXT("player: not wired yet (-Apply wires it)"));
        return bDone || !bApply ? 0 : 12;
    }

    Backup(Blueprint);
    Blueprint->Modify();
    if (!Node)
    {
        Node = Blueprint->SimpleConstructionScript->CreateNode(UVTGCombatComponent::StaticClass(), TEXT("Combat"));
        Blueprint->SimpleConstructionScript->AddNode(Node);
    }
    auto* Template = CastChecked<UVTGCombatComponent>(Node->ComponentTemplate);
    // Fill only what is empty: a tree or action someone already chose by hand stays.
    if (!Template->DefaultTree)
        Template->DefaultTree = Unarmed;
    if (Hammered && !Template->WeaponTrees.Contains(HammerKey))
        Template->WeaponTrees.Add(HammerKey, Hammered);
    if (!Template->RightAttackAction)
        Template->RightAttackAction = Right;
    if (!Template->MoveAction)
        Template->MoveAction = Load<UInputAction>(MoveAction);

    for (UEdGraphNode* Site : Attacks)
        RouteThrough(Blueprint, Site, TEXT("AttackLeft"));
    for (UEdGraphNode* Site : Dodges)
        RouteThrough(Blueprint, Site, TEXT("Dodge"));
    // The old attack path stays in the graph, unreachable, so a play test can compare against it.
    if (UK2Node_CustomEvent* Old = FindEventNode(Blueprint, TEXT("ExcuteCombo")))
    {
        Old->NodeComment = Marker + TEXT(": no callers left - attacks are played by VTGCombatComponent. "
                                         "Delete with ResetCombo / EndAttackSafely / SaveAttack / IsInComboWindow once play-tested.");
        Old->bCommentBubbleVisible = true;
    }

    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FCompilerResultsLog Results;
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
    Say(FString::Printf(TEXT("player compile errors=%d warnings=%d"), Results.NumErrors, Results.NumWarnings));
    for (const TSharedRef<FTokenizedMessage>& Message : Results.Messages)
        if (Message->GetSeverity() == EMessageSeverity::Error)
            Say(TEXT("  ") + Message->ToText().ToString());
    if (Results.NumErrors || Blueprint->Status == BS_Error)
        return 13; // not saved: the file on disk is still the working Blueprint
    return Save(Blueprint) ? 0 : 14;
}

// =================================================================================================
//  Attack data: types instead of the chain position
// =================================================================================================

/** The old Blueprint hit stop, by ComboIndex (its Select node in DealPunchDmg): the starting point for each type. */
const float OldHitStops[] = {.07f, .08f, .10f, .40f};

/**
 * The Blueprint's own damage numbers for one weapon (WeaponDataMap[weapon].BaseDamge, indexed by the old
 * ComboIndex), so the first attack types land exactly as hard as the moves they replace.
 * Weapon: the E_MeleeType display name, or None for the default (empty hands).
 */
bool ReadOldDamage(FName Weapon, TArray<float>& Out)
{
    auto* Blueprint = Load<UBlueprint>(PlayerBlueprint);
    UClass* Class = Blueprint ? Blueprint->GeneratedClass.Get() : nullptr;
    UObject* Defaults = Class ? Class->GetDefaultObject() : nullptr;
    auto* Map = Class ? FindFProperty<FMapProperty>(Class, TEXT("WeaponDataMap")) : nullptr;
    auto* Current = Class ? FindFProperty<FByteProperty>(Class, TEXT("CurrentMeleeWeapon")) : nullptr;
    if (!Defaults || !Map || !Current)
        return false;
    int64 Key = Current->GetPropertyValue_InContainer(Defaults);
    if (!Weapon.IsNone() && Current->Enum)
        for (int32 Index = 0; Index < Current->Enum->NumEnums(); ++Index)
            if (Current->Enum->GetDisplayNameTextByIndex(Index).ToString() == Weapon.ToString())
                Key = Current->Enum->GetValueByIndex(Index);
    auto* Value = CastField<FStructProperty>(Map->ValueProp);
    FScriptMapHelper Helper(Map, Map->ContainerPtrToValuePtr<void>(Defaults));
    for (int32 Index = 0; Index < Helper.GetMaxIndex(); ++Index)
    {
        if (!Helper.IsValidIndex(Index) || *Helper.GetKeyPtr(Index) != uint8(Key) || !Value)
            continue;
        for (TFieldIterator<FArrayProperty> Field(Value->Struct); Field; ++Field)
        {
            if (!Field->GetName().StartsWith(TEXT("BaseDamge")) && !Field->GetName().StartsWith(TEXT("BaseDamage")))
                continue;
            auto* Number = CastField<FNumericProperty>(Field->Inner);
            FScriptArrayHelper Array(*Field, Field->ContainerPtrToValuePtr<void>(Helper.GetValuePtr(Index)));
            for (int32 Item = 0; Number && Item < Array.Num(); ++Item)
                Out.Add(Number->IsInteger() ? float(Number->GetSignedIntPropertyValue(Array.GetRawPtr(Item)))
                                            : float(Number->GetFloatingPointPropertyValue(Array.GetRawPtr(Item))));
            return Out.Num() > 0;
        }
    }
    return false;
}

/**
 * The ComboIndex a move used to play with: its depth under the rules it played by (the Was lists),
 * breadth-first from the moves nothing led to.
 */
int32 OldDepth(const TArray<FMoveSpec>& Specs, const TCHAR* Id)
{
    TMap<FName, int32> Seen;
    TArray<FName> Frontier;
    for (const FMoveSpec& Spec : Specs)
        if (!Specs.ContainsByPredicate([&](const FMoveSpec& Other) { return Other.Was.Contains(FName(Spec.Id)); }))
        {
            Seen.Add(Spec.Id, 0);
            Frontier.Add(Spec.Id);
        }
    for (int32 Index = 0; Index < Frontier.Num(); ++Index)
        if (const FMoveSpec* Spec = Specs.FindByPredicate([&](const FMoveSpec& S) { return FName(S.Id) == Frontier[Index]; }))
            for (FName Next : Spec->Was)
                if (!Seen.Contains(Next))
                {
                    Seen.Add(Next, Seen[Frontier[Index]] + 1);
                    Frontier.Add(Next);
                }
    const int32* Found = Seen.Find(Id);
    return Found ? *Found : 0;
}

/**
 * Bring a tree up to the current rules without touching anything edited by hand:
 *   - a Next list still exactly as the previous rules generated it is replaced by the new one;
 *   - a move with no attack type gets its spec's;
 *   - a tree with no attack types gets them, each from the first move of that type, numbered as that
 *     move used to hit (its old ComboIndex into the Blueprint's damage array and hit-stop select).
 */
bool MigrateTree(UVTGComboTree* Tree, const TArray<FMoveSpec>& Specs, FName Weapon, bool bApply)
{
    if (!Tree)
        return false;
    bool bChanged = false;
    TArray<FString> Notes;
    for (const FMoveSpec& Spec : Specs)
        for (FVTGComboMove& Move : Tree->Moves)
            if (Move.Id == Spec.Id)
            {
                if (Move.Next != Spec.Next && Move.Next == Spec.Was)
                {
                    Notes.Add(FString::Printf(TEXT("%s Next -> v3 rules"), Spec.Id));
                    if (bApply)
                        Move.Next = Spec.Next;
                    bChanged = true;
                }
                if (Move.AttackType.IsNone() && *Spec.Type)
                {
                    Notes.Add(FString::Printf(TEXT("%s type %s"), Spec.Id, Spec.Type));
                    if (bApply)
                        Move.AttackType = Spec.Type;
                    bChanged = true;
                }
            }
    if (Tree->AttackTypes.IsEmpty())
    {
        TArray<float> Damage;
        const bool bRead = ReadOldDamage(Weapon, Damage);
        if (!bRead)
            Say(FString::Printf(TEXT("%s: could not read WeaponDataMap - attack types start at 10 damage"), *Tree->GetName()));
        for (const FMoveSpec& Spec : Specs)
        {
            if (!*Spec.Type || Tree->AttackTypes.ContainsByPredicate([&](const FVTGAttackType& T) { return T.Name == Spec.Type; }))
                continue;
            const int32 Depth = OldDepth(Specs, Spec.Id);
            FVTGAttackType Type;
            Type.Name = Spec.Type;
            Type.Damage = Damage.IsValidIndex(Depth) ? Damage[Depth] : 10.f;
            Type.HitStop = OldHitStops[FMath::Clamp(Depth, 0, 3)];
            Notes.Add(FString::Printf(TEXT("type %s = %.1f damage, %.2fs hit stop (was %s's)"), Spec.Type, Type.Damage,
                                      Type.HitStop, Spec.Id));
            if (bApply)
                Tree->AttackTypes.Add(Type);
            bChanged = true;
        }
    }
    for (const FString& Note : Notes)
        Say(FString::Printf(TEXT("%s: %s%s"), *Tree->GetName(), bApply ? TEXT("") : TEXT("would set "), *Note));
    if (bChanged && bApply)
    {
        Backup(Tree);
        Tree->Modify();
        return Save(Tree);
    }
    return true;
}

/** Walk back from an input pin through reroute knots to the pin whose link carries the value in. */
UEdGraphPin* ValueEntry(UEdGraphPin* Pin)
{
    while (Pin && Pin->LinkedTo.Num() == 1)
    {
        auto* Knot = Cast<UK2Node_Knot>(Pin->LinkedTo[0]->GetOwningNode());
        if (!Knot)
            break;
        Pin = Knot->GetInputPin();
    }
    return Pin;
}

bool FedBy(const UEdGraphPin* Pin, FName Function)
{
    if (!Pin || Pin->LinkedTo.Num() != 1)
        return false;
    const auto* Call = Cast<UK2Node_CallFunction>(Pin->LinkedTo[0]->GetOwningNode());
    return Call && Call->FunctionReference.GetMemberName() == Function;
}

/**
 * DealPunchDmg stops reading ComboIndex: base damage, hit stop and the hit search centre come from the
 * attack playing (UVTGCombatStatics::GetAttackDamage / GetAttackHitStop / GetAttackCenter). The old value
 * nodes stay in the graph, unlinked, so the change can be compared and undone by hand.
 */
int32 WireAttackData(bool bApply)
{
    auto* Blueprint = Load<UBlueprint>(PlayerBlueprint);
    UK2Node_CustomEvent* Event = Blueprint ? FindEventNode(Blueprint, TEXT("DealPunchDmg")) : nullptr;
    if (!Event)
    {
        Say(TEXT("attack data: no DealPunchDmg event"));
        return 20;
    }
    // The exec chain of the event, enough to find the three consumers.
    UK2Node_CallFunction *Damage = nullptr, *Feedback = nullptr, *Search = nullptr;
    TSet<UEdGraphNode*> Seen;
    TArray<UEdGraphNode*> Queue{Event};
    while (Queue.Num() && Seen.Num() < 80)
    {
        UEdGraphNode* Node = Queue.Pop();
        if (Seen.Contains(Node))
            continue;
        Seen.Add(Node);
        if (auto* Call = Cast<UK2Node_CallFunction>(Node))
        {
            const FName Name = Call->FunctionReference.GetMemberName();
            Damage = Name == TEXT("ApplyPointDamage") ? Call : Damage;
            Feedback = Name == TEXT("PlayMeleeHitFeedback") ? Call : Feedback;
            Search = Name == TEXT("FindMeleeTargets") ? Call : Search;
        }
        for (UEdGraphPin* Pin : Node->Pins)
            if (Pin->Direction == EGPD_Output && Pin->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec)
                for (UEdGraphPin* Linked : Pin->LinkedTo)
                    Queue.Add(Linked->GetOwningNode());
    }
    struct FWire
    {
        UEdGraphPin* Pin;
        FName Function;
    };
    TArray<FWire> Wires;
    if (Damage)
        Wires.Add({Damage->FindPin(TEXT("BaseDamage")), TEXT("GetAttackDamage")});
    if (Feedback)
        Wires.Add({Feedback->FindPin(TEXT("HitStopSeconds")), TEXT("GetAttackHitStop")});
    if (Search)
        Wires.Add({ValueEntry(Search->FindPin(TEXT("Center"))), TEXT("GetAttackCenter")});
    if (Wires.Num() != 3 || Wires.ContainsByPredicate([](const FWire& W) { return W.Pin == nullptr; }))
    {
        Say(FString::Printf(TEXT("attack data: REFUSED - DealPunchDmg is not the shape Inspect reported (damage=%d feedback=%d search=%d)"),
                            Damage != nullptr, Feedback != nullptr, Search != nullptr));
        return 21;
    }
    Wires.RemoveAll([](const FWire& W) { return FedBy(W.Pin, W.Function); });
    Say(FString::Printf(TEXT("attack data: %d of 3 DealPunchDmg inputs still read ComboIndex"), Wires.Num()));
    if (Wires.IsEmpty() || !bApply)
        return 0;

    Backup(Blueprint);
    Blueprint->Modify();
    const UEdGraphSchema_K2* Schema = GetDefault<UEdGraphSchema_K2>();
    for (const FWire& Wire : Wires)
    {
        UEdGraphNode* Owner = Wire.Pin->GetOwningNode();
        UEdGraph* Graph = Owner->GetGraph();
        auto* Call = NewObject<UK2Node_CallFunction>(Graph);
        Graph->AddNode(Call, false, false);
        Call->CreateNewGuid();
        Call->PostPlacedNewNode();
        Call->SetFromFunction(UVTGCombatStatics::StaticClass()->FindFunctionByName(Wire.Function));
        Call->AllocateDefaultPins();
        Call->NodePosX = Owner->NodePosX - 320;
        Call->NodePosY = Owner->NodePosY + 160;
        Call->NodeComment = Marker + TEXT(": from the attack playing (combo tree attack type), not ComboIndex");
        Call->bCommentBubbleVisible = true;
        Wire.Pin->BreakAllPinLinks(true);
        if (!Schema->TryCreateConnection(Call->GetReturnValuePin(), Wire.Pin))
        {
            Say(TEXT("attack data: could not connect ") + Wire.Function.ToString());
            return 22;
        }
    }
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FCompilerResultsLog Results;
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
    Say(FString::Printf(TEXT("attack data: player compile errors=%d warnings=%d"), Results.NumErrors, Results.NumWarnings));
    if (Results.NumErrors || Blueprint->Status == BS_Error)
        return 23;
    return Save(Blueprint) ? 0 : 24;
}

#include "VTGWeaponSwitch.inl"
#include "VTGChargeSetup.inl"
#include "VTGChargedMontages.inl"

/** -Resolve=LRLRR: what each press of a sequence plays, through the live tree. */
void PrintResolve(const FString& Inputs)
{
    auto* Tree = Load<UVTGComboTree>(UnarmedTree);
    if (!Tree)
        return;
    const VTGComboList::FRow Row = VTGComboList::Describe(*Tree, Inputs);
    Say(FString::Printf(TEXT("resolve %s: legal=%d logical=[%s] played=[%s] finisher=%d next=%s lap=%d x%.2f"), *Row.Inputs,
                        Row.bLegal, *Row.Logical, *Row.Played, Row.bFinisher, *Row.AllowedNext, Row.Lap, Row.Scale));
}

int32 Apply(bool bApply, bool bReset, bool bResetTrees)
{
    int32 Problems = 0;
    // Kick montages first: the tree points at them.
    for (const TCHAR* Sequence : KickSequences)
        Problems += EnsureKickMontage(Sequence, bApply) == nullptr && bApply;

    const TCHAR* UnarmedRoot = TEXT("/Game/Characters/Sa/Anm/Combat/");
    for (const FMoveSpec& Spec : UnarmedMoves())
        Problems += !AuthorWindows(Load<UAnimMontage>(MontagePath(UnarmedRoot, Spec.Montage)), bApply, bReset, Spec.AttackAt);
    for (const FMoveSpec& Spec : UnarmedMoves())
        Problems += !AuthorEffects(Load<UAnimMontage>(MontagePath(UnarmedRoot, Spec.Montage)), Spec.bHeavy, bApply, bReset);
    // The hammer's head socket must exist before its impact bars point at it.
    EnsureHammerHeadSocket(bApply);
    for (const FMoveSpec& Spec : HammerMoves())
        Problems += !AuthorWindows(Load<UAnimMontage>(MontagePath(Hammer, Spec.Montage)), bApply, bReset, Spec.AttackAt);
    for (const FMoveSpec& Spec : HammerMoves())
        Problems += !AuthorEffects(Load<UAnimMontage>(MontagePath(Hammer, Spec.Montage)), Spec.bHeavy, bApply, bReset,
                                   Spec.HitJoint ? FName(Spec.HitJoint) : NAME_None);
    for (const TCHAR* Path : DodgeMontages)
        Problems += !AuthorWindows(Load<UAnimMontage>(Path), bApply, bReset);

    UVTGComboTree* Unarmed = EnsureTree(UnarmedTree, TEXT("/Game/Characters/Sa/Anm/Combat/"), UnarmedMoves(),
                                        {TEXT("L01"), TEXT("R01")}, bApply, bReset || bResetTrees);
    UVTGComboTree* HammerTreeAsset = EnsureTree(VTGComboAssets::HammerTree, Hammer, HammerMoves(), {TEXT("H01")}, bApply, bReset);
    Problems += !MigrateTree(Unarmed, UnarmedMoves(), NAME_None, bApply);
    Problems += !MigrateTree(HammerTreeAsset, HammerMoves(), HammerKey, bApply);
    // The hammer gained the kick: added to the tree in place, so the numbers already tuned on it stay.
    Problems += !AddMissingMoves(HammerTreeAsset, HammerMoves(), Hammer, Unarmed, bApply);
    for (UVTGComboTree* Tree : {Unarmed, HammerTreeAsset})
        if (Tree)
            for (const FString& Problem : Tree->Validate())
            {
                Say(FString::Printf(TEXT("%s: %s"), *Tree->GetName(), *Problem));
                ++Problems;
            }

    UInputAction* Right = EnsureRightAction(bApply);
    EnsureRightMouse(Right, bApply);
    UInputAction* Switch = EnsureSwitchAction(bApply);
    EnsureSwitchKey(Switch, bApply);
    if (!Unarmed && bApply)
        return 20;
    const int32 Wired = WirePlayer(Unarmed, HammerTreeAsset, Right, bApply);
    Problems += WireAttackData(bApply) != 0;
    WireSwitchAction(Switch, bApply);
    WireSwitchHint(Switch, bApply);
    Problems += EnsureOwnedVariable(bApply) != 0;
    Problems += WireAttackRadius(bApply) != 0;
    Problems += EnsureChargeAll(Unarmed, HammerTreeAsset, bApply);
    Problems += EnsureChargedMontages(Unarmed, HammerTreeAsset, bApply);
    Say(FString::Printf(TEXT("assets problems=%d wiring=%d"), Problems, Wired));
    return Wired ? Wired : (Problems ? 21 : 0);
}

void WriteReport()
{
    const FString Path = FPaths::ProjectSavedDir() / TEXT("VTGCombo/Inspect.txt");
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
    FFileHelper::SaveStringToFile(Report, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    UE_LOG(LogTemp, Display, TEXT("COMBO report written to %s"), *Path);
}
} // namespace VTGCombo

UVTGComboCommandlet::UVTGComboCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UVTGComboCommandlet::Main(const FString& Params)
{
    using namespace VTGCombo;
    Report.Reset();
    int32 Result = 0;
    if (FParse::Param(*Params, TEXT("Inspect")))
    {
        Result = Inspect();
        WriteReport();
        return Result;
    }
    if (FParse::Param(*Params, TEXT("ChargedInspect")))
    {
        Result = InspectCharged();
        WriteReport();
        return Result;
    }
    FString Sequence;
    if (FParse::Value(*Params, TEXT("Resolve="), Sequence))
    {
        PrintResolve(Sequence);
        WriteReport();
        return 0;
    }
    const bool bApply = FParse::Param(*Params, TEXT("Apply"));
    Result = Apply(bApply, bApply && FParse::Param(*Params, TEXT("Reset")), bApply && FParse::Param(*Params, TEXT("ResetTrees")));
    WriteReport();
    if (Result)
        return Result;
    if (FParse::Param(*Params, TEXT("Test")) || !bApply)
        return VTGRunComboRegression();
    return 0;
}
