#pragma once
#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "VTGCommentColors.generated.h"

class UEdGraphNode_Comment;

/** One named comment colour: "this colour means this kind of thing". */
USTRUCT()
struct FVTGCommentColorPreset
{
    GENERATED_BODY()

    /** What the colour means. Shown in the right-click menu. */
    UPROPERTY(Config, EditAnywhere, Category = "Comment Colors")
    FString Name;

    UPROPERTY(Config, EditAnywhere, Category = "Comment Colors")
    FLinearColor Color = FLinearColor::White;
};

/**
 * Preset colours for comment boxes (the ones C makes), shared by the whole team so one colour
 * always means one thing. Project Settings > Editor > VTG Comment Colors; saved in DefaultEditor.ini.
 * Apply one from a comment's right-click menu ("Comment Color Preset").
 */
UCLASS(Config = Editor, DefaultConfig, meta = (DisplayName = "VTG Comment Colors"))
class UVTGCommentColorSettings : public UDeveloperSettings
{
    GENERATED_BODY()

  public:
    UVTGCommentColorSettings();
    virtual FName GetContainerName() const override { return TEXT("Project"); }
    virtual FName GetCategoryName() const override { return TEXT("Editor"); }

    /** Order = menu order. Add, remove, rename or recolour freely. */
    UPROPERTY(Config, EditAnywhere, Category = "Comment Colors", meta = (TitleProperty = "Name"))
    TArray<FVTGCommentColorPreset> Presets;
};

namespace VTGCommentColors
{
/** Preset colour by index, or white if the list is shorter. */
FLinearColor Get(int32 Index);
void Apply(UEdGraphNode_Comment* Comment, const FLinearColor& Color);

void Startup();
void Shutdown();
}
