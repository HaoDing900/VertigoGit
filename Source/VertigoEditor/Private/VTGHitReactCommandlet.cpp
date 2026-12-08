#include "VTGHitReactCommandlet.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Combat/VTGCombatPresentation.h"
#include "Engine/Blueprint.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "NiagaraSystem.h"
#include "UObject/Package.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/SavePackage.h"

namespace VTGHitReact
{
const TCHAR* Folder = TEXT("/Game/Characters/Sa/Anm/GetHit");
const TCHAR* Authored = TEXT("/Game/Characters/Sa/Anm/GetHit/Sa_GetHit_FL_Inplace1_Montage");

void DumpMontage(const TCHAR* Path)
{
    auto* Montage = LoadObject<UAnimMontage>(nullptr, Path);
    if (!Montage)
    {
        UE_LOG(LogTemp, Warning, TEXT("HIT missing montage %s"), Path);
        return;
    }
    UE_LOG(LogTemp, Display, TEXT("HIT ==== %s len=%.3f rate=%.2f blendIn=%.3f blendOut=%.3f trigger=%.3f ===="),
           *Montage->GetName(), Montage->GetPlayLength(), Montage->RateScale,
           Montage->BlendIn.GetBlendTime(), Montage->BlendOut.GetBlendTime(), Montage->BlendOutTriggerTime);
    for (const FSlotAnimationTrack& Track : Montage->SlotAnimTracks)
    {
        UE_LOG(LogTemp, Display, TEXT("HIT   slot %s (%d segments)"), *Track.SlotName.ToString(),
               Track.AnimTrack.AnimSegments.Num());
        for (const FAnimSegment& Segment : Track.AnimTrack.AnimSegments)
            UE_LOG(LogTemp, Display, TEXT("HIT     segment %s start=%.3f in=%.3f..%.3f rate=%.2f"),
                   *GetNameSafe(Segment.GetAnimReference()), Segment.StartPos, Segment.AnimStartTime,
                   Segment.AnimEndTime, Segment.AnimPlayRate);
    }
    for (const FCompositeSection& Section : Montage->CompositeSections)
        UE_LOG(LogTemp, Display, TEXT("HIT   section %s at %.3f -> %s"), *Section.SectionName.ToString(),
               Section.GetTime(), *Section.NextSectionName.ToString());
}

const TCHAR* PlayerBlueprint = TEXT("/Game/ThirdPerson/Blueprints/BP_Player_Sa");
const TCHAR* Blood =
    TEXT("/Game/Resource/VFX/BloodPack/Hit/Niagara/NS_BulletHit_Cyan_Mist_SlightRed.NS_BulletHit_Cyan_Mist_SlightRed");
/**
 * The clips are a second and a sixth long, which is a knockdown, not a flinch. Played at this rate
 * the whole motion still reads but she is back in control in just over half a second.
 */
const float FlinchRate = 2.f;
struct FReaction
{
    const TCHAR* Clip;
    const TCHAR* Montage;
    const TCHAR* Slot;
};
const FReaction Reactions[] = {
    {TEXT("/Game/Characters/Sa/Anm/GetHit/Sa_Hit_F_Inplace"), TEXT("AM_Sa_HitReact_F"), TEXT("HitReactFront")},
    {TEXT("/Game/Characters/Sa/Anm/GetHit/Sa_Hit_B_Inplace"), TEXT("AM_Sa_HitReact_B"), TEXT("HitReactBack")},
    {TEXT("/Game/Characters/Sa/Anm/GetHit/Sa_GetHit_FL_Inplace1"), TEXT("AM_Sa_HitReact_L"), TEXT("HitReactLeft")},
    {TEXT("/Game/Characters/Sa/Anm/GetHit/Sa_Hit_FR_Inplace"), TEXT("AM_Sa_HitReact_R"), TEXT("HitReactRight")},
};

void Backup(UObject* Object)
{
    const FString File = FPackageName::LongPackageNameToFilename(Object->GetOutermost()->GetName(),
                                                                FPackageName::GetAssetPackageExtension());
    const FString To = FPaths::ProjectDir() / TEXT("Scripts/HitReact/Backup") / FPaths::GetCleanFilename(File);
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

/** Built to match the one montage that was already authored here: DefaultSlot, 0.25s either side. */
UAnimMontage* BuildMontage(const FReaction& Reaction)
{
    const FString Package = FString(TEXT("/Game/Characters/Sa/Anm/GetHit/")) + Reaction.Montage;
    if (auto* Existing = LoadObject<UAnimMontage>(nullptr, *Package))
        return Existing;
    auto* Clip = LoadObject<UAnimSequence>(nullptr, Reaction.Clip);
    checkf(Clip, TEXT("missing hit clip %s"), Reaction.Clip);
    UPackage* Outer = CreatePackage(*Package);
    auto* Montage = NewObject<UAnimMontage>(Outer, FName(Reaction.Montage), RF_Public | RF_Standalone);
    Montage->SetSkeleton(Clip->GetSkeleton());
    Montage->SetPreviewMesh(Clip->GetPreviewMesh());
    FSlotAnimationTrack& Track = Montage->SlotAnimTracks[0];
    Track.SlotName = FAnimSlotGroup::DefaultSlotName;
    FAnimSegment Segment;
    Segment.SetAnimReference(Clip, true);
    Segment.AnimStartTime = 0.f;
    Segment.AnimEndTime = Clip->GetPlayLength();
    Segment.AnimPlayRate = 1.f;
    Segment.StartPos = 0.f;
    Track.AnimTrack.AnimSegments.Add(Segment);
    FCompositeSection Section;
    Section.SectionName = TEXT("Default");
    Section.Link(Clip, 0.f);
    Montage->CompositeSections.Add(Section);
    Montage->BlendIn.SetBlendTime(.1f);
    Montage->BlendOut.SetBlendTime(.25f);
    Montage->RateScale = FlinchRate;
    Montage->SetCompositeLength(Clip->GetPlayLength());
    Montage->PostEditChange();
    Save(Montage);
    FAssetRegistryModule::AssetCreated(Montage);
    UE_LOG(LogTemp, Display, TEXT("HIT built %s from %s, %.3fs at %.1fx = %.3fs"), *Montage->GetName(),
           *Clip->GetName(), Clip->GetPlayLength(), FlinchRate, Clip->GetPlayLength() / FlinchRate);
    return Montage;
}

int32 Apply()
{
    auto* Blueprint = LoadObject<UBlueprint>(nullptr, PlayerBlueprint);
    check(Blueprint && Blueprint->SimpleConstructionScript);
    UVTGPlayerPresentationComponent* Component = nullptr;
    for (USCS_Node* Node : Blueprint->SimpleConstructionScript->GetAllNodes())
        if (auto* Found = Cast<UVTGPlayerPresentationComponent>(Node->ComponentTemplate))
            Component = Found;
    checkf(Component, TEXT("no VTGPlayerPresentation component on the player"));
    auto* Spray = LoadObject<UNiagaraSystem>(nullptr, Blood);
    checkf(Spray, TEXT("missing blood system"));

    UAnimMontage* Built[UE_ARRAY_COUNT(Reactions)] = {};
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Reactions); ++Index)
        Built[Index] = BuildMontage(Reactions[Index]);

