#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Engine/DeveloperSettings.h"
#include "Dialogue.h"
#include "NarrativeEvent.h"
#include "InputCoreTypes.h"
#include "Styling/SlateBrush.h"
#include "VTGFreemoveDialogue.generated.h"

class UNarrativeComponent;
class UDialogueNode_NPC;

/** Project Settings > Game > VTG Freemove Dialogue. Every number of the system lives here and nowhere else. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "VTG Freemove Dialogue"))
class VERTIGO_API UVTGFreemoveSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** 一段 freemove 结束后，至少隔这么久才开下一段（秒）。续播不受这个限制。 */
	UPROPERTY(Config, EditAnywhere, Category = "Pacing", meta = (DisplayName = "两段之间的间隔 / Gap Between Conversations", ClampMin = "0"))
	float GapSeconds = 7.f;

	/** 正在播的时候最多留几段排队。超出时丢掉旧的、留新的。 */
	UPROPERTY(Config, EditAnywhere, Category = "Pacing", meta = (DisplayName = "最多排队几段 / Max Queued", ClampMin = "0"))
	int32 MaxQueued = 1;

	/** 排队的那段，画面空闲这么久后开播（秒）。 */
	UPROPERTY(Config, EditAnywhere, Category = "Pacing", meta = (DisplayName = "排队开播前的停顿 / Queue Delay", ClampMin = "0.3"))
	float QueueDelay = 0.5f;

	/** 排队/等续播时，玩家离开触发位置（续播的是被打断的位置）超过这么远就作废（厘米）。0 = 不作废。 */
	UPROPERTY(Config, EditAnywhere, Category = "Place", meta = (DisplayName = "走远作废的距离 / Drop Beyond Distance", ClampMin = "0"))
	float DropDistance = 2000.f;

	/** 被打断后，画面空闲这么久再接着说（秒）。 */
	UPROPERTY(Config, EditAnywhere, Category = "Resume", meta = (DisplayName = "续播前的停顿 / Resume Delay", ClampMin = "0.3"))
	float ResumeDelay = 1.f;

	/** 被打断后这么久还没能续上就作废（秒）。0 = 一直等。 */
	UPROPERTY(Config, EditAnywhere, Category = "Resume", meta = (DisplayName = "续播最多等多久 / Give Up After", ClampMin = "0"))
	float GiveUpSeconds = 90.f;

	/** 同一段最多续播几次。 */
	UPROPERTY(Config, EditAnywhere, Category = "Resume", meta = (DisplayName = "最多续播几次 / Max Resumes", ClampMin = "0"))
	int32 MaxResumes = 4;

	/** 可选："刚说到哪了"这类过渡句所在的对白。从中间被打断、续播之前先说一句。留空 = 直接续。 */
	UPROPERTY(Config, EditAnywhere, Category = "Resume", meta = (DisplayName = "过渡句对白 / Bridge Dialogue"))
	TSoftClassPtr<UDialogue> BridgeDialogue;

	/** 过渡句的起始节点，每次随机挑一个。每个节点后面不要再接别的句子。 */
	UPROPERTY(Config, EditAnywhere, Category = "Resume", meta = (DisplayName = "过渡句节点 / Bridge Start IDs"))
	TArray<FName> BridgeStartIDs;

	/**
	 * Freemove 对白一律用这个样式播（BP_Player_Sa 的 DialogueStyle）。开播时切过去，结束或被打断时切回开播前的样式，
	 * 所以后面的 Story 对白不会沾上 Action 的样子。留空 = 不管样式。
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Style", meta = (DisplayName = "Freemove 对白样式 / Dialogue Style"))
	FName DialogueStyle = TEXT("Action");

	/**
	 * 每段对白开播时自动设样式：勾了 Free Movement 的用上面的 freemove 样式，没勾的用下面的普通样式。
	 * 对白节点里手动设的样式（比如 Cine）在这之后才跑，所以仍然有效。关掉 = 回到全靠手连。
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Style", meta = (DisplayName = "开播时自动设样式 / Auto Style"))
	bool bAutoStyle = true;

	/** 没勾 Free Movement 的对白用这个样式。 */
	UPROPERTY(Config, EditAnywhere, Category = "Style", meta = (DisplayName = "普通对白样式 / Still Dialogue Style", EditCondition = "bAutoStyle"))
	FName StillDialogueStyle = TEXT("Story");

	/** 勾上：战斗中开播的对白不自动设样式（保持战斗切过去的 Action）。默认关 = 战斗中也照规则设。 */
	UPROPERTY(Config, EditAnywhere, Category = "Style", meta = (DisplayName = "战斗中不动样式 / Leave Style Alone In Combat", EditCondition = "bAutoStyle"))
	bool bLeaveStyleAloneInCombat = false;

	/** "按键才继续"用的键（键盘）。只有短版标记上勾了 Require Button 的对白会用到。 */
	UPROPERTY(Config, EditAnywhere, Category = "Continue Prompt", meta = (DisplayName = "继续键（键盘） / Continue Key"))
	FKey ContinueKey = EKeys::R;

	/** "按键才继续"用的键（手柄）。 */
	UPROPERTY(Config, EditAnywhere, Category = "Continue Prompt", meta = (DisplayName = "继续键（手柄） / Continue Gamepad Key"))
	FKey ContinueGamepadKey = EKeys::Gamepad_DPad_Up;

};

