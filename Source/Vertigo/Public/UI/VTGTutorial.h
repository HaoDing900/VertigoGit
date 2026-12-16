#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameFramework/Actor.h"
#include "Engine/DataTable.h"
#include "Engine/DeveloperSettings.h"
#include "InputCoreTypes.h"
#include "NarrativeEvent.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "VTGTutorial.generated.h"

class UDialogue;
class UDialogueNode_Player;
class UImage;
class UInputAction;
class UNarrativeComponent;
class UTextBlock;
class UTexture2D;
class UVTGPlayerPresentationComponent;
class UVTGInfoInGamePage;
class UVTGTutorialHint;

/** How one tutorial is shown. */
UENUM(BlueprintType)
enum class EVTGTutorialStyle : uint8
{
	/** 小提示：角落一行字 + 按键，不暂停；按了那个键或时间到就消失 */
	Hint UMETA(DisplayName = "小提示 / Hint"),
	/** 大卡片：暂停，借 WBP_InfoInGame 显示 DT_InfoPages 里的一页 */
	Card UMETA(DisplayName = "大卡片 / Card"),
};

/** A moment an open Tutorial Director watches for by itself. */
UENUM(BlueprintType)
enum class EVTGTutorialTrigger : uint8
{
	/** 只靠 Show Tutorial 调用 */
	None UMETA(DisplayName = "无（手动调用）/ None"),
	/** AuxPump 第一次漏电（不管 Leashed / Raw，序章也算） */
	FirstLeakage UMETA(DisplayName = "第一次漏电 / First Leakage"),
	/** 第一次漏电，且当时是 Leashed。序章不算 */
	FirstLeakageLeashed UMETA(DisplayName = "第一次漏电·Leashed"),
	/** 第一次漏电，且当时是 Raw。序章不算 */
	FirstLeakageRaw UMETA(DisplayName = "第一次漏电·Raw"),
	/** 第一次完美闪避 */
	FirstPerfectDodge UMETA(DisplayName = "第一次完美闪避 / First Perfect Dodge"),
	/** Sa 第一次进入战斗 */
	FirstCombat UMETA(DisplayName = "第一次进战斗 / First Combat"),
	/** 第一次拿到拳头以外的武器（捡起锤子） */
	FirstWeaponPickup UMETA(DisplayName = "第一次拿到武器 / First Weapon Pickup"),
	/** 第一次有带壳的敌人醒着、离 Sa 不远（距离见 Project Settings > VTG Tutorials） */
	FirstArmoredEnemy UMETA(DisplayName = "第一次遇到带壳敌人 / First Armored Enemy"),
	/** 第一次有敌人醒着、离 Sa 不远（距离见 Project Settings > VTG Tutorials）。谁让敌人出现（对话、关卡、Encounter）都行 */
	FirstEnemyAppears UMETA(DisplayName = "第一次有敌人出现 / First Enemy Appears"),
	/** 接在另一条教程后面：那一条弹过、并且已经关掉以后 */
	AfterTutorial UMETA(DisplayName = "接在另一条后面 / After Tutorial"),
	/** 第一次漏电，且这张图是序章（BPLM 勾了 Always Leashed Here）。那时不能提 Leashed / Raw */
	FirstLeakagePrologue UMETA(DisplayName = "第一次漏电·序章 / First Leakage (Prologue)"),
	/** 附近第一次有敌人举手格挡。只有人类敌人会 */
	FirstEnemyGuard UMETA(DisplayName = "第一次敌人格挡 / First Enemy Guard"),
};

/**
 * One tutorial. The row NAME is its id ("Basic", "Hammer"...): what Show Tutorial asks for and what the
 * "seen" list remembers. A Card's wording lives in DT_InfoPages (CardPage), so the card layout, key lines
 * and localization are the info page's; a Hint's one line lives here.
 */
