#include "VTGLocoSpeedCommandlet.h"

#include "Animation/AnimBlueprint.h"
#include "Animation/BlendSpace.h"
#include "Animation/AnimSequence.h"
#include "EdGraphSchema_K2.h"
#include "EdGraph/EdGraphPin.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "Serialization/ArchiveReplaceObjectRef.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/FileManager.h"
#include "K2Node_CallFunction.h"
#include "K2Node_VariableSet.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/SavePackage.h"
#include "UObject/UnrealType.h"

namespace VTGLocoSpeed
{
const TCHAR* PlayerBlueprint = TEXT("/Game/ThirdPerson/Blueprints/BP_Player_Sa");
const TCHAR* AnimBlueprint = TEXT("/Game/Characters/Sa/ABP_Sa");
const TCHAR* LegacyLoco = TEXT("/Game/Characters/Sa/Anm/BS_Sa_NoRunningLegacy.BS_Sa_NoRunningLegacy");
const TCHAR* SlightSlow = TEXT("/Game/Characters/Sa/BlendSpace_Sa_LocoSlightSlow.BlendSpace_Sa_LocoSlightSlow");
const TCHAR* Loco = TEXT("/Game/Characters/Sa/BlendSpace_Sa_Loco.BlendSpace_Sa_Loco");
const TCHAR* Hammer = TEXT("/Game/Characters/Sa/BlendSpace_Sa_Hammer.BlendSpace_Sa_Hammer");
/** One number drives all of it, so the legs and the ground can never disagree. */
const float Faster = 1.2f;
/** The restricted "walk and talk" gaits, which get their own scale. */
const float Restricted = 1.3f;
/** Between the restricted walk (354.9) and the restricted sprint (442), which is what it separates. */
const float RunThreshold = 400.f;
/** The gaits as authored, which is also how this pass knows it has not already run. */
const TArray<float> Authored = {250.f, 273.f, 340.f, 479.f};

FProperty* Field(const UStruct* Owner, const TCHAR* Name)
{
    const FString Wanted = Name;
    for (TFieldIterator<FProperty> It(Owner); It; ++It)
        if (It->GetName() == Wanted || It->GetName().StartsWith(Wanted + TEXT("_")))
            return *It;
    return nullptr;
}

void Backup(UObject* Object)
{
    const FString File = FPackageName::LongPackageNameToFilename(Object->GetOutermost()->GetName(),
                                                                FPackageName::GetAssetPackageExtension());
    const FString To = FPaths::ProjectDir() / TEXT("Scripts/LocoSpeed/Backup") / FPaths::GetCleanFilename(File);
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(To), true);
    if (IFileManager::Get().FileExists(*File) && !IFileManager::Get().FileExists(*To))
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

/** The author-visible contents of a blend space: what drives it, and what each sample plays at. */
void DumpBlendSpace(const TCHAR* Path)
{
    auto* Space = LoadObject<UBlendSpace>(nullptr, Path);
    if (!Space)
    {
        UE_LOG(LogTemp, Warning, TEXT("LOCO missing blend space %s"), Path);
        return;
    }
    UE_LOG(LogTemp, Display, TEXT("LOCO ==== %s ===="), *Space->GetName());
    for (int32 Axis = 0; Axis < 3; ++Axis)
    {
        const FBlendParameter& Parameter = Space->GetBlendParameter(Axis);
        if (Parameter.Max > Parameter.Min)
            UE_LOG(LogTemp, Display, TEXT("LOCO   axis %d '%s' %.1f..%.1f grid=%d"), Axis, *Parameter.DisplayName,
                   Parameter.Min, Parameter.Max, Parameter.GridNum);
    }
    const TArray<FBlendSample>& Samples = Space->GetBlendSamples();
    for (int32 Index = 0; Index < Samples.Num(); ++Index)
        UE_LOG(LogTemp, Display, TEXT("LOCO   sample %d at %s rate=%.3f anim=%s"), Index,
               *Samples[Index].SampleValue.ToCompactString(), Samples[Index].RateScale,
               *GetNameSafe(Samples[Index].Animation));
}

/** Which blend spaces the anim graph actually plays, and from which node. */
void DumpAnimGraph()
{
    auto* Blueprint = LoadObject<UAnimBlueprint>(nullptr, AnimBlueprint);
    if (!Blueprint)
    {
        UE_LOG(LogTemp, Warning, TEXT("LOCO missing %s"), AnimBlueprint);
        return;
    }
    TArray<UEdGraph*> Graphs;
    Blueprint->GetAllGraphs(Graphs);
    UE_LOG(LogTemp, Display, TEXT("LOCO ==== %s (%d graphs) ===="), *Blueprint->GetName(), Graphs.Num());
    for (UEdGraph* Graph : Graphs)
        for (UEdGraphNode* Node : Graph->Nodes)
            for (TFieldIterator<FObjectPropertyBase> It(Node->GetClass()); It; ++It)
            {
                UObject* Value = It->GetObjectPropertyValue_InContainer(Node);
                if (Cast<UBlendSpace>(Value))
                    UE_LOG(LogTemp, Display, TEXT("LOCO   %s.%s plays %s"), *Graph->GetName(),
                           *Node->GetNodeTitle(ENodeTitleType::ListView).ToString(), *Value->GetName());
                // The asset usually hangs off the node's FAnimNode_* struct, not the node itself.
            }
    // FAnimNode_BlendSpacePlayer keeps its asset inside a struct property, so walk those too.
    for (UEdGraph* Graph : Graphs)
        for (UEdGraphNode* Node : Graph->Nodes)
            for (TFieldIterator<FStructProperty> Outer(Node->GetClass()); Outer; ++Outer)
                for (TFieldIterator<FObjectPropertyBase> It(Outer->Struct); It; ++It)
                {
                    UObject* Value =
                        It->GetObjectPropertyValue(It->ContainerPtrToValuePtr<void>(Outer->ContainerPtrToValuePtr<void>(Node)));
                    if (Cast<UBlendSpace>(Value))
                        UE_LOG(LogTemp, Display, TEXT("LOCO   %s / %s . %s.%s plays %s"), *Graph->GetName(),
                               *Node->GetNodeTitle(ENodeTitleType::ListView).ToString(), *Outer->GetName(),
                               *It->GetName(), *Value->GetName());
                }
}

/** Every number on the player that looks like a movement speed, wherever it is written. */
void DumpSpeeds()
{
    auto* Blueprint = LoadObject<UBlueprint>(nullptr, PlayerBlueprint);
    if (!Blueprint || !Blueprint->GeneratedClass)
        return;
    UE_LOG(LogTemp, Display, TEXT("LOCO ==== %s speeds ===="), *Blueprint->GetName());
    for (UClass* Step = Blueprint->GeneratedClass; Step; Step = Step->GetSuperClass())
        if (auto* Generated = Cast<UBlueprintGeneratedClass>(Step); Generated && Generated->SimpleConstructionScript)
            for (USCS_Node* Node : Generated->SimpleConstructionScript->GetAllNodes())
                if (auto* Movement = Cast<UCharacterMovementComponent>(Node->ComponentTemplate))
                    UE_LOG(LogTemp, Display,
                           TEXT("LOCO   SCS %s MaxWalkSpeed=%.1f Crouched=%.1f MaxAcceleration=%.1f"),
                           *Node->GetVariableName().ToString(), Movement->MaxWalkSpeed,
                           Movement->MaxWalkSpeedCrouched, Movement->MaxAcceleration);
    if (auto* Character = Cast<ACharacter>(Blueprint->GeneratedClass->GetDefaultObject()))
        if (auto* Movement = Character->GetCharacterMovement())
            UE_LOG(LogTemp, Display, TEXT("LOCO   CDO MaxWalkSpeed=%.1f Crouched=%.1f MaxAcceleration=%.1f"),
                   Movement->MaxWalkSpeed, Movement->MaxWalkSpeedCrouched, Movement->MaxAcceleration);
    UObject* CDO = Blueprint->GeneratedClass->GetDefaultObject();
    for (UClass* Step = Blueprint->GeneratedClass; Step; Step = Step->GetSuperClass())
        if (auto* Generated = Cast<UBlueprintGeneratedClass>(Step); Generated && Generated->SimpleConstructionScript)
            for (USCS_Node* Node : Generated->SimpleConstructionScript->GetAllNodes())
                if (UActorComponent* Audio = Node->ComponentTemplate;
                    Audio && Audio->GetClass()->GetName().Contains(TEXT("VTGPlayerAudioComponent")))
                    if (auto* T = CastField<FFloatProperty>(Field(Audio->GetClass(), TEXT("RestrictedRunSpeedThreshold"))))
                        UE_LOG(LogTemp, Display, TEXT("LOCO   audio RestrictedRunSpeedThreshold=%.1f"),
                               *T->ContainerPtrToValuePtr<float>(Audio));
    for (TFieldIterator<FNumericProperty> It(Blueprint->GeneratedClass, EFieldIterationFlags::None); It; ++It)
        if (It->GetName().Contains(TEXT("Speed")) || It->GetName().Contains(TEXT("Walk")) ||
            It->GetName().Contains(TEXT("Run")) || It->GetName().Contains(TEXT("Sprint")))
            UE_LOG(LogTemp, Display, TEXT("LOCO   var %s = %.3f"), *It->GetName(),
                   It->GetFloatingPointPropertyValue(It->ContainerPtrToValuePtr<void>(CDO)));
    // Speeds written at runtime are the ones a default value cannot show.
    TArray<UEdGraph*> Graphs;
    Blueprint->GetAllGraphs(Graphs);
    for (UEdGraph* Graph : Graphs)
        for (UEdGraphNode* Node : Graph->Nodes)
        {
            FString What;
            if (auto* Call = Cast<UK2Node_CallFunction>(Node); Call && Call->FunctionReference.GetMemberName()
                                                                            .ToString()
                                                                            .Contains(TEXT("MaxWalkSpeed")))
                What = Call->FunctionReference.GetMemberName().ToString();
            if (auto* Set = Cast<UK2Node_VariableSet>(Node);
                Set && Set->GetVarName().ToString().Contains(TEXT("Speed")))
                What = TEXT("set ") + Set->GetVarName().ToString();
            if (What.IsEmpty())
                continue;
            FString Literals;
            for (UEdGraphPin* Pin : Node->Pins)
                if (Pin->Direction == EGPD_Input && Pin->LinkedTo.Num() == 0 && !Pin->DefaultValue.IsEmpty())
                    Literals += FString::Printf(TEXT("%s=%s "), *Pin->PinName.ToString(), *Pin->DefaultValue);
            UE_LOG(LogTemp, Display, TEXT("LOCO   graph %s : %s | %s"), *Graph->GetName(), *What, *Literals);
        }
}

/**
 * Count the footstep notifies a blend space's animations carry.
 *
 * Footsteps are anim notifies, not a timer, so speeding an animation up speeds its steps up by the
 * same factor for free - but only if the steps are actually on these clips. This prints that.
 */
void AuditFootsteps(const TCHAR* Path)
{
    auto* Space = LoadObject<UBlendSpace>(nullptr, Path);
    if (!Space)
        return;
    int32 WithSteps = 0, Total = 0, Steps = 0;
    for (const FBlendSample& Sample : Space->GetBlendSamples())
    {
        if (!Sample.Animation)
            continue;
        ++Total;
        int32 Here = 0;
        for (const FAnimNotifyEvent& Notify : Sample.Animation->Notifies)
            if (Notify.Notify && Notify.Notify->GetClass()->GetName().Contains(TEXT("VTGFootstepNotify")))
                ++Here;
        Steps += Here;
        WithSteps += Here > 0 ? 1 : 0;
    }
    UE_LOG(LogTemp, Display, TEXT("LOCO FOOTSTEPS %s: %d of %d clips carry notifies, %d in all"), *Space->GetName(),
           WithSteps, Total, Steps);
}

/**
 * One uniform 1.2x time scale on a locomotion blend space.
 *
 * Three things have to move together or the feet slide: the speed axis range, where each sample
 * sits on it, and how fast that sample plays. The idle sample is the exception - it sits at speed
 * zero and nothing about standing still got faster, so its rate is left alone.
 */
int32 ScaleBlendSpace(const TCHAR* Path, float Factor, float AuthoredMax)
{
    auto* Space = LoadObject<UBlendSpace>(nullptr, Path);
    checkf(Space, TEXT("missing blend space %s"), Path);
    FBlendParameter& Speed = const_cast<FBlendParameter&>(Space->GetBlendParameter(1));
    const float Want = AuthoredMax * Factor;
    if (FMath::Abs(Speed.Max - Want) < 1.f)
    {
        UE_LOG(LogTemp, Display, TEXT("LOCO %s already scaled (axis max %.1f)"), *Space->GetName(), Speed.Max);
        return 0;
    }
    Backup(Space);
    Space->Modify();
    // RateScale has no setter, so it is written where it is declared.
    auto* Samples = CastFieldChecked<FArrayProperty>(Field(UBlendSpace::StaticClass(), TEXT("SampleData")));
    auto* Entry = CastFieldChecked<FStructProperty>(Samples->Inner);
    auto* Rate = CastFieldChecked<FFloatProperty>(Field(Entry->Struct, TEXT("RateScale")));
    FScriptArrayHelper Array(Samples, Samples->ContainerPtrToValuePtr<void>(Space));
    TArray<FVector> Moved;
    for (int32 Index = 0; Index < Array.Num(); ++Index)
    {
        void* Sample = Array.GetRawPtr(Index);
        const FVector Value = Space->GetBlendSamples()[Index].SampleValue;
        Moved.Add(FVector(Value.X, Value.Y * Factor, Value.Z));
        if (Value.Y > KINDA_SMALL_NUMBER)
        {
            float* Scale = Rate->ContainerPtrToValuePtr<float>(Sample);
            *Scale = *Scale * Factor;
        }
    }
    Speed.Min *= Factor;
    Speed.Max *= Factor;
    // The axis has to be wide enough before a sample can be put at the far end of it.
    for (int32 Index = 0; Index < Moved.Num(); ++Index)
        Space->EditSampleValue(Index, Moved[Index]);
    Space->ValidateSampleData();
    Space->PostEditChange();
    Save(Space);
    UE_LOG(LogTemp, Display, TEXT("LOCO %s scaled x%.2f: axis 0..%.1f"), *Space->GetName(), Factor, Speed.Max);
    return 0;
}

/** Swap one blend space for another everywhere in the anim Blueprint, nodes and defaults alike. */
int32 SwapLegacyBlendSpace()
{
    auto* Blueprint = LoadObject<UAnimBlueprint>(nullptr, AnimBlueprint);
    auto* From = LoadObject<UBlendSpace>(nullptr, LegacyLoco);
    auto* To = LoadObject<UBlendSpace>(nullptr, SlightSlow);
    check(Blueprint && From && To);
    TMap<UObject*, UObject*> Swap;
    Swap.Add(From, To);
    Backup(Blueprint);
    Blueprint->Modify();
    FArchiveReplaceObjectRef<UObject> Replace(Blueprint, Swap, EArchiveReplaceObjectFlags::IgnoreOuterRef);
    if (Replace.GetReplacedReferences().Num() == 0)
    {
        UE_LOG(LogTemp, Display, TEXT("LOCO %s no longer references %s"), *Blueprint->GetName(), *From->GetName());
        return 0;
    }
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FCompilerResultsLog Results;
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
    UE_LOG(LogTemp, Display, TEXT("LOCO %s compile errors=%d warnings=%d"), *Blueprint->GetName(), Results.NumErrors,
           Results.NumWarnings);
    if (Results.NumErrors || Blueprint->Status == BS_Error)
        return 20;
    Save(Blueprint);
    UE_LOG(LogTemp, Display, TEXT("LOCO swapped %s -> %s in %s"), *From->GetName(), *To->GetName(),
           *Blueprint->GetName());
    return 0;
}

/**
 * The player's four authored speeds, each written by a Set Max Walk Speed node in her event graph,
 * plus the component default she starts at and the threshold the armour foley reads.
 */
int32 ScaleSpeeds()
{
    auto* Blueprint = LoadObject<UBlueprint>(nullptr, PlayerBlueprint);
    check(Blueprint && Blueprint->GeneratedClass);
    auto* Character = Cast<ACharacter>(Blueprint->GeneratedClass->GetDefaultObject());
    auto* Movement = Character ? Character->GetCharacterMovement() : nullptr;
    check(Movement);
    Backup(Blueprint);
    Blueprint->Modify();
    int32 Changed = 0;
    for (UClass* Step = Blueprint->GeneratedClass; Step; Step = Step->GetSuperClass())
        if (auto* Generated = Cast<UBlueprintGeneratedClass>(Step); Generated && Generated->SimpleConstructionScript)
            for (USCS_Node* Node : Generated->SimpleConstructionScript->GetAllNodes())
            {
                if (auto* Template = Cast<UCharacterMovementComponent>(Node->ComponentTemplate);
                    Template && Template->MaxWalkSpeed < 299.f)
                {
                    Template->Modify();
                    Template->MaxWalkSpeed *= Faster;
                    ++Changed;
                }
                // The armour foley calls anything above its threshold a run; the threshold is in the
                // same units as the speeds, so leaving it alone would reclassify the middle gait.
                if (UActorComponent* Audio = Node->ComponentTemplate;
                    Audio && Audio->GetClass()->GetName().Contains(TEXT("VTGPlayerAudioComponent")))
                    if (auto* Threshold =
                            CastField<FFloatProperty>(Field(Audio->GetClass(), TEXT("RestrictedRunSpeedThreshold"))))
                    {
                        // Set outright, not scaled: it has to sit between the two restricted gaits
                        // (354.9 walk, 442 sprint), and a multiply would compound every time this
                        // pass runs - which it already did, four times, before anyone noticed.
                        float* Value = Threshold->ContainerPtrToValuePtr<float>(Audio);
                        if (!FMath::IsNearlyEqual(*Value, RunThreshold, .5f))
                        {
                            Audio->Modify();
                            UE_LOG(LogTemp, Display, TEXT("LOCO   audio threshold %.1f -> %.1f"), *Value, RunThreshold);
                            *Value = RunThreshold;
                            ++Changed;
                        }
                    }
            }
    if (Movement->MaxWalkSpeed < 299.f)
    {
        Movement->MaxWalkSpeed *= Faster;
        ++Changed;
    }
    TArray<UEdGraph*> Graphs;
    Blueprint->GetAllGraphs(Graphs);
    for (UEdGraph* Graph : Graphs)
        for (UEdGraphNode* Node : Graph->Nodes)
        {
            // Her gaits are written straight onto the movement component's MaxWalkSpeed variable,
            // not through SetMaxWalkSpeed, so the node to look for is a variable set.
            auto* Call = Cast<UK2Node_CallFunction>(Node);
            auto* Set = Cast<UK2Node_VariableSet>(Node);
            const bool bSpeedNode =
                (Call && Call->FunctionReference.GetMemberName().ToString().Contains(TEXT("MaxWalkSpeed"))) ||
                (Set && Set->GetVarName().ToString().Contains(TEXT("MaxWalkSpeed")));
            if (!bSpeedNode)
                continue;
            for (UEdGraphPin* Pin : Node->Pins)
            {
                if (Pin->Direction != EGPD_Input || Pin->LinkedTo.Num() > 0 || Pin->DefaultValue.IsEmpty())
                    continue;
                if (Pin->PinType.PinCategory != UEdGraphSchema_K2::PC_Real &&
                    Pin->PinType.PinCategory != UEdGraphSchema_K2::PC_Float)
                    continue;
                const float Was = FCString::Atof(*Pin->DefaultValue);
                // Only the four speeds this pass was written against, so running it twice is a no-op:
                // none of the scaled values is one of the originals.
                if (!Authored.ContainsByPredicate([Was](float Known) { return FMath::IsNearlyEqual(Known, Was, .5f); }))
                    continue;
                Pin->Modify();
                Pin->DefaultValue = FString::SanitizeFloat(Was * Faster);
                UE_LOG(LogTemp, Display, TEXT("LOCO   %s.%s %.1f -> %s"), *Graph->GetName(), *Pin->PinName.ToString(),
                       Was, *Pin->DefaultValue);
                ++Changed;
            }
        }
    if (!Changed)
    {
        UE_LOG(LogTemp, Display, TEXT("LOCO speeds already scaled, asset left untouched"));
        return 0;
    }
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FCompilerResultsLog Results;
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
    UE_LOG(LogTemp, Display, TEXT("LOCO player compile errors=%d warnings=%d changed=%d"), Results.NumErrors,
           Results.NumWarnings, Changed);
    if (Results.NumErrors || Blueprint->Status == BS_Error)
        return 21;
    Save(Blueprint);
    return 0;
}

/**
 * Put the no-running blend space back, and make it 1.3x instead of 1.2x.
 *
 * BlendSpace_Sa_LocoSlightSlow turned out to be sample-for-sample identical to BlendSpace_Sa_Loco -
 * same axis, same positions, same clips - so swapping it in removed the "cannot run" cap without
 * giving anything slower in return, and the narrative walk-and-talk state had nothing left holding
 * it down. BS_Sa_NoRunningLegacy is the one that caps at a jog, and its two samples sit exactly on
 * the two restricted speeds (273.81 / 342.26 against 273 / 340), which is what makes it that state.
 */
int32 RestoreNoRunning()
{
    auto* Blueprint = LoadObject<UAnimBlueprint>(nullptr, AnimBlueprint);
    auto* From = LoadObject<UBlendSpace>(nullptr, SlightSlow);
    auto* To = LoadObject<UBlendSpace>(nullptr, LegacyLoco);
    check(Blueprint && From && To);
    // Written node by node rather than through FArchiveReplaceObjectRef, so what changed is
    // observable: the archive reports nothing useful about how many references it touched, and an
    // "already correct" that is really "silently did nothing" is the worst possible outcome here.
    TArray<UEdGraph*> Graphs;
    Blueprint->GetAllGraphs(Graphs);
    int32 Changed = 0;
    for (UEdGraph* Graph : Graphs)
        for (UEdGraphNode* Node : Graph->Nodes)
            for (TFieldIterator<FStructProperty> Outer(Node->GetClass()); Outer; ++Outer)
                for (TFieldIterator<FObjectPropertyBase> It(Outer->Struct); It; ++It)
                {
                    void* Slot = It->ContainerPtrToValuePtr<void>(Outer->ContainerPtrToValuePtr<void>(Node));
                    if (It->GetObjectPropertyValue(Slot) != From)
                        continue;
                    if (Changed == 0)
                    {
                        Backup(Blueprint);
                        Blueprint->Modify();
                    }
                    Node->Modify();
                    It->SetObjectPropertyValue(Slot, To);
                    UE_LOG(LogTemp, Display, TEXT("LOCO   %s / %s . %s -> %s"), *Graph->GetName(),
                           *Node->GetNodeTitle(ENodeTitleType::ListView).ToString(), *It->GetName(), *To->GetName());
                    ++Changed;
                }
    if (!Changed)
    {
        UE_LOG(LogTemp, Display, TEXT("LOCO %s plays %s already, nothing to restore"), *Blueprint->GetName(),
               *To->GetName());
        return 0;
    }
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FCompilerResultsLog Results;
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
    UE_LOG(LogTemp, Display, TEXT("LOCO %s compile errors=%d warnings=%d, %d node(s) restored"),
           *Blueprint->GetName(), Results.NumErrors, Results.NumWarnings, Changed);
    if (Results.NumErrors || Blueprint->Status == BS_Error)
        return 20;
    Save(Blueprint);
    return 0;
}

/**
 * The two restricted gaits go to 1.3x of what they were authored at, not the 1.2x the rest got, so
 * walking and talking is a little brisker than it would otherwise be. They move with the blend
 * space above, which is scaled by the same 1.3.
 */
int32 ScaleRestricted()
{
    auto* Blueprint = LoadObject<UBlueprint>(nullptr, PlayerBlueprint);
    check(Blueprint && Blueprint->GeneratedClass);
    // Already 1.2x from the first pass; this is what 1.3x of the original looks like.
    const TArray<TPair<float, float>> Retune = {{273.f * 1.2f, 273.f * Restricted}, {340.f * 1.2f, 340.f * Restricted}};
    TArray<UEdGraph*> Graphs;
    Blueprint->GetAllGraphs(Graphs);
    int32 Changed = 0;
    for (UEdGraph* Graph : Graphs)
        for (UEdGraphNode* Node : Graph->Nodes)
        {
            auto* Set = Cast<UK2Node_VariableSet>(Node);
            if (!Set || !Set->GetVarName().ToString().Contains(TEXT("MaxWalkSpeed")))
                continue;
            for (UEdGraphPin* Pin : Node->Pins)
            {
                if (Pin->Direction != EGPD_Input || Pin->LinkedTo.Num() > 0 || Pin->DefaultValue.IsEmpty())
                    continue;
                const float Was = FCString::Atof(*Pin->DefaultValue);
                for (const TPair<float, float>& Pair : Retune)
                    if (FMath::IsNearlyEqual(Pair.Key, Was, .5f))
                    {
                        if (Changed == 0)
                        {
                            Backup(Blueprint);
                            Blueprint->Modify();
                        }
                        Pin->Modify();
                        Pin->DefaultValue = FString::SanitizeFloat(Pair.Value);
                        UE_LOG(LogTemp, Display, TEXT("LOCO   restricted %.1f -> %s"), Was, *Pin->DefaultValue);
                        ++Changed;
                    }
            }
        }
    if (!Changed)
    {
        UE_LOG(LogTemp, Display, TEXT("LOCO restricted speeds already retuned"));
        return 0;
    }
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FCompilerResultsLog Results;
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
    UE_LOG(LogTemp, Display, TEXT("LOCO restricted compile errors=%d warnings=%d changed=%d"), Results.NumErrors,
           Results.NumWarnings, Changed);
    if (Results.NumErrors || Blueprint->Status == BS_Error)
        return 22;
    Save(Blueprint);
    return 0;
}

int32 Apply()
{
    if (const int32 Bad = ScaleBlendSpace(Loco, Faster, 497.6f))
        return Bad;
    if (const int32 Bad = ScaleBlendSpace(Hammer, Faster, 497.6f))
        return Bad;
    if (const int32 Bad = ScaleSpeeds())
        return Bad;
    // The slow-walk state: its own blend space back, at its own 1.3x.
    if (const int32 Bad = ScaleBlendSpace(LegacyLoco, Restricted, 479.2f))
        return Bad;
    if (const int32 Bad = RestoreNoRunning())
        return Bad;
    if (const int32 Bad = ScaleRestricted())
        return Bad;
    return 0;
}

int32 Inspect()
{
    DumpSpeeds();
    DumpAnimGraph();
    for (const TCHAR* Path : {LegacyLoco, SlightSlow, Loco, Hammer})
        DumpBlendSpace(Path);
    for (const TCHAR* Path : {Loco, Hammer, SlightSlow})
        AuditFootsteps(Path);
    return 0;
}
} // namespace VTGLocoSpeed

UVTGLocoSpeedCommandlet::UVTGLocoSpeedCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UVTGLocoSpeedCommandlet::Main(const FString& Params)
{
    using namespace VTGLocoSpeed;
    if (FParse::Param(*Params, TEXT("Inspect")))
        return Inspect();
    if (FParse::Param(*Params, TEXT("Apply")))
        if (const int32 Bad = Apply())
            return Bad;
    return Inspect();
}
