#include "VTGLocoSpeedCommandlet.h"

#include "Animation/AnimBlueprint.h"
#include "Animation/BlendSpace.h"
#include "Animation/AnimSequence.h"
#include "EdGraphSchema_K2.h"
#include "EdGraph/EdGraphPin.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "AnimGraphNode_BlendListByBool.h"
#include "AnimGraphNode_BlendSpacePlayer.h"
#include "Animation/VTGCameraLookAnimInstance.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Characters/VTGSaPace.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_Knot.h"
#include "K2Node_VariableGet.h"
#include "Kismet/KismetMathLibrary.h"
#include "Misc/FileHelper.h"
#include "VTGLevelManagerBase.h"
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
const TCHAR* Loco = TEXT("/Game/Characters/Sa/BlendSpace_Sa_Loco.BlendSpace_Sa_Loco");
const TCHAR* Hammer = TEXT("/Game/Characters/Sa/BlendSpace_Sa_Hammer.BlendSpace_Sa_Hammer");
/** Her normal gaits. Every map starts from these; a BPLM's Sa Speed Multiplier scales them. */
const float WalkSpeed = 255.f;
const float RunSpeed = 488.6f;
/** The same thing for the blend spaces, against what they were authored at. Move all three together. */
const float Baseline = 1.02f;
/** A flag that never earned its keep. Nothing reads it any more; the name says so. */
const FName OldFlag(TEXT("NoRunning!SlowDownWalk"));
const FName NewFlag(TEXT("Unused_NoRunning!SlowDownWalk"));
/** Maps that are not x1. The market is 1/0.85: huge, so it keeps the speed from before the 15% cut. */
const TArray<TPair<const TCHAR*, float>> Maps = {
    {TEXT("/Game/LevelNSequence/In_Level/SaApartment/BPLM_SaApartment"), .85f},
    {TEXT("/Game/LevelNSequence/In_Level/L4BlackMarket/AdultStore/BPLM_AdultStore"), .85f},
    {TEXT("/Game/LevelNSequence/In_Level/L5Clinic/BPLM_Clinic"), .85f},
    {TEXT("/Game/LevelNSequence/In_Level/L4BlackMarket/BPLM_BlackMarket"), 1.18f}};

