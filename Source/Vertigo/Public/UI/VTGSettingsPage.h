#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/ComboBoxString.h"
#include "VTGSettingsPage.generated.h"
class UVTGMenuSubPage;
class UWidgetTree;
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FVTGSettingsClosed);

/** Shared by main menu and pause; navigation is local, pause/travel remains with the owner. */
UCLASS()
class VERTIGO_API UVTGSettingsPage : public UUserWidget
{
 GENERATED_BODY()
public:
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Settings") TSubclassOf<UVTGMenuSubPage> LanguagePageClass;
 UPROPERTY(BlueprintAssignable,Category="Settings") FVTGSettingsClosed OnBackRequested;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Settings|Text") TMap<FString,FText> DisplayModeNames;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Settings|Text") TMap<FString,FText> QualityNames;
 static void BuildDefaultLayout(UWidgetTree* Tree);
 /** Adds the display row without rebuilding designer-authored settings wording. */
 static void AddDisplayModeLayout(UWidgetTree* Tree);
 static void AddScreenLayout(UWidgetTree* Tree);
 static void AddAudioLayout(UWidgetTree* Tree);
 static void ApplySliderStyle(UWidgetTree* Tree);
 void FocusPage();
 bool HandleBack();
protected:
 virtual void NativeConstruct() override;
 virtual void NativeDestruct() override;
 virtual FReply NativeOnPreviewKeyDown(const FGeometry&,const FKeyEvent&) override;
private:
 UFUNCTION() void OpenScreen();
 void CloseScreen();
 UFUNCTION() void ChangeQuality(FString Quality,ESelectInfo::Type Type);
 UFUNCTION() UWidget* GenerateQualityOption(FString Quality);
 UFUNCTION() void OpenLanguage();
 UFUNCTION() void CloseLanguage();
 UFUNCTION() void CloseSettings();
 UFUNCTION() void ChangeSensitivity(float Value);
 UFUNCTION() void ChangeVolume(float Value);
 UFUNCTION() void ChangeDisplayMode(FString Mode,ESelectInfo::Type Type);
 UFUNCTION() UWidget* GenerateDisplayModeOption(FString Mode);
 bool IsPIE() const;
 bool bUpdatingDisplayMode=false;
 bool bScreenOpen=false;
 TMap<TWeakObjectPtr<UWidget>,ESlateVisibility> HiddenForScreen;
 UPROPERTY(Transient) TObjectPtr<UVTGMenuSubPage> LanguagePage;
 TMap<TWeakObjectPtr<UWidget>,ESlateVisibility> HiddenForLanguage;
};
