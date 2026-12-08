#include "VTGCombatTuneCommandlet.h"

#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "HAL/FileManager.h"
#include "K2Node_CallFunction.h"
#include "Camera/CameraComponent.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "GameFramework/SpringArmComponent.h"
#include "K2Node_Event.h"
#include "K2Node_VariableSet.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/SavePackage.h"
#include "UObject/UnrealType.h"

namespace VTGCombatTune
{
const TCHAR* PlayerBlueprint = TEXT("/Game/ThirdPerson/Blueprints/BP_Player_Sa");
/** The ground ring every Boss AI Toolkit enemy draws before an attack, the Egg's Gas Burst included. */
const TCHAR* TelegraphMaterials[] = {
    TEXT("/Game/AI/BossAIToolkit/Assets/Decals/Materials/M_Telegraph"),
    TEXT("/Game/AI/BossAIToolkit/Assets/Decals/Materials/M_Telegraph_Sub"),
    TEXT("/Game/AI/BossAIToolkit/Assets/Decals/Materials/MI_Telegraph_Circle"),
    TEXT("/Game/AI/BossAIToolkit/Assets/Decals/Materials/MI_Telegraph_Cone"),
    TEXT("/Game/AI/BossAIToolkit/Assets/Decals/Materials/MI_Telegraph_Donut"),
    TEXT("/Game/AI/BossAIToolkit/Assets/Decals/Materials/MI_Telegraph_Line"),
};
/** How much further Sa reaches. */
const float Reach = 1.5f;
/** Where the two swing reaches have to end up: the authored 300 and 200, each 1.5x. */
const TMap<FName, float> Swing = {{FName("A"), 450.f}, {FName("B"), 300.f}};
/** Detection, likewise written outright: 500 authored, 1.5x. */
const float DetectionWanted = 750.f;

void Backup(UObject* Object)
{
    const FString File = FPackageName::LongPackageNameToFilename(Object->GetOutermost()->GetName(),
                                                                FPackageName::GetAssetPackageExtension());
    const FString To = FPaths::ProjectDir() / TEXT("Scripts/CombatTune/Backup") / FPaths::GetCleanFilename(File);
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

/** The telegraph is an asset chain, not code: print what it is and what can be tuned on it. */
void DumpTelegraph()
{
    for (const TCHAR* Path : TelegraphMaterials)
    {
        UObject* Loaded = LoadObject<UObject>(nullptr, Path);
        if (!Loaded)
        {
            UE_LOG(LogTemp, Warning, TEXT("TUNE missing %s"), Path);
            continue;
        }
        if (auto* Instance = Cast<UMaterialInstanceConstant>(Loaded))
        {
            UE_LOG(LogTemp, Display, TEXT("TUNE ==== %s (instance of %s) ===="), *Instance->GetName(),
                   *GetNameSafe(Instance->Parent));
            for (const FScalarParameterValue& Value : Instance->ScalarParameterValues)
                UE_LOG(LogTemp, Display, TEXT("TUNE   scalar %s = %.3f"), *Value.ParameterInfo.Name.ToString(),
                       Value.ParameterValue);
            for (const FVectorParameterValue& Value : Instance->VectorParameterValues)
                UE_LOG(LogTemp, Display, TEXT("TUNE   vector %s = %s"), *Value.ParameterInfo.Name.ToString(),
                       *Value.ParameterValue.ToString());
            for (const FTextureParameterValue& Value : Instance->TextureParameterValues)
                UE_LOG(LogTemp, Display, TEXT("TUNE   texture %s = %s"), *Value.ParameterInfo.Name.ToString(),
                       *GetNameSafe(Value.ParameterValue));
            continue;
        }
        if (auto* Material = Cast<UMaterial>(Loaded))
        {
            UE_LOG(LogTemp, Display, TEXT("TUNE ==== %s (master, domain=%d blend=%d expressions=%d) ===="),
                   *Material->GetName(), int32(Material->MaterialDomain), int32(Material->BlendMode),
                   Material->GetExpressions().Num());
            TArray<FMaterialParameterInfo> Infos;
            TArray<FGuid> Guids;
            Material->GetAllScalarParameterInfo(Infos, Guids);
            for (const FMaterialParameterInfo& Info : Infos)
            {
                float Value = 0.f;
                Material->GetScalarParameterValue(Info, Value);
                UE_LOG(LogTemp, Display, TEXT("TUNE   scalar %s = %.3f"), *Info.Name.ToString(), Value);
            }
            Infos.Reset();
            Material->GetAllVectorParameterInfo(Infos, Guids);
            for (const FMaterialParameterInfo& Info : Infos)
            {
                FLinearColor Value;
                Material->GetVectorParameterValue(Info, Value);
                UE_LOG(LogTemp, Display, TEXT("TUNE   vector %s = %s"), *Info.Name.ToString(), *Value.ToString());
            }
            Infos.Reset();
            Material->GetAllTextureParameterInfo(Infos, Guids);
            for (const FMaterialParameterInfo& Info : Infos)
            {
                UTexture* Value = nullptr;
                Material->GetTextureParameterValue(Info, Value);
                UE_LOG(LogTemp, Display, TEXT("TUNE   texture %s = %s"), *Info.Name.ToString(), *GetNameSafe(Value));
            }
        }
    }
}

/** Sa's reach is a literal on each Find Melee Targets node, not a variable. */
/** What the player exposes for entering combat, and which graph writes InCombat. */
/** How the player actually loses health: which damage event she implements, if any. */
void DumpDamageEntry()
{
    auto* Blueprint = LoadObject<UBlueprint>(nullptr, PlayerBlueprint);
    if (!Blueprint || !Blueprint->GeneratedClass)
        return;
    for (UFunction* Function : TFieldRange<UFunction>(Blueprint->GeneratedClass, EFieldIterationFlags::None))
        if (Function->GetName().Contains(TEXT("Damage")) || Function->GetName().Contains(TEXT("Hurt")) ||
            Function->GetName().Contains(TEXT("Health")))
            UE_LOG(LogTemp, Display, TEXT("TUNE damage function %s (%d params)"), *Function->GetName(),
                   Function->NumParms);
    TArray<UEdGraph*> Graphs;
    Blueprint->GetAllGraphs(Graphs);
    for (UEdGraph* Graph : Graphs)
        for (UEdGraphNode* Node : Graph->Nodes)
        {
            if (auto* Event = Cast<UK2Node_Event>(Node))
            {
                const FString Name = Event->EventReference.GetMemberName().ToString();
                if (Name.Contains(TEXT("Damage")))
                    UE_LOG(LogTemp, Display, TEXT("TUNE damage event %s in %s"), *Name, *Graph->GetName());
            }
            if (auto* Set = Cast<UK2Node_VariableSet>(Node); Set && Set->GetVarName() == FName("Health"))
                UE_LOG(LogTemp, Display, TEXT("TUNE damage: set Health in %s"), *Graph->GetName());
        }
    if (auto* Character = Cast<AActor>(Blueprint->GeneratedClass->GetDefaultObject()))
        UE_LOG(LogTemp, Display, TEXT("TUNE damage: CanBeDamaged=%d"), Character->CanBeDamaged());
}
/** Every camera distance the player carries, and every place one is written. */
void DumpCameras()
{
    auto* Blueprint = LoadObject<UBlueprint>(nullptr, PlayerBlueprint);
    if (!Blueprint || !Blueprint->GeneratedClass)
        return;
    for (UClass* Step = Blueprint->GeneratedClass; Step; Step = Step->GetSuperClass())
        if (auto* Generated = Cast<UBlueprintGeneratedClass>(Step); Generated && Generated->SimpleConstructionScript)
            for (USCS_Node* Node : Generated->SimpleConstructionScript->GetAllNodes())
            {
                if (auto* Arm = Cast<USpringArmComponent>(Node->ComponentTemplate))
                    UE_LOG(LogTemp, Display, TEXT("TUNE camera arm %s length=%.1f lag=%d socket=%s"),
                           *Node->GetVariableName().ToString(), Arm->TargetArmLength,
                           Arm->bEnableCameraLag ? 1 : 0, *Arm->SocketOffset.ToCompactString());
                if (auto* Cam = Cast<UCameraComponent>(Node->ComponentTemplate))
                    UE_LOG(LogTemp, Display, TEXT("TUNE camera %s fov=%.1f"), *Node->GetVariableName().ToString(),
                           Cam->FieldOfView);
            }
    // The two camera distances are Blueprint variables, not component defaults: ToggleCombatMode
    // swaps between them.
    UObject* CDO = Blueprint->GeneratedClass->GetDefaultObject();
    for (TFieldIterator<FProperty> It(Blueprint->GeneratedClass, EFieldIterationFlags::None); It; ++It)
        if (It->GetName().Contains(TEXT("Cam_")) || It->GetName().Contains(TEXT("Arm Length")))
        {
            FString Value;
            It->ExportTextItem_Direct(Value, It->ContainerPtrToValuePtr<void>(CDO), nullptr, nullptr, PPF_None);
            UE_LOG(LogTemp, Display, TEXT("TUNE camera var %s = %s"), *It->GetName(), *Value);
        }
    TArray<UEdGraph*> Graphs;
    Blueprint->GetAllGraphs(Graphs);
    for (UEdGraph* Graph : Graphs)
        for (UEdGraphNode* Node : Graph->Nodes)
        {
            FString What;
            if (auto* Set = Cast<UK2Node_VariableSet>(Node);
                Set && (Set->GetVarName().ToString().Contains(TEXT("ArmLength")) ||
                        Set->GetVarName().ToString().Contains(TEXT("SocketOffset")) ||
                        Set->GetVarName().ToString().Contains(TEXT("FieldOfView"))))
                What = TEXT("set ") + Set->GetVarName().ToString();
            if (auto* Call = Cast<UK2Node_CallFunction>(Node);
                Call && Call->FunctionReference.GetMemberName().ToString().Contains(TEXT("ArmLength")))
                What = Call->FunctionReference.GetMemberName().ToString();
            if (What.IsEmpty())
                continue;
            FString Literals;
            for (UEdGraphPin* Pin : Node->Pins)
                if (Pin->Direction == EGPD_Input && Pin->LinkedTo.Num() == 0 && !Pin->DefaultValue.IsEmpty())
                    Literals += FString::Printf(TEXT("%s=%s "), *Pin->PinName.ToString(), *Pin->DefaultValue);
            UE_LOG(LogTemp, Display, TEXT("TUNE camera graph %s : %s | %s"), *Graph->GetName(), *What, *Literals);
        }
}
void DumpCombatEntry()
{
    auto* Blueprint = LoadObject<UBlueprint>(nullptr, PlayerBlueprint);
    if (!Blueprint || !Blueprint->GeneratedClass)
        return;
    for (UFunction* Function : TFieldRange<UFunction>(Blueprint->GeneratedClass, EFieldIterationFlags::None))
        if (Function->GetName().Contains(TEXT("Combat")) || Function->GetName().Contains(TEXT("Battle")))
            UE_LOG(LogTemp, Display, TEXT("TUNE entry function %s (%d params)"), *Function->GetName(),
                   Function->NumParms);
    TArray<UEdGraph*> Graphs;
    Blueprint->GetAllGraphs(Graphs);
    for (UEdGraph* Graph : Graphs)
        for (UEdGraphNode* Node : Graph->Nodes)
        {
            FString What;
            if (auto* Set = Cast<UK2Node_VariableSet>(Node); Set && Set->GetVarName() == FName("InCombat"))
                What = TEXT("set InCombat");
            if (auto* Call = Cast<UK2Node_CallFunction>(Node);
                Call && Call->FunctionReference.GetMemberName().ToString().Contains(TEXT("CombatMode")))
                What = Call->FunctionReference.GetMemberName().ToString();
            if (!What.IsEmpty())
                UE_LOG(LogTemp, Display, TEXT("TUNE entry %s : %s"), *Graph->GetName(), *What);
        }
}
int32 Melee(bool bApply)
{
    auto* Blueprint = LoadObject<UBlueprint>(nullptr, PlayerBlueprint);
    check(Blueprint);
    TArray<UEdGraph*> Graphs;
    Blueprint->GetAllGraphs(Graphs);
    int32 Changed = 0;
    for (UEdGraph* Graph : Graphs)
        for (UEdGraphNode* Node : Graph->Nodes)
        {
            auto* Call = Cast<UK2Node_CallFunction>(Node);
            if (!Call || Call->FunctionReference.GetMemberName() != FName("FindMeleeTargets"))
                continue;
            UEdGraphPin* Radius = Call->FindPin(TEXT("Radius"));
            if (!Radius)
                continue;
            if (Radius->LinkedTo.Num() > 0)
            {
                // The swing's reach is picked by a Select node, so the literals to move are its
                // inputs rather than the pin itself. Follow exactly one hop: anything deeper is
                // someone computing a radius, and widening that silently would be guesswork.
                UEdGraphNode* Feeder = Radius->LinkedTo[0]->GetOwningNode();
                for (UEdGraphPin* Pin : Feeder->Pins)
                {
                    if (Pin->Direction != EGPD_Input || Pin->LinkedTo.Num() > 0 || Pin->DefaultValue.IsEmpty())
                        continue;
                    if (Pin->PinType.PinCategory != UEdGraphSchema_K2::PC_Real &&
                        Pin->PinType.PinCategory != UEdGraphSchema_K2::PC_Float)
                        continue;
                    const float Reached = FCString::Atof(*Pin->DefaultValue);
                    UE_LOG(LogTemp, Display, TEXT("TUNE melee %s swing reach %s=%.1f (via %s)"), *Graph->GetName(),
                           *Pin->PinName.ToString(), Reached,
                           *Feeder->GetNodeTitle(ENodeTitleType::ListView).ToString());
                    // Written outright rather than multiplied. Multiplying needed a list of the
                    // authored values to recognise, and when the heavy reach became 450 the light
                    // one's new 300 was still on that list - so a second run scaled it again and
                    // the two reaches collapsed into one. A target value cannot do that.
                    const float* Want = Swing.Find(Pin->PinName);
                    if (!bApply || !Want || FMath::IsNearlyEqual(*Want, Reached, .5f))
                        continue;
                    if (Changed == 0)
                    {
                        Backup(Blueprint);
                        Blueprint->Modify();
                    }
                    Pin->Modify();
                    Pin->DefaultValue = FString::SanitizeFloat(*Want);
                    UE_LOG(LogTemp, Display, TEXT("TUNE   %.1f -> %s"), Reached, *Pin->DefaultValue);
                    ++Changed;
                }
                continue;
            }
            // How far she looks for someone to face - the detection range, as opposed to the reach
            // of the swing itself. Both move together now, so the two cannot drift apart.
            const float Was = FCString::Atof(*Radius->DefaultValue);
            UE_LOG(LogTemp, Display, TEXT("TUNE melee %s detection radius=%.1f"), *Graph->GetName(), Was);
            if (!bApply || FMath::IsNearlyEqual(Was, DetectionWanted, .5f))
                continue;
            if (Changed == 0)
            {
                Backup(Blueprint);
                Blueprint->Modify();
            }
            Radius->Modify();
            Radius->DefaultValue = FString::SanitizeFloat(DetectionWanted);
            UE_LOG(LogTemp, Display, TEXT("TUNE   %.1f -> %s"), Was, *Radius->DefaultValue);
            ++Changed;
        }
    if (!Changed)
        return 0;
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FCompilerResultsLog Results;
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
    UE_LOG(LogTemp, Display, TEXT("TUNE melee compile errors=%d warnings=%d changed=%d"), Results.NumErrors,
           Results.NumWarnings, Changed);
    if (Results.NumErrors || Blueprint->Status == BS_Error)
        return 20;
    Save(Blueprint);
    return 0;
}
} // namespace VTGCombatTune

UVTGCombatTuneCommandlet::UVTGCombatTuneCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UVTGCombatTuneCommandlet::Main(const FString& Params)
{
    using namespace VTGCombatTune;
    const bool bApply = FParse::Param(*Params, TEXT("Apply"));
    if (const int32 Bad = Melee(bApply))
        return Bad;
    DumpTelegraph();
    DumpCombatEntry();
    DumpCameras();
    DumpDamageEntry();
    return 0;
}
