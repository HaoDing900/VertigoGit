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

class UImage;
class UInputAction;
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
	/** AuxPump 第一次漏电（不管 Leashed / Raw） */
	FirstLeakage UMETA(DisplayName = "第一次漏电 / First Leakage"),
	/** 第一次漏电，且当时是 Leashed */
	FirstLeakageLeashed UMETA(DisplayName = "第一次漏电·Leashed"),
	/** 第一次漏电，且当时是 Raw */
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
		EditCondition = "Style == EVTGTutorialStyle::Hint", EditConditionHides))
	FText HintText;

	/** 提示前面画的按键：读玩家当前的绑定，换手柄自动变图标。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Hint", meta = (AllowedClasses = "/Script/EnhancedInput.InputAction",
		DisplayName = "按键动作 / Hint Action", EditCondition = "Style == EVTGTutorialStyle::Hint", EditConditionHides))
	TSoftObjectPtr<UInputAction> HintAction;

	/** 没有 Input Action 时显示的固定按键。都空着就不画按键。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Hint", meta = (DisplayName = "固定按键 / Key Override",
		EditCondition = "Style == EVTGTutorialStyle::Hint", EditConditionHides))
	FKey HintKeyOverride;

	/** 小提示左边的小图（可空）。高度见下一格，宽度按图片比例。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Hint", meta = (DisplayName = "小图 / Hint Picture",
		EditCondition = "Style == EVTGTutorialStyle::Hint", EditConditionHides))
	TSoftObjectPtr<UTexture2D> HintPicture;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Hint", meta = (ClampMin = "32", ClampMax = "300", DisplayName = "小图高度 / Hint Picture Height",
		EditCondition = "Style == EVTGTutorialStyle::Hint", EditConditionHides))
	float HintPictureHeight = 120.f;

	/** 最多显示几秒（游戏暂停时不算）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Hint", meta = (ClampMin = "1", ForceUnits = "s", DisplayName = "显示秒数 / Seconds",
		EditCondition = "Style == EVTGTutorialStyle::Hint", EditConditionHides))
	float HintSeconds = 8.f;

	/** 勾上：玩家按了 Hint Action 就提前消失（「做到了就消失」）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Hint", meta = (DisplayName = "按了就消失 / Hide When Pressed",
		EditCondition = "Style == EVTGTutorialStyle::Hint", EditConditionHides))
	bool bHideWhenActionPressed = true;

	/** DT_InfoPages 的行名。卡片的标题、正文、按键行都在那里写。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Card", meta = (DisplayName = "卡片页 / Card Page",
		EditCondition = "Style == EVTGTutorialStyle::Card", EditConditionHides))
	FName CardPage;

	/** 关卡里的 Tutorial Director 打开后，它自己等这个时刻。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial", meta = (DisplayName = "自动触发 / Auto Trigger"))
	EVTGTutorialTrigger AutoTrigger = EVTGTutorialTrigger::None;

	/** 接在哪一条后面（DT_Tutorials 的行名）。那一条关掉以后才开始算下面的延迟。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial", meta = (DisplayName = "接在后面 / After",
		EditCondition = "AutoTrigger == EVTGTutorialTrigger::AfterTutorial", EditConditionHides))
	FName After;

	/**
	 * 触发以后等几秒再弹（游戏暂停时不算）。只管自动触发；蓝图或对话直接调 Show Tutorial 不等。
	 * 等完了还要屏幕空着（没对话、没过场、没别的卡片）才真的出来。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial", meta = (ClampMin = "0", ForceUnits = "s", DisplayName = "延迟 / Delay"))
	float Delay = 0.f;

	/** 以后的 Combat Manual 菜单：看过的、勾了这个的会列出来。 */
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

	/** Take the hint down now if it is this one (or any hint, with None). Also drops it from the queue. */
	UFUNCTION(BlueprintCallable, Category = "Tutorial", meta = (WorldContext = "WorldContextObject"))
	static void HideTutorialHint(const UObject* WorldContextObject, FName TutorialId);

	UFUNCTION(BlueprintPure, Category = "Tutorial", meta = (WorldContext = "WorldContextObject"))
	static bool HasSeenTutorial(const UObject* WorldContextObject, FName TutorialId);

	/** Seen tutorials marked In Manual, in table order: what a Combat Manual page lists. */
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

	bool Request(FName TutorialId, bool bEvenIfSeen);
	void HideHint(FName TutorialId);
	bool IsAllowed(FName TutorialId) const;
	/** Nothing else on screen: not paused, no info page, no dialogue, no cutscene. */
	bool IsScreenFree() const;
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

	UPROPERTY(VisibleInstanceOnly, Transient, Category = "Tutorial", meta = (DisplayName = "已打开 / Open"))
	bool bOpen = false;

	TArray<FName> Pending;
	/** Triggered, still counting down its Delay (game seconds). */
	TMap<FName, float> Waiting;
	FName ShownCardId;
	TWeakObjectPtr<UVTGInfoInGamePage> ShownCard;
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

/** Dialogue node event: show a tutorial. It waits for the dialogue to finish by itself. */
UCLASS(DisplayName = "VTG Show Tutorial")
class VERTIGO_API UVTGShowTutorialEvent : public UNarrativeEvent
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Tutorial") FName TutorialId;
	UPROPERTY(EditAnywhere, Category = "Tutorial") bool bEvenIfSeen = false;
	virtual void ExecuteEvent_Implementation(APawn* Pawn, APlayerController* Controller, UNarrativeComponent* NarrativeComponent) override;
	virtual FString GetGraphDisplayText_Implementation() override;
};
