#pragma once
#include "CoreMinimal.h"
#include "NarrativeEvent.h"
#include "VTGEnsureQuestStateEvent.generated.h"
class UQuest;

/** Start a missing quest or advance its existing instance, without restarting its saved history. */
UCLASS(DisplayName="VTG Ensure Quest State")
class VERTIGO_API UVTGEnsureQuestStateEvent : public UNarrativeEvent
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, Category="Quest") TSubclassOf<UQuest> Quest;
    UPROPERTY(EditAnywhere, Category="Quest", meta=(GetOptions="GetQuestStateOptions",ToolTip="目标 State 的实际 ID。下拉项来自所选 Quest；不是 Branch 编号或数组下标。纯数字 2 也会解析为 QuestState_2。")) FName StateID;
    UPROPERTY(EditAnywhere, Category="Quest", meta=(ToolTip="开启后明确进入并重新显示指定 State，即使曾到过该状态；已结束的 Quest 会从该状态重启。关闭时保留旧的后续/完成进度，适合可重复提醒。")) bool bForceRequestedState=true;
    UFUNCTION() TArray<FString> GetQuestStateOptions() const;
    virtual void ExecuteEvent_Implementation(APawn* Pawn,APlayerController* Controller,UNarrativeComponent* Component) override;
    virtual FString GetGraphDisplayText_Implementation() override;
};
