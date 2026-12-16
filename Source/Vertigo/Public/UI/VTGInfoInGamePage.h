#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Engine/DataTable.h"
#include "Engine/DeveloperSettings.h"
#include "InputCoreTypes.h"
#include "Engine/EngineBaseTypes.h"
#include "VTGInfoInGamePage.generated.h"

class SWidget;
class UButton;
class UHorizontalBox;
class UImage;
class UInputAction;
class ULocalPlayer;
class UPanelWidget;
class UTextBlock;
class UTexture2D;
class UVTGLocalizationSubsystem;

/**
 * One in-game info page. The row NAME is the page id a level asks for ("Combat"), so a new page is a
 * new row plus its lines - no new widget asset and no C++.
 */
USTRUCT(BlueprintType)
struct VERTIGO_API FVTGInfoPageRow : public FTableRowBase
{
	GENERATED_BODY()

	/** 面包屑 / The small line above the title, e.g. INFO / COMBAT. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Info Page", meta = (DisplayName = "面包屑 / Breadcrumb"))
	FText Breadcrumb;

	/** 标题 / Page title. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Info Page", meta = (DisplayName = "标题 / Title"))
	FText Title;

	/** 正文 / Optional paragraph above the key list. Left empty, its line is hidden. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Info Page", meta = (MultiLine = true, DisplayName = "正文 / Body"))
	FText Body;

	/** 插图 / Optional picture on the right of the body and key lines. Empty = text uses the full width. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Info Page|Picture", meta = (DisplayName = "插图 / Picture"))
	TSoftObjectPtr<UTexture2D> Picture;

	/** 插图宽度 / Width on the 940-wide card; height follows the picture's proportions (at most 330). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Info Page|Picture", meta = (ClampMin = "80", ClampMax = "460", DisplayName = "插图宽度 / Picture Width"))
	float PictureWidth = 300.f;

	/** 关闭按钮文字 / Label on the button that closes the page. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Info Page", meta = (DisplayName = "关闭按钮 / Dismiss Label"))
	FText DismissLabel;

	/** Keep normal tutorial dismissal, or return through the loading screen for ending pages. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Info Page", meta=(DisplayName="返回主菜单 / Return To Main Menu"))
	bool bReturnToMainMenu=false;
};

/**
 * One "key - what it does" line on an info page.
 *
 * Action is preferred over KeyOverride: it reads the player's actual binding and the current input
 * device, so the prompt follows a rebind and turns into the gamepad glyph by itself.
 */
USTRUCT(BlueprintType)
struct VERTIGO_API FVTGInfoPageLineRow : public FTableRowBase
{
	GENERATED_BODY()

	/** 属于哪一页 / Which page row this line belongs to. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Info Page Line", meta = (DisplayName = "所属页面 / Page"))
	FName Page;

	/** 排序 / Lines are shown in ascending order. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Info Page Line", meta = (DisplayName = "排序 / Order"))
	int32 Order = 0;

	/** 输入动作 / The action whose current binding this line shows. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Info Page Line",
		meta = (AllowedClasses = "/Script/EnhancedInput.InputAction", DisplayName = "输入动作 / Action"))
	TSoftObjectPtr<UInputAction> Action;

	/** 固定按键 / Used when Action is empty, for things with no Input Action of their own. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Info Page Line", meta = (DisplayName = "固定按键 / Key Override"))
	FKey KeyOverride;

	/** 说明 / What the key does. Translated through the manual localization panel. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Info Page Line", meta = (DisplayName = "说明 / Label"))
	FText Label;
};

/** After a card closes: put input (cursor, focus) back the way it was before the card opened? */
UENUM()
enum class EVTGInfoPageRestoreInput : uint8
{
	/** 永远切回游戏操作（以前的做法） */
	Never UMETA(DisplayName = "不恢复，切回游戏操作 / Never"),
	/** 只有在对白中弹出的卡片才恢复：选项还能接着点 */
	InDialogue UMETA(DisplayName = "只在对白中恢复 / In Dialogue"),
	/** 任何时候都恢复成打开前的样子 */
	Always UMETA(DisplayName = "总是恢复 / Always"),
};

/** Where the two info-page tables live. */
UCLASS(config = Game, defaultconfig, meta = (DisplayName = "VTG Info Pages"))
class VERTIGO_API UVTGInfoPageSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Vertigo"); }

