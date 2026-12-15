#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "VTGTerminalInfoPage.generated.h"

class UPanelWidget;
class UScrollBox;
class UTextBlock;
class UVTGTerminalInfoPage;
struct FVTGInfoPageLineRow;

/** The sub pages of the terminal's INFO tab, in menu order. Quest is the one it opens on. */
UENUM(BlueprintType)
enum class EVTGTerminalInfoSection : uint8
{
	Quest,
	Character,
	Tutorial,
};

/** One title in the tutorial list. Never takes focus: the terminal's Q/E needs it to stay on the page. */
UCLASS()
class VERTIGO_API UVTGTerminalInfoButton : public UButton
{
	GENERATED_BODY()

public:
	void Setup(UVTGTerminalInfoPage* InPage, int32 InIndex);

private:
	UFUNCTION() void HandleClicked();
	TWeakObjectPtr<UVTGTerminalInfoPage> Page;
	int32 Index = INDEX_NONE;
};

/**
 * The INFO tab of the terminal (parent class of WB_TabWidget_Quest, which is still widget index 1).
 *
 * The layout is authored in the widget blueprint: a menu on the left, one panel per section on the right.
 * This class switches the panels and fills the Tutorial one from DT_Tutorials / DT_InfoPages, so a card's
 * wording has one source. It only reads those tables: it never pauses, takes input or marks anything seen.
 *
 * SectionQuest wraps BOTH the journal and the "No Quest." text. That text is bound to the journal's own
 * visibility, so hide the wrapper, never the journal.
 */
UCLASS()
class VERTIGO_API UVTGTerminalInfoPage : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Terminal|Info")
	void SelectSection(EVTGTerminalInfoSection NewSection);

	UFUNCTION(BlueprintPure, Category = "Terminal|Info")
	EVTGTerminalInfoSection GetSection() const { return Section; }

	/** The terminal was just opened: back to Quest. Q/E away and back keeps the section instead. */
	void ResetForOpen();

	/** Up/Down (W/S, D-pad, stick), Right/Left into and out of the tutorial list. False = not ours. */
	bool HandleMenuKey(const FKey& Key);

	void SelectTutorial(int32 Index);
	const TArray<FName>& GetListedTutorials() const { return Listed; }
	int32 GetSelectedTutorial() const { return SelectedTutorial; }

	/** 选中的那一项的底色 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Terminal Info", meta = (DisplayName = "选中底色 / Selected Color"))
	FLinearColor SelectedColor = FLinearColor(.85f, .83f, .78f, .88f);

	/** 选中的那一项的字色：底是浅的，字要深 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Terminal Info", meta = (DisplayName = "选中字色 / Selected Text Color"))
	FLinearColor SelectedTextColor = FLinearColor(.02f, .015f, .01f, 1.f);

	/** 选中了、但键盘现在不在这一列时的底色 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Terminal Info", meta = (DisplayName = "选中但不在这一列 / Selected, Inactive"))
	FLinearColor SelectedInactiveColor = FLinearColor(.85f, .83f, .78f, .50f);

protected:
	virtual void NativeConstruct() override;

private:
	UFUNCTION() void HandleQuest();
	UFUNCTION() void HandleCharacter();
	UFUNCTION() void HandleTutorial();

	void RefreshTutorials();
	void BuildDetail();
	void AddKeyLine(const FVTGInfoPageLineRow& Line);
	void RefreshHighlight();
	void Paint(UButton* Button, bool bSelected, bool bColumnActive) const;
	UTextBlock* MakeText(const FText& Value, const TCHAR* Weight, int32 Size) const;

	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> MenuQuest;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> MenuCharacter;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> MenuTutorial;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> SectionQuest;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> SectionCharacter;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> SectionTutorial;
	/** List + detail; hidden while TutorialEmpty shows. */
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> TutorialColumns;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UScrollBox> TutorialList;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UScrollBox> TutorialDetail;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> TutorialEmpty;

	UPROPERTY(Transient) TArray<TObjectPtr<UVTGTerminalInfoButton>> TutorialButtons;

	EVTGTerminalInfoSection Section = EVTGTerminalInfoSection::Quest;
	TArray<FName> Listed;
	int32 SelectedTutorial = INDEX_NONE;
	/** The keyboard is in the tutorial list rather than the left menu. */
	bool bInList = false;
	/** MenuQuest's authored look, before any highlight. Every button on the page uses it. */
	FButtonStyle BaseStyle;
	bool bHasBaseStyle = false;
};