FProperty* Field(const UStruct* Owner, const TCHAR* Name)
{
    const FString Wanted = Name;
    for (TFieldIterator<FProperty> It(Owner); It; ++It)
        if (It->GetName() == Wanted || It->GetName().StartsWith(Wanted + TEXT("_")))
            return *It;
    return nullptr;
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
 * One uniform time scale on a locomotion blend space, to Factor x of what it was authored at.
 *
 * Three things have to move together or the feet slide: the speed axis range, where each sample
 * sits on it, and how fast that sample plays. The idle sample is the exception - it sits at speed
 * zero and nothing about standing still changed, so its rate is left alone.
 */
void ScaleBlendSpace(const TCHAR* Path, float Factor, float AuthoredMax)
{
    auto* Space = LoadObject<UBlendSpace>(nullptr, Path);
    checkf(Space, TEXT("missing blend space %s"), Path);
    FBlendParameter& Speed = const_cast<FBlendParameter&>(Space->GetBlendParameter(1));
    const float Ratio = AuthoredMax * Factor / Speed.Max;
    if (FMath::IsNearlyEqual(Ratio, 1.f, .002f))
    {
        UE_LOG(LogTemp, Display, TEXT("LOCO %s already scaled (axis max %.1f)"), *Space->GetName(), Speed.Max);
        return;
    }
    Space->Modify();
    // RateScale has no setter, so it is written where it is declared.
    auto* Samples = CastFieldChecked<FArrayProperty>(Field(UBlendSpace::StaticClass(), TEXT("SampleData")));
    auto* Entry = CastFieldChecked<FStructProperty>(Samples->Inner);
    auto* Rate = CastFieldChecked<FFloatProperty>(Field(Entry->Struct, TEXT("RateScale")));
    FScriptArrayHelper Array(Samples, Samples->ContainerPtrToValuePtr<void>(Space));
    TArray<FVector> Moved;
    for (int32 Index = 0; Index < Array.Num(); ++Index)
    {
        const FVector Value = Space->GetBlendSamples()[Index].SampleValue;
        Moved.Add(FVector(Value.X, Value.Y * Ratio, Value.Z));
        if (Value.Y > KINDA_SMALL_NUMBER)
            *Rate->ContainerPtrToValuePtr<float>(Array.GetRawPtr(Index)) *= Ratio;
    }
    // A sample can only be put inside the axis: widen before moving, narrow after.
    const float Max = Speed.Max * Ratio;
    Speed.Max = FMath::Max(Speed.Max, Max);
    for (int32 Index = 0; Index < Moved.Num(); ++Index)
        Space->EditSampleValue(Index, Moved[Index]);
    Speed.Max = Max;
    Space->ValidateSampleData();
    Space->PostEditChange();
    check(Space->GetBlendSamples().Num() == Moved.Num());
    for (int32 Index = 0; Index < Moved.Num(); ++Index)
        checkf(Space->GetBlendSamples()[Index].SampleValue.Equals(Moved[Index], .5f), TEXT("sample %d did not move"), Index);
    Save(Space);
    UE_LOG(LogTemp, Display, TEXT("LOCO %s scaled x%.3f: axis 0..%.1f"), *Space->GetName(), Ratio, Speed.Max);
}

bool CompileAndSave(UBlueprint* Blueprint)
{
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FCompilerResultsLog Results;
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
    UE_LOG(LogTemp, Display, TEXT("LOCO %s compile errors=%d warnings=%d"), *Blueprint->GetName(), Results.NumErrors,
           Results.NumWarnings);
    if (Results.NumErrors || Blueprint->Status == BS_Error)
        return false;
    Save(Blueprint);
    return true;
}

template <class T> TArray<T*> NodesOf(UBlueprint* Blueprint)
{
    TArray<UEdGraph*> Graphs;
    Blueprint->GetAllGraphs(Graphs);
    TArray<T*> Found;
    for (UEdGraph* Graph : Graphs)
        for (UEdGraphNode* Node : Graph->Nodes)
            if (auto* Typed = Cast<T>(Node))
                Found.Add(Typed);
    return Found;
}

void Remove(UEdGraphNode* Node)
{
    Node->Modify();
    Node->BreakAllNodeLinks();
    Node->GetGraph()->RemoveNode(Node);
}

/** Everything that only existed to serve a removed branch: reroutes and setters nothing runs any more. */
void RemoveDeadChain(UEdGraphPin* From, TSet<UEdGraphNode*>& Doomed)
{
    for (UEdGraphPin* To : From->LinkedTo)
    {
        UEdGraphNode* Node = To->GetOwningNode();
        auto* Set = Cast<UK2Node_VariableSet>(Node);
        checkf(Cast<UK2Node_Knot>(Node) || Set, TEXT("unexpected node %s behind the old flag"), *Node->GetName());
        if (Doomed.Contains(Node))
            continue;
        Doomed.Add(Node);
        for (UEdGraphPin* Pin : Node->Pins)
            if (Pin->Direction == EGPD_Output && Pin->PinName != TEXT("Output_Get"))
                RemoveDeadChain(Pin, Doomed);
    }
}

/** Take every "if <flag>" out of a Blueprint, keeping what ran when it was false. */
int32 RemoveFlagBranches(UBlueprint* Blueprint, bool bDropElseToo)
{
    int32 Removed = 0;
    for (auto* Get : NodesOf<UK2Node_VariableGet>(Blueprint))
    {
        if (Get->GetVarName() != OldFlag && Get->GetVarName() != NewFlag)
            continue;
        UEdGraphPin* Value = Get->GetValuePin();
        check(Value);
        TSet<UEdGraphNode*> Doomed;
        for (UEdGraphPin* User : TArray<UEdGraphPin*>(Value->LinkedTo))
        {
            auto* Branch = CastChecked<UK2Node_IfThenElse>(User->GetOwningNode());
            Doomed.Add(Branch);
            RemoveDeadChain(Branch->GetThenPin(), Doomed);
            if (bDropElseToo)
            {
                RemoveDeadChain(Branch->GetElsePin(), Doomed);
                continue;
            }
            const TArray<UEdGraphPin*> Before = Branch->GetExecPin()->LinkedTo;
            const TArray<UEdGraphPin*> After = Branch->GetElsePin()->LinkedTo;
            check(After.Num() == 1);
            Branch->BreakAllNodeLinks();
            for (UEdGraphPin* In : Before)
                In->MakeLinkTo(After[0]);
        }
        for (UEdGraphNode* Node : Doomed)
            Remove(Node);
        Remove(Get);
        ++Removed;
    }
    return Removed;
}

/** BP_Player_Sa: the baseline speeds, each multiplied by what this map asks for; the old flag inert. */
bool PatchPlayer()
{
    auto* Blueprint = LoadObject<UBlueprint>(nullptr, PlayerBlueprint);
    check(Blueprint && Blueprint->GeneratedClass);
    Blueprint->Modify();
    const int32 Flags = RemoveFlagBranches(Blueprint, false);
    bool bRenamed = false;
    if (FBlueprintEditorUtils::FindNewVariableIndex(Blueprint, OldFlag) != INDEX_NONE)
    {
        FBlueprintEditorUtils::RenameMemberVariable(Blueprint, OldFlag, NewFlag);
        bRenamed = true;
    }
    check(FBlueprintEditorUtils::FindNewVariableIndex(Blueprint, NewFlag) != INDEX_NONE);

    int32 Speeds = 0;
    for (auto* Set : NodesOf<UK2Node_VariableSet>(Blueprint))
    {
        if (Set->GetVarName() != TEXT("MaxWalkSpeed"))
            continue;
        UEdGraphPin* Value = Set->FindPinChecked(FName(TEXT("MaxWalkSpeed")), EGPD_Input);
        if (Value->LinkedTo.Num())
            continue;
        const float Was = FCString::Atof(*Value->DefaultValue);
        const float Now = FMath::IsNearlyEqual(Was, 574.8f, .5f) ? RunSpeed : FMath::IsNearlyEqual(Was, 300.f, .5f) ? WalkSpeed : 0.f;
        checkf(Now > 0.f, TEXT("unknown speed %.1f on %s"), Was, *Set->GetName());
        UEdGraph* Graph = Set->GetGraph();
        auto* Call = NewObject<UK2Node_CallFunction>(Graph);
        Call->SetFromFunction(UVTGSaPaceSubsystem::StaticClass()->FindFunctionByName(
            GET_FUNCTION_NAME_CHECKED(UVTGSaPaceSubsystem, SaSpeedInThisMap)));
        Call->CreateNewGuid();
        Graph->AddNode(Call, false, false);
        Call->PostPlacedNewNode();
        Call->AllocateDefaultPins();
        Call->NodePosX = Set->NodePosX - 320;
        Call->NodePosY = Set->NodePosY + 140;
        Call->FindPinChecked(TEXT("BaseSpeed"))->DefaultValue = FString::SanitizeFloat(Now);
        check(GetDefault<UEdGraphSchema_K2>()->TryCreateConnection(Call->GetReturnValuePin(), Value));
        UE_LOG(LogTemp, Display, TEXT("LOCO   %.1f -> %.1f x map multiplier"), Was, Now);
        ++Speeds;
    }
    auto* Movement = CastChecked<ACharacter>(Blueprint->GeneratedClass->GetDefaultObject())->GetCharacterMovement();
    const bool bDefault = !FMath::IsNearlyEqual(Movement->MaxWalkSpeed, WalkSpeed, .1f);
    if (bDefault)
    {
        Movement->Modify();
        Movement->MaxWalkSpeed = WalkSpeed;
    }
    UE_LOG(LogTemp, Display, TEXT("LOCO player: %d flag branches removed, renamed=%d, %d speeds, default=%d"), Flags,
           bRenamed, Speeds, bDefault);
    return !(Flags || bRenamed || Speeds || bDefault) || CompileAndSave(Blueprint);
}

UEdGraphNode* AddGet(UEdGraph* Graph, FName Variable, int32 X, int32 Y)
{
    auto* Get = NewObject<UK2Node_VariableGet>(Graph);
    Get->VariableReference.SetSelfMember(Variable);
    Get->CreateNewGuid();
    Graph->AddNode(Get, false, false);
    Get->PostPlacedNewNode();
    Get->AllocateDefaultPins();
    Get->NodePosX = X;
    Get->NodePosY = Y;
    return Get;
}

/** ABP_Sa: the no-running blend space out; the two locomotion ones follow the map's multiplier. */
bool PatchAnimBlueprint()
{
    auto* Blueprint = LoadObject<UAnimBlueprint>(nullptr, AnimBlueprint);
    check(Blueprint);
    const auto* Schema = GetDefault<UEdGraphSchema_K2>();
    Blueprint->Modify();
    int32 Changed = RemoveFlagBranches(Blueprint, true);

    const FName Switch(TEXT("BS_NoRunning"));
    for (auto* Get : NodesOf<UK2Node_VariableGet>(Blueprint))
    {
        if (Get->GetVarName() != Switch)
            continue;
        for (UEdGraphPin* User : TArray<UEdGraphPin*>(Get->GetValuePin()->LinkedTo))
        {
            auto* Blend = CastChecked<UAnimGraphNode_BlendListByBool>(User->GetOwningNode());
            UEdGraphPin* Slow = Blend->FindPinChecked(TEXT("BlendPose_0"));
            UEdGraphPin* Normal = Blend->FindPinChecked(TEXT("BlendPose_1"));
            check(Slow->LinkedTo.Num() == 1 && Normal->LinkedTo.Num() == 1);
            auto* SlowPlayer = CastChecked<UAnimGraphNode_BlendSpacePlayer>(Slow->LinkedTo[0]->GetOwningNode());
            auto* NormalPlayer = CastChecked<UAnimGraphNode_BlendSpacePlayer>(Normal->LinkedTo[0]->GetOwningNode());
            check(SlowPlayer->GetAnimationAsset() && SlowPlayer->GetAnimationAsset()->GetName().Contains(TEXT("NoRunning")));
            check(NormalPlayer->GetAnimationAsset() && NormalPlayer->GetAnimationAsset()->GetPathName() == Loco);
            UEdGraphPin* Out = Normal->LinkedTo[0];
            UEdGraphPin* Into = nullptr;
            for (UEdGraphPin* Pin : Blend->Pins)
                if (Pin->Direction == EGPD_Output && Pin->LinkedTo.Num() == 1)
                    Into = Pin->LinkedTo[0];
            check(Into);
            Remove(SlowPlayer);
            Remove(Blend);
            Out->MakeLinkTo(Into);
        }
        Remove(Get);
        ++Changed;
    }
    if (FBlueprintEditorUtils::FindNewVariableIndex(Blueprint, Switch) != INDEX_NONE)
    {
        for (auto* Set : NodesOf<UK2Node_VariableSet>(Blueprint))
            check(Set->GetVarName() != Switch);
        FBlueprintEditorUtils::RemoveMemberVariable(Blueprint, Switch);
        ++Changed;
    }

    // Ground Speed, as the blend spaces and transitions see it, is the speed she would have at x1.
    for (auto* Set : NodesOf<UK2Node_VariableSet>(Blueprint))
    {
        if (Set->GetVarName() != TEXT("Ground Speed"))
            continue;
        UEdGraphPin* Value = Set->FindPinChecked(FName(TEXT("Ground Speed")), EGPD_Input);
        check(Value->LinkedTo.Num() == 1);
        UEdGraphPin* Source = Value->LinkedTo[0];
        if (auto* Call = Cast<UK2Node_CallFunction>(Source->GetOwningNode());
            Call && Call->FunctionReference.GetMemberName() == GET_FUNCTION_NAME_CHECKED(UKismetMathLibrary, Divide_DoubleDouble))
            continue;
        UEdGraph* Graph = Set->GetGraph();
        auto* Divide = NewObject<UK2Node_CallFunction>(Graph);
        Divide->SetFromFunction(UKismetMathLibrary::StaticClass()->FindFunctionByName(
            GET_FUNCTION_NAME_CHECKED(UKismetMathLibrary, Divide_DoubleDouble)));
        Divide->CreateNewGuid();
        Graph->AddNode(Divide, false, false);
        Divide->PostPlacedNewNode();
        Divide->AllocateDefaultPins();
        Divide->NodePosX = Set->NodePosX - 180;
        Divide->NodePosY = Set->NodePosY + 120;
        UEdGraphNode* Pace = AddGet(Graph, TEXT("LocomotionPace"), Divide->NodePosX - 200, Divide->NodePosY + 60);
        Value->BreakAllPinLinks();
        check(Schema->TryCreateConnection(Source, Divide->FindPinChecked(TEXT("A"))));
        check(Schema->TryCreateConnection(Pace->FindPinChecked(TEXT("LocomotionPace")), Divide->FindPinChecked(TEXT("B"))));
        check(Schema->TryCreateConnection(Divide->GetReturnValuePin(), Value));
        ++Changed;
    }

    for (auto* Player : NodesOf<UAnimGraphNode_BlendSpacePlayer>(Blueprint))
    {
        const FString Asset = GetPathNameSafe(Player->GetAnimationAsset());
        if (Asset != Loco && Asset != Hammer)
            continue;
        UEdGraphPin* Rate = Player->FindPin(TEXT("PlayRate"));
        if (Rate && Rate->LinkedTo.Num())
            continue;
        if (!Rate)
        {
            const int32 Index = Player->ShowPinForProperties.IndexOfByPredicate(
                [](const FOptionalPinFromProperty& Pin) { return Pin.PropertyName == TEXT("PlayRate"); });
            check(Index != INDEX_NONE);
            Player->SetPinVisibility(true, Index);
            Rate = Player->FindPin(TEXT("PlayRate"));
            if (!Rate)
            {
                Player->ReconstructNode();
                Rate = Player->FindPin(TEXT("PlayRate"));
            }
            check(Rate);
        }
        UEdGraphNode* Get = AddGet(Player->GetGraph(), TEXT("LocomotionPlayRate"), Player->NodePosX - 260, Player->NodePosY + 140);
        check(Schema->TryCreateConnection(Get->FindPinChecked(TEXT("LocomotionPlayRate")), Rate));
        UE_LOG(LogTemp, Display, TEXT("LOCO   %s play rate follows the map"), *Asset);
        ++Changed;
    }
    UE_LOG(LogTemp, Display, TEXT("LOCO anim blueprint: %d changes"), Changed);
    return !Changed || CompileAndSave(Blueprint);
}

/** Blueprints that still set the old flag: pick up its new name so searching for it finds the truth. */
bool RenameInUsers()
{
    auto& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
    Registry.SearchAllAssets(true);
    TArray<FName> Users;
    Registry.GetReferencers(FName(PlayerBlueprint), Users);
    Users.Sort(FNameLexicalLess());
    bool bGood = true;
    for (const FName User : Users)
    {
        const FString Name = User.ToString();
        const FString File = FPackageName::LongPackageNameToFilename(Name, FPackageName::GetAssetPackageExtension());
        TArray<uint8> Bytes;
        if (Name == AnimBlueprint || !FFileHelper::LoadFileToArray(Bytes, *File, FILEREAD_Silent))
            continue;
        const FTCHARToUTF8 Old(*OldFlag.ToString()), New(*NewFlag.ToString());
        auto Count = [&Bytes](const FTCHARToUTF8& Text)
        {
            int32 Hits = 0;
            for (int32 At = 0; At + Text.Length() <= Bytes.Num(); ++At)
                Hits += FMemory::Memcmp(Bytes.GetData() + At, Text.Get(), Text.Length()) == 0;
            return Hits;
        };
        // The new name contains the old one.
        if (Count(Old) <= Count(New))
            continue;
        UBlueprint* Blueprint = nullptr;
        if (UPackage* Package = LoadPackage(nullptr, *Name, LOAD_None))
            ForEachObjectWithPackage(Package, [&](UObject* Object) { Blueprint = Cast<UBlueprint>(Object); return !Blueprint; }, false);
        if (!Blueprint)
        {
            UE_LOG(LogTemp, Warning, TEXT("LOCO %s mentions the old flag but is not a Blueprint"), *Name);
            continue;
        }
        int32 Sets = 0;
        for (auto* Node : NodesOf<UK2Node_Variable>(Blueprint))
        {
            const FName Was = Node->GetVarName();
            if (Was != OldFlag && Was != NewFlag)
                continue;
            Node->ReconstructNode();
            const UEdGraphPin* Value = Node->FindPin(NewFlag);
            checkf(Node->GetVarName() == NewFlag && Value, TEXT("%s: %s did not follow the rename"), *Name, *Node->GetName());
            UE_LOG(LogTemp, Display, TEXT("LOCO   %s %s = %s"), *Blueprint->GetName(), *Node->GetName(), *Value->DefaultValue);
            ++Sets;
        }
        UE_LOG(LogTemp, Display, TEXT("LOCO user %s: %d nodes"), *Name, Sets);
        bGood &= CompileAndSave(Blueprint);
    }
    return bGood;
}

/** The per-map numbers, written as Class Defaults of each map's BPLM. */
bool SetMaps()
{
    for (const TPair<const TCHAR*, float>& Map : Maps)
    {
        auto* Blueprint = LoadObject<UBlueprint>(nullptr, Map.Key);
        check(Blueprint && Blueprint->GeneratedClass);
        auto* Manager = CastChecked<AVTGLevelManagerBase>(Blueprint->GeneratedClass->GetDefaultObject());
        UE_LOG(LogTemp, Display, TEXT("LOCO %s: %.3f -> %.3f"), *Blueprint->GetName(), Manager->SaSpeedMultiplier, Map.Value);
        if (FMath::IsNearlyEqual(Manager->SaSpeedMultiplier, Map.Value, .0001f))
            continue;
        Manager->Modify();
        Manager->SaSpeedMultiplier = Map.Value;
        if (!CompileAndSave(Blueprint))
            return false;
        Manager = CastChecked<AVTGLevelManagerBase>(Blueprint->GeneratedClass->GetDefaultObject());
        check(FMath::IsNearlyEqual(Manager->SaSpeedMultiplier, Map.Value, .0001f));
    }
    return true;
}

/** Spawn speed, and combat switching a slow map's multiplier off and back on, through the real subsystem. */
void TestCombat(TFunctionRef<void(const TCHAR*, float, float, float)> Near)
{
    auto* Game = NewObject<UGameInstance>(GEngine);
    Game->InitializeStandalone();
    UWorld* World = Game->GetWorld();
    auto* Class = LoadClass<ACharacter>(nullptr, TEXT("/Game/ThirdPerson/Blueprints/BP_Player_Sa.BP_Player_Sa_C"));
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Sa = World->SpawnActor<ACharacter>(Class, FTransform::Identity, Spawn);
    auto* Controller = World->SpawnActor<APlayerController>();
    // Nothing registers actors in a world that never began play.
    World->AddController(Controller);
    Controller->SetPawn(Sa);
    check(UGameplayStatics::GetPlayerPawn(World, 0) == Sa);
    auto* Combat = FindFProperty<FBoolProperty>(Class, TEXT("InCombat"));
    auto* Pace = World->GetSubsystem<UVTGSaPaceSubsystem>();
    check(Combat && Pace);
    Combat->SetPropertyValue_InContainer(Sa, false);
    Sa->GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
    auto Step = [&](const TCHAR* What, bool bFight, float Want)
    {
        Combat->SetPropertyValue_InContainer(Sa, bFight);
        Pace->Tick(.016f);
        Pace->Tick(.016f);
        Near(What, Sa->GetCharacterMovement()->MaxWalkSpeed, Want, .1f);
    };
    Pace->SetLevelMultiplier(.85f, nullptr);
    Step(TEXT("slow map, before any key press"), false, WalkSpeed * .85f);
    Step(TEXT("slow map, fighting"), true, WalkSpeed);
    Step(TEXT("slow map, fight over"), false, WalkSpeed * .85f);
    Pace->SetLevelMultiplier(1.18f, nullptr);
    Step(TEXT("big map"), false, WalkSpeed * 1.18f);
    Step(TEXT("big map, fighting"), true, WalkSpeed * 1.18f);
}

/**
 * Drives the real player and real ABP
 in a bare world: the speed she ends up with, and whether the
 * blend space sees her x1 gait at the map's play rate - which is what keeps her feet planted.
 */
int32 Test()
{
    int32 Failed = 0;
    auto Near = [&Failed](const TCHAR* What, float Got, float Want, float Slack)
    {
        const bool bOk = FMath::IsNearlyEqual(Got, Want, Slack);
        Failed += !bOk;
        UE_LOG(LogTemp, Display, TEXT("LOCO TEST %s %s got %.3f want %.3f"), bOk ? TEXT("ok  ") : TEXT("FAIL"), What, Got, Want);
    };
    TGuardValue<bool> Scripts(GAllowActorScriptExecutionInEditor, true);
    auto* Class = LoadClass<ACharacter>(nullptr, TEXT("/Game/ThirdPerson/Blueprints/BP_Player_Sa.BP_Player_Sa_C"));
    check(Class);
    for (const float Multiplier : {1.f, .85f, 1.18f})
    {
        auto Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false);
        auto* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
        GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
        FActorSpawnParameters Spawn;
        Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* Sa = World->SpawnActor<ACharacter>(Class, FTransform::Identity, Spawn);
        auto* Pace = World->GetSubsystem<UVTGSaPaceSubsystem>();
        check(Sa && Pace);
        Pace->SetLevelMultiplier(Multiplier, nullptr);
        auto* Move = Sa->GetCharacterMovement();
        auto* Accel = FindFProperty<FStructProperty>(Move->GetClass(), TEXT("Acceleration"));
        auto* Anim = CastChecked<UVTGCameraLookAnimInstance>(Sa->GetMesh()->GetAnimInstance());
        auto* Ground = FindFProperty<FNumericProperty>(Anim->GetClass(), TEXT("Ground Speed"));
        check(Accel && Ground);
        for (const float Base : {WalkSpeed, RunSpeed})
        {
            Move->MaxWalkSpeed = UVTGSaPaceSubsystem::SaSpeedInThisMap(Sa, Base);
            Near(TEXT("speed"), Move->MaxWalkSpeed, Base * Multiplier, .1f);
            for (int32 Frame = 0; Frame < 60; ++Frame)
            {
                Move->SetMovementMode(MOVE_Walking);
                Move->Velocity = FVector(Move->MaxWalkSpeed, 0, 0);
                *Accel->ContainerPtrToValuePtr<FVector>(Move) = FVector(1500, 0, 0);
                Sa->GetMesh()->TickAnimation(1.f / 30.f, false);
                Sa->GetMesh()->RefreshBoneTransforms();
            }
            Near(TEXT("blend space speed"), Ground->GetFloatingPointPropertyValue(Ground->ContainerPtrToValuePtr<void>(Anim)), Base, .5f);
            bool bPlaying = false;
            auto Look = [&](const FAnimTickRecord& Record)
            {
                if (Record.SourceAsset && Record.SourceAsset->GetPathName() == Loco && Record.EffectiveBlendWeight > .5f)
                {
                    bPlaying = true;
                    Near(TEXT("blend space play rate"), Record.PlayRateMultiplier, Multiplier, .001f);
                }
            };
            for (const auto& Record : Anim->GetUngroupedActivePlayersRead()) Look(Record);
            for (const auto& Group : Anim->GetSyncGroupMapRead())
                for (const auto& Record : Group.Value.ActivePlayers) Look(Record);
            Near(TEXT("locomotion blend space is playing"), bPlaying, 1.f, .1f);
        }
        World->DestroyWorld(false);
        GEngine->DestroyWorldContext(World);
    }
    TestCombat(Near);
    for (const TPair<const TCHAR*, float>& Map : Maps)
    {
        auto* Blueprint = LoadObject<UBlueprint>(nullptr, Map.Key);
        Near(Map.Key, GetDefault<AVTGLevelManagerBase>(Blueprint->GeneratedClass)->SaSpeedMultiplier, Map.Value, .001f);
    }
    UE_LOG(LogTemp, Display, TEXT("LOCO TEST %s, %d failed"), Failed ? TEXT("FAILED") : TEXT("PASSED"), Failed);
    return Failed ? 30 : 0;
}

