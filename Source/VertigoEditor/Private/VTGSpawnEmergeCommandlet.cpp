#include "VTGSpawnEmergeCommandlet.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Combat/VTGSpawnEmerge.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/DataTable.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "HAL/FileManager.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Sound/SoundBase.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace VTGSpawnEmergeSetup
{
const TCHAR* SoundsPath = TEXT("/Game/Characters/DT_SpawnSounds");
const TCHAR* StylesPath = TEXT("/Game/Characters/DT_SpawnEmerge");
const TCHAR* GooSound = TEXT("/Game/SFX/Goo_Edited_Cue.Goo_Edited_Cue");
const TCHAR* EggDecal = TEXT("/Game/Resource/VFX/BloodPack/_Commons/Materials/Decals/MI_Decal_SpawnGool.MI_Decal_SpawnGool");
const TCHAR* LeechDecal = TEXT("/Game/Resource/VFX/BloodPack/_Commons/Materials/Decals/MI_Decal_SpawnGool2.MI_Decal_SpawnGool2");
const FName GoonRow(TEXT("SeaMonsterGoon"));

struct FTarget
{
    const TCHAR* Blueprint;
    FName Row;
};
const FTarget Targets[] = {
    {TEXT("/Game/Characters/Monster/SeaMonsterBoss/BP_SeaMonster_Egg"), TEXT("EggGoo")},
    {TEXT("/Game/Characters/Monster/AbyssLeech/BP_Enm_AbyssLeech"), TEXT("LeechGoo")},
};

void Say(const FString& Line) { UE_LOG(LogTemp, Display, TEXT("SPAWNEMERGE %s"), *Line); }

FString FileOf(const UPackage* Package)
{
    return FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
}

void Backup(const UPackage* Package)
{
    const FString File = FileOf(Package);
    const FString Copy = FPaths::ProjectDir() / TEXT("Scripts/SpawnEmerge/Backup") / FPaths::GetCleanFilename(File);
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Copy), true);
    if (IFileManager::Get().FileExists(*File) && !IFileManager::Get().FileExists(*Copy))
        IFileManager::Get().Copy(*Copy, *File);
}

bool Save(UObject* Asset)
{
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    Args.SaveFlags = SAVE_NoError;
    UPackage* Package = Asset->GetOutermost();
    Package->MarkPackageDirty();
    const bool bOk = UPackage::SavePackage(Package, Asset, *FileOf(Package), Args);
    Say(FString::Printf(TEXT("%s %s"), bOk ? TEXT("saved") : TEXT("SAVE FAILED"), *Package->GetName()));
    return bOk;
}

/** The table at Path, made with RowStruct if missing and bWrite. */
UDataTable* Table(const TCHAR* Path, UScriptStruct* RowStruct, bool bWrite, bool& bCreated)
{
    bCreated = false;
    if (auto* Existing = LoadObject<UDataTable>(nullptr, Path))
        return Existing;
    if (!bWrite)
        return nullptr;
    UPackage* Package = CreatePackage(Path);
    auto* Made = NewObject<UDataTable>(Package, FName(FPackageName::GetShortName(Path)), RF_Public | RF_Standalone);
    Made->RowStruct = RowStruct;
    FAssetRegistryModule::AssetCreated(Made);
    bCreated = true;
    return Made;
}

/** The SpawnEmerge component node anywhere up the Blueprint chain. */
USCS_Node* EmergeNode(const UBlueprint* Blueprint)
{
    for (const UClass* Class = Blueprint->GeneratedClass; Class; Class = Class->GetSuperClass())
        if (const auto* Owner = Cast<UBlueprint>(Class->ClassGeneratedBy); Owner && Owner->SimpleConstructionScript)
            for (USCS_Node* Node : Owner->SimpleConstructionScript->GetAllNodes())
                if (Node && Node->ComponentClass && Node->ComponentClass->IsChildOf(UVTGSpawnEmergeComponent::StaticClass()))
                    return Node;
    return nullptr;
}

