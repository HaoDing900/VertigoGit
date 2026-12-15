#include "VTGPortraitImport.h"
#include "Editor.h"
#include "Engine/Texture2D.h"
#include "Misc/CoreDelegates.h"
#include "Subsystems/ImportSubsystem.h"

namespace VTGPortraitImport
{
static FDelegateHandle PostEngineInitHandle;
static FDelegateHandle PostImportHandle;

bool Apply(UTexture2D* Texture)
{
    if (!Texture || !Texture->GetName().StartsWith(TEXT("Avt_")) || Texture->LODGroup != TEXTUREGROUP_World)
    {
        return false;
    }
    Texture->Modify();
    Texture->PreEditChange(nullptr);
    Texture->LODGroup = TEXTUREGROUP_UI;
    Texture->NeverStream = true;
    Texture->MipGenSettings = TMGS_NoMipmaps;
    Texture->MaxTextureSize = 1024;
    Texture->PostEditChange();
    Texture->MarkPackageDirty();
    UE_LOG(LogTemp, Display, TEXT("VTGPortraitImport: applied portrait settings to %s"), *Texture->GetPathName());
    return true;
}

static void Bind()
{
    if (!GEditor || PostImportHandle.IsValid())
    {
        return;
    }
    if (UImportSubsystem* Import = GEditor->GetEditorSubsystem<UImportSubsystem>())
    {
        PostImportHandle = Import->OnAssetPostImport.AddLambda([](UFactory*, UObject* Object)
        {
            Apply(Cast<UTexture2D>(Object));
        });
    }
}

void Startup()
{
    if (GEditor)
    {
        Bind();
    }
    else
    {
        PostEngineInitHandle = FCoreDelegates::OnPostEngineInit.AddStatic(&Bind);
    }
}

void Shutdown()
{
    FCoreDelegates::OnPostEngineInit.Remove(PostEngineInitHandle);
    if (GEditor && PostImportHandle.IsValid())
    {
        if (UImportSubsystem* Import = GEditor->GetEditorSubsystem<UImportSubsystem>())
        {
            Import->OnAssetPostImport.Remove(PostImportHandle);
        }
    }
    PostImportHandle.Reset();
}
}
