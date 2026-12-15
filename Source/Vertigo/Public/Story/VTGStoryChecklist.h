#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "NarrativeEvent.h"
#include "VTGStoryChecklist.generated.h"

class UDialogue;
class UNarrativeComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FVTGStoryChecklistConcluded, FName, ChecklistId);

/**
 * "Do these N things in any order, then the wrap-up plays" - as one actor dropped in the level.
 *
 * Each thing ticks its item (the VTG Check Story Item dialogue event, or the Check Story Item node).
 * When the last one is ticked the conclusion starts at the END of whatever the player is in right now,
 * after a short beat - never on a timer and never over another conversation.
 *
 * Ticks and "already concluded" live in the save coordinator's persistent ints, so they survive a load
 * and a trip to another map. See Docs/StoryChecklist.zh-CN.md.
 */
UCLASS(meta = (DisplayName = "VTG Story Checklist"))
class VERTIGO_API AVTGStoryChecklist : public AActor
{
	GENERATED_BODY()

public:
	AVTGStoryChecklist();

	/** 这张清单的名字，全游戏唯一。用来记"结论播过了"。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story Checklist", meta = (DisplayName = "清单名 / Checklist Id"))
	FName ChecklistId;

	/** 要做完的事。名字全游戏唯一，和对白事件 / Check Story Item 节点里填的一致。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story Checklist", meta = (DisplayName = "要做完的事 / Items"))
	TArray<FName> Items;

	/** 全部做完后播的对白。留空 = 不播对白，只发 On Concluded 和下面的关卡事件。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Conclusion", meta = (DisplayName = "结论对白 / Conclusion Dialogue"))
	TSubclassOf<UDialogue> ConclusionDialogue;

	/** 从对白的哪个节点开始。留空 = 从头。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Conclusion", meta = (DisplayName = "起始节点 / Start From ID"))
	FName StartFromID;

	/** 对白优先级，数字小的会顶掉数字大的。-1 = 用对白资产自己的。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Conclusion", meta = (DisplayName = "优先级 / Priority"))
	int32 Priority = 0;

	/** 上一段对白结束后，隔多久接结论（秒）。画面必须连续空闲这么久才会播。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Conclusion", meta = (DisplayName = "停顿 / Pause Before Conclusion", ClampMin = "0.3", UIMin = "0.3", UIMax = "3.0"))
	float PauseBeforeConclusion = 0.6f;

	/** 可选：结论开始前，在本关 BPLM 上调用的事件名（不带参数的自定义事件）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Conclusion", meta = (DisplayName = "关卡事件 / Level Manager Event"))
	FName LevelManagerEvent;

	/** 结论开始的那一刻（对白开播之前）。 */
	UPROPERTY(BlueprintAssignable, Category = "Story Checklist")
	FVTGStoryChecklistConcluded OnConcluded;

	UFUNCTION(BlueprintPure, Category = "Story Checklist")
	bool AreAllItemsChecked() const;

	UFUNCTION(BlueprintPure, Category = "Story Checklist")
	bool HasConcluded() const;

	/** Re-read the ticks; start waiting for a free moment if the list is complete. Safe to call any time. */
	void Evaluate();

	/** Nothing else owns the screen: not paused, no dialogue, no info page. */
	bool IsSceneFree() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	void Poll();
	void Conclude();

	FTimerHandle PollTimer;
	float FreeSeconds = 0.f;
};

/** Blueprint nodes. Items are global by name, so any Blueprint can tick or read one without a reference. */
UCLASS()
class VERTIGO_API UVTGStoryChecklistStatics : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** 把一件事标成做完。重复调用没影响。清单凑齐后会自己等对白结束再播结论。 */
	UFUNCTION(BlueprintCallable, Category = "Story Checklist", meta = (WorldContext = "WorldContextObject"))
	static void CheckStoryItem(const UObject* WorldContextObject, FName ItemId);

	UFUNCTION(BlueprintPure, Category = "Story Checklist", meta = (WorldContext = "WorldContextObject"))
	static bool IsStoryItemChecked(const UObject* WorldContextObject, FName ItemId);

	/** 这张清单的结论是不是已经开始播过了（读档、换图后仍然有效）。 */
	UFUNCTION(BlueprintPure, Category = "Story Checklist", meta = (WorldContext = "WorldContextObject"))
	static bool HasStoryChecklistConcluded(const UObject* WorldContextObject, FName ChecklistId);

	static FName ItemKey(FName ItemId);
	static FName ConcludedKey(FName ChecklistId);
};

/** The dialogue-node way to tick an item: add this to the node's Events. */
UCLASS(meta = (DisplayName = "VTG Check Story Item"))
class VERTIGO_API UVTGCheckStoryItemEvent : public UNarrativeEvent
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Story Checklist")
	FName ItemId;

	virtual void ExecuteEvent_Implementation(APawn* Pawn, APlayerController* Controller, UNarrativeComponent* NarrativeComponent) override;
	virtual FString GetGraphDisplayText_Implementation() override;
};
