#include "VTGEnemyMovesCommandlet.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "Animation/Skeleton.h"
#include "Engine/Blueprint.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/InheritableComponentHandler.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "UObject/UnrealType.h"
#include "AssetToolsModule.h"
#include "Combat/VTGPosture.h"
#include "Engine/DataTable.h"
#include "Factories/AnimMontageFactory.h"
#include "HAL/FileManager.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/SavePackage.h"
#include "UObject/MetaData.h"
#include "NiagaraSystem.h"
#include "NiagaraScript.h"
#include "NiagaraEmitter.h"
#include "NiagaraEmitterHandle.h"
#include "Algo/AnyOf.h"

namespace VTGEnemyMoves
{
const TCHAR* Enemies[] = {
    TEXT("/Game/Characters/NPC/GenericOnes/DrunkBarFightGuy/BP_Enm_BarFighter"),
    TEXT("/Game/Characters/NPC/StreetGoons/BP_Enm_StreetGoon1Misto"),
    TEXT("/Game/Characters/NPC/StreetGoons/BP_Enm_StreetGoon2Nara"),
};
const TCHAR* Sequences[] = {
    TEXT("/Game/AnimationAsset/UnarmedFight/A_UnarmedFightingAnimationsV1_7_IP"),
    TEXT("/Game/AnimationAsset/UnarmedFight/A_UnarmedFightingAnimationsV1_Hit_2"),
    TEXT("/Game/AnimationAsset/UnarmedFight/A_UnarmedFightingAnimationsV1_2_IP1"),
    TEXT("/Game/AnimationAsset/UnarmedFight/A_UnarmedFightingAnimationsV1_10_IP"),
};
const TCHAR* Limbs[] = {TEXT("hand_l"), TEXT("hand_r"), TEXT("foot_l"), TEXT("foot_r"), TEXT("root"), TEXT("pelvis")};

void Say(const FString& Line)
{
    UE_LOG(LogTemp, Display, TEXT("MOVES %s"), *Line);
}

FString Props(const UObject* Object)
{
    FString Out;
    for (TFieldIterator<FProperty> It(Object->GetClass()); It; ++It)
    {
        if (It->GetOwnerClass() == UObject::StaticClass() || It->GetOwnerClass() == UAnimNotify::StaticClass() ||
            It->GetOwnerClass() == UAnimNotifyState::StaticClass())
            continue;
        FString Value;
        It->ExportTextItem_Direct(Value, It->ContainerPtrToValuePtr<void>(Object), nullptr, nullptr, PPF_None);
        if (Value.Len() > 160)
            Value = Value.Left(160) + TEXT("...");
        const UEnum* Enum = nullptr;
        int64 Raw = 0;
        if (const auto* Byte = CastField<FByteProperty>(*It); Byte && Byte->Enum)
            Enum = Byte->Enum, Raw = Byte->GetPropertyValue_InContainer(Object);
        else if (const auto* EnumProp = CastField<FEnumProperty>(*It))
            Enum = EnumProp->GetEnum(), Raw = EnumProp->GetUnderlyingProperty()->GetSignedIntPropertyValue(EnumProp->ContainerPtrToValuePtr<void>(Object));
        if (Enum)
        {
            Value += FString::Printf(TEXT("(%lld '%s' of %s:"), Raw, *Enum->GetDisplayNameTextByValue(Raw).ToString(), *Enum->GetPathName());
            for (int32 I = 0; I < Enum->NumEnums() - 1; ++I)
                Value += FString::Printf(TEXT(" %lld=%s"), Enum->GetValueByIndex(I), *Enum->GetDisplayNameTextByIndex(I).ToString());
            Value += TEXT(")");
        }
        Out += FString::Printf(TEXT(" %s=%s"), *It->GetName(), *Value);
    }
    return Out;
}

void DumpMontage(const UAnimMontage* Montage)
{
    if (!Montage)
        return;
    FString Slots;
    for (const FSlotAnimationTrack& Track : Montage->SlotAnimTracks)
    {
        Slots += Track.SlotName.ToString() + TEXT(":");
        for (const FAnimSegment& Segment : Track.AnimTrack.AnimSegments)
            Slots += FString::Printf(TEXT(" %s[%.2f-%.2f rate %.2f]"), *GetNameSafe(Segment.GetAnimReference()), Segment.AnimStartTime,
                                     Segment.AnimEndTime, Segment.AnimPlayRate);
    }
    Say(FString::Printf(TEXT("-- montage %s len %.3f rate %.2f blendIn %.2f blendOut %.2f autoBlendOut %d group %s | %s"),
                        *Montage->GetPathName(), Montage->GetPlayLength(), Montage->RateScale, Montage->BlendIn.GetBlendTime(),
                        Montage->BlendOut.GetBlendTime(), Montage->bEnableAutoBlendOut, *Montage->GetGroupName().ToString(), *Slots));
    FString Tracks;
    for (const FAnimNotifyTrack& Track : Montage->AnimNotifyTracks)
        Tracks += Track.TrackName.ToString() + TEXT(" | ");
    Say(TEXT("   tracks: ") + Tracks);
    for (const FAnimNotifyEvent& Notify : Montage->Notifies)
    {
        const UObject* Object = Notify.NotifyStateClass ? (UObject*)Notify.NotifyStateClass : (UObject*)Notify.Notify;
        Say(FString::Printf(TEXT("   %.3f-%.3f trk%d %s name=%s%s"), Notify.GetTriggerTime(), Notify.GetEndTriggerTime(), Notify.TrackIndex,
                            *GetNameSafe(Object ? Object->GetClass() : nullptr), *Notify.NotifyName.ToString(),
                            Object ? *Props(Object) : TEXT("")));
    }
}

void FindMontages(const FProperty* Property, const void* Value, const FString& Path, TArray<FString>& Out)
{
    if (const auto* Object = CastField<FObjectPropertyBase>(Property))
    {
        if (const UObject* Found = Object->GetObjectPropertyValue(Value); Found && Found->IsA<UAnimMontage>())
            Out.Add(Path + TEXT(" = ") + Found->GetPathName());
    }
    else if (const auto* Soft = CastField<FSoftObjectProperty>(Property))
    {
        const FSoftObjectPtr& Ptr = *static_cast<const FSoftObjectPtr*>(Value);
        if (Ptr.ToString().Contains(TEXT("Montage")) || Ptr.ToString().Contains(TEXT("_IP")))
            Out.Add(Path + TEXT(" ~ ") + Ptr.ToString());
    }
    else if (const auto* Array = CastField<FArrayProperty>(Property))
    {
        FScriptArrayHelper Helper(Array, Value);
        for (int32 I = 0; I < Helper.Num(); ++I)
            FindMontages(Array->Inner, Helper.GetRawPtr(I), FString::Printf(TEXT("%s[%d]"), *Path, I), Out);
    }
    else if (const auto* Struct = CastField<FStructProperty>(Property))
    {
        for (TFieldIterator<FProperty> It(Struct->Struct); It; ++It)
            FindMontages(*It, It->ContainerPtrToValuePtr<void>(Value), Path + TEXT(".") + It->GetName(), Out);
    }
    else if (const auto* Map = CastField<FMapProperty>(Property))
    {
        FScriptMapHelper Helper(Map, Value);
        for (int32 I = 0; I < Helper.GetMaxIndex(); ++I)
            if (Helper.IsValidIndex(I))
                FindMontages(Map->ValueProp, Helper.GetValuePtr(I), FString::Printf(TEXT("%s{%d}"), *Path, I), Out);
    }
}

void DumpObjectMontages(const UObject* Object, const FString& Label, TSet<const UAnimMontage*>& Seen)
{
    TArray<FString> Found;
    for (TFieldIterator<FProperty> It(Object->GetClass()); It; ++It)
        FindMontages(*It, It->ContainerPtrToValuePtr<void>(Object), It->GetName(), Found);
    for (const FString& Line : Found)
        Say(FString::Printf(TEXT("   %s.%s"), *Label, *Line));
}

/** Component-space position of a bone at a time, composed up the reference skeleton. */
FVector BoneAt(const UAnimSequence* Sequence, const FReferenceSkeleton& Ref, int32 Bone, double Time)
{
    FTransform Total = FTransform::Identity;
    for (int32 Index = Bone; Index != INDEX_NONE; Index = Ref.GetParentIndex(Index))
    {
        FTransform Local;
        Sequence->GetBoneTransform(Local, FSkeletonPoseBoneIndex(Index), Time, true);
        Total = Total * Local;
    }
    return Total.GetLocation();
}

void DumpSequence(const TCHAR* Path)
{
    const UAnimSequence* Sequence = LoadObject<UAnimSequence>(nullptr, Path);
    if (!Sequence)
    {
        Say(FString::Printf(TEXT("-- sequence %s MISSING"), Path));
        return;
    }
    const USkeleton* Skeleton = Sequence->GetSkeleton();
    Say(FString::Printf(TEXT("-- sequence %s len %.3f frames %d skeleton %s rootMotion %d forceRootLock %d rate %.2f"), *Sequence->GetName(),
                        Sequence->GetPlayLength(), Sequence->GetNumberOfSampledKeys(), *GetNameSafe(Skeleton), Sequence->bEnableRootMotion,
                        Sequence->bForceRootLock, Sequence->RateScale));
    if (!Skeleton)
        return;
    const FReferenceSkeleton& Ref = Skeleton->GetReferenceSkeleton();
    TArray<int32> Bones;
    FString Header = TEXT("   t     ");
    for (const TCHAR* Limb : Limbs)
    {
        Bones.Add(Ref.FindBoneIndex(Limb));
        Header += FString::Printf(TEXT("%-26s"), Limb);
    }
    Say(Header + TEXT("(speed cm/s, then pos)"));
    const double Step = 1.0 / 30.0;
    TArray<FVector> Last;
    Last.SetNum(Bones.Num());
    for (double Time = 0.0; Time <= Sequence->GetPlayLength() + 1e-4; Time += Step)
    {
        FString Line = FString::Printf(TEXT("   %.3f "), Time);
        for (int32 I = 0; I < Bones.Num(); ++I)
        {
            if (Bones[I] == INDEX_NONE)
            {
                Line += FString::Printf(TEXT("%-26s"), TEXT("-"));
                continue;
            }
            const FVector At = BoneAt(Sequence, Ref, Bones[I], Time);
            const double Speed = Time > 0.0 ? (At - Last[I]).Size() / Step : 0.0;
            Last[I] = At;
            Line += FString::Printf(TEXT("%5.0f (%4.0f,%4.0f,%4.0f)   "), Speed, At.X, At.Y, At.Z);
        }
        Say(Line);
    }
}

void Inspect()
{
    TSet<const UAnimMontage*> Seen;
    for (const TCHAR* Path : Enemies)
    {
        UBlueprint* Blueprint = LoadObject<UBlueprint>(nullptr, Path);
        if (!Blueprint || !Blueprint->GeneratedClass)
        {
            Say(FString::Printf(TEXT("== %s MISSING"), Path));
            continue;
        }
        Say(FString::Printf(TEXT("== %s parent %s"), *Blueprint->GetName(), *GetNameSafe(Blueprint->ParentClass)));
        const UObject* CDO = Blueprint->GeneratedClass->GetDefaultObject();
        DumpObjectMontages(CDO, TEXT("CDO"), Seen);
        for (UClass* Class = Blueprint->GeneratedClass; Class; Class = Class->GetSuperClass())
            if (const UBlueprint* Owner = Cast<UBlueprint>(Class->ClassGeneratedBy); Owner && Owner->SimpleConstructionScript)
                for (const USCS_Node* Node : Owner->SimpleConstructionScript->GetAllNodes())
                    if (Node->ComponentTemplate)
                        DumpObjectMontages(Node->ComponentTemplate, Node->GetVariableName().ToString(), Seen);
        if (UInheritableComponentHandler* Handler = Blueprint->GetInheritableComponentHandler(false))
        {
            TArray<UActorComponent*> Templates;
            Handler->GetAllTemplates(Templates);
            for (UActorComponent* Template : Templates)
                DumpObjectMontages(Template, TEXT("override ") + Template->GetName(), Seen);
        }
        TArray<UEdGraph*> Graphs;
        Blueprint->GetAllGraphs(Graphs);
        for (const UEdGraph* Graph : Graphs)
            for (const UEdGraphNode* Node : Graph->Nodes)
                for (const UEdGraphPin* Pin : Node->Pins)
                    if (Pin->DefaultObject && Pin->DefaultObject->IsA<UAnimMontage>())
                        Say(FString::Printf(TEXT("   graph %s node %s pin %s = %s"), *Graph->GetName(), *Node->GetNodeTitle(ENodeTitleType::ListView).ToString(), *Pin->PinName.ToString(), *Pin->DefaultObject->GetPathName()));
    }
    for (const TCHAR* Path : {TEXT("/Game/AnimationAsset/UnarmedFight/A_UnarmedFightingAnimationsV1_7_IP_Montage"), TEXT("/Game/AnimationAsset/UnarmedFight/A_UnarmedFightingAnimationsV1_Hit_2_Montage"), TEXT("/Game/AnimationAsset/UnarmedFight/A_UnarmedFightingAnimationsV1_10_IP_Montage"),
                              TEXT("/Game/AnimationAsset/UnarmedFight/A_UnarmedFightingAnimationsV1_2_IP1_Montage"),
                              TEXT("/Game/AnimationAsset/HitReact/AM_HitReact_Front"), TEXT("/Game/AnimationAsset/HitReact/AM_HitReact_Back")})
        DumpMontage(LoadObject<UAnimMontage>(nullptr, Path));
    for (const TCHAR* Path : Sequences)
        DumpSequence(Path);
}
// ---- writing -----------------------------------------------------------------------------------------
const TCHAR* Folder = TEXT("/Game/AnimationAsset/UnarmedFight");
const TCHAR* TablePath = TEXT("/Game/Characters/DT_EnemyTypes");
const FName HumanRow(TEXT("Human"));
const FName MoveListStruct(TEXT("MeleeAttackAnimation"));
const FString MoveListArrayPrefix(TEXT("Montage"));

/** The posture break's knock-back: the guy reels back and comes upright again. */
const TCHAR* BreakSequence = TEXT("/Game/AnimationAsset/UnarmedFight/A_UnarmedFightingAnimationsV1_Hit_2");
const TCHAR* BreakMontageName = TEXT("A_UnarmedFightingAnimationsV1_Hit_2_Montage");
constexpr float BreakBlendIn = .08f; // a blow, not a drift: snap into it
/** First seed of the break's push-back (the Hit_2 sway alone goes back about a quarter metre and returns). */
constexpr float BreakPushSeed = 60.f, BreakPushSecondsSeed = .3f;
const FName PushSeededKey(TEXT("VTG.BreakPushSeeded"));

/** The third attack: right hand, left hand, spinning right kick. Notifies copied from the existing attacks. */
const TCHAR* AttackSequence = TEXT("/Game/AnimationAsset/UnarmedFight/A_UnarmedFightingAnimationsV1_7_IP");
const TCHAR* AttackMontageName = TEXT("A_UnarmedFightingAnimationsV1_7_IP_Montage");
/** The existing attack whose notifies (and their settings) are the template. */
const TCHAR* TemplateMontage = TEXT("/Game/AnimationAsset/UnarmedFight/A_UnarmedFightingAnimationsV1_2_IP1_Montage");
constexpr float AttackRate = 1.2f; // the other two: 1.2 and 1.4
/** E_CollisionPart values. */
constexpr uint8 RightHand = 2, LeftHand = 3, RightFoot = 4;
struct FWindow
{
    float Start, End;
    int32 Track;
    uint8 Part; // 0: a turn-to-target window, not a hit
};
/**
 * Read off the limbs' speed in this animation (-Inspect prints it): each hit window runs from the limb
 * starting to accelerate to the end of its reach, the way the existing attacks' windows sit on theirs.
 * The turn-to-target windows stop just after each wind-up, as on the existing attacks.
 */
const FWindow AttackWindows[] = {
    {0.00f, 0.55f, 0, 0},         {0.50f, 0.72f, 1, RightHand}, // right hand, reaching at 0.57-0.63
    {0.75f, 1.35f, 0, 0},         {1.00f, 1.17f, 2, LeftHand},  // left hand, across at 1.07-1.13
    {1.33f, 1.63f, 3, RightFoot},                                // the kick, highest at 1.47-1.53
};

int32 Failures = 0;
void Check(bool bOk, const FString& What)
{
    Failures += !bOk;
    Say(FString::Printf(TEXT("%s %s"), bOk ? TEXT("ok  ") : TEXT("FAIL"), *What));
}

template <class T> T* Load(const FString& Path)
{
    const FString Object = Path.Contains(TEXT(".")) ? Path : Path + TEXT(".") + FPackageName::GetShortName(Path);
    return LoadObject<T>(nullptr, *Object, nullptr, LOAD_NoWarn | LOAD_Quiet);
}

void Backup(UObject* Object)
{
    const FString File = FPackageName::LongPackageNameToFilename(Object->GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension());
    const FString To = FPaths::ProjectDir() / TEXT("Scripts/EnemyMoves/Backup") / FPaths::GetCleanFilename(File);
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
    const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
    const bool bSaved = UPackage::SavePackage(Package, Object, *File, Args);
    Say(FString::Printf(TEXT("%s %s"), bSaved ? TEXT("saved") : TEXT("COULD NOT SAVE"), *Package->GetName()));
    return bSaved;
}

/** A montage on Sequence in the default slot, created only if it does not exist yet. */
UAnimMontage* EnsureMontage(const TCHAR* SequencePath, const TCHAR* Name, bool& bCreated)
{
    bCreated = false;
    const FString Path = FString(Folder) / Name;
    if (UAnimMontage* Existing = Load<UAnimMontage>(Path))
        return Existing;
    UAnimSequence* Sequence = Load<UAnimSequence>(SequencePath);
    check(Sequence);
    auto* Factory = NewObject<UAnimMontageFactory>();
    Factory->SourceAnimation = Sequence;
    Factory->TargetSkeleton = Sequence->GetSkeleton();
    IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
    auto* Montage = Cast<UAnimMontage>(Tools.CreateAsset(Name, Folder, UAnimMontage::StaticClass(), Factory));
    check(Montage);
    bCreated = true;
    Say(FString::Printf(TEXT("created %s on %s"), *Montage->GetPathName(), *Sequence->GetName()));
    return Montage;
}

bool IsHitWindow(const FAnimNotifyEvent& Event)
{
    return Event.NotifyStateClass && Event.NotifyStateClass->GetClass()->GetName().Contains(UVTGPostureComponent::KitHitWindow);
}

FByteProperty* PartProperty(const UObject* Notify)
{
    for (TFieldIterator<FByteProperty> It(Notify->GetClass()); It; ++It)
        if (It->Enum && It->Enum->GetName() == TEXT("E_CollisionPart"))
            return *It;
    return nullptr;
}

/** The new attack's notifies: the template's two kinds, duplicated, retimed and pointed at the right limb. */
void FillAttack(UAnimMontage* Montage)
{
    const UAnimMontage* Template = Load<UAnimMontage>(TemplateMontage);
    check(Template);
    const UAnimNotifyState* Turn = nullptr;
    const UAnimNotifyState* Hit = nullptr;
    for (const FAnimNotifyEvent& Event : Template->Notifies)
        if (IsHitWindow(Event))
            Hit = Hit ? Hit : Event.NotifyStateClass.Get();
        else if (Event.NotifyStateClass)
            Turn = Turn ? Turn : Event.NotifyStateClass.Get();
    check(Turn && Hit);
    Montage->Modify();
    Montage->Notifies.Reset();
    Montage->AnimNotifyTracks.Reset();
    for (int32 Track = 0; Track < 4; ++Track)
        Montage->AnimNotifyTracks.Add(FAnimNotifyTrack(FName(*FString::FromInt(Track + 1)), FLinearColor::White));
    for (const FWindow& Window : AttackWindows)
    {
        auto* Notify = DuplicateObject<UAnimNotifyState>(Window.Part ? Hit : Turn, Montage);
        if (Window.Part)
        {
            FByteProperty* Part = PartProperty(Notify);
            check(Part);
            Part->SetPropertyValue_InContainer(Notify, Window.Part);
        }
        FAnimNotifyEvent Event;
        Event.NotifyStateClass = Notify;
        Event.NotifyName = FName(*Notify->GetNotifyName());
        Event.TrackIndex = Window.Track;
        Event.Guid = FGuid::NewGuid();
        Event.Link(Montage, Window.Start);
        Event.TriggerTimeOffset = GetTriggerTimeOffsetForType(Montage->CalculateOffsetForNotify(Window.Start));
        Event.SetDuration(Window.End - Window.Start);
        Event.EndLink.Link(Montage, Window.End);
        Montage->Notifies.Add(Event);
    }
    Montage->RateScale = AttackRate;
    Montage->BlendIn = Template->BlendIn;
    Montage->BlendOut = Template->BlendOut;
    Montage->SortNotifies();
    Montage->RefreshCacheData();
    Montage->PostEditChange();
}

UActorComponent* BehaviorsOverride(UBlueprint* Blueprint)
{
    UInheritableComponentHandler* Handler = Blueprint ? Blueprint->GetInheritableComponentHandler(false) : nullptr;
    if (!Handler)
        return nullptr;
    TArray<UActorComponent*> Templates;
    Handler->GetAllTemplates(Templates);
    for (UActorComponent* Template : Templates)
        if (Template->GetName().StartsWith(TEXT("AIBehaviorsComponent")))
            return Template;
    return nullptr;
}

/** The enemy's attack list: AIBehaviorsComponent.MeleeAttackAnimation.Montage[]. */
bool MoveList(UActorComponent* Behaviors, FArrayProperty*& Array, void*& Value)
{
    const auto* Struct = Behaviors ? CastField<FStructProperty>(Behaviors->GetClass()->FindPropertyByName(MoveListStruct)) : nullptr;
    if (!Struct)
        return false;
    for (TFieldIterator<FArrayProperty> It(Struct->Struct); It; ++It)
        if (It->GetName().StartsWith(MoveListArrayPrefix))
        {
            Array = *It;
            Value = It->ContainerPtrToValuePtr<void>(Struct->ContainerPtrToValuePtr<void>(Behaviors));
            return true;
        }
    return false;
}

bool ListHas(UActorComponent* Behaviors, const UAnimMontage* Montage, int32* Count = nullptr)
{
    FArrayProperty* Array = nullptr;
    void* Value = nullptr;
    if (!MoveList(Behaviors, Array, Value))
        return false;
    FScriptArrayHelper Helper(Array, Value);
    if (Count)
        *Count = Helper.Num();
    const auto* Inner = CastField<FObjectPropertyBase>(Array->Inner);
    for (int32 I = 0; I < Helper.Num(); ++I)
        if (Inner && Inner->GetObjectPropertyValue(Helper.GetRawPtr(I)) == Montage)
            return true;
    return false;
}

// ---- the break's glass burst: bigger -----------------------------------------------------------------
const TCHAR* BurstPath = TEXT("/Game/Resource/VFX/BloodPack/Burst/Niagara/NS_GlassBurst_StanceBreak");
/** The user's ask (2026-12-03): the burst at 1.5x its original size. A target, not a step: see ScaleBurst. */
constexpr float BurstScale = 1.5f;
const FName BurstScaleKey(TEXT("VTG.SizeScale"));
/**
 * The burst's sprites live in world space, so the cue row's EffectScale (the component's scale) cannot
 * grow them - their size and spread are constants inside the asset. These are every length in it: sprite
 * size, launch speeds and their ranges, fall, spawn radius, speed caps. Scaling all of them by k scales the
 * whole effect by k and keeps its timing.
 */
const TCHAR* BurstLengths[] = {
    TEXT(".AddVelocity.Velocity"),           TEXT(".AddVelocity.Velocity Speed"),         TEXT(".SphereLocation.Sphere Radius"),
    TEXT(".SolveForcesAndVelocity.Speed Limit"), TEXT(".ScaleSpriteSizeBySpeed.Velocity Threshold"),
    TEXT(".ScaleSpriteSize.Uniform Curve Scale"), TEXT(".RandomRangeVector.Minimum"),     TEXT(".RandomRangeVector.Maximum"),
    TEXT(".RandomRangeVector001.Minimum"),   TEXT(".RandomRangeVector001.Maximum"),
    TEXT("Niji.Multiply_Float002.B"), // the rainbow glints: random share x this = their size
};

float AppliedBurstScale(const UNiagaraSystem* System)
{
    const FString Value = System->GetOutermost()->GetMetaData()->GetValue(System, BurstScaleKey);
    return Value.IsEmpty() ? 1.f : FCString::Atof(*Value);
}

int32 ScaleBurst()
{
    UNiagaraSystem* System = Load<UNiagaraSystem>(BurstPath);
    if (!System)
    {
        Say(FString::Printf(TEXT("%s missing"), BurstPath));
        return 0;
    }
    const float Applied = AppliedBurstScale(System);
    const float Factor = BurstScale / Applied;
    if (FMath::IsNearlyEqual(Factor, 1.f, .001f))
        return 0;
    Backup(System);
    System->Modify();
    int32 Scaled = 0;
    for (const FNiagaraEmitterHandle& Handle : System->GetEmitterHandles())
    {
        FVersionedNiagaraEmitterData* Data = Handle.GetEmitterData();
        if (!Data)
            continue;
        for (UNiagaraScript* Script : {Data->SpawnScriptProps.Script, Data->UpdateScriptProps.Script})
        {
            if (!Script)
                continue;
            Script->Modify();
            TArray<FNiagaraVariable> Vars;
            Script->RapidIterationParameters.GetParameters(Vars);
            for (const FNiagaraVariable& Var : Vars)
            {
                const FString Name = Var.GetName().ToString();
                if (!Name.StartsWith(FString::Printf(TEXT("Constants.%s."), *Handle.GetUniqueInstanceName())) ||
                    !Algo::AnyOf(BurstLengths, [&](const TCHAR* Suffix) { return Name.EndsWith(Suffix); }))
                    continue;
                if (Var.GetType() == FNiagaraTypeDefinition::GetFloatDef())
                    Script->RapidIterationParameters.SetParameterValue<float>(Script->RapidIterationParameters.GetParameterValue<float>(Var) * Factor, Var);
                else if (Var.GetType() == FNiagaraTypeDefinition::GetVec3Def())
                    Script->RapidIterationParameters.SetParameterValue<FVector3f>(Script->RapidIterationParameters.GetParameterValue<FVector3f>(Var) * Factor, Var);
                else
                    continue;
                ++Scaled;
            }
        }
    }
    System->GetOutermost()->GetMetaData()->SetValue(System, BurstScaleKey, *FString::SanitizeFloat(BurstScale));
    System->RequestCompile(false);
    System->WaitForCompilationComplete();
    Save(System);
    Say(FString::Printf(TEXT("%s: %d lengths x%.3f (now %.2fx the original)"), *System->GetName(), Scaled, Factor, BurstScale));
    return 1;
}

int32 Apply()
{
    int32 Changed = 0;
    bool bCreated = false;

    UAnimMontage* Break = EnsureMontage(BreakSequence, BreakMontageName, bCreated);
    if (bCreated)
    {
        Break->BlendIn.SetBlendTime(BreakBlendIn);
        Break->PostEditChange();
        Save(Break);
        ++Changed;
    }
    if (UDataTable* Table = Load<UDataTable>(TablePath))
        if (FVTGEnemyTypeRow* Human = Table->FindRow<FVTGEnemyTypeRow>(HumanRow, TEXT("moves"), false); Human && Human->BreakMontage.IsNull())
        {
            Backup(Table);
            Table->Modify();
            Human->BreakMontage = Break;
            Save(Table);
            ++Changed;
            Say(TEXT("Human breaks with ") + Break->GetName());
        }
    // The push-back: seeded once. The table remembers it was seeded, so a 0 the user types in later stays 0.
    if (UDataTable* Table = Load<UDataTable>(TablePath))
        if (FVTGEnemyTypeRow* Human = Table->FindRow<FVTGEnemyTypeRow>(HumanRow, TEXT("moves"), false);
            Human && Table->GetOutermost()->GetMetaData()->GetValue(Table, PushSeededKey).IsEmpty())
        {
            Backup(Table);
            Table->Modify();
            if (Human->BreakPushDistance <= 0.f)
            {
                Human->BreakPushDistance = BreakPushSeed;
                Human->BreakPushSeconds = BreakPushSecondsSeed;
            }
            Table->GetOutermost()->GetMetaData()->SetValue(Table, PushSeededKey, TEXT("1"));
            Save(Table);
            ++Changed;
            Say(FString::Printf(TEXT("Human is pushed back %.0f cm over %.2fs on a break"), Human->BreakPushDistance, Human->BreakPushSeconds));
        }
    Changed += ScaleBurst();

    UAnimMontage* Attack = EnsureMontage(AttackSequence, AttackMontageName, bCreated);
    if (bCreated)
    {
        FillAttack(Attack);
        Save(Attack);
        ++Changed;
    }
    for (const TCHAR* Path : Enemies)
    {
        UBlueprint* Blueprint = Load<UBlueprint>(Path);
        UActorComponent* Behaviors = BehaviorsOverride(Blueprint);
        FArrayProperty* Array = nullptr;
        void* Value = nullptr;
        if (!MoveList(Behaviors, Array, Value))
        {
            Say(FString::Printf(TEXT("%s: no attack list found - add %s by hand"), Path, AttackMontageName));
            continue;
        }
        if (ListHas(Behaviors, Attack))
            continue;
        Backup(Blueprint);
        Behaviors->Modify();
        FScriptArrayHelper Helper(Array, Value);
        const int32 Index = Helper.AddValue();
        CastField<FObjectPropertyBase>(Array->Inner)->SetObjectPropertyValue(Helper.GetRawPtr(Index), Attack);
        FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
        FKismetEditorUtilities::CompileBlueprint(Blueprint);
        Save(Blueprint);
        ++Changed;
        Say(FString::Printf(TEXT("%s: attack %d is %s"), *Blueprint->GetName(), Index, *Attack->GetName()));
    }
    Say(FString::Printf(TEXT("changed=%d"), Changed));
    return Changed;
}

int32 Tests()
{
    Failures = 0;
    const UDataTable* Table = Load<UDataTable>(TablePath);
    const FVTGEnemyTypeRow* Human = Table ? Table->FindRow<FVTGEnemyTypeRow>(HumanRow, TEXT("moves"), false) : nullptr;
    const UAnimMontage* Break = Human ? Human->BreakMontage.LoadSynchronous() : nullptr;
    const UAnimSequence* BreakAnim = Load<UAnimSequence>(BreakSequence);
    Check(Break != nullptr, TEXT("the Human row has a break montage"));
    Check(Break && BreakAnim && Break->GetSkeleton() == BreakAnim->GetSkeleton() && Break->SlotAnimTracks.Num() == 1 &&
              Break->SlotAnimTracks[0].AnimTrack.AnimSegments.Num() == 1 &&
              Break->SlotAnimTracks[0].AnimTrack.AnimSegments[0].GetAnimReference() == BreakAnim,
          TEXT("the break montage plays the knock-back animation on the enemies' skeleton"));
    Check(Break && Break->SlotAnimTracks.Num() == 1 && Break->SlotAnimTracks[0].SlotName == FName(TEXT("DefaultSlot")),
          TEXT("in the slot the hit reactions use"));

    const UAnimMontage* Attack = Load<UAnimMontage>(FString(Folder) / AttackMontageName);
    Check(Attack != nullptr, TEXT("the third attack's montage exists"));
    TArray<uint8> Parts;
    int32 Turns = 0;
    if (Attack)
        for (const FAnimNotifyEvent& Event : Attack->Notifies)
            if (IsHitWindow(Event))
            {
                const FByteProperty* Part = PartProperty(Event.NotifyStateClass);
                Parts.Add(Part ? Part->GetPropertyValue_InContainer(Event.NotifyStateClass) : 0);
            }
            else
                Turns += Event.NotifyStateClass != nullptr;
    Check(Parts == TArray<uint8>({RightHand, LeftHand, RightFoot}), TEXT("its hits: right hand, left hand, right foot"));
    Check(Turns == 2, TEXT("and it turns to its target before each wind-up"));
    const float FirstHit = UVTGPostureComponent::HitWindowStart(Attack);
    Check(Attack && FirstHit > .3f && FirstHit < Attack->GetPlayLength(), TEXT("its first hit comes after a wind-up (the counter armor reads this)"));
    for (const TCHAR* Path : Enemies)
    {
        int32 Count = 0;
        const bool bHas = ListHas(BehaviorsOverride(Load<UBlueprint>(Path)), Attack, &Count);
        Check(bHas && Count >= 3,
              FString::Printf(TEXT("%s picks from %d attacks, the new one among them"), *FPackageName::GetShortName(Path), Count));
    }
    const UNiagaraSystem* Burst = Load<UNiagaraSystem>(BurstPath);
    Check(Burst && FMath::IsNearlyEqual(AppliedBurstScale(Burst), BurstScale, .001f),
          FString::Printf(TEXT("the break's glass burst is %.2fx its original size"), BurstScale));
    Check(Table && !Table->GetOutermost()->GetMetaData()->GetValue(Table, PushSeededKey).IsEmpty(), TEXT("the break push-back was seeded once"));
    Say(FString::Printf(TEXT("failures=%d"), Failures));
    return Failures;
}
} // namespace VTGEnemyMoves

UVTGEnemyMovesCommandlet::UVTGEnemyMovesCommandlet()
{
    IsClient = false;
    IsEditor = true;
    IsServer = false;
    LogToConsole = true;
}

int32 UVTGEnemyMovesCommandlet::Main(const FString& Params)
{
    using namespace VTGEnemyMoves;
    if (FString Path; FParse::Value(*Params, TEXT("DumpMontage="), Path))
    {
        TArray<FString> Paths;
        Path.ParseIntoArray(Paths, TEXT(","));
        for (const FString& One : Paths)
            DumpMontage(Load<UAnimMontage>(One));
        return 0;
    }
    if (Params.Contains(TEXT("-Inspect")))
    {
        Inspect();
        return 0;
    }
    if (Params.Contains(TEXT("-Apply")))
        Apply();
    return Tests();
}
