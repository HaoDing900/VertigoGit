#include "VTGPortraitsCommandlet.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/Texture2D.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "TextureResource.h"
#include "RenderingThread.h"
#include "TextureCompiler.h"
#include "UObject/SavePackage.h"
#include "Dialogue.h"
#include "DialogueSM.h"
#include "DialogueBlueprintGeneratedClass.h"
#include "HAL/IConsoleManager.h"
#include "NarrativeDialogueSettings.h"

UVTGPortraitsCommandlet::UVTGPortraitsCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UVTGPortraitsCommandlet::Main(const FString& Params)
{
    const bool bGenerate = FParse::Param(*Params, TEXT("Generate"));
    int32 Resolution = 1024;
    FParse::Value(*Params, TEXT("Resolution="), Resolution);
    if (Resolution != 512 && Resolution != 1024)
    {
        UE_LOG(LogTemp, Error, TEXT("Resolution must be 512 or 1024"));
        return 1;
    }
    auto& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
    Registry.SearchAllAssets(true);
    TArray<FAssetData> Assets;
    Registry.GetAssetsByPath(TEXT("/Game"), Assets, true);
    int32 Count = 0;
    int32 Failures = 0;
    uint64 OriginalBytes = 0;
    uint64 VariantBytes = 0;
    FString Report(TEXT("source,original_width,original_height,original_streamable,variant_width,variant_height,variant_streamable,original_gpu_bytes,variant_gpu_bytes,original_resident_width,original_resident_height,variant_resident_width,variant_resident_height\n"));
    IConsoleVariable* Toggle = IConsoleManager::Get().FindConsoleVariable(TEXT("Narrative.PortraitResolution"));
    check(Toggle);
    const int32 PreviousToggle = Toggle->GetInt();
    IConsoleVariable* LegacyToggle = IConsoleManager::Get().FindConsoleVariable(TEXT("Narrative.Portraits512"));
    check(LegacyToggle);
    const int32 PreviousLegacyToggle = LegacyToggle->GetInt();
    for (const FAssetData& Asset : Assets)
    {
        if (!Asset.AssetName.ToString().StartsWith(TEXT("Avt_")) || Asset.PackageName.ToString().StartsWith(TEXT("/Game/2DArt/DialoguePortraits512/")) || Asset.PackageName.ToString().StartsWith(TEXT("/Game/2DArt/DialoguePortraits1024/"))) continue;
        UTexture2D* Source = Cast<UTexture2D>(Asset.GetAsset());
        if (!Source) continue;
        const FString VariantPackage = FString::Printf(TEXT("/Game/2DArt/DialoguePortraits%d/"), Resolution) + Source->GetOutermost()->GetName().RightChop(6);
        const FString VariantPath = VariantPackage + TEXT(".") + Source->GetName();
        UTexture2D* Variant = LoadObject<UTexture2D>(nullptr, *VariantPath, nullptr, LOAD_NoWarn);
        if (bGenerate)
        {
            FImage OriginalImage;
            if (!FImageUtils::GetTexture2DSourceImage(Source, OriginalImage))
            {
                UE_LOG(LogTemp, Error, TEXT("Cannot read source pixels: %s"), *Source->GetPathName());
                ++Failures;
                continue;
            }
            const double Scale = FMath::Min(1.0, double(Resolution) / FMath::Max(OriginalImage.SizeX, OriginalImage.SizeY));
            FImage Resized;
            OriginalImage.ResizeTo(Resized, FMath::Max(1, FMath::RoundToInt(OriginalImage.SizeX * Scale)), FMath::Max(1, FMath::RoundToInt(OriginalImage.SizeY * Scale)), ERawImageFormat::BGRA8, Source->SRGB ? EGammaSpace::sRGB : EGammaSpace::Linear);
            if (!Variant)
            {
                Variant = NewObject<UTexture2D>(CreatePackage(*VariantPackage), Source->GetFName(), RF_Public | RF_Standalone);
                FAssetRegistryModule::AssetCreated(Variant);
            }
            Variant->Source.Init(Resized.SizeX, Resized.SizeY, 1, 1, TSF_BGRA8, Resized.RawData.GetData());
            Variant->SRGB = Source->SRGB;
            Variant->CompressionSettings = Source->CompressionSettings;
            Variant->CompressionNoAlpha = Source->CompressionNoAlpha;
            Variant->LODGroup = TEXTUREGROUP_UI;
            Variant->MipGenSettings = TMGS_NoMipmaps;
            Variant->NeverStream = true;
            Variant->VirtualTextureStreaming = false;
            Variant->Filter = TF_Bilinear;
            Variant->AddressX = Source->AddressX;
            Variant->AddressY = Source->AddressY;
            Variant->LODBias = 0;
            Variant->MaxTextureSize = Resolution;
            Variant->PostEditChange();
            FTextureCompilingManager::Get().FinishAllCompilation();
            FSavePackageArgs SaveArgs;
            SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
            SaveArgs.SaveFlags = SAVE_NoError;
            const FString Filename = FPackageName::LongPackageNameToFilename(VariantPackage, FPackageName::GetAssetPackageExtension());
            if (!UPackage::SavePackage(Variant->GetOutermost(), Variant, *Filename, SaveArgs))
            {
                ++Failures;
                continue;
            }
        }
        if (!Variant)
        {
            UE_LOG(LogTemp, Error, TEXT("Missing variant: %s"), *VariantPath);
            ++Failures;
            continue;
        }
        FTextureCompilingManager::Get().FinishAllCompilation();
        Source->WaitForPendingInitOrStreaming();
        Variant->WaitForPendingInitOrStreaming();
        FlushRenderingCommands();
        const int32 ExpectedWidth = FMath::Max(1, FMath::RoundToInt(Source->Source.GetSizeX() * FMath::Min(1.0, double(Resolution) / FMath::Max(Source->Source.GetSizeX(), Source->Source.GetSizeY()))));
        const int32 ExpectedHeight = FMath::Max(1, FMath::RoundToInt(Source->Source.GetSizeY() * FMath::Min(1.0, double(Resolution) / FMath::Max(Source->Source.GetSizeX(), Source->Source.GetSizeY()))));
        bool bValid = Variant->GetSizeX() == ExpectedWidth && Variant->GetSizeY() == ExpectedHeight && Variant->NeverStream && !Variant->IsStreamable() && Variant->GetNumMips() == 1;
        if (!FParse::Param(*Params, TEXT("nullrhi")))
        {
            const FTextureResource* Resource = Variant->GetResource();
            bValid &= Resource && Resource->GetSizeX() == ExpectedWidth && Resource->GetSizeY() == ExpectedHeight;
        }
        Toggle->Set(0, ECVF_SetByCode);
        bValid &= UDialogue::ResolvePortraitTexture(Source) == Source;
        Toggle->Set(Resolution, ECVF_SetByCode);
        bValid &= UDialogue::ResolvePortraitTexture(Source) == Variant;
        FSpeakerInfo Speaker;
        Speaker.ProfilePicture = Source;
        FDialogueLine Line;
        bValid &= UDialogue::GetActiveProfilePicture(Speaker, Line) == Variant;
        Line.ProfilePictureExpression = Source;
        bValid &= UDialogue::GetActiveProfilePicture(Speaker, Line) == Variant;
        bValid &= UDialogue::GetActiveResponsePicture({}, Source) == Variant;
        if (Resolution == 1024)
        {
            const FString LowPath = TEXT("/Game/2DArt/DialoguePortraits512/") + Source->GetPathName().RightChop(6);
            UTexture2D* LowVariant = LoadObject<UTexture2D>(nullptr, *LowPath);
            Toggle->Set(512, ECVF_SetByCode);
            bValid &= LowVariant && UDialogue::ResolvePortraitTexture(Source) == LowVariant;
            Toggle->Set(-1, ECVF_SetByCode);
            LegacyToggle->Set(0, ECVF_SetByCode);
            bValid &= UDialogue::ResolvePortraitTexture(Source) == Source;
            LegacyToggle->Set(1, ECVF_SetByCode);
            bValid &= UDialogue::ResolvePortraitTexture(Source) == LowVariant;
            // An explicit resolution wins over the legacy 512 override.
            Toggle->Set(1024, ECVF_SetByCode);
            bValid &= UDialogue::ResolvePortraitTexture(Source) == Variant;
            Toggle->Set(-1, ECVF_SetByCode);
            LegacyToggle->Set(-1, ECVF_SetByCode);
            const auto ProjectMode = GetDefault<UNarrativeDialogueSettings>()->PortraitResolution;
            bValid &= UDialogue::ResolvePortraitTexture(Source) == (ProjectMode == ENarrativePortraitResolution::Pixels1024 ? Variant : ProjectMode == ENarrativePortraitResolution::Pixels512 ? LowVariant : Source);
            Toggle->Set(Resolution, ECVF_SetByCode);
        }
        const uint64 SourceMemory = Source->CalcTextureMemorySizeEnum(TMC_AllMips);
        const uint64 VariantMemory = Variant->CalcTextureMemorySizeEnum(TMC_AllMips);
        OriginalBytes += SourceMemory;
        VariantBytes += VariantMemory;
        const FTextureResource* SourceResource = Source->GetResource();
        const FTextureResource* VariantResource = Variant->GetResource();
        Report += FString::Printf(TEXT("%s,%d,%d,%d,%d,%d,%d,%llu,%llu,%u,%u,%u,%u\n"), *Source->GetPathName(), Source->GetSizeX(), Source->GetSizeY(), Source->IsStreamable(), Variant->GetSizeX(), Variant->GetSizeY(), Variant->IsStreamable(), SourceMemory, VariantMemory,
            SourceResource ? SourceResource->GetSizeX() : 0, SourceResource ? SourceResource->GetSizeY() : 0,
            VariantResource ? VariantResource->GetSizeX() : 0, VariantResource ? VariantResource->GetSizeY() : 0);
        if (!bValid)
        {
            UE_LOG(LogTemp, Error, TEXT("Portrait verification failed: %s"), *Source->GetPathName());
            ++Failures;
        }
        ++Count;
    }
    // Exercise the actual dialogue instance path and check that the blueprint template stays intact.
    const TCHAR* DialoguePath = TEXT("/Game/Narrative/Dialogues/Levels/L4BlackMarket/L4_BlackMarketInvestigation_Still_MainInvestigation.L4_BlackMarketInvestigation_Still_MainInvestigation_C");
    auto* DialogueClass = LoadObject<UDialogueBlueprintGeneratedClass>(nullptr, DialoguePath);
    if (!DialogueClass)
    {
        UE_LOG(LogTemp, Error, TEXT("Cannot load dialogue regression fixture"));
        ++Failures;
    }
    else
    {
        TArray<UTexture2D*> TemplatePictures;
        auto CollectPictures = [](UDialogue* Dialogue)
        {
            TArray<UTexture2D*> Pictures;
            Pictures.Add(Dialogue->PlayerSpeakerInfo.ProfilePicture);
            for (const FSpeakerInfo& Speaker : Dialogue->Speakers) Pictures.Add(Speaker.ProfilePicture);
            for (const FPlayerSpeakerInfo& Speaker : Dialogue->PartySpeakerInfo) Pictures.Add(Speaker.ProfilePicture);
            for (UDialogueNode* Node : Dialogue->GetNodes()) if (Node)
            {
                Pictures.Add(Node->Line.ProfilePictureExpression);
                Pictures.Add(Node->Line.ResponsePicture);
                for (const FDialogueLine& Line : Node->AlternativeLines)
                {
                    Pictures.Add(Line.ProfilePictureExpression);
                    Pictures.Add(Line.ResponsePicture);
                }
            }
            return Pictures;
        };
        TemplatePictures = CollectPictures(DialogueClass->GetDialogueTemplate());
        auto* Instance = NewObject<UDialogue>(GetTransientPackage(), DialogueClass);
        DialogueClass->InitializeDialogue(Instance);
        const TArray<UTexture2D*> Originals = CollectPictures(Instance);
        Toggle->Set(0, ECVF_SetByCode);
        Instance->PreparePortraitTextures();
        bool bDialogueValid = Originals == CollectPictures(Instance);
        Toggle->Set(Resolution, ECVF_SetByCode);
        Instance->PreparePortraitTextures();
        const TArray<UTexture2D*> Prepared = CollectPictures(Instance);
        bDialogueValid &= Prepared.Num() == Originals.Num();
        int32 Changed = 0;
        for (int32 Index = 0; Index < Prepared.Num() && Index < Originals.Num(); ++Index)
        {
            bDialogueValid &= Prepared[Index] == UDialogue::ResolvePortraitTexture(Originals[Index]);
            Changed += Prepared[Index] != Originals[Index];
        }
        bDialogueValid &= Changed > 0;
        bDialogueValid &= TemplatePictures == CollectPictures(DialogueClass->GetDialogueTemplate());
        UE_LOG(LogTemp, Display, TEXT("PORTRAIT_DIALOGUE_CHECK passed=%d substituted_references=%d"), bDialogueValid, Changed);
        if (!bDialogueValid) ++Failures;
    }
    Toggle->Set(PreviousToggle, ECVF_SetByCode);
    LegacyToggle->Set(PreviousLegacyToggle, ECVF_SetByCode);
    FFileHelper::SaveStringToFile(Report, *(FPaths::ProjectDir() / FString::Printf(TEXT("Scripts/AvatarStreaming/verification-%d.csv"), Resolution)));
    UE_LOG(LogTemp, Display, TEXT("PORTRAIT_CHECK resolution=%d count=%d failures=%d all_original_mips_bytes=%llu variants_bytes=%llu"), Resolution, Count, Failures, OriginalBytes, VariantBytes);
    return Failures == 0 && Count > 0 ? 0 : 1;
}
