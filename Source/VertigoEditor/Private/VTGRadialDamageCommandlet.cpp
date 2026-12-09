#include "VTGRadialDamageCommandlet.h"

#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "FileHelpers.h"
#include "HAL/FileManager.h"
#include "K2Node_CallFunction.h"
#include "K2Node_Event.h"
#include "K2Node_Knot.h"
#include "K2Node_Message.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"

namespace VTGRadialDamage
{
const TCHAR* SaPath = TEXT("/Game/ThirdPerson/Blueprints/BP_Player_Sa");
const FName Health(TEXT("Health"));
const FName NewDamage(TEXT("NewDamage"));

/** The pieces of the radial path, found by wiring rather than node names (those change on every edit). */
struct FPath
{
    UK2Node_Message* Process = nullptr; // Process Damage fed by Event RadialDamage
    UEdGraphPin* ExecOut = nullptr;     // the exec pin that leads on from it (through reroutes)
    UK2Node_VariableSet* SharedSet = nullptr;
    UEdGraphPin* UiExec = nullptr;      // Update Health UI's exec input, after the shared Set Health
    UEdGraphPin* UiHealthInt = nullptr; // the int feeding Update Health UI's CurrentHealth
};

UEdGraphNode* Owner(const UEdGraphPin* Pin) { return Pin ? Pin->GetOwningNode() : nullptr; }

bool Find(UBlueprint* Sa, FPath& Out)
{
    for (UEdGraph* Graph : Sa->UbergraphPages)
        for (UEdGraphNode* Node : Graph->Nodes)
        {
            auto* Event = Cast<UK2Node_Event>(Node);
            if (!Event || Event->EventReference.GetMemberName() != FName("ReceiveRadialDamage"))
                continue;
            const UEdGraphPin* Type = Event->FindPin(TEXT("DamageType"));
            for (const UEdGraphPin* Linked : Type ? Type->LinkedTo : TArray<UEdGraphPin*>())
                if (auto* Message = Cast<UK2Node_Message>(Owner(Linked)))
                    Out.Process = Message;
        }
    if (!Out.Process)
        return false;
    UEdGraphPin* From = Out.Process->FindPinChecked(UEdGraphSchema_K2::PN_Then);
    while (From->LinkedTo.Num() == 1)
        if (auto* Knot = Cast<UK2Node_Knot>(Owner(From->LinkedTo[0])))
            From = Knot->GetOutputPin();
        else
            break;
    Out.ExecOut = From;
    Out.SharedSet = From->LinkedTo.Num() == 1 ? Cast<UK2Node_VariableSet>(Owner(From->LinkedTo[0])) : nullptr;
    // Already applied: the radial path ends in its own Set Health, whose `then` leads to the same UI call.
    const UEdGraphPin* Then = Out.SharedSet ? Out.SharedSet->FindPin(UEdGraphSchema_K2::PN_Then) : nullptr;
    Out.UiExec = Then && Then->LinkedTo.Num() == 1 ? Then->LinkedTo[0] : nullptr;
    if (auto* Ui = Cast<UK2Node_CallFunction>(Owner(Out.UiExec)))
        if (UEdGraphPin* Current = Ui->FindPin(TEXT("CurrentHealth")); Current && Current->LinkedTo.Num() == 1)
            if (auto* ToFloat = Cast<UK2Node_CallFunction>(Owner(Current->LinkedTo[0])))
                Out.UiHealthInt = ToFloat->FindPin(TEXT("InInt"));
    return Out.SharedSet && Out.SharedSet->GetVarName() == Health;
}

bool Wired(const FPath& Path)
{
    return Path.Process->FindPinChecked(NewDamage)->LinkedTo.Num() > 0;
}

template <class T> T* Spawn(UEdGraph* Graph, int32 X, int32 Y)
{
    T* Node = NewObject<T>(Graph);
    Node->NodePosX = X;
    Node->NodePosY = Y;
    Graph->AddNode(Node, false, false);
    Node->CreateNewGuid();
    Node->PostPlacedNewNode();
    return Node;
}

UK2Node_CallFunction* Call(UEdGraph* Graph, FName Function, int32 X, int32 Y)
{
    auto* Node = Spawn<UK2Node_CallFunction>(Graph, X, Y);
    Node->SetFromFunction(UKismetMathLibrary::StaticClass()->FindFunctionByName(Function));
    Node->AllocateDefaultPins();
    return Node;
}

UK2Node_VariableGet* GetHealth(UEdGraph* Graph, int32 X, int32 Y)
{
    auto* Node = Spawn<UK2Node_VariableGet>(Graph, X, Y);
    Node->VariableReference.SetSelfMember(Health);
    Node->AllocateDefaultPins();
    return Node;
}

int32 Apply(UBlueprint* Sa, FPath& Path)
{
    if (Wired(Path))
        return 0;
    if (!Path.UiExec || !Path.UiHealthInt)
    {
        UE_LOG(LogTemp, Error, TEXT("RADIAL Set Health is not followed by Update Health UI as expected - not touching it"));
        return 2;
    }
    const FString Extension = FPackageName::GetAssetPackageExtension();
    const FString To = FPaths::ProjectDir() / TEXT("Scripts/RadialDamage/Backup/BP_Player_Sa") + Extension;
    if (!IFileManager::Get().FileExists(*To))
        IFileManager::Get().Copy(*To, *FPackageName::LongPackageNameToFilename(Sa->GetOutermost()->GetName(), Extension));

    UEdGraph* Graph = Path.Process->GetGraph();
    const UEdGraphSchema_K2* Schema = GetDefault<UEdGraphSchema_K2>();
    Sa->Modify();
    Graph->Modify();
    const int32 X = Path.Process->NodePosX + 360, Y = Path.Process->NodePosY + 220;

    UK2Node_VariableGet* Before = GetHealth(Graph, X, Y + 80);
    UK2Node_CallFunction* Minus = Call(Graph, GET_FUNCTION_NAME_CHECKED(UKismetMathLibrary, Subtract_DoubleDouble), X + 200, Y + 80);
    UK2Node_CallFunction* Trunc = Call(Graph, GET_FUNCTION_NAME_CHECKED(UKismetMathLibrary, FTrunc), X + 400, Y + 80);
    auto* Set = Spawn<UK2Node_VariableSet>(Graph, X + 600, Y);
    Set->VariableReference.SetSelfMember(Health);
    Set->AllocateDefaultPins();

    check(Schema->TryCreateConnection(Before->FindPinChecked(Health), Minus->FindPinChecked(TEXT("A"))));
    check(Schema->TryCreateConnection(Path.Process->FindPinChecked(NewDamage), Minus->FindPinChecked(TEXT("B"))));
    check(Schema->TryCreateConnection(Minus->GetReturnValuePin(), Trunc->FindPinChecked(TEXT("A"))));
    check(Schema->TryCreateConnection(Trunc->GetReturnValuePin(), Set->FindPinChecked(Health)));

    Schema->BreakSinglePinLink(Path.ExecOut, Path.SharedSet->FindPinChecked(UEdGraphSchema_K2::PN_Execute));
    check(Schema->TryCreateConnection(Path.ExecOut, Set->FindPinChecked(UEdGraphSchema_K2::PN_Execute)));
    check(Schema->TryCreateConnection(Set->FindPinChecked(UEdGraphSchema_K2::PN_Then), Path.UiExec));

    // The bar shows Health as it now is, whichever path set it.
    UK2Node_VariableGet* After = GetHealth(Graph, Owner(Path.UiHealthInt)->NodePosX - 200, Owner(Path.UiHealthInt)->NodePosY);
    Path.UiHealthInt->BreakAllPinLinks();
    check(Schema->TryCreateConnection(After->FindPinChecked(Health), Path.UiHealthInt));

    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Sa);
    FKismetEditorUtilities::CompileBlueprint(Sa, EBlueprintCompileOptions::SkipGarbageCollection);
    if (Sa->Status == BS_Error)
    {
        UE_LOG(LogTemp, Error, TEXT("RADIAL BP_Player_Sa does not compile"));
        return 3;
    }
    if (!UEditorLoadingAndSavingUtils::SavePackages({Sa->GetOutermost()}, false))
        return 4;
    UE_LOG(LogTemp, Display, TEXT("RADIAL applied: radial damage now sets Health from its own Process Damage"));
    return 0;
}
} // namespace VTGRadialDamage

UVTGRadialDamageCommandlet::UVTGRadialDamageCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UVTGRadialDamageCommandlet::Main(const FString& Params)
{
    using namespace VTGRadialDamage;
    UBlueprint* Sa = LoadObject<UBlueprint>(nullptr, SaPath);
    check(Sa);
    FPath Path;
    if (!Find(Sa, Path))
    {
        UE_LOG(LogTemp, Error, TEXT("RADIAL could not find Event RadialDamage -> Process Damage -> Set Health in BP_Player_Sa"));
        return 2;
    }
    if (FParse::Param(*Params, TEXT("Apply")))
        if (const int32 Code = Apply(Sa, Path))
            return Code;
    FPath Again;
    const bool bOK = Find(Sa, Again) && Wired(Again);
    UE_LOG(LogTemp, Display, TEXT("RADIAL BP_Player_Sa radial damage uses its own NewDamage: %s"), bOK ? TEXT("yes") : TEXT("NO"));
    return bOK ? 0 : 1;
}