    const bool bSame = Component->HitBlood == Spray && Component->HitReactFront == Built[0] &&
                       Component->HitReactBack == Built[1] && Component->HitReactLeft == Built[2] &&
                       Component->HitReactRight == Built[3];
    if (bSame)
    {
        UE_LOG(LogTemp, Display, TEXT("HIT player already wired"));
        return 0;
    }
    Backup(Blueprint);
    Component->Modify();
    Component->HitBlood = Spray;
    Component->HitReactFront = Built[0];
    Component->HitReactBack = Built[1];
    Component->HitReactLeft = Built[2];
    Component->HitReactRight = Built[3];
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FCompilerResultsLog Results;
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
    UE_LOG(LogTemp, Display, TEXT("HIT player compile errors=%d warnings=%d"), Results.NumErrors, Results.NumWarnings);
    if (Results.NumErrors || Blueprint->Status == BS_Error)
        return 20;
    Save(Blueprint);
    UE_LOG(LogTemp, Display, TEXT("HIT wired blood=%s F=%s B=%s L=%s R=%s normal shove=%.0fcm punch=%.2f"),
           *GetNameSafe(Component->HitBlood), *GetNameSafe(Component->HitReactFront),
           *GetNameSafe(Component->HitReactBack), *GetNameSafe(Component->HitReactLeft),
           *GetNameSafe(Component->HitReactRight), Component->NormalHit.Knockback, Component->NormalHit.CameraPunch);
    return 0;
}

int32 Inspect()
{
    FARFilter Filter;
    Filter.PackagePaths.Add(FName(Folder));
    Filter.bRecursivePaths = true;
    TArray<FAssetData> Assets;
    FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry")
        .Get()
        .GetAssets(Filter, Assets);
    for (const FAssetData& Asset : Assets)
    {
        UObject* Loaded = Asset.GetAsset();
        if (auto* Sequence = Cast<UAnimSequence>(Loaded))
        {
            UE_LOG(LogTemp, Display, TEXT("HIT clip %s len=%.3f rate=%.2f skeleton=%s notifies=%d"),
                   *Sequence->GetName(), Sequence->GetPlayLength(), Sequence->RateScale,
                   *GetNameSafe(Sequence->GetSkeleton()), Sequence->Notifies.Num());
        }
        else if (Loaded)
        {
            UE_LOG(LogTemp, Display, TEXT("HIT other %s : %s"), *Loaded->GetName(), *Loaded->GetClass()->GetName());
        }
    }
    DumpMontage(Authored);
    return 0;
}
} // namespace VTGHitReact

UVTGHitReactCommandlet::UVTGHitReactCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UVTGHitReactCommandlet::Main(const FString& Params)
{
    using namespace VTGHitReact;
    // Read-only: look at the hit overlay texture (and any other) as a PNG.
    if (FString Path; FParse::Value(*Params, TEXT("ExportTexture="), Path))
    {
        UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, *Path);
        FImage Image;
        if (!Texture || !Texture->Source.GetMipImage(Image, 0))
            return 40;
        const FString Out = FPaths::ProjectDir() / TEXT("Scripts/HitReact/") + Texture->GetName() + TEXT(".png");
        UE_LOG(LogTemp, Display, TEXT("HITREACT texture %s %dx%d format=%d srgb=%d compression=%d -> %s"), *Texture->GetName(), Image.SizeX, Image.SizeY,
               int32(Image.Format), Texture->SRGB, int32(Texture->CompressionSettings), *Out);
        return FImageUtils::SaveImageByExtension(*Out, Image) ? 0 : 41;
    }
    using namespace VTGHitReact;
    if (FParse::Param(*Params, TEXT("Inspect")))
        return Inspect();
    if (FParse::Param(*Params, TEXT("Apply")))
        if (const int32 Bad = Apply())
            return Bad;
    return Inspect();
}