USTRUCT(BlueprintType)
struct VERTIGO_API FVTGTutorialRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial", meta = (DisplayName = "形式 / Style"))
	EVTGTutorialStyle Style = EVTGTutorialStyle::Hint;

	/** 小提示的文字，例如「连按攻击打出连招」。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Hint", meta = (MultiLine = true, DisplayName = "提示文字 / Hint Text",
		EditCondition = "Style == EVTGTutorialStyle::Hint"))
	FText HintText;

	/** 提示前面画的按键：读玩家当前的绑定，换手柄自动变图标。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Hint", meta = (AllowedClasses = "/Script/EnhancedInput.InputAction",
		DisplayName = "按键动作 / Hint Action", EditCondition = "Style == EVTGTutorialStyle::Hint"))
	TSoftObjectPtr<UInputAction> HintAction;

	/** 没有 Input Action 时显示的固定按键。都空着就不画按键。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Hint", meta = (DisplayName = "固定按键 / Key Override",
		EditCondition = "Style == EVTGTutorialStyle::Hint"))
	FKey HintKeyOverride;

	/** 小提示左边的小图（可空）。高度见下一格，宽度按图片比例。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Hint", meta = (DisplayName = "小图 / Hint Picture",
		EditCondition = "Style == EVTGTutorialStyle::Hint"))
	TSoftObjectPtr<UTexture2D> HintPicture;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Hint", meta = (ClampMin = "32", ClampMax = "300", DisplayName = "小图高度 / Hint Picture Height",
		EditCondition = "Style == EVTGTutorialStyle::Hint"))
	float HintPictureHeight = 120.f;

	/** 最多显示几秒（游戏暂停时不算）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Hint", meta = (ClampMin = "1", ForceUnits = "s", DisplayName = "显示秒数 / Seconds",
		EditCondition = "Style == EVTGTutorialStyle::Hint"))
	float HintSeconds = 8.f;

	/** 勾上：玩家按了 Hint Action 就提前消失（「做到了就消失」）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Hint", meta = (DisplayName = "按了就消失 / Hide When Pressed",
		EditCondition = "Style == EVTGTutorialStyle::Hint"))
	bool bHideWhenActionPressed = true;

	/** DT_InfoPages 的行名。卡片的标题、正文、按键行都在那里写。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Card", meta = (DisplayName = "卡片页 / Card Page",
		EditCondition = "Style == EVTGTutorialStyle::Card"))
	FName CardPage;

	/**
	 * 同一张卡片的第 2、3…页（DT_InfoPages 的行名，按顺序）。空着 = 只有一页。
	 * 有后续页时按钮写「下一页」，翻到最后一页才是那一页自己的关闭按钮文字。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Card", meta = (DisplayName = "后续页 / More Pages",
		EditCondition = "Style == EVTGTutorialStyle::Card"))
	TArray<FName> MorePages;

	/**
	 * 勾上：对白进行中也弹，不等对白结束（卡片会暂停对白，关掉后对白接着走）。同时不受「卡片最短间隔」限制。
	 * 不勾：对白中调用会排队，对白结束才弹。对白事件 VTG Show Tutorial 上可以单独盖掉这一格。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|When", meta = (DisplayName = "对白中也弹 / Show During Dialogue"))
	bool bShowDuringDialogue = false;

	/** 勾上：这张卡片不守「卡片最短间隔」，轮到它就弹。剧情里必须当场解释的卡片用。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|When", meta = (DisplayName = "不守卡片间隔 / Ignore Card Gap",
		EditCondition = "Style == EVTGTutorialStyle::Card"))
	bool bIgnoreCardGap = false;

	/** 勾上：每次调用都弹，不管看没看过（读档重来、再做一次选择时还能再看到）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|When", meta = (DisplayName = "每次都弹 / Show Every Time"))
	bool bShowEveryTime = false;

	/** 关卡里的 Tutorial Director 打开后，它自己等这个时刻。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial", meta = (DisplayName = "自动触发 / Auto Trigger"))
	EVTGTutorialTrigger AutoTrigger = EVTGTutorialTrigger::None;

	/** 接在哪一条后面（DT_Tutorials 的行名）。那一条关掉以后才开始算下面的延迟。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial", meta = (DisplayName = "接在后面 / After",
		EditCondition = "AutoTrigger == EVTGTutorialTrigger::AfterTutorial"))
	FName After;

	/**
	 * 触发以后等几秒再弹（游戏暂停时不算）。只管自动触发；蓝图或对话直接调 Show Tutorial 不等。
	 * 等完了还要屏幕空着（没对话、没过场、没别的卡片）才真的出来。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial", meta = (ClampMin = "0", ForceUnits = "s", DisplayName = "延迟 / Delay"))
	float Delay = 0.f;

	/**
	 * 勾上：这张卡片能在终端 Info > Tutorial 里重看。默认只列看过的（Project Settings > VTG Tutorials 可以改成全列）。
	 * 只对大卡片有效，小提示没有标题，勾了也不列。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Manual", meta = (DisplayName = "进教程菜单 / In Manual"))
	bool bInManual = false;
};

/** Where the tutorial table lives. */
UCLASS(config = Game, defaultconfig, meta = (DisplayName = "VTG Tutorials"))
class VERTIGO_API UVTGTutorialSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Vertigo"); }

	/** 教程表。行名就是教程 id */
	UPROPERTY(config, EditAnywhere, Category = "Tutorials", meta = (AllowedClasses = "/Script/Engine.DataTable", DisplayName = "教程表 / Tutorials"))
	TSoftObjectPtr<UDataTable> Tutorials;

	/** 带壳敌人离 Sa 多近算「遇到」（First Armored Enemy 用） */
	UPROPERTY(config, EditAnywhere, Category = "Tutorials", meta = (ClampMin = "100", ForceUnits = "cm", DisplayName = "带壳敌人距离 / Armored Enemy Distance"))
	float ArmoredEnemyDistance = 1500.f;

	/** 敌人离 Sa 多近算「出现」（First Enemy Appears 用） */
	UPROPERTY(config, EditAnywhere, Category = "Tutorials", meta = (ClampMin = "100", ForceUnits = "cm", DisplayName = "敌人出现距离 / Enemy Appears Distance"))
	float EnemyAppearDistance = 2000.f;

	/**
	 * 两张卡片之间至少隔几秒（游戏时间，从上一张关掉算起）。到时间前，排队的卡片先等着，小提示照常出。
	 * 为了不让卡片一张接一张地打断战斗。0 = 不限制。
	 */
	UPROPERTY(config, EditAnywhere, Category = "Tutorials", meta = (ClampMin = "0", ForceUnits = "s", DisplayName = "卡片最短间隔 / Min Seconds Between Cards"))
	float MinSecondsBetweenCards = 20.f;

	/**
	 * 总开关。关掉 = 不管表里和对白事件怎么填，对白进行中一律不弹，全部等对白结束（以前的做法）。
	 * 对白中弹卡片出了问题时，先关这个。
	 */
	UPROPERTY(config, EditAnywhere, Category = "Dialogue", meta = (DisplayName = "允许对白中弹教程 / Allow Tutorials During Dialogue"))
	bool bAllowDuringDialogue = true;

	/** 卡片的层级。要比对白 UI 高，卡片才盖得住对白。小提示固定在 50。 */
	UPROPERTY(config, EditAnywhere, Category = "Tutorials", meta = (DisplayName = "卡片层级 / Card Z Order"))
	int32 CardZOrder = 500;

	/**
	 * 终端 Info > Tutorial 列哪些。不勾：只列玩家看过的。勾上：表里勾了「进教程菜单」的全部列出来，不管看没看过。
	 */
	UPROPERTY(config, EditAnywhere, Category = "Manual", meta = (DisplayName = "教程菜单也列没看过的 / List Unseen In Manual"))
	bool bListUnseenInManual = false;
};

