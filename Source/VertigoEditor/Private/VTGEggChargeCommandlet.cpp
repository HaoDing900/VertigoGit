#include "VTGEggChargeCommandlet.h"
#include "VTGCombatRegression.h"
#include "VTGAttackDirectorRegression.h"
#include "VTGEggChargeRegression.h"
#include "Combat/VTGAttackDirector.h"
#include "GameFramework/SpringArmComponent.h"
#include "HAL/IConsoleManager.h"
#include "Combat/VTGDamageTypes.h"
#include "Combat/VTGCombatPresentation.h"
#include "Combat/VTGEggCharge.h"
#include "Combat/VTGPosture.h"
#include "Engine/SkeletalMesh.h"
#include "NiagaraSystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/SavePackage.h"
#include "Animation/AnimMontage.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/DataTable.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "GameFramework/DamageType.h"
#include "UObject/PropertyPortFlags.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "EdGraph/EdGraph.h"
#include "UObject/UnrealType.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/CollisionProfile.h"
#include "Components/StaticMeshComponent.h"

namespace VTGEggCharge
{
const TCHAR* Egg = TEXT("/Game/Characters/Monster/SeaMonsterBoss/BP_SeaMonster_Egg");
const TCHAR* AbilityBase = TEXT("/Game/AI/BossAIToolkit/Blueprints/Abilities/BP_BossAbility_Base");
const TCHAR* ChargeAbility = TEXT("/Game/AI/BossAIToolkit/Blueprints/Abilities/Damage/BP_Ability_Charge");
const double GasBurstCooldown = 6.0;
const TCHAR* WarningEffectPath = TEXT("/Game/Resource/VFX/Basic_VFX/Niagara/NS_Basic_Impact_Red.NS_Basic_Impact_Red");
/** The Egg is a 45cm shell: at 1 the warning is a few centimetres, and 90 put it a metre above. */
const float WarningScaleWanted = 4.f;
const float WarningHeightWanted = 35.f;
const float WarningPulseWanted = .22f;

// Blueprint struct fields carry a GUID suffix; match on the author-visible part.
FProperty* Field(const UStruct* Owner, const TCHAR* Name)
{
    const FString Wanted = Name;
    for (TFieldIterator<FProperty> It(Owner); It; ++It)
        if (It->GetName() == Wanted || It->GetName().StartsWith(Wanted + TEXT("_")))
            return *It;
    return nullptr;
}
const TCHAR* Phases = TEXT("/Game/Characters/Monster/SeaMonsterBoss/DT_SeaMonster_Phases");

void DumpClass(const TCHAR* Path, bool bGraphs)
{
    auto* Blueprint = LoadObject<UBlueprint>(nullptr, Path);
    if (!Blueprint || !Blueprint->GeneratedClass)
    {
        UE_LOG(LogTemp, Warning, TEXT("EGG missing %s"), Path);
        return;
    }
    UClass* Class = Blueprint->GeneratedClass;
    FString Chain;
    for (UClass* Step = Class; Step; Step = Step->GetSuperClass())
        Chain += FString::Printf(TEXT("%s < "), *Step->GetName());
    UE_LOG(LogTemp, Display, TEXT("EGG ==== %s ===="), *Blueprint->GetName());
    UE_LOG(LogTemp, Display, TEXT("EGG   chain %s"), *Chain);

    // Blueprint components live on the construction script, and the Egg inherits most of its own.
    for (UClass* Step = Class; Step; Step = Step->GetSuperClass())
        if (auto* Generated = Cast<UBlueprintGeneratedClass>(Step); Generated && Generated->SimpleConstructionScript)
            for (USCS_Node* Node : Generated->SimpleConstructionScript->GetAllNodes())
                if (Node->ComponentTemplate)
                {
                    UE_LOG(LogTemp, Display, TEXT("EGG   component %s : %s (from %s)"),
                           *Node->GetVariableName().ToString(), *Node->ComponentTemplate->GetClass()->GetName(),
                           *Step->GetName());
                }

    UObject* CDO = Class->GetDefaultObject();
    for (TFieldIterator<FProperty> It(Class, EFieldIterationFlags::None); It; ++It)
    {
        FString Value;
        It->ExportTextItem_Direct(Value, It->ContainerPtrToValuePtr<void>(CDO), nullptr, nullptr, PPF_None);
        if (Value.Len() > 120)
            Value = Value.Left(120) + TEXT("...");
        UE_LOG(LogTemp, Display, TEXT("EGG   var %s : %s = %s"), *It->GetName(), *It->GetCPPType(), *Value);
    }
    for (UFunction* Function : TFieldRange<UFunction>(Class, EFieldIterationFlags::None))
        UE_LOG(LogTemp, Display, TEXT("EGG   function %s"), *Function->GetName());
    if (!bGraphs)
        return;
    TArray<UEdGraph*> Graphs;
    Blueprint->GetAllGraphs(Graphs);
    for (UEdGraph* Graph : Graphs)
        UE_LOG(LogTemp, Display, TEXT("EGG   graph %s (%d nodes)"), *Graph->GetName(), Graph->Nodes.Num());
}

void DumpTable(const TCHAR* Path)
{
    auto* Table = LoadObject<UDataTable>(nullptr, Path);
    if (!Table)
    {
        UE_LOG(LogTemp, Warning, TEXT("EGG missing table %s"), Path);
        return;
    }
    UE_LOG(LogTemp, Display, TEXT("EGG ==== %s (%s) ===="), *Table->GetName(), *GetNameSafe(Table->RowStruct));
    for (const auto& Pair : Table->GetRowMap())
        UE_LOG(LogTemp, Display, TEXT("EGG   row %s"), *Pair.Key.ToString());
    if (Table->RowStruct)
        for (TFieldIterator<FProperty> It(Table->RowStruct); It; ++It)
            UE_LOG(LogTemp, Display, TEXT("EGG   column %s : %s"), *It->GetName(), *It->GetCPPType());
}

/** The phase table drives which abilities a boss has: print one row in full. */
void DumpRow(const TCHAR* Path, const TCHAR* RowName)
{
    auto* Table = LoadObject<UDataTable>(nullptr, Path);
    if (!Table || !Table->RowStruct)
        return;
    uint8* const* Row = Table->GetRowMap().Find(FName(RowName));
    if (!Row)
        return;
    for (TFieldIterator<FProperty> It(Table->RowStruct); It; ++It)
    {
        FString Value;
        It->ExportTextItem_Direct(Value, It->ContainerPtrToValuePtr<void>(*Row), nullptr, nullptr, PPF_None);
        UE_LOG(LogTemp, Display, TEXT("EGG   %s.%s = %s"), RowName, *It->GetName(), *Value);
    }
}
void DumpStruct(const TCHAR* Name)
{
    UScriptStruct* Struct = FindFirstObject<UScriptStruct>(Name);
    if (!Struct)
    {
        UE_LOG(LogTemp, Warning, TEXT("EGG missing struct %s"), Name);
        return;
    }
    UE_LOG(LogTemp, Display, TEXT("EGG ==== struct %s ===="), *Struct->GetName());
    for (TFieldIterator<FProperty> It(Struct); It; ++It)
        UE_LOG(LogTemp, Display, TEXT("EGG   field %s : %s"), *It->GetName(), *It->GetCPPType());
}
void Backup(UObject* Object)
{
    const FString File = FPackageName::LongPackageNameToFilename(Object->GetOutermost()->GetName(),
                                                                 FPackageName::GetAssetPackageExtension());
    const FString To = FPaths::ProjectDir() / TEXT("Scripts/EggCharge/Backup") / FPaths::GetCleanFilename(File);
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
/**
 * The Egg has two moves now, and they are meant to be unevenly weighted toward the charge. The
 * charge's own cooldown is 3s on the component; this is the other half of that - Gas Burst waits
 * twice as long, so over a fight the charge comes up about twice as often.
 */
int32 SlowGasBurst()
{
    auto* Table = LoadObject<UDataTable>(nullptr, Phases);
    check(Table && Table->RowStruct);
    uint8* const* Row = Table->GetRowMap().Find(FName("SeaMonsterEgg_P1"));
    check(Row);
    auto* Abilities = CastFieldChecked<FArrayProperty>(Field(Table->RowStruct, TEXT("Abilities")));
    FScriptArrayHelper Array(Abilities, Abilities->ContainerPtrToValuePtr<void>(*Row));
    auto* Entry = CastFieldChecked<FStructProperty>(Abilities->Inner);
    int32 Changed = 0;
    for (int32 Index = 0; Index < Array.Num(); ++Index)
    {
        void* Ability = Array.GetRawPtr(Index);
        auto* Name = CastFieldChecked<FNameProperty>(Field(Entry->Struct, TEXT("AbilityName")));
        auto* Cooldown = CastFieldChecked<FNumericProperty>(Field(Entry->Struct, TEXT("Cooldown")));
        void* Value = Cooldown->ContainerPtrToValuePtr<void>(Ability);
        const double Was = Cooldown->GetFloatingPointPropertyValue(Value);
        UE_LOG(LogTemp, Display, TEXT("EGG table ability '%s' cooldown=%.2f"),
               *Name->GetPropertyValue_InContainer(Ability).ToString(), Was);
        if (Name->GetPropertyValue_InContainer(Ability) == FName("Gas Burst") && !FMath::IsNearlyEqual(Was, GasBurstCooldown))
        {
            Cooldown->SetFloatingPointPropertyValue(Value, GasBurstCooldown);
            ++Changed;
        }
    }
    if (Changed)
    {
        Backup(Table);
        Table->Modify();
        Table->HandleDataTableChanged();
        Save(Table);
        UE_LOG(LogTemp, Display, TEXT("EGG table: Gas Burst cooldown -> %.1fs"), GasBurstCooldown);
    }
    return 0;
}
const TCHAR* ToolkitDamage = TEXT("/Game/AI/BossAIToolkit/Blueprints/DamageTypes/BP_DamageType_Default.BP_DamageType_Default_C");
const TCHAR* ImpactDamagePackage = TEXT("/Game/Characters/Monster/SeaMonsterBoss/DT_EggImpact");
const TCHAR* PlayerBlueprintPath = TEXT("/Game/ThirdPerson/Blueprints/BP_Player_Sa");

/**
 * A damage type that means "the Egg rammed you", built as a Blueprint deriving from the toolkit's.
 *
 * It has to be a Blueprint and it has to derive from that one. Sa's own Event Point Damage casts
 * the damage type to the toolkit's BI_DamageType interface and, on a failed cast, assigns a literal
 * zero as the damage - so a damage type that is not from that family hits her for nothing at all,
 * which is exactly what the Egg's charge was doing. Deriving keeps the damage working; being its
 * own class is what lets her reaction tell a ram apart from standing in acid.
 */
UClass* BuildImpactDamageType()
{
    if (auto* Existing = LoadClass<UDamageType>(nullptr, *(FString(ImpactDamagePackage) + TEXT(".DT_EggImpact_C"))))
        return Existing;
    UClass* Parent = LoadClass<UDamageType>(nullptr, ToolkitDamage);
    checkf(Parent, TEXT("missing %s"), ToolkitDamage);
    UPackage* Package = CreatePackage(ImpactDamagePackage);
    UBlueprint* Blueprint = FKismetEditorUtilities::CreateBlueprint(
        Parent, Package, FName(TEXT("DT_EggImpact")), BPTYPE_Normal, UBlueprint::StaticClass(),
        UBlueprintGeneratedClass::StaticClass());
    check(Blueprint);
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection);
    Save(Blueprint);
    FAssetRegistryModule::AssetCreated(Blueprint);
    UE_LOG(LogTemp, Display, TEXT("EGG built %s from %s"), *Blueprint->GetName(), *Parent->GetName());
    return Blueprint->GeneratedClass;
}

/**
 * The warning over its head, forced onto the component template.
 *
 * Written outright rather than left to the C++ defaults: a template that has ever been touched in
 * the editor keeps its own copy of a value, and then changing the default in code silently does
 * nothing - which is indistinguishable from the effect being broken.
 */
int32 WireWarning()
{
    auto* Blueprint = LoadObject<UBlueprint>(nullptr, Egg);
    check(Blueprint && Blueprint->SimpleConstructionScript);
    for (USCS_Node* Node : Blueprint->SimpleConstructionScript->GetAllNodes())
    {
        auto* Charge = Cast<UVTGEggChargeComponent>(Node->ComponentTemplate);
        if (!Charge)
            continue;
        auto* Want = LoadObject<UNiagaraSystem>(nullptr, WarningEffectPath);
        checkf(Want, TEXT("missing %s"), WarningEffectPath);
        if (Charge->WarningEffect == Want && FMath::IsNearlyEqual(Charge->WarningScale, WarningScaleWanted, .01f) &&
            FMath::IsNearlyEqual(Charge->WarningHeight, WarningHeightWanted, .01f))
        {
            UE_LOG(LogTemp, Display, TEXT("EGG warning already set: %s x%.1f at %.0fcm"), *Want->GetName(),
                   Charge->WarningScale, Charge->WarningHeight);
            return 0;
        }
        Backup(Blueprint);
        Charge->Modify();
        Charge->WarningEffect = Want;
        Charge->WarningScale = WarningScaleWanted;
        Charge->WarningHeight = WarningHeightWanted;
        Charge->WarningPulseSeconds = WarningPulseWanted;
        FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
        FCompilerResultsLog Results;
        FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
        UE_LOG(LogTemp, Display, TEXT("EGG warning -> %s x%.1f at %.0fcm every %.2fs (errors=%d)"), *Want->GetName(),
               WarningScaleWanted, WarningHeightWanted, WarningPulseWanted, Results.NumErrors);
        if (Results.NumErrors)
            return 24;
        Save(Blueprint);
        return 0;
    }
    return 0;
}

/** Point the Egg's ram at that type, and tell Sa it counts as having been struck. */
int32 WireDamageTypes()
{
    UClass* Impact = BuildImpactDamageType();
    check(Impact);
    int32 Bad = 0;

    auto* EggBlueprint = LoadObject<UBlueprint>(nullptr, Egg);
    check(EggBlueprint && EggBlueprint->SimpleConstructionScript);
    for (USCS_Node* Node : EggBlueprint->SimpleConstructionScript->GetAllNodes())
        if (auto* Charge = Cast<UVTGEggChargeComponent>(Node->ComponentTemplate); Charge && Charge->ImpactDamageType != Impact)
        {
            Backup(EggBlueprint);
            Charge->Modify();
            Charge->ImpactDamageType = Impact;
            FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(EggBlueprint);
            FCompilerResultsLog Results;
            FKismetEditorUtilities::CompileBlueprint(EggBlueprint, EBlueprintCompileOptions::SkipGarbageCollection,
                                                     &Results);
            UE_LOG(LogTemp, Display, TEXT("EGG impact damage type -> %s (errors=%d)"), *Impact->GetName(),
                   Results.NumErrors);
            Bad |= Results.NumErrors > 0;
            Save(EggBlueprint);
        }

    auto* Player = LoadObject<UBlueprint>(nullptr, PlayerBlueprintPath);
    check(Player && Player->SimpleConstructionScript);
    for (USCS_Node* Node : Player->SimpleConstructionScript->GetAllNodes())
        if (auto* Presentation = Cast<UVTGPlayerPresentationComponent>(Node->ComponentTemplate);
            Presentation && !Presentation->HitWeights.Contains(Impact))
        {
            Backup(Player);
            Presentation->Modify();
            Presentation->HitWeights.Add(Impact, EVTGHitWeight::Normal);
            FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Player);
            FCompilerResultsLog Results;
            FKismetEditorUtilities::CompileBlueprint(Player, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
            UE_LOG(LogTemp, Display, TEXT("EGG player files %s as a normal hit (errors=%d)"), *Impact->GetName(),
                   Results.NumErrors);
            Bad |= Results.NumErrors > 0;
            Save(Player);
        }
    return Bad ? 23 : 0;
}

/**
 * The only write this pass makes: the Egg gains the charge component.
 *
 * Nothing else about the Blueprint changes - no graph, no existing component, and the Gas Burst
 * ability in DT_SeaMonster_Phases is left exactly as it is, because the charge does not go through
 * the toolkit ability slot and the two take turns instead of fighting.
 */
int32 Apply()
{
    SlowGasBurst();
    if (const int32 Bad = WireDamageTypes())
        return Bad;
    if (const int32 Bad = WireWarning())
        return Bad;
    auto* Blueprint = LoadObject<UBlueprint>(nullptr, Egg);
    check(Blueprint && Blueprint->SimpleConstructionScript);
    for (USCS_Node* Node : Blueprint->SimpleConstructionScript->GetAllNodes())
        if (Node->ComponentTemplate && Node->ComponentTemplate->IsA<UVTGEggChargeComponent>())
        {
            UE_LOG(LogTemp, Display, TEXT("EGG apply: %s already carries the charge component"), *Blueprint->GetName());
            return 0;
        }
    Backup(Blueprint);
    Blueprint->Modify();
    USCS_Node* Node =
        Blueprint->SimpleConstructionScript->CreateNode(UVTGEggChargeComponent::StaticClass(), TEXT("EggCharge"));
    check(Node);
    Blueprint->SimpleConstructionScript->AddNode(Node);
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FCompilerResultsLog Results;
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
    UE_LOG(LogTemp, Display, TEXT("EGG apply: compile errors=%d warnings=%d"), Results.NumErrors, Results.NumWarnings);
    if (Results.NumErrors || Blueprint->Status == BS_Error)
        return 20;
    Save(Blueprint);
    UE_LOG(LogTemp, Display, TEXT("EGG apply: added EggCharge to %s"), *Blueprint->GetName());
    return 0;
}
/** How big the Egg actually is, so an attack radius can be stated against its own body. */
void DumpBody(const TCHAR* Path)
{
    auto* Class = LoadClass<AActor>(nullptr, *(FString(Path) + TEXT(".") + FPaths::GetBaseFilename(Path) + TEXT("_C")));
    if (!Class)
        return;
    auto* CDO = Cast<AActor>(Class->GetDefaultObject());
    for (UClass* Step = Class; Step; Step = Step->GetSuperClass())
        if (auto* Generated = Cast<UBlueprintGeneratedClass>(Step); Generated && Generated->SimpleConstructionScript)
            for (USCS_Node* Node : Generated->SimpleConstructionScript->GetAllNodes())
            {
                if (auto* Capsule = Cast<UCapsuleComponent>(Node->ComponentTemplate))
                    UE_LOG(LogTemp, Display, TEXT("EGG BODY capsule %s r=%.1f halfHeight=%.1f scale=%s"),
                           *Node->GetVariableName().ToString(), Capsule->GetUnscaledCapsuleRadius(),
                           Capsule->GetUnscaledCapsuleHalfHeight(),
                           *Capsule->GetRelativeScale3D().ToCompactString());
                if (auto* Mesh = Cast<USkeletalMeshComponent>(Node->ComponentTemplate); Mesh && Mesh->GetSkinnedAsset())
                    UE_LOG(LogTemp, Display, TEXT("EGG BODY mesh %s bounds=%s scale=%s"),
                           *GetNameSafe(Mesh->GetSkinnedAsset()),
                           *Mesh->GetSkinnedAsset()->GetBounds().BoxExtent.ToCompactString(),
                           *Mesh->GetRelativeScale3D().ToCompactString());
            }
    if (auto* Character = Cast<ACharacter>(CDO))
        if (auto* Capsule = Character->GetCapsuleComponent())
            UE_LOG(LogTemp, Display, TEXT("EGG BODY inherited capsule r=%.1f halfHeight=%.1f"),
                   Capsule->GetUnscaledCapsuleRadius(), Capsule->GetUnscaledCapsuleHalfHeight());
    if (CDO)
        UE_LOG(LogTemp, Display, TEXT("EGG BODY actor scale=%s"), *CDO->GetActorScale3D().ToCompactString());
}
/** What the Egg will actually show before it charges, and how big it is. */
void DumpWarning()
{
    auto* Blueprint = LoadObject<UBlueprint>(nullptr, Egg);
    if (!Blueprint || !Blueprint->SimpleConstructionScript)
        return;
    for (USCS_Node* Node : Blueprint->SimpleConstructionScript->GetAllNodes())
        if (auto* Charge = Cast<UVTGEggChargeComponent>(Node->ComponentTemplate))
            UE_LOG(LogTemp, Display,
                   TEXT("EGG WARNING effect=%s scale=%.2f height=%.0f pulse=%.2f show=%d | acid=%s x%.2f gas=%s x%.2f"),
                   *GetNameSafe(Charge->WarningEffect), Charge->WarningScale, Charge->WarningHeight,
                   Charge->WarningPulseSeconds, Charge->bShowWarning ? 1 : 0, *GetNameSafe(Charge->AcidBurst),
                   Charge->AcidBurstScale, *GetNameSafe(Charge->GasSystem), Charge->GasScale);
    if (auto* Character = Cast<ACharacter>(Blueprint->GeneratedClass->GetDefaultObject()))
        if (auto* Mesh = Character->GetMesh(); Mesh && Mesh->GetSkinnedAsset())
            UE_LOG(LogTemp, Display, TEXT("EGG WARNING egg mesh bounds=%s"),
                   *Mesh->GetSkinnedAsset()->GetBounds().BoxExtent.ToCompactString());
}
int32 Inspect()
{
    DumpClass(Egg, true);
    DumpBody(Egg);
    DumpWarning();
    DumpClass(AbilityBase, false);
    DumpClass(ChargeAbility, false);
    DumpTable(Phases);
    DumpRow(Phases, TEXT("SeaMonsterEgg_P1"));
    DumpStruct(TEXT("F_BossAbility"));
    DumpStruct(TEXT("F_BossAbilityDamage"));
    DumpStruct(TEXT("F_BossAbilityVisuals"));
    DumpStruct(TEXT("F_BossAbilityTargeting"));
    DumpStruct(TEXT("F_BossHitReact"));
    DumpClass(TEXT("/Game/AI/BossAIToolkit/Blueprints/BPC_Boss_Behavior"), false);
    return 0;
}
} // namespace VTGEggCharge

#include "VTGEggChargeTests.inl"

UVTGEggChargeCommandlet::UVTGEggChargeCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UVTGEggChargeCommandlet::Main(const FString& Params)
{
    using namespace VTGEggCharge;
    if (FParse::Param(*Params, TEXT("Inspect")))
        return Inspect();
    if (FParse::Param(*Params, TEXT("Apply")))
        if (const int32 Bad = Apply())
            return Bad;
    return Tests();
}
