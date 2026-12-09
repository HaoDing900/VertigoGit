#include "VTGEyedNestCommandlet.h"

#include "Animation/AnimMontage.h"
#include "Combat/VTGCombatPresentation.h"
#include "Engine/DataTable.h"
#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace VTGEyedNest
{
const TCHAR* PhasesPath = TEXT("/Game/Characters/Monster/SeaMonsterBoss/DT_SeaMonster_Phases");
const TCHAR* GasMontagePath = TEXT("/Game/Characters/Monster/SeaMonsterBoss/Montages/AM_EggProducer_ToxicGas");
const FName BossRow(TEXT("SeaMonster_P1"));
const FString GasName(TEXT("Toxic Gas"));

/** 2026-12-08: 75% of the 645.37 cm it had (user: the AOE was too big). */
constexpr double GasRadius = 484.03;
/** The values -Apply may replace: the ones this tool knows were there before. Anything else is someone's tuning. */
constexpr double KnownOldRadii[] = {645.368112};

void Say(const FString& Line) { UE_LOG(LogTemp, Display, TEXT("EYEDNEST %s"), *Line); }

FProperty* FieldOf(const UStruct* Struct, const TCHAR* Name)
{
    // Boss AI Toolkit structs are Blueprint structs: field names carry a GUID suffix, the authored name does not.
    for (TFieldIterator<FProperty> It(Struct); It; ++It)
        if (It->GetAuthoredName() == Name || It->GetName() == Name)
            return *It;
    return nullptr;
}

/** The Toxic Gas entry's Modifier (X = radius for an area ability), or null. */
FVector* GasModifier(UDataTable* Table)
{
    uint8* Row = Table ? Table->FindRowUnchecked(BossRow) : nullptr;
    const auto* List = Row ? CastField<FArrayProperty>(FieldOf(Table->RowStruct, TEXT("Abilities"))) : nullptr;
    const auto* Item = List ? CastField<FStructProperty>(List->Inner) : nullptr;
    const FProperty* NameField = Item ? FieldOf(Item->Struct, TEXT("AbilityName")) : nullptr;
    const auto* ModifierField = Item ? CastField<FStructProperty>(FieldOf(Item->Struct, TEXT("Modifier"))) : nullptr;
    if (!NameField || !ModifierField || ModifierField->Struct != TBaseStructure<FVector>::Get())
        return nullptr;
    FScriptArrayHelper Abilities(List, List->ContainerPtrToValuePtr<void>(Row));
    for (int32 Index = 0; Index < Abilities.Num(); ++Index)
    {
        void* Entry = Abilities.GetRawPtr(Index);
        FString Name;
        NameField->ExportTextItem_InContainer(Name, Entry, nullptr, nullptr, PPF_None);
        if (Name.TrimQuotes() == GasName)
            return ModifierField->ContainerPtrToValuePtr<FVector>(Entry);
    }
    return nullptr;
}

void ReportNotify(double Radius)
{
    const auto* Montage = LoadObject<UAnimMontage>(nullptr, GasMontagePath);
    if (!Montage)
        return Say(TEXT("no AM_EggProducer_ToxicGas"));
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
        if (const auto* FX = Cast<UVTGAttackEffectNotify>(Event.Notify))
        {
            const double Visual = FX->EffectReferenceRadius > 0.f ? FX->EffectScale * Radius / FX->EffectReferenceRadius : FX->EffectScale;
            Say(FString::Printf(TEXT("gas notify at %.2fs: EffectScale %.3f, EffectReferenceRadius %.2f -> cloud scale %.3f (%s), "
                                     "lingering smoke %s (damage radius = ability radius %.1f)"),
                                Event.GetTime(), FX->EffectScale, FX->EffectReferenceRadius, Visual,
                                FX->EffectReferenceRadius > 0.f ? TEXT("follows the radius") : TEXT("FIXED - does not follow the radius"),
                                FX->bPersistentSmokeDamage ? TEXT("on") : TEXT("off"), Radius));
        }
}

int32 Run(bool bApply)
{
    auto* Table = LoadObject<UDataTable>(nullptr, PhasesPath);
    FVector* Modifier = GasModifier(Table);
    if (!Modifier)
    {
        Say(TEXT("Toxic Gas entry / Modifier not found in DT_SeaMonster_Phases"));
        return 1;
    }
    Say(FString::Printf(TEXT("Toxic Gas radius (Modifier.X) %.2f"), Modifier->X));
    if (bApply && !FMath::IsNearlyEqual(Modifier->X, GasRadius, .01))
    {
        bool bKnown = false;
        for (double Old : KnownOldRadii)
            bKnown |= FMath::IsNearlyEqual(Modifier->X, Old, .01);
        if (!bKnown)
        {
            Say(TEXT("radius was changed by hand since - left alone"));
        }
        else
        {
            UPackage* Package = Table->GetOutermost();
            const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
            const FString Backup = FPaths::ProjectDir() / TEXT("Scripts/EyedNest/Backup") / FPaths::GetCleanFilename(File);
            IFileManager::Get().MakeDirectory(*FPaths::GetPath(Backup), true);
            if (!IFileManager::Get().FileExists(*Backup))
                IFileManager::Get().Copy(*Backup, *File);
            Table->Modify();
            const double Was = Modifier->X;
            Modifier->X = GasRadius;
            Package->MarkPackageDirty();
            FSavePackageArgs Args;
            Args.TopLevelFlags = RF_Public | RF_Standalone;
            Args.SaveFlags = SAVE_NoError;
            if (!UPackage::SavePackage(Package, Table, *File, Args))
            {
                Say(TEXT("save FAILED"));
                return 2;
            }
            Say(FString::Printf(TEXT("Toxic Gas radius %.2f -> %.2f"), Was, GasRadius));
        }
    }
    ReportNotify(Modifier->X);
    return 0;
}
} // namespace VTGEyedNest

int32 UVTGEyedNestCommandlet::Main(const FString& Params)
{
    return VTGEyedNest::Run(FParse::Param(*Params, TEXT("Apply")));
}