/**
 * Walk-and-talk conversations that follow the player instead of the trigger.
 *
 * Started with the Play Freemove Dialogue node instead of Begin Dialogue. Only conversations started
 * that way are looked after; every other dialogue behaves exactly as before.
 *
 *  - Interrupted: picks up again once the scene is quiet (per-node switch, on by default). On its first
 *    line it simply starts over, on its last line it lets it go, in between it resumes from the line it
 *    was cut off on - after a bridge line, if one is set up.
 *  - A conversation triggered while another plays waits its turn; conversations keep a gap between them.
 *  - Anything waiting is dropped once the player has left the place it belongs to.
 *  - A cutscene ends it for good: the conversation is stopped and nothing waiting survives.
 *  - Every conversation plays in the freemove style and hands the previous style back when it ends.
 *  - A node carrying VTG Freemove: Short Version Ends Here stops there; the rest plays only if the player
 *    stays around - or, with Require Button ticked, presses the continue key while the prompt is up.
 *
 * Holds nothing between maps and nothing in the save. See Docs/FreemoveDialogue.zh-CN.md.
 */
UCLASS()
class VERTIGO_API UVTGFreemoveDialogueSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/**
	 * 播一段边走边听的对白。
	 * @param Dialogue          对白资产
	 * @param StartFromID       起始节点。留空 = 从头
	 * @param bResumeIfInterrupted  被打断后接着说（默认开）。"这个点过了就不该再播"的对白把它关掉。
	 * @param Priority          Narrative 优先级，freemove 一直用 10
	 * @return 已经开播或已经排上队。同一段已在播/在排队时返回 false。
	 */
	UFUNCTION(BlueprintCallable, Category = "Freemove Dialogue",
		meta = (WorldContext = "WorldContextObject", AdvancedDisplay = "Priority", DisplayName = "Play Freemove Dialogue"))
	static bool PlayFreemoveDialogue(const UObject* WorldContextObject, TSubclassOf<UDialogue> Dialogue, FName StartFromID,
		bool bResumeIfInterrupted = true, int32 Priority = 10);

	/** 丢掉所有在排队/等着续播的 freemove 对白（正在播的不动）。换阶段、进过场前可以调。 */
	UFUNCTION(BlueprintCallable, Category = "Freemove Dialogue", meta = (WorldContext = "WorldContextObject"))
	static void ClearPendingFreemoveDialogues(const UObject* WorldContextObject);

	/** 有没有 freemove 对白正在播、排队或等着续播。 */
	UFUNCTION(BlueprintPure, Category = "Freemove Dialogue", meta = (WorldContext = "WorldContextObject"))
	static bool IsFreemoveDialoguePending(const UObject* WorldContextObject);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UVTGFreemoveDialogueSubsystem, STATGROUP_Tickables); }

	void PrintState() const;

	/** From UVTGFreemovePauseEvent, inside the node's end events: stop here, keep the rest for a player who stays. */
	void PauseHere(UNarrativeComponent* Narrative, float StaySeconds, float StayRadius, bool bRequireButton, float PromptSeconds);

