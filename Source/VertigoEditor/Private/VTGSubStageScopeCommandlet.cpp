#include "VTGSubStageScopeCommandlet.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "K2Node_CallFunction.h"
#include "K2Node_Self.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/CompilerResultsLog.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"
#include "VTGLevelStatics.h"
#include "VTGSubStageStart.h"

UVTGSubStageScopeCommandlet::UVTGSubStageScopeCommandlet()
{
    IsClient = false;
    IsEditor = true;
    IsServer = false;
    LogToConsole = true;
}

namespace SubStageScope
{
const TCHAR* const Blueprints[] = {
    TEXT("/Game/Blueprints/BPA_0SmartTrigger"),       TEXT("/Game/Blueprints/BPA_SmartProp"),
    TEXT("/Game/Blueprints/BPA_StageBlockingVolume"), TEXT("/Game/Blueprints/BP_0CameraLockPoint"),
    TEXT("/Game/Blueprints/BP_0ISXInteractiveCollision"),
};
const FText Category = FText::FromString(TEXT("Sub-Stage"));
const TCHAR* const Tooltip =
    TEXT("读档回到这里列出的 sub-stage 时，这个 actor 自己消失（不进存档）。\n")
    TEXT("填的是它已经被用掉之后的那些段，比如一次性 trigger 之后的 sub-stage。\n")
    TEXT("不填 = 和以前一样。名字要和 Hard Initiate 里 sub-stage switch 的 case 一致。");

/** "Destroy if Not on Stage" / "DestroyIfNotOnStage" / "Destroy If Not On Stage" - all spellings in use. */
UEdGraph* StageFilter(UBlueprint* BP)
{
    for (UEdGraph* Graph : BP->FunctionGraphs)
        if (Graph->GetName().Replace(TEXT(" "), TEXT("")).Equals(TEXT("DestroyIfNotOnStage"), ESearchCase::IgnoreCase))
            return Graph;
    return nullptr;
}

UK2Node_CallFunction* FindCall(UEdGraph* Graph, FName Function)
{
    for (UEdGraphNode* Node : Graph->Nodes)
        if (auto* Call = Cast<UK2Node_CallFunction>(Node); Call && Call->FunctionReference.GetMemberName() == Function) return Call;
    return nullptr;
}

const FBPVariableDescription* FindList(UBlueprint* BP)
{
    for (const FBPVariableDescription& Var : BP->NewVariables)
        if (Var.VarName == AVTGSubStageStart::GoneInSubStagesProperty) return &Var;
    return nullptr;
}

bool ListIsRight(const FBPVariableDescription* Var)
{
    return Var && Var->VarType.ContainerType == EPinContainerType::Array && Var->VarType.PinCategory == UEdGraphSchema_K2::PC_Name &&
           !(Var->PropertyFlags & CPF_DisableEditOnInstance) && Var->Category.EqualTo(Category);
}

void AddList(UBlueprint* BP)
{
    const FName Name = AVTGSubStageStart::GoneInSubStagesProperty;
    if (!FindList(BP))
    {
        FEdGraphPinType Type;
        Type.PinCategory = UEdGraphSchema_K2::PC_Name;
        Type.ContainerType = EPinContainerType::Array;
        check(FBlueprintEditorUtils::AddMemberVariable(BP, Name, Type));
    }
    FBlueprintEditorUtils::SetBlueprintOnlyEditableFlag(BP, Name, false);
    FBlueprintEditorUtils::SetBlueprintVariableCategory(BP, Name, nullptr, Category, true);
    FBlueprintEditorUtils::SetBlueprintVariableMetaData(BP, Name, nullptr, TEXT("tooltip"), Tooltip);
    for (FBPVariableDescription& Var : BP->NewVariables)
        if (Var.VarName == Name) Var.FriendlyName = TEXT("Gone In Sub-Stages");
}

/** Same spot, same wires: only the node changes, so the function still reads the same. */
void SwapToNoSave(UEdGraph* Graph)
{
    UK2Node_CallFunction* Old = FindCall(Graph, GET_FUNCTION_NAME_CHECKED(AActor, K2_DestroyActor));
    if (!Old) return;
    auto* New = NewObject<UK2Node_CallFunction>(Graph);
    New->FunctionReference.SetExternalMember(GET_FUNCTION_NAME_CHECKED(UVTGLevelStatics, DestroyActorNoSave), UVTGLevelStatics::StaticClass());
    New->NodePosX = Old->NodePosX;
    New->NodePosY = Old->NodePosY;
    New->NodeComment = Old->NodeComment;
    Graph->AddNode(New, false, false);
    New->CreateNewGuid();
    New->AllocateDefaultPins();
    auto* Self = NewObject<UK2Node_Self>(Graph);
    Self->NodePosX = Old->NodePosX - 160;
    Self->NodePosY = Old->NodePosY + 80;
    Graph->AddNode(Self, false, false);
    Self->CreateNewGuid();
    Self->AllocateDefaultPins();
    const UEdGraphSchema_K2* Schema = GetDefault<UEdGraphSchema_K2>();
    check(Schema->TryCreateConnection(Self->FindPin(UEdGraphSchema_K2::PN_Self), New->FindPin(TEXT("Actor"))));
    for (const FName Pin : {UEdGraphSchema_K2::PN_Execute, UEdGraphSchema_K2::PN_Then})
        for (UEdGraphPin* Linked : TArray<UEdGraphPin*>(Old->FindPin(Pin)->LinkedTo))
            check(Schema->TryCreateConnection(Linked, New->FindPin(Pin)));
    Old->BreakAllNodeLinks();
    Graph->RemoveNode(Old);
}

bool Save(UBlueprint* BP)
{
    FCompilerResultsLog Results;
    FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
    if (Results.NumErrors > 0) return false;
    UPackage* Package = BP->GetOutermost();
    Package->FullyLoad();
    ResetLoaders(Package);
    Package->MarkPackageDirty();
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    Args.SaveFlags = SAVE_NoError;
    return UPackage::SavePackage(Package, BP, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
}
}

int32 UVTGSubStageScopeCommandlet::Main(const FString& Params)
{
    using namespace SubStageScope;
    const bool bApply = FParse::Param(*Params, TEXT("Apply"));
    int32 Bad = 0;
    for (const TCHAR* Path : Blueprints)
    {
        auto* BP = LoadObject<UBlueprint>(nullptr, Path);
        if (!BP) { UE_LOG(LogTemp, Error, TEXT("SUB-STAGE SCOPE %s: not found"), Path); ++Bad; continue; }
        UEdGraph* Filter = StageFilter(BP);
        if (!Filter) { UE_LOG(LogTemp, Error, TEXT("SUB-STAGE SCOPE %s: no Destroy if Not on Stage function"), Path); ++Bad; continue; }
        if (bApply)
        {
            AddList(BP);
            SwapToNoSave(Filter);
            if (!Save(BP)) { UE_LOG(LogTemp, Error, TEXT("SUB-STAGE SCOPE %s: compile/save FAILED"), Path); ++Bad; continue; }
        }
        const bool bList = ListIsRight(FindList(BP));
        const bool bNoSave = FindCall(Filter, GET_FUNCTION_NAME_CHECKED(UVTGLevelStatics, DestroyActorNoSave)) &&
                             !FindCall(Filter, GET_FUNCTION_NAME_CHECKED(AActor, K2_DestroyActor));
        // The runtime looks the list up on the generated class: make sure that is where it ended up.
        const auto* Property = BP->GeneratedClass ? FindFProperty<FArrayProperty>(BP->GeneratedClass, AVTGSubStageStart::GoneInSubStagesProperty) : nullptr;
        const bool bRuntime = Property && Property->Inner->IsA<FNameProperty>();
        UE_LOG(LogTemp, Display, TEXT("SUB-STAGE SCOPE %s: list=%s stageFilterNoSave=%s runtimeVisible=%s"), Path,
               bList ? TEXT("ok") : TEXT("MISSING"), bNoSave ? TEXT("ok") : TEXT("MISSING"), bRuntime ? TEXT("ok") : TEXT("MISSING"));
        if (!bList || !bNoSave || !bRuntime) ++Bad;
    }
    UE_LOG(LogTemp, Display, TEXT("SUB-STAGE SCOPE %s"), Bad ? TEXT("FAILED") : TEXT("PASS: all five carry Gone In Sub-Stages and remove themselves off-stage without saving"));
    return Bad ? 1 : 0;
}
