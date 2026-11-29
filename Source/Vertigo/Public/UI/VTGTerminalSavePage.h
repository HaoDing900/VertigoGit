#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/CanvasPanelSlot.h"
#include "Save/VTGSaveTypes.h"
#include "VTGTerminalSavePage.generated.h"
class UTextBlock;
class UScrollBox;
class UBackgroundBlur;
class UVerticalBox;
class UVTGTerminalSavePage;

UCLASS()
class VERTIGO_API UVTGSaveSlotText : public UTextBlock
{
 GENERATED_BODY()
public:
 void SetWrapWidth(float Width) { WrapTextAt=Width; SynchronizeProperties(); }
};

UCLASS()
class VERTIGO_API UVTGTerminalSlotButton : public UButton
{
 GENERATED_BODY()
public:
 void Setup(UVTGTerminalSavePage* Page,int32 Index);
private:
 UPROPERTY(Transient) TObjectPtr<UVTGTerminalSavePage> PageOwner;
 int32 SlotIndex=0;
 UFUNCTION() void Select();
};

UCLASS()
class VERTIGO_API UVTGTerminalSavePage : public UUserWidget
{
 GENERATED_BODY()
public:
 static FText FormatSaveTimestamp(const FDateTime& TimeUtc);
 void OpenForTerminal(UUserWidget* Terminal,UUserWidget* ScreenSource,UUserWidget* DocumentSource=nullptr);
 /**
  * Same page, opened from the main menu instead of the in-game terminal: load only, no terminal
  * frame to borrow, and CLOSE hands the screen back to Menu rather than closing a terminal.
  */
 void OpenForMainMenu(UUserWidget* Menu);
 void SelectSlot(int32 Index);
protected:
 virtual TSharedRef<SWidget> RebuildWidget() override;
 virtual void NativeTick(const FGeometry& Geometry,float DeltaTime) override;
 virtual void NativeDestruct() override;
 UFUNCTION() void SaveClicked();
 UFUNCTION() void LoadClicked();
 UFUNCTION() void CancelClicked();
 UFUNCTION() void CloseClicked();
 UFUNCTION() void TerminalVisibilityChanged(ESlateVisibility InVisibility);
private:
 friend struct FVTGTerminalSaveRegression;
 void RefreshTerminalFrame();
 void RefreshSlots();
 void BuildSlotRows();
 void SortSlotMetas();
 /** Combat can start or end while the page is open, so this is re-checked every tick. */
 void RefreshAvailability();
 void UpdateSelection();
 void ShowResult(const FText& Message,bool Success);
 UTextBlock* Text(FName Name,const FText& Value,int32 Size);
 UButton* Action(FName Name,const FText& Label);
 UPROPERTY(Transient) TObjectPtr<UButton> SaveButton;
 UPROPERTY(Transient) TObjectPtr<UButton> LoadButton;
 UPROPERTY(Transient) TObjectPtr<UButton> CancelButton;
 UPROPERTY(Transient) TObjectPtr<UTextBlock> StatusText;
 UPROPERTY(Transient) TObjectPtr<UTextBlock> DetailText;
 UPROPERTY(Transient) TObjectPtr<UTextBlock> DetailDate;
 UPROPERTY(Transient) TObjectPtr<UTextBlock> DetailTitle;
 UPROPERTY(Transient) TObjectPtr<UTextBlock> DetailNote;
 UPROPERTY(Transient) TObjectPtr<UScrollBox> SlotList;
 /** Shown instead of the page while a fight is on, styled like the Mail tab’s empty state. */
 UPROPERTY(Transient) TObjectPtr<UTextBlock> Unavailable;
 UPROPERTY(Transient) TObjectPtr<UVerticalBox> PageBody;
 UPROPERTY(Transient) TArray<TObjectPtr<UVTGTerminalSlotButton>> SlotButtons;
 UPROPERTY(Transient) TWeakObjectPtr<UUserWidget> TerminalOwner;
 /** Set in main-menu mode: there is no world to save, so SAVE is hidden and CLOSE returns here. */
 UPROPERTY(Transient) TWeakObjectPtr<UUserWidget> MenuOwner;
 bool LoadOnly=false;
 float AvailabilityCountdown=0.f;
 TArray<FVTGSlotMeta> Metas;
 int32 SelectedSlot=INDEX_NONE;
 int32 PendingAction=0;
 bool Busy=false;
 UPROPERTY(Transient) FSlateBrush TerminalFrameBrush;
 UPROPERTY(Transient) FSlateBrush TerminalArtworkBrush;
 FAnchorData TerminalArtworkLayout;
 bool HasTerminalArtwork=false;
 FAnchorData TerminalFrameLayout;
 bool HasTerminalFrame=false;
 UPROPERTY(Transient) TObjectPtr<UBackgroundBlur> BlurSource;
 UPROPERTY(Transient) TSubclassOf<UUserWidget> SharedBackgroundClass;
 UPROPERTY(Transient) TObjectPtr<UUserWidget> SharedBackground;
 FAnchorData BlurLayout;
 FAnchorData ScreenLayout;
 bool HasScreenLayout=false;
};
