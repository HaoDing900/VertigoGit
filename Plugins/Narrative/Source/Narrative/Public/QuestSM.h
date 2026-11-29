// Copyright Narrative Tools 2022. 

#pragma once

#include "CoreMinimal.h"
#include "NarrativeNodeBase.h"
#include "QuestSM.generated.h"

class UQuest;
class UQuestState;
class UQuestBranch;
class UNarrativeDataTask;
class UQuestBlueprint;

/**
* Used for checking the result of our state machine.
*/
UENUM(BlueprintType)
enum class EStateNodeType : uint8
{
	//This is a regular state and upon being reached the quest will be considered still in progress
	Regular,
	// Success, the quest will be completed when this state is reached
	Success,
	// Fail, the quest will be failed when this state is reached 
	Failure
};

//A quest is a series of state machines, branches are taken by completing all the FNarrativeTasks in that branch.
USTRUCT(BlueprintType)
struct NARRATIVE_API FQuestTask
{
GENERATED_BODY()

public:
	FQuestTask(UNarrativeDataTask* InEvent, const FString& InArgument, const int32 InQuantity, const bool bInHidden, const bool bInOptional) : Task(InEvent), Argument(InArgument), Quantity(InQuantity), bHidden(bInHidden), bOptional(bInOptional)
	{
		CurrentProgress = 0;
	};

	FQuestTask()
	{
		Task = nullptr;
		Argument = "";
		Quantity = 1;
		CurrentProgress = 0;
		bHidden = false;
		bOptional = false;
		bRetroactive = false;
	};

	virtual ~FQuestTask(){};

	/**The event the player needs to do to complete this task*/
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Task")
	UNarrativeDataTask* Task;

	/**The reference to be passed into the action*/
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Task")
	FString Argument;

	/**The amount of times we need to complete this action to move on to the next part of the quest*/
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Task", meta = (ClampMin = 1))
	int32 Quantity;

	/**Should this task be hidden from the player (Great for quests with hidden options)*/
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Task")
	bool bHidden;

	/** SINGLE PLAYER ONLY: Should this task be optional?*/
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Task")
	bool bOptional;

	/** SINGLE PLAYER ONLY: Should it count if the player has already done this task in the past?*/
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Task")
	bool bRetroactive;

	/**Description for this task. For example "Kill 10 Goblins", "Obtain an Iron Sword", "Find the briefcase", etc... */
	UPROPERTY(EditAnywhere, Category = "Task", BlueprintReadOnly, meta = (MultiLine = true))
	FText TaskDescription;

	UPROPERTY(BlueprintReadOnly, Category = "Quests")
	int32 CurrentProgress;

};

/**Base class for states and branches in the quests state machine*/
 UCLASS()
 class NARRATIVE_API UQuestNode : public UNarrativeNodeBase
 {

	 GENERATED_BODY()

 public:

	 /**Called when the node activates/deactivates*/
	 virtual void Activate();
	 virtual void Deactivate();

	 virtual void EnsureUniqueID() override;


	/**
	* On a BRANCH: the objective text shown to the player, e.g. "Go to the police station".
	*   If you type anything here it OVERRIDES the Task's auto-generated text (like "Go to Location").
	*   Leave empty to use the Task's auto text instead.
	* On a STATE: a progress-update line shown when you reach this state. This project leaves it empty (unused).
	* NOTE: this is a single shared C++ field on the base node, so States show the same "Branch Description"
	*   label - just ignore it on State nodes.
	*/
	UPROPERTY(EditAnywhere, Category = "Details", BlueprintReadOnly, meta = (MultiLine = true, DisplayAfter="ID", DisplayName="Branch Description"))
	FText Description;

	//Get the quest that this quest node belongs to
	UQuest* GetOwningQuest() const;
	class UNarrativeComponent* GetOwningNarrativeComp() const;

	//The title the node should have on the quest node title
	virtual FText GetNodeTitle() const { return FText::FromString("Node"); };

	//Name of custom event to call when this state/branch is reached/taken
	UPROPERTY(VisibleDefaultsOnly, BlueprintReadWrite, Category = "Details", meta = (AdvancedDisplay=true))
	FName OnEnteredFuncName;

	//The quest object that owns this node. 
	UPROPERTY()
	class UQuest* OwningQuest;
 };

 DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnStateReachedEvent);

UCLASS(BlueprintType, editinlinenew)
class NARRATIVE_API UQuestState : public UQuestNode
{
	GENERATED_BODY()

public:

	UQuestState();

 /** Notification mode presents the tasks leading INTO this state; automatic mode presents outgoing objectives. */
 UFUNCTION(BlueprintPure, Category="Quest State")
 TArray<UQuestBranch*> GetPresentationBranches() const;
 UFUNCTION(BlueprintPure, Category="Quest State")
 EStateNodeType GetPresentationStateType() const;

	/**Called when the node activates/deactivates*/
	virtual void Activate();
	virtual void Deactivate();

	virtual FText GetNodeTitle() const override;

	UPROPERTY(BlueprintReadOnly, Category = "Quest State")
	TArray<UQuestBranch*> Branches;

	/**Determines how the state is interpreted by the quest that has reached it .*/
	UPROPERTY(BlueprintReadOnly, EditDefaultsOnly, Category = "Quest State")
	EStateNodeType StateNodeType;

};

UCLASS(BlueprintType)
class NARRATIVE_API UQuestBranch : public UQuestNode
{

	GENERATED_BODY()

public:

	UQuestBranch();

	/**Called when the node activates/deactivates*/
	virtual void Activate();
	virtual void Deactivate();

	/**Called when one of our quest tasks completes*/
	void OnQuestTaskComplete(class UNarrativeTask* Task);

	/**
	*The tasks that need to be completed to take this branch to its destination 
	* 
	* Plenty of quest tasks come with narrative, Please see the the Narrative/Content/DefaultTasks/ folder 
	* for some examples. You can copy these and create custom ones for your game, like ObtainItem, KillEnemy, etc - whatever you need. 
	*/
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Instanced, Category = "Task")
	TArray<class UNarrativeTask*> QuestTasks;

	/**Should this branch be hidden from the player on the narrative demo UI (Great for quests with hidden options that we want to be part
	of the quest logic, but we don't want the UI to show)*/
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Details")
	bool bHidden;

	/**State where we will go if this branch is taken. Branch will be ignored if this is null*/
	UPROPERTY(BlueprintReadOnly, Category = "Details")
	UQuestState* DestinationState;

	virtual FText GetNodeTitle() const override;

protected:

#if WITH_EDITOR

	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
	virtual void PostEditChangeChainProperty(FPropertyChangedChainEvent& PropertyChangedEvent) override;

#endif

	virtual bool AreTasksComplete() const;

};