	/** 页面表。行名就是 page id，例如 Combat */
	UPROPERTY(config, EditAnywhere, Category = "Info Pages",
		meta = (AllowedClasses = "/Script/Engine.DataTable", DisplayName = "页面表 / Info Pages"))
	TSoftObjectPtr<UDataTable> Pages;

	/** 按键提示表。每行一条提示，用 Page 列挂到页面上 */
	UPROPERTY(config, EditAnywhere, Category = "Info Pages",
		meta = (AllowedClasses = "/Script/Engine.DataTable", DisplayName = "按键提示表 / Info Page Lines"))
	TSoftObjectPtr<UDataTable> Lines;

	/**
	 * 卡片刚打开、刚翻页后，确认按钮有这么多秒点了没反应（真实时间）。
	 * 防止连按攻击或连按确认把卡片一口气翻完。0 = 不锁。
	 */
	UPROPERTY(config, EditAnywhere, Category = "Paging", meta = (ClampMin = "0", ClampMax = "3", ForceUnits = "s", DisplayName = "按钮锁 / Button Lock Seconds"))
	float ButtonLockSeconds = 0.3f;

	/** 多页卡片：能不能往回翻（上一页按钮、方向键左） */
	UPROPERTY(config, EditAnywhere, Category = "Paging", meta = (DisplayName = "允许往回翻 / Allow Page Back"))
	bool bAllowPageBack = true;

	/** 多页卡片：右下角显示「1 / 3」 */
	UPROPERTY(config, EditAnywhere, Category = "Paging", meta = (DisplayName = "显示页码 / Show Page Counter"))
	bool bShowPageCounter = true;

	/** 多页卡片：方向键、A/D、手柄十字键和肩键也能翻页。关掉 = 只能点按钮 */
	UPROPERTY(config, EditAnywhere, Category = "Paging", meta = (DisplayName = "按键翻页 / Page With Keys"))
	bool bPageWithKeys = true;

	/**
	 * 最后一页点了确认后，卡片用这么多秒淡出再消失（真实时间）。淡出期间按键都被卡片吃掉，
	 * 所以关卡片的那一下不会漏到后面的对白选项上。0 = 立刻消失。
	 */
	UPROPERTY(config, EditAnywhere, Category = "Closing", meta = (ClampMin = "0", ClampMax = "2", ForceUnits = "s", DisplayName = "关闭淡出 / Close Fade Seconds"))
	float CloseFadeSeconds = 0.15f;

	/** 卡片关掉以后，鼠标和焦点要不要回到打开之前的样子 */
	UPROPERTY(config, EditAnywhere, Category = "Closing", meta = (DisplayName = "关闭后恢复输入 / Restore Input After Close"))
	EVTGInfoPageRestoreInput RestoreInput = EVTGInfoPageRestoreInput::InDialogue;
};

/**
 * The reusable in-game info page (WBP_InfoInGame).
 *
 * The layout lives in the widget asset, laid out on the pause menu's sub-page grid so every page in
 * the game reads the same. This class only fills it: the wording comes from the page tables, and the
 * key prompts are resolved the way WBP_Action's are - the platform's input brush when there is one,
 * the key's short name when there is not.
 *
 * Which page is shown comes from InfoPageId, so one asset serves every page: set it on a child
 * widget blueprint, or call Show() with the id.
 */
UCLASS()
class VERTIGO_API UVTGInfoInGamePage : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Row name in the page table. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Info Page")
	FName InfoPageId = TEXT("Combat");

	/** Swaps the page in place; safe before or after the widget is constructed. */
	UFUNCTION(BlueprintCallable, Category = "Info Page")
	void SetInfoPageId(FName PageId);

	/** Creates WBP_InfoInGame showing PageId and adds it to the viewport. */
	UFUNCTION(BlueprintCallable, Category = "Info Page", meta = (WorldContext = "WorldContextObject"))
	static UVTGInfoInGamePage* ShowInfoPage(const UObject* WorldContextObject, FName PageId, int32 ZOrder = 0);

	/**
	 * One card, several pages: the button reads Next until the last page, where it is that page's Dismiss
	 * Label and closes the card. The player can go back. Each id is a row of the page table.
	 */
	UFUNCTION(BlueprintCallable, Category = "Info Page", meta = (WorldContext = "WorldContextObject"))
	static UVTGInfoInGamePage* ShowInfoPages(const UObject* WorldContextObject, const TArray<FName>& PageIds, int32 ZOrder = 0);

	/** 0-based. */
	UFUNCTION(BlueprintPure, Category = "Info Page")
	int32 GetPageIndex() const { return PageIndex; }