/** When a tutorial asked for from a dialogue node shows. */
UENUM(BlueprintType)
enum class EVTGTutorialDialogueTiming : uint8
{
	/** 看教程表里那一行的「对白中也弹」 */
	FollowRow UMETA(DisplayName = "跟教程表 / Follow Row"),
	/** 这一句一到就弹，对白暂停 */
	Now UMETA(DisplayName = "现在就弹 / Now"),
	/** 等这句说完、玩家的选项出来的那一刻再弹。没有选项就等对白结束 */
	WhenRepliesAppear UMETA(DisplayName = "选项出现时弹 / When Replies Appear"),
	/** 等整段对白结束 */
	AfterDialogue UMETA(DisplayName = "对白结束后弹 / After Dialogue"),
};

/**
 * Static entry points and the "seen" list. Holds no running state: everything that watches and shows lives
 * on the level's AVTGTutorialDirector, so a level without an open director shows nothing.
 *
 * "Seen" is the only thing saved: one PersistentInt per tutorial ("Tutorial.<Id>") in the save coordinator,
 * so it rides the save file and a New Game clears it.
 */
UCLASS()
class VERTIGO_API UVTGTutorialSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/**
	 * Ask for a tutorial. Needs an open Tutorial Director in this level. Returns false if none is open, the
	 * director does not allow it, it was already seen (and not forced), or the id has no row. True means it
	 * is queued; it appears as soon as the screen is free, usually at once.
	 */
	UFUNCTION(BlueprintCallable, Category = "Tutorial", meta = (WorldContext = "WorldContextObject"))
	static bool ShowTutorial(const UObject* WorldContextObject, FName TutorialId, bool bEvenIfSeen = false);

	/**
	 * Show Tutorial, saying what to do if a dialogue is running: Now pauses the dialogue under the card,
	 * When Replies Appear waits for the player's options, After Dialogue waits it out, Follow Row reads the
	 * table. Outside a dialogue all four are the same as Show Tutorial.
	 */
	UFUNCTION(BlueprintCallable, Category = "Tutorial", meta = (WorldContext = "WorldContextObject"))
	static bool ShowTutorialInDialogue(const UObject* WorldContextObject, FName TutorialId, EVTGTutorialDialogueTiming Timing, bool bEvenIfSeen = false);

	/** Take the hint down now if it is this one (or any hint, with None). Also drops it from the queue. */
	UFUNCTION(BlueprintCallable, Category = "Tutorial", meta = (WorldContext = "WorldContextObject"))
	static void HideTutorialHint(const UObject* WorldContextObject, FName TutorialId);

	UFUNCTION(BlueprintPure, Category = "Tutorial", meta = (WorldContext = "WorldContextObject"))
	static bool HasSeenTutorial(const UObject* WorldContextObject, FName TutorialId);

	/** Cards marked In Manual, in table order: what the terminal's Info > Tutorial lists. Seen ones only, unless the project setting says all. */
	UFUNCTION(BlueprintPure, Category = "Tutorial", meta = (WorldContext = "WorldContextObject"))
	static TArray<FName> GetManualTutorials(const UObject* WorldContextObject);

	/** Seen tutorials marked In Manual, in table order. */
	UFUNCTION(BlueprintPure, Category = "Tutorial", meta = (WorldContext = "WorldContextObject"))
	static TArray<FName> GetSeenManualTutorials(const UObject* WorldContextObject);

	/** Forget one (None = all) so it shows again. For testing. */
	UFUNCTION(BlueprintCallable, Category = "Tutorial", meta = (WorldContext = "WorldContextObject"))
	static void ResetTutorialSeen(const UObject* WorldContextObject, FName TutorialId);

	bool IsSeen(FName TutorialId) const;
	void MarkSeen(FName TutorialId);
	static UDataTable* GetTable();
	static const FVTGTutorialRow* FindRow(FName TutorialId);
};

