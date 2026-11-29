#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "VTGMainMenu.generated.h"
class UVTGTerminalSavePage;
class UVTGMenuSubPage;
class UVTGSettingsPage;
class ULevelSequence;
class ULevelSequencePlayer;
UCLASS()
class VERTIGO_API UVTGMainMenu : public UUserWidget
{
 GENERATED_BODY()
 friend class UVTGMainMenuFlowCommandlet;
public:
 UVTGMainMenu(const FObjectInitializer& Initializer);
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Main Menu|Text") TMap<FString,FText> LanguageNames;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Main Menu|Pages") TSubclassOf<UVTGMenuSubPage> LanguagePageClass;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Main Menu|Pages") TSubclassOf<UVTGSettingsPage> SettingsPageClass;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Main Menu|Pages") TSubclassOf<UVTGMenuSubPage> AgreementPageClass;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Main Menu|Pages") TSubclassOf<UVTGMenuSubPage> InternalTestPageClass;
 /** Temporary notice between language selection and the agreement. Disable for public releases. */
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Main Menu|First Run") bool bShowInternalTestNotice=true;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Main Menu|Pages") TSubclassOf<UVTGMenuSubPage> NewGamePageClass;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Main Menu|First Run") int32 AgreementVersion=2;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Main Menu|First Run") bool bPreviewFirstRun=false;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Main Menu|New Game") FName NewGameMap=TEXT("L2Bar");
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Main Menu|New Game") FName NewGameStage=TEXT("Stage_Bar_Intro");
 /** Plays once after confirmation, before the loading screen. */
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Main Menu|New Game") TObjectPtr<ULevelSequence> NewGameSequence;
protected:
 virtual void TravelToNewGame();
 virtual void NativeConstruct() override;
 virtual void NativeDestruct() override;
private:
 UFUNCTION() void LanguageSelected(FString Item, ESelectInfo::Type SelectionType);
 UFUNCTION() void ContinueGame();
 UFUNCTION() void NewGame();
 UFUNCTION() void StartNewGame();
 UFUNCTION() void FinishNewGameSequence();
 UFUNCTION() void ShowLanguage();
 UFUNCTION() void ShowSettings();
 UFUNCTION() void CloseSettings();
 UFUNCTION() void ShowAgreement();
 UFUNCTION() void ShowInternalTestNotice();
 UFUNCTION() void AcceptAgreement();
 UFUNCTION() void ExitAgreement();
 UFUNCTION() void ClosePage();
 UFUNCTION() void RefreshLabels(const FString& Language);
 void OpenPage(TSubclassOf<UVTGMenuSubPage> PageClass);
 void RefreshContinue();
 bool bOnboarding=false;
 bool bAgreementExitRequested=false;
 bool bStarting=false;
 bool bUpdatingLanguageSelector=false;
 bool bTravelRequested=false;
 UPROPERTY(Transient) TObjectPtr<ULevelSequencePlayer> NewGameSequencePlayer;
 UPROPERTY(Transient) TObjectPtr<UVTGMenuSubPage> ActivePage;
 UPROPERTY(Transient) TObjectPtr<UVTGTerminalSavePage> SavePage;
 UPROPERTY(Transient) TObjectPtr<UVTGSettingsPage> SettingsPage;
};
