#include "VTGAIKitHealthCommandlet.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "FileHelpers.h"
#include "HAL/FileManager.h"
#include "K2Node_CallFunction.h"
#include "K2Node_Event.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/UnrealType.h"

namespace VTGAIKitHealth
{
const TCHAR* BasePath = TEXT("/Game/AI/AIBehaviorSystem/Blueprint/AI/BP_AI_Base");
const TCHAR* BarFighterPath = TEXT("/Game/Characters/NPC/GenericOnes/DrunkBarFightGuy/BP_Enm_BarFighter");
const FName Current(TEXT("CurrentHealth"));
const FName Max(TEXT("MaxHealth"));
const FName UpdateBar(TEXT("UpdateHealthUI"));
const FName MaxPin(TEXT("MaxHealth"));
constexpr double BarFighterHealth = 200.0;

void Backup(const UPackage* Package)
{
    const FString Name = Package->GetName();
    const FString Extension = FPackageName::GetAssetPackageExtension();
    const FString To = FPaths::ProjectDir() / TEXT("Scripts/AIKitHealth/Backup") / Name.RightChop(1) + Extension;
    if (!IFileManager::Get().FileExists(*To))
        IFileManager::Get().Copy(*To, *FPackageName::LongPackageNameToFilename(Name, Extension));
}

UEdGraph* EventGraph(UBlueprint* Blueprint)
{
    return Blueprint->UbergraphPages.Num() ? Blueprint->UbergraphPages[0] : nullptr;
}

UK2Node_Event* BeginPlay(UEdGraph* Graph)
{
    for (UEdGraphNode* Node : Graph->Nodes)
        if (auto* Event = Cast<UK2Node_Event>(Node); Event && Event->EventReference.GetMemberName() == FName("ReceiveBeginPlay"))
            return Event;
    return nullptr;
}

bool SetsMaxFirst(UK2Node_Event* Event)
{
    const UEdGraphPin* Then = Event ? Event->FindPin(UEdGraphSchema_K2::PN_Then) : nullptr;
    const auto* Set = Then && Then->LinkedTo.Num() ? Cast<UK2Node_VariableSet>(Then->LinkedTo[0]->GetOwningNode()) : nullptr;
    return Set && Set->GetVarName() == Max;
}

TArray<UK2Node_CallFunction*> BarCalls(UEdGraph* Graph)
{
    TArray<UK2Node_CallFunction*> Out;
    for (UEdGraphNode* Node : Graph->Nodes)
        if (auto* Call = Cast<UK2Node_CallFunction>(Node); Call && Call->FunctionReference.GetMemberName() == UpdateBar)
            Out.Add(Call);
    return Out;
}

double Read(const UObject* Object, FName Name, bool& bOK)
{
    const auto* Number = CastField<FNumericProperty>(Object->GetClass()->FindPropertyByName(Name));
    bOK = Number != nullptr;
    return bOK ? Number->GetFloatingPointPropertyValue(Number->ContainerPtrToValuePtr<void>(Object)) : 0.;
}

/** Wired = MaxHealth exists, BeginPlay sets it first, and every bar update reads it. */
bool Report(UBlueprint* Base)
{
    UEdGraph* Graph = EventGraph(Base);
    const bool bVariable = FBlueprintEditorUtils::FindNewVariableIndex(Base, Max) != INDEX_NONE;
    const bool bBeginPlay = Graph && SetsMaxFirst(BeginPlay(Graph));
    int32 Literal = 0, Wired = 0;
    for (UK2Node_CallFunction* Call : Graph ? BarCalls(Graph) : TArray<UK2Node_CallFunction*>())
        if (const UEdGraphPin* Pin = Call->FindPin(MaxPin))
            (Pin->LinkedTo.Num() ? Wired : Literal) += 1;
    UE_LOG(LogTemp, Display, TEXT("AIHEALTH BP_AI_Base: MaxHealth variable %s, BeginPlay sets it first %s, bar updates reading it %d, still a literal %d"),
           bVariable ? TEXT("yes") : TEXT("NO"), bBeginPlay ? TEXT("yes") : TEXT("NO"), Wired, Literal);

    // Every AI-kit enemy Blueprint, and every placed copy whose starting health differs from its Blueprint.
    IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
    TArray<FAssetData> Assets;
    Registry.GetAssetsByPath(TEXT("/Game/Characters"), Assets, true);
    for (const FAssetData& Asset : Assets)
    {
        if (Asset.AssetClassPath != UBlueprint::StaticClass()->GetClassPathName() || Asset.PackagePath.ToString().Contains(TEXT("BackUp")))
            continue;
        auto* Blueprint = Cast<UBlueprint>(Asset.GetAsset());
        if (!Blueprint || !Blueprint->GeneratedClass || !Blueprint->GeneratedClass->IsChildOf(Base->GeneratedClass))
            continue;
        bool bOK = false;
        const UObject* CDO = Blueprint->GeneratedClass->GetDefaultObject();
        const double Health = Read(CDO, Current, bOK);
        UE_LOG(LogTemp, Display, TEXT("AIHEALTH %s starting health %.0f"), *Blueprint->GetName(), Health);
        TArray<FName> Referencers;
        Registry.GetReferencers(Asset.PackageName, Referencers);
        for (const FName& Package : Referencers)
        {
            TArray<FAssetData> InPackage;
            Registry.GetAssetsByPackageName(Package, InPackage);
            for (const FAssetData& Each : InPackage)
                if (Each.AssetClassPath == UWorld::StaticClass()->GetClassPathName())
                    if (const UWorld* Map = Cast<UWorld>(Each.GetAsset()); Map && Map->PersistentLevel)
                        for (const AActor* Actor : Map->PersistentLevel->Actors)
                            if (Actor && Actor->GetClass() == Blueprint->GeneratedClass)
                            {
                                const double Placed = Read(Actor, Current, bOK);
                                UE_LOG(LogTemp, Display, TEXT("AIHEALTH   placed in %s as %s: %.0f%s"), *Package.ToString(), *Actor->GetActorLabel(),
                                       Placed, FMath::IsNearlyEqual(Placed, Health) ? TEXT("") : TEXT("  <- overrides the Blueprint"));
                            }
        }
    }
    return bVariable && bBeginPlay && Literal == 0 && Wired > 0;
}

UK2Node_VariableGet* GetMax(UEdGraph* Graph, int32 X, int32 Y, FName Variable = Max)
{
    auto* Get = NewObject<UK2Node_VariableGet>(Graph);
    Get->VariableReference.SetSelfMember(Variable);
    Get->NodePosX = X;
    Get->NodePosY = Y;
    Graph->AddNode(Get, false, false);
    Get->CreateNewGuid();
    Get->PostPlacedNewNode();
    Get->AllocateDefaultPins();
    return Get;
}

int32 Apply(UBlueprint* Base)
{
    UEdGraph* Graph = EventGraph(Base);
    UK2Node_Event* Event = Graph ? BeginPlay(Graph) : nullptr;
    if (!Event)
    {
        UE_LOG(LogTemp, Error, TEXT("AIHEALTH BP_AI_Base has no BeginPlay"));
        return 2;
    }
    const UEdGraphSchema_K2* Schema = GetDefault<UEdGraphSchema_K2>();
    TArray<UPackage*> Save;
    int32 Changed = 0;

    bool bTouched = false;
    auto Touch = [&] {
        if (!bTouched)
        {
            Backup(Base->GetOutermost());
            Base->Modify();
            Graph->Modify();
            bTouched = true;
        }
    };
    if (FBlueprintEditorUtils::FindNewVariableIndex(Base, Max) == INDEX_NONE)
    {
        const int32 Index = FBlueprintEditorUtils::FindNewVariableIndex(Base, Current);
        check(Index != INDEX_NONE);
        Touch();
        check(FBlueprintEditorUtils::AddMemberVariable(Base, Max, Base->NewVariables[Index].VarType));
        FBlueprintEditorUtils::SetBlueprintVariableCategory(Base, Max, nullptr, FText::FromString(TEXT("Health")));
        FBlueprintEditorUtils::SetBlueprintVariableMetaData(Base, Max, nullptr, TEXT("tooltip"),
                                                            TEXT("The health bar's 100%. Set from CurrentHealth at BeginPlay - tune CurrentHealth, not this."));
        ++Changed;
    }
    if (!SetsMaxFirst(Event))
    {
        Touch();
        UEdGraphPin* Then = Event->FindPinChecked(UEdGraphSchema_K2::PN_Then);
        UEdGraphPin* Rest = Then->LinkedTo.Num() ? Then->LinkedTo[0] : nullptr;
        auto* Set = NewObject<UK2Node_VariableSet>(Graph);
        Set->VariableReference.SetSelfMember(Max);
        Set->NodePosX = Event->NodePosX + 40;
        Set->NodePosY = Event->NodePosY + 220;
        Graph->AddNode(Set, false, false);
        Set->CreateNewGuid();
        Set->PostPlacedNewNode();
        Set->AllocateDefaultPins();
        UK2Node_VariableGet* Health = GetMax(Graph, Set->NodePosX - 220, Set->NodePosY + 60, Current);
        Then->BreakAllPinLinks();
        check(Schema->TryCreateConnection(Then, Set->FindPinChecked(UEdGraphSchema_K2::PN_Execute)));
        check(Schema->TryCreateConnection(Health->FindPinChecked(Current), Set->FindPinChecked(Max)));
        if (Rest)
            check(Schema->TryCreateConnection(Set->FindPinChecked(UEdGraphSchema_K2::PN_Then), Rest));
        ++Changed;
    }
    for (UK2Node_CallFunction* Call : BarCalls(Graph))
        if (UEdGraphPin* Pin = Call->FindPin(MaxPin); Pin && Pin->LinkedTo.IsEmpty())
        {
            Touch();
            UK2Node_VariableGet* Get = GetMax(Graph, Call->NodePosX - 200, Call->NodePosY + 120);
            check(Schema->TryCreateConnection(Get->FindPinChecked(Max), Pin));
            ++Changed;
        }
    if (bTouched)
    {
        FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Base);
        FKismetEditorUtilities::CompileBlueprint(Base, EBlueprintCompileOptions::SkipGarbageCollection);
        if (Base->Status == BS_Error)
        {
            UE_LOG(LogTemp, Error, TEXT("AIHEALTH BP_AI_Base does not compile"));
            return 3;
        }
        Save.Add(Base->GetOutermost());
    }