private:
	enum class EKind : uint8 { Fresh, Resume, Continue };

	struct FEntry
	{
		TSubclassOf<UDialogue> Dialogue;
		FName OriginalStart;      // what the trigger asked for: identity, and the dedupe key
		FName StartFromID;        // where to start next
		FVector Anchor = FVector::ZeroVector; // the place it belongs to
		EKind Kind = EKind::Fresh;
		int32 Priority = 10;
		int32 Resumes = 0;
		int32 LinesStarted = 0;
		double Since = 0.0;       // when it was interrupted / paused
		float StaySeconds = 0.f;  // Continue: how long the player has to stay...
		float StayRadius = 0.f;   // ...and how close
		bool bResumeIfInterrupted = true;
		bool bWantsBridge = false;
		bool bNeedsButton = false; // Continue: wait for the continue key instead of for the player to stay
		float PromptSeconds = 0.f; // ...and give up after this long
	};

	bool Enqueue(const FEntry& Entry);
	void EnsurePolling();
	void Poll();
	void DropStale();
	bool Start(FEntry& Entry);
	bool StartBridge(FEntry& Entry);
	bool IsSceneFree() const;
	bool GapPassed() const;
	bool IsCutscenePlaying() const;
	void TakeStyle();
	void GiveStyleBack();
	void HandleAboutToBegin(UNarrativeComponent* Narrative, TSubclassOf<UDialogue> Dialogue);
	void Bind(UNarrativeComponent* Narrative);
	void ShowPrompt(bool bGamepad);
	void HidePrompt();

	UFUNCTION()
	void HandleLineStarted(UDialogue* Dialogue, UDialogueNode_NPC* Node, const FDialogueLine& Line, const FSpeakerInfo& Speaker);
	UFUNCTION()
	void HandleLineFinished(UDialogue* Dialogue, UDialogueNode_NPC* Node, const FDialogueLine& Line, const FSpeakerInfo& Speaker);
	UFUNCTION()
	void HandleDialogueFinished(UDialogue* Dialogue, bool bStartingNewDialogue);

	TArray<FEntry> Queue;
	TOptional<FEntry> Active;
	TWeakObjectPtr<UDialogue> ActiveInstance;
	TWeakObjectPtr<UDialogueNode_NPC> LastNode;
	TWeakObjectPtr<UNarrativeComponent> Bound;
	FTimerHandle PollTimer;
	double LastEndTime = -1000.0;
	float FreeSeconds = 0.f;
	bool bLastLineFinished = false;
	bool bOnLastLine = false;
	bool bActiveIsBridge = false;
	bool bSkipDelayOnce = false;
	// Set only while a cutscene is ending the active conversation: it is not to come back.
	bool bDropping = false;
	// The pawn's dialogue style before a freemove conversation took it; None while nothing is taken.
	FName StyleBefore;
	// Set only around this system's own Begin Dialogue calls: those are freemove whatever the asset says.
	bool bStartingOurs = false;
	// Set only for the duration of PauseHere's ExitDialogue call.
	bool bPausing = false;
	FName PauseNextID;
	float PauseStaySeconds = 0.f;
	float PauseStayRadius = 0.f;
	float PausePromptSeconds = 0.f;
	bool bPauseNeedsButton = false;

	// The continue prompt: one at a time, only for the head of the queue.
	UPROPERTY(Transient) FSlateBrush PromptBrush;
	TSharedPtr<class SWidget> Prompt;
	TWeakObjectPtr<class UGameViewportClient> PromptViewport;
	bool bPromptHasIcon = false;
	bool bPromptGamepad = false;
};

/**
 * Put this on the last line of a freemove conversation's short version. The conversation stops after
 * that line; the rest plays only if the player stays near for a moment, and is dropped if they walk on.
 * Does nothing in a dialogue that was not started with Play Freemove Dialogue.
 */
UCLASS(meta = (DisplayName = "VTG Freemove: Short Version Ends Here"))
class VERTIGO_API UVTGFreemovePauseEvent : public UNarrativeEvent
{
	GENERATED_BODY()

public:
	UVTGFreemovePauseEvent(const FObjectInitializer& ObjectInitializer);

	/** 玩家要在附近待多久，才接着说后面的（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Freemove", meta = (ClampMin = "0.3"))
	float StaySeconds = 2.f;

	/** "附近"有多近（厘米）。走出这个范围，后面的就不说了。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Freemove", meta = (ClampMin = "50"))
	float StayRadius = 800.f;

	/** 勾上：不看停留，改成出一个按键提示，玩家按了才接着说。默认关。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Freemove")
	bool bRequireButton = false;

	/** 按键提示最多挂多久（秒）。到时间、或玩家走出 Stay Radius，提示消失，后面的不说了。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Freemove", meta = (EditCondition = "bRequireButton", ClampMin = "1"))
	float PromptSeconds = 8.f;

	virtual void ExecuteEvent_Implementation(APawn* Pawn, APlayerController* Controller, UNarrativeComponent* NarrativeComponent) override;
	virtual FString GetGraphDisplayText_Implementation() override;
};
