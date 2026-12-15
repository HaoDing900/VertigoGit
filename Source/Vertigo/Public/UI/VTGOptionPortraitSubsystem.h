#pragma once
#include "CoreMinimal.h"
#include "Components/SlateWrapperTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "VTGOptionPortraitSubsystem.generated.h"

class UDialogue;
class UWidget;

/**
 * Folds the main dialogue portrait (AvtProfile_Main in BP_Narrative3Overlay) while reply options are up,
 * when the line left on screen was spoken by a character listed in the dialogue's
 * "Fold Portrait During Options" (default: Sa). The options show their own Response Picture, so the
 * same face would otherwise be on screen twice. The portrait comes back as soon as the options go away.
 */
UCLASS()
class VERTIGO_API UVTGOptionPortraitSubsystem : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

    /** Fold or restore; public so a test can drive it without a live dialogue. */
    void Apply(UDialogue* Dialogue, bool bOptionsUp);
    bool IsFolding() const { return Folded.Num() > 0; }

private:
    struct FFolded { TWeakObjectPtr<UWidget> Widget; ESlateVisibility Previous; };
    TArray<FFolded> Folded;
    FDelegateHandle Handle;
};