/**
 * The level's tutorial switch. Drop one in the level; it does nothing until the level script opens it
 * (BPLM: Get Tutorial Director -> Open, in Hard Initiate so a checkpoint load opens it too). While open it
 * watches for the Auto Trigger moments, queues Show Tutorial requests, and shows each when nothing else owns
 * the screen (not paused, no info page, no dialogue, no cutscene, no other hint). Leaving or reloading the
 * level destroys it, which closes it: queued tutorials are dropped and the hint is taken down.
 *
 * Combat code never knows tutorials exist: the few combat moments worth teaching are listened to here.
 */
UCLASS(meta = (DisplayName = "VTG Tutorial Director"))
class VERTIGO_API AVTGTutorialDirector : public AActor
{
	GENERATED_BODY()

public:
	AVTGTutorialDirector();

	/** The director in this level (the first one if there are several). None if the level has none. */
	UFUNCTION(BlueprintPure, Category = "Tutorial", meta = (WorldContext = "WorldContextObject"))
	static AVTGTutorialDirector* GetTutorialDirector(const UObject* WorldContextObject);

	/** Start watching and showing. Calling it again does nothing. */
	UFUNCTION(BlueprintCallable, Category = "Tutorial")
	void Open();

	/** Stop: drop the queue, take the hint down. A card already up stays until the player closes it. */
	UFUNCTION(BlueprintCallable, Category = "Tutorial")
	void Close();