/** What runs into each speed, and what the dodge key runs into. */
void DumpWiring()
{
    auto* Blueprint = LoadObject<UBlueprint>(nullptr, PlayerBlueprint);
    for (auto* Node : NodesOf<UK2Node>(Blueprint))
    {
        const auto* Set = Cast<UK2Node_VariableSet>(Node);
        const bool bSpeed = Set && Set->GetVarName() == TEXT("MaxWalkSpeed");
        if (!bSpeed && !Node->GetNodeTitle(ENodeTitleType::ListView).ToString().Contains(TEXT("IA_Dodge")))
            continue;
        for (UEdGraphPin* Pin : Node->Pins)
            for (UEdGraphPin* Other : Pin->LinkedTo)
                UE_LOG(LogTemp, Display, TEXT("LOCO   wire %s.%s -- %s.%s"), *Node->GetName(), *Pin->PinName.ToString(),
                       *Other->GetOwningNode()->GetName(), *Other->PinName.ToString());
    }
}

int32 Inspect()
{
    DumpWiring();
    DumpSpeeds();
    DumpAnimGraph();
    for (const TCHAR* Path : {Loco, Hammer})
    {
        DumpBlendSpace(Path);
        AuditFootsteps(Path);
    }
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
    if (FParse::Param(*Params, TEXT("Apply")))
    {
        ScaleBlendSpace(Loco, Baseline, 497.6f);
        ScaleBlendSpace(Hammer, Baseline, 497.6f);
        if (!PatchPlayer()) return 20;
        if (!PatchAnimBlueprint()) return 21;
        if (!SetMaps()) return 22;
    }
    if (FParse::Param(*Params, TEXT("RenameUsers")) && !RenameInUsers())
        return 23;
    if (FParse::Param(*Params, TEXT("Test")))
        return Test();
    return Inspect();
}