	UFUNCTION(BlueprintPure, Category = "Info Page")
	int32 GetPageCount() const { return FMath::Max(1, Pages.Num()); }

	/** The player has closed this card (it may still be on its way out of memory). */
	UFUNCTION(BlueprintPure, Category = "Info Page")
	bool IsDismissed() const { return bDismissing; }

	/** Go to a page of this card (clamped). Restarts the button lock. */
	UFUNCTION(BlueprintCallable, Category = "Info Page")
	void GoToPage(int32 Index);

	/**
	 * The key prompt every VTG hint draws: the player's current binding for Action (Override when there is
	 * no action or no binding), as the platform glyph when there is one, otherwise the key's short name.
	 * Shared so the tutorial hints read exactly like the info page lines.
	 */
	static void ApplyKeyPromptFor(const ULocalPlayer* LocalPlayer, UImage* Icon, UTextBlock* Text, const UInputAction* Action, const FKey& Override);

	/**
	 * Loads a card or hint picture with its real size known. In the editor a texture first shows as a square stand-in
	 * while it builds, so sizing a widget from GetSizeX/Y right after a load squashes it; packaged games never do this.
	 */
	static UTexture2D* LoadPicture(const TSoftObjectPtr<UTexture2D>& Picture);

	/**
	 * CommonInput's key brushes come back 0 wide (ImageSize X=0, Y=32), so an icon draws nothing. Give the brush
	 * its texture's own proportions at this height. Every place that shows a key icon calls this.
	 */
	static void FixKeyBrushSize(FSlateBrush& Brush, float Height = 32.f);

	/** A page's row and its key lines in order, for other screens that show the same wording (the terminal's Tutorial list). */
	static bool FindPageRow(FName PageId, FVTGInfoPageRow& OutRow);
	static void CollectPageLines(FName PageId, TArray<FVTGInfoPageLineRow>& OutLines);

protected:
	virtual void NativePreConstruct() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent) override;

private:
	/** The main button: next page, or on the last page start closing. */
	UFUNCTION() void DismissPage();
	UFUNCTION() void HandleBackClicked();
	/** Take the card down, un-pause, and hand input back. */
	void FinishClose();
	bool IsButtonLocked() const;
	/** The Back button and the page counter: made on first use, hidden on a one-page card. */
	void RefreshPaging();
	bool bDismissing=false;
	/** The last page was confirmed; the card is fading out and swallows input. */
	bool bClosing = false;
	double ClosingSince = 0.0;
	/** Real time (FPlatformTime) before which the main button does nothing. */
	double LockedUntil = 0.0;
	bool bDestructed = false;

	/** Every page of this card, in order. Empty = just InfoPageId. */
	TArray<FName> Pages;
	int32 PageIndex = 0;

	/** What the player's input looked like before the card took it, so a card over a dialogue can give it back. */
	struct FInputSnapshot
	{
		bool bValid = false;
		bool bInDialogue = false;
		bool bShowCursor = false;
		bool bHasAllowCursor = false;
		bool bAllowCursor = false;
		bool bIgnoreInput = false;
		bool bHideCursorDuringCapture = false;
		EMouseCaptureMode Capture = EMouseCaptureMode::CapturePermanently;
		EMouseLockMode Lock = EMouseLockMode::DoNotLock;
		TWeakPtr<SWidget> Focus;
		/** Plain gameplay input (no cursor, focus on the game): the close already goes back to that. */
		bool bPlainGame = true;
	};
	FInputSnapshot Before;
	void TakeInputSnapshot(APlayerController* PC);
	void RestoreInputSnapshot(APlayerController* PC) const;
	bool ShouldRestoreInput() const;

	void Refresh();
	/** Puts Picture on the right and narrows the text column, or restores the full width when there is none. */
	void ApplyPicture(const FVTGInfoPageRow& Page);
	void BuildLines();

	UFUNCTION()
	void HandleLanguageChanged(const FString& Language);

	/** The prompt for one line: the platform brush if it has one, otherwise the key's short name. */
	void ApplyKeyPrompt(UImage* Icon, UTextBlock* Text, const FVTGInfoPageLineRow& Line) const;
	FKey ResolveKey(const FVTGInfoPageLineRow& Line) const;

	UPROPERTY(Transient)
	TObjectPtr<UVTGLocalizationSubsystem> Languages;

	/** Lines are rebuilt from the table, so the ones from a previous refresh are dropped first. */
	UPROPERTY(Transient)
	TObjectPtr<UPanelWidget> LineBox;
};