	UFUNCTION(BlueprintPure, Category = "Tutorial")
	bool IsOpen() const { return bOpen; }

	/**
	 * 这一关允许哪些教程（DT_Tutorials 的行名）。空着 = 全部。
	 * 不在名单里的：自动触发不看，Show Tutorial 也不放。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial", meta = (DisplayName = "本关教程 / Allowed Tutorials"))
	TArray<FName> AllowedTutorials;

	bool Request(FName TutorialId, bool bEvenIfSeen, EVTGTutorialDialogueTiming Timing = EVTGTutorialDialogueTiming::FollowRow);
	void HideHint(FName TutorialId);
	bool IsAllowed(FName TutorialId) const;
	/** Nothing else on screen: not paused, no info page, no dialogue, no cutscene. */
	bool IsScreenFree() const { return IsScreenFreeFor(false); }
	/** The same, but a running dialogue (and its camera shots) does not count when bDuringDialogue. */
	bool IsScreenFreeFor(bool bDuringDialogue) const;
	bool IsPlayerInDialogue() const;
	/** Watch this component for "the player's options are up" (what When Replies Appear waits for). */
	void ListenForReplies(UNarrativeComponent* Narrative) { if (Narrative) { BindNarrative(Narrative); } }
	const TArray<FName>& GetPending() const { return Pending; }

protected:
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	void ShowNow(FName TutorialId, const FVTGTutorialRow& Row);
	void BindPlayer(APawn* Pawn);
	void FireAuto(EVTGTutorialTrigger Trigger);
	/** One row's trigger happened: start its Delay, or queue it now. */
	void FireRow(FName TutorialId, const FVTGTutorialRow& Row);
	/** AfterTutorial rows whose tutorial has been shown and closed. */
	void PollChains();
	/** On screen now: the hint showing it, or the card it opened still up. */
	bool IsOnScreen(FName TutorialId) const;
	/** Queued, counting down its Delay, or on screen. */
	bool IsInFlight(FName TutorialId) const;
	/** The moments that have no event of their own, checked by looking: combat, a weapon, a crust. */
	void PollAutoTriggers(APawn* Pawn);
	/** Some allowed row with this trigger is not seen yet - so it is worth looking for. */
	bool IsTriggerWanted(EVTGTutorialTrigger Trigger) const;
	UVTGTutorialSubsystem* GetSeenList() const;

