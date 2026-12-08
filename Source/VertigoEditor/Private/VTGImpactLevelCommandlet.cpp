#include "VTGImpactLevelCommandlet.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Combat/VTGCombatStatics.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "FileHelpers.h"
#include "HAL/FileManager.h"
#include "K2Node_CallFunction.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_FunctionResult.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_Message.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "VTGInstanceOverrides.h"

namespace VTGImpactLevel
{
const TCHAR* InterfacePath = TEXT("/Game/AI/BossAIToolkit/Blueprints/Interfaces/BI_Ability.BI_Ability");
const TCHAR* SaPath = TEXT("/Game/ThirdPerson/Blueprints/BP_Player_Sa.BP_Player_Sa");
const TCHAR* EggPath = TEXT("/Game/Characters/Monster/SeaMonsterBoss/BP_SeaMonster_Egg.BP_SeaMonster_Egg");
const FName Question = TEXT("GetStaggerInfo");
const FName HitTypePin = TEXT("HitType");
const TCHAR* Heavy = TEXT("NewEnumerator2"); // E_HitType: NewEnumerator1 = Light, NewEnumerator2 = Heavy
const TCHAR* EggInterruptedBy = TEXT("(NewEnumerator2)");

void Backup(const UPackage* Package)
{
    const FString Name = Package->GetName();
    const FString Extension = FPackageName::GetAssetPackageExtension();
    const FString To = FPaths::ProjectDir() / TEXT("Scripts/ImpactLevel/Backup") / Name.RightChop(1) + Extension;
    if (!IFileManager::Get().FileExists(*To))
        IFileManager::Get().Copy(*To, *FPackageName::LongPackageNameToFilename(Name, Extension));
}

UEdGraph* QuestionGraph(UBlueprint* Blueprint, const UClass* Interface)
{
    for (FBPInterfaceDescription& Each : Blueprint->ImplementedInterfaces)
        if (Each.Interface == Interface)
            for (UEdGraph* Graph : Each.Graphs)
                if (Graph && Graph->GetFName() == Question)
                    return Graph;
    return nullptr;
}

bool AsksIsHeavyHit(const UEdGraph* Graph)
{
    for (const UEdGraphNode* Node : Graph ? Graph->Nodes : TArray<TObjectPtr<UEdGraphNode>>())
        if (const auto* Call = Cast<UK2Node_CallFunction>(Node))
            if (Call->GetTargetFunction() &&
                Call->GetTargetFunction() == UVTGCombatStatics::StaticClass()->FindFunctionByName(TEXT("IsHeavyHit")))
                return true;
    return false;
}

/** The egg's own Behavior component (its override of the inherited one), never the parent's. */
UObject* EggBehavior(UBlueprint* Egg)
{
    for (UActorComponent* Template : VTGInstanceOverrides::EffectiveTemplates(Egg->GeneratedClass))
        if (Template->GetClass()->GetName().StartsWith(TEXT("BPC_Boss_Behavior")))
            return Template->IsIn(Egg) || Template->IsIn(Egg->GeneratedClass) ? Template : nullptr;
    return nullptr;
}

/** Everything that talks to BI_Ability: who implements it, who asks it, who checks for it. */
void Survey(const UClass* Interface)
{
    IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
    TArray<FName> Referencers;
    Registry.GetReferencers(Interface->GetOutermost()->GetFName(), Referencers);
    for (const FName& Package : Referencers)
    {
        if (Package.ToString().Contains(TEXT("/BackUp/")))
            continue;
        TArray<FAssetData> Assets;
        Registry.GetAssetsByPackageName(Package, Assets);
        for (const FAssetData& Asset : Assets)
        {
            UBlueprint* Blueprint = Cast<UBlueprint>(Asset.GetAsset());
            if (!Blueprint)
                continue;
            for (const FBPInterfaceDescription& Each : Blueprint->ImplementedInterfaces)
                if (Each.Interface == Interface)
                    UE_LOG(LogTemp, Display, TEXT("IMPACT %s implements BI_Ability"), *Blueprint->GetName());
            TArray<UEdGraph*> Graphs;
            Blueprint->GetAllGraphs(Graphs);
            for (const UEdGraph* Graph : Graphs)
                for (const UEdGraphNode* Node : Graph->Nodes)
                {
                    if (const auto* Message = Cast<UK2Node_Message>(Node))
                    {
                        if (Message->FunctionReference.GetMemberParentClass() != Interface)
                            continue;
                        const UEdGraphPin* Target = Message->FindPin(UEdGraphSchema_K2::PN_Self);
                        const FString Who = Target && Target->LinkedTo.Num()
                                                ? Target->LinkedTo[0]->GetOwningNode()->GetNodeTitle(ENodeTitleType::ListView).ToString()
                                                : TEXT("self");
                        UE_LOG(LogTemp, Display, TEXT("IMPACT %s.%s asks %s of [%s]"), *Blueprint->GetName(),
                               *Graph->GetName(), *Message->FunctionReference.GetMemberName().ToString(), *Who);
                    }
                    for (const UEdGraphPin* Pin : Node ? Node->Pins : TArray<UEdGraphPin*>())
                        if (Pin && Pin->DefaultObject == Interface)
                            UE_LOG(LogTemp, Display, TEXT("IMPACT %s.%s CHECKS for BI_Ability: %s"), *Blueprint->GetName(),
                                   *Graph->GetName(), *Node->GetNodeTitle(ENodeTitleType::ListView).ToString());
                }
        }
    }
}

/** Sa answers GetStaggerInfo: Heavy for a finisher, Light otherwise, posture damage 0. */
bool WireSa(UBlueprint* Sa, UClass* Interface)
{
    if (!FBlueprintEditorUtils::ImplementsInterface(Sa, true, Interface) &&
        !FBlueprintEditorUtils::ImplementNewInterface(Sa, Interface->GetClassPathName()))
        return false;
    UEdGraph* Graph = QuestionGraph(Sa, Interface);
    if (!Graph)
        return false;
    UK2Node_FunctionEntry* Entry = nullptr;
    UK2Node_FunctionResult* Light = nullptr;
    for (UEdGraphNode* Node : Graph->Nodes)
    {
        Entry = Entry ? Entry : Cast<UK2Node_FunctionEntry>(Node);
        Light = Light ? Light : Cast<UK2Node_FunctionResult>(Node);
    }
    if (!Entry || !Light)
        return false;
    const UEdGraphSchema_K2* Schema = GetDefault<UEdGraphSchema_K2>();

    FGraphNodeCreator<UK2Node_CallFunction> MakeQuery(*Graph);
    UK2Node_CallFunction* Query = MakeQuery.CreateNode();
    Query->SetFromFunction(UVTGCombatStatics::StaticClass()->FindFunctionByName(TEXT("IsHeavyHit")));
    Query->NodePosX = Entry->NodePosX + 200;
    Query->NodePosY = Entry->NodePosY + 160;
    MakeQuery.Finalize();

    FGraphNodeCreator<UK2Node_IfThenElse> MakeBranch(*Graph);
    UK2Node_IfThenElse* Branch = MakeBranch.CreateNode();
    Branch->NodePosX = Entry->NodePosX + 450;
    Branch->NodePosY = Entry->NodePosY;
    MakeBranch.Finalize();

    FGraphNodeCreator<UK2Node_FunctionResult> MakeHeavy(*Graph);
    UK2Node_FunctionResult* HeavyResult = MakeHeavy.CreateNode();
    HeavyResult->FunctionReference = Light->FunctionReference;
    HeavyResult->NodePosX = Entry->NodePosX + 750;
    HeavyResult->NodePosY = Entry->NodePosY - 120;
    MakeHeavy.Finalize();

    Light->NodePosX = Entry->NodePosX + 750;
    Light->NodePosY = Entry->NodePosY + 120;

    UEdGraphPin* Then = Entry->FindPinChecked(UEdGraphSchema_K2::PN_Then);
    Then->BreakAllPinLinks();
    if (!Schema->TryCreateConnection(Then, Branch->GetExecPin()) ||
        !Schema->TryCreateConnection(Query->GetReturnValuePin(), Branch->GetConditionPin()) ||
        !Schema->TryCreateConnection(Branch->GetThenPin(), HeavyResult->GetExecPin()) ||
        !Schema->TryCreateConnection(Branch->GetElsePin(), Light->GetExecPin()))
        return false;
    UEdGraphPin* HeavyType = HeavyResult->FindPin(HitTypePin);
    if (!HeavyType)
        return false;
    Schema->TrySetDefaultValue(*HeavyType, Heavy);
    return HeavyType->DefaultValue == Heavy;
}

int32 Run(bool bApply)
{
    UBlueprint* InterfaceBP = LoadObject<UBlueprint>(nullptr, InterfacePath);
    UBlueprint* Sa = LoadObject<UBlueprint>(nullptr, SaPath);
    UBlueprint* Egg = LoadObject<UBlueprint>(nullptr, EggPath);
    UClass* Interface = InterfaceBP ? InterfaceBP->GeneratedClass.Get() : nullptr;
    UObject* Behavior = Egg ? EggBehavior(Egg) : nullptr;
    const FProperty* InterruptedBy = Behavior ? FindFProperty<FProperty>(Behavior->GetClass(), TEXT("InterruptedBy")) : nullptr;
    if (!Interface || !Sa || !InterruptedBy)
    {
        UE_LOG(LogTemp, Error, TEXT("IMPACT missing: interface=%d Sa=%d egg's own InterruptedBy=%d"), Interface != nullptr,
               Sa != nullptr, InterruptedBy != nullptr);
        return 1;
    }
    Survey(Interface);

    const bool bSaDone = AsksIsHeavyHit(QuestionGraph(Sa, Interface));
    const FString EggNow = VTGInstanceOverrides::Export(InterruptedBy, Behavior);
    UE_LOG(LogTemp, Display, TEXT("IMPACT Sa answers GetStaggerInfo with IsHeavyHit: %s"), bSaDone ? TEXT("yes") : TEXT("no"));
    UE_LOG(LogTemp, Display, TEXT("IMPACT egg InterruptedBy = %s (target %s)"), *EggNow, EggInterruptedBy);
    if (!bApply)
        return 0;

    int32 Changed = 0;
    if (!bSaDone)
    {
        Backup(Sa->GetOutermost());
        if (!WireSa(Sa, Interface))
        {
            UE_LOG(LogTemp, Error, TEXT("IMPACT could not wire Sa's GetStaggerInfo - nothing saved"));
            return 1;
        }
        ++Changed;
    }
    if (EggNow != EggInterruptedBy)
    {
        Backup(Egg->GetOutermost());
        Behavior->Modify();
        InterruptedBy->ImportText_Direct(EggInterruptedBy, InterruptedBy->ContainerPtrToValuePtr<void>(Behavior), Behavior,
                                         PPF_None);
        if (VTGInstanceOverrides::Export(InterruptedBy, Behavior) != EggInterruptedBy)
        {
            UE_LOG(LogTemp, Error, TEXT("IMPACT egg InterruptedBy did not take - nothing saved"));
            return 1;
        }
        ++Changed;
    }
    TArray<UBlueprint*> Edited;
    if (!bSaDone)
        Edited.Add(Sa);
    if (EggNow != EggInterruptedBy)
        Edited.Add(Egg);
    TArray<UPackage*> Save;
    for (UBlueprint* Blueprint : Edited)
        {
            FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
            FKismetEditorUtilities::CompileBlueprint(Blueprint);
            if (Blueprint->Status == BS_Error)
            {
                UE_LOG(LogTemp, Error, TEXT("IMPACT %s no longer compiles - nothing saved"), *Blueprint->GetName());
                return 1;
            }
            Save.Add(Blueprint->GetOutermost());
        }
    if (Save.Num() && !UEditorLoadingAndSavingUtils::SavePackages(Save, /*bOnlyDirty*/ false))
        return 1;
    UE_LOG(LogTemp, Display, TEXT("IMPACT changed=%d"), Changed);
    return 0;
}
} // namespace VTGImpactLevel

UVTGImpactLevelCommandlet::UVTGImpactLevelCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UVTGImpactLevelCommandlet::Main(const FString& Params)
{
    return VTGImpactLevel::Run(Params.Contains(TEXT("-Apply")));
}