int32 Run(bool bWrite)
{
    bool bNewSounds = false, bNewStyles = false;
    UDataTable* Sounds = Table(SoundsPath, FVTGSpawnSoundRow::StaticStruct(), bWrite, bNewSounds);
    UDataTable* Styles = Table(StylesPath, FVTGSpawnEmergeRow::StaticStruct(), bWrite, bNewStyles);
    if (!Sounds || !Styles)
    {
        Say(TEXT("tables not made yet (add -Apply)"));
        return 0;
    }

    // Rows: only the missing ones. A row someone tuned is theirs.
    bool bSoundsDirty = bNewSounds, bStylesDirty = bNewStyles;
    if (!Sounds->FindRowUnchecked(GoonRow) && bWrite)
    {
        if (!bNewSounds)
            Backup(Sounds->GetOutermost());
        FVTGSpawnSoundRow Goon;
        Goon.Sound = LoadObject<USoundBase>(nullptr, GooSound);
        Goon.OncePer = .5f;
        Sounds->AddRow(GoonRow, Goon);
        bSoundsDirty = true;
    }
    auto AddStyle = [&](FName Name, const TCHAR* Decal, TFunctionRef<void(FVTGSpawnEmergeRow&)> Fill)
    {
        if (Styles->FindRowUnchecked(Name) || !bWrite)
            return;
        if (!bNewStyles && !bStylesDirty)
            Backup(Styles->GetOutermost());
        FVTGSpawnEmergeRow Row;
        Row.Decal = LoadObject<UMaterialInterface>(nullptr, Decal);
        Row.SoundClass.DataTable = Sounds;
        Row.SoundClass.RowName = GoonRow;
        Fill(Row);
        Styles->AddRow(Name, Row);
        bStylesDirty = true;
    };
    AddStyle(TEXT("EggGoo"), EggDecal, [](FVTGSpawnEmergeRow& R) {
        R.DecalRadius = 110.f;
        R.RiseSeconds = .8f;
    });
    // The leech: its goo base wells up first, then the body pushes out of it.
    AddStyle(TEXT("LeechGoo"), LeechDecal, [](FVTGSpawnEmergeRow& R) {
        R.DecalRadius = 170.f;
        R.BaseComponent = TEXT("BaseGoo_AbyssLeech");
        R.BaseSeconds = .5f;
        R.BaseStartScale = .2f;
        R.RiseSeconds = 1.2f;
    });
    if (bSoundsDirty && !Save(Sounds))
        return 2;
    if (bStylesDirty && !Save(Styles))
        return 2;

    for (const FName& Name : Sounds->GetRowNames())
    {
        const auto* R = Sounds->FindRow<FVTGSpawnSoundRow>(Name, TEXT(""));
        Say(FString::Printf(TEXT("sound class %s: %s, once per %.2fs"), *Name.ToString(), *GetNameSafe(R->Sound), R->OncePer));
    }
    for (const FName& Name : Styles->GetRowNames())
    {
        const auto* R = Styles->FindRow<FVTGSpawnEmergeRow>(Name, TEXT(""));
        Say(FString::Printf(TEXT("style %s: puddle %s r=%.0f keep=%d, base '%s' %.2fs, rise %.2fs, sound %s"), *Name.ToString(),
                            *GetNameSafe(R->Decal), R->DecalRadius, R->bKeepDecal, *R->BaseComponent.ToString(), R->BaseSeconds,
                            R->RiseSeconds, *R->SoundClass.RowName.ToString()));
    }

    for (const FTarget& Target : Targets)
    {
        auto* Blueprint = LoadObject<UBlueprint>(nullptr, Target.Blueprint);
        if (!Blueprint || !Blueprint->SimpleConstructionScript)
        {
            Say(FString::Printf(TEXT("%s not found"), Target.Blueprint));
            return 1;
        }
        if (USCS_Node* Node = EmergeNode(Blueprint))
        {
            const auto* Template = Cast<UVTGSpawnEmergeComponent>(Node->ComponentTemplate);
            Say(FString::Printf(TEXT("%s: SpawnEmerge on row %s"), *Blueprint->GetName(), Template ? *Template->Style.RowName.ToString() : TEXT("?")));
            continue;
        }
        if (!bWrite)
        {
            Say(FString::Printf(TEXT("%s: no SpawnEmerge yet"), *Blueprint->GetName()));
            continue;
        }
        Backup(Blueprint->GetOutermost());
        Blueprint->Modify();
        USCS_Node* Node = Blueprint->SimpleConstructionScript->CreateNode(UVTGSpawnEmergeComponent::StaticClass(), TEXT("SpawnEmerge"));
        auto* Template = CastChecked<UVTGSpawnEmergeComponent>(Node->ComponentTemplate);
        Template->Style.DataTable = Styles;
        Template->Style.RowName = Target.Row;
        Blueprint->SimpleConstructionScript->AddNode(Node);
        FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
        FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipSave);
        if (Blueprint->Status == BS_Error || !Save(Blueprint))
            return 2;
        Say(FString::Printf(TEXT("%s: SpawnEmerge added, row %s"), *Blueprint->GetName(), *Target.Row.ToString()));
    }
    return 0;
}
} // namespace VTGSpawnEmergeSetup

int32 UVTGSpawnEmergeCommandlet::Main(const FString& Params)
{
    return VTGSpawnEmergeSetup::Run(FParse::Param(*Params, TEXT("Apply")));
}