	UFUNCTION() void HandleLeakage(bool bLeashed, bool bFirstThisSession);
	UFUNCTION() void HandlePerfectDodge(float HealthRestored);
	UFUNCTION() void HandleRepliesAvailable(UDialogue* Dialogue, const TArray<UDialogueNode_Player*>& PlayerReplies);
	/** Show the first queued tutorial that may go now. */
	void DrainPending();
	void BindNarrative(UNarrativeComponent* Narrative);

	/** Queued tutorials that may show over a running dialogue. */
	TSet<FName> PendingDuringDialogue;
	/** Asked for "when replies appear": held until the dialogue offers the player options (or ends). */
	TArray<FName> WaitingForReplies;
	TWeakObjectPtr<UNarrativeComponent> BoundNarrative;

	UPROPERTY(VisibleInstanceOnly, Transient, Category = "Tutorial", meta = (DisplayName = "已打开 / Open"))
	bool bOpen = false;
	/** This map's BPLM has Always Leashed Here on. Read once in Open: some BPLMs destroy themselves later. */
	bool bPrologue = false;

	TArray<FName> Pending;
	/** Triggered, still counting down its Delay (game seconds). */
	TMap<FName, float> Waiting;
	FName ShownCardId;
	TWeakObjectPtr<UVTGInfoInGamePage> ShownCard;
	/** Game time the last card was closed; a queued card waits out MinSecondsBetweenCards from here. */
	double CardClosedAt = -1.0e9;
	bool bCardWasUp = false;
	/** Whether this queued tutorial may show now (a hint waits for the hint on screen, a card for the card gap). */
	bool CanShowNow(const FVTGTutorialRow& Row, bool bDuringDialogue) const;
	TWeakObjectPtr<UVTGPlayerPresentationComponent> BoundPresentation;
	/** Weak: the viewport owns it, so a level change takes it down with the old world. */
	TWeakObjectPtr<UVTGTutorialHint> Hint;
};

/** The small non-pausing hint: key glyph + one line, middle-left. Built in C++, no widget asset. */
UCLASS()
class VERTIGO_API UVTGTutorialHint : public UUserWidget
{
	GENERATED_BODY()

public:
	void Present(FName InTutorialId, const FVTGTutorialRow& Row);
	void Dismiss();
	bool IsShowing() const { return !TutorialId.IsNone(); }
	FName GetTutorialId() const { return TutorialId; }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	virtual void NativeDestruct() override;

private:
	void Unbind();
	void HandleActionPressed();

	UPROPERTY(Transient) TObjectPtr<UImage> Picture;
	UPROPERTY(Transient) TObjectPtr<UImage> KeyIcon;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> KeyText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Label;
	FName TutorialId;
	float Remaining = 0.f;
	float FadeOut = 0.f;
	TWeakObjectPtr<class UEnhancedInputComponent> BoundInput;
	uint32 BindingHandle = 0;
};

/**
 * Dialogue node event: show a tutorial. By default the table row decides whether it waits for the dialogue
 * to finish; Timing overrides that for this one node.
 */
UCLASS(DisplayName = "VTG Show Tutorial")
class VERTIGO_API UVTGShowTutorialEvent : public UNarrativeEvent
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Tutorial") FName TutorialId;
	UPROPERTY(EditAnywhere, Category = "Tutorial") bool bEvenIfSeen = false;
	/** 对白还在进行时什么时候弹。要在玩家做选择前解释选项，选「选项出现时弹」。 */
	UPROPERTY(EditAnywhere, Category = "Tutorial", meta = (DisplayName = "时机 / Timing"))
	EVTGTutorialDialogueTiming Timing = EVTGTutorialDialogueTiming::FollowRow;
	virtual void ExecuteEvent_Implementation(APawn* Pawn, APlayerController* Controller, UNarrativeComponent* NarrativeComponent) override;
	virtual FString GetGraphDisplayText_Implementation() override;
};