    UBlueprint* BarFighter = LoadObject<UBlueprint>(nullptr, BarFighterPath);
    check(BarFighter);
    FKismetEditorUtilities::CompileBlueprint(BarFighter, EBlueprintCompileOptions::SkipGarbageCollection);
    UObject* CDO = BarFighter->GeneratedClass->GetDefaultObject();
    const auto* Health = CastField<FNumericProperty>(CDO->GetClass()->FindPropertyByName(Current));
    check(Health);
    void* Value = Health->ContainerPtrToValuePtr<void>(CDO);
    const UObject* Parent = Base->GeneratedClass->GetDefaultObject();
    // Seed only while it is still the inherited value: a number someone tuned is left alone.
    if (FMath::IsNearlyEqual(Health->GetFloatingPointPropertyValue(Value),
                             Health->GetFloatingPointPropertyValue(Health->ContainerPtrToValuePtr<void>(Parent))))
    {
        Backup(BarFighter->GetOutermost());
        CDO->Modify();
        Health->SetFloatingPointPropertyValue(Value, BarFighterHealth);
        BarFighter->MarkPackageDirty();
        ++Changed;
        UE_LOG(LogTemp, Display, TEXT("AIHEALTH BP_Enm_BarFighter starting health = %.0f"), BarFighterHealth);
    }
    Save.Add(BarFighter->GetOutermost());
    if (!UEditorLoadingAndSavingUtils::SavePackages(Save, false))
        return 4;
    UE_LOG(LogTemp, Display, TEXT("AIHEALTH apply changed=%d"), Changed);
    return 0;
}
} // namespace VTGAIKitHealth

UVTGAIKitHealthCommandlet::UVTGAIKitHealthCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UVTGAIKitHealthCommandlet::Main(const FString& Params)
{
    UBlueprint* Base = LoadObject<UBlueprint>(nullptr, VTGAIKitHealth::BasePath);
    check(Base);
    if (FParse::Param(*Params, TEXT("Apply")))
        if (const int32 Code = VTGAIKitHealth::Apply(Base))
            return Code;
    return VTGAIKitHealth::Report(Base) ? 0 : 1;
}
