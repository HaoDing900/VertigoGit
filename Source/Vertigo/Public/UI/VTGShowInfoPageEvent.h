#pragma once
#include "CoreMinimal.h"
#include "NarrativeEvent.h"
#include "VTGShowInfoPageEvent.generated.h"
class UDialogue;
class UNarrativeComponent;
class APlayerController;

/** Wait for this dialogue's teardown, then show the page on the next world tick. */
UCLASS(DisplayName="VTG Show Info Page After Dialogue")
class VERTIGO_API UVTGShowInfoPageEvent : public UNarrativeEvent
{
 GENERATED_BODY()
public:
 UPROPERTY(EditAnywhere, Category="Info Page") FName PageId=TEXT("DemoEnd");
 virtual void ExecuteEvent_Implementation(APawn*,APlayerController*,UNarrativeComponent*) override;
 virtual FString GetGraphDisplayText_Implementation() override;
private:
 TWeakObjectPtr<UNarrativeComponent> PendingComponent;
 TWeakObjectPtr<UDialogue> ExpectedDialogue;
 TWeakObjectPtr<APlayerController> Player;
 UFUNCTION() void DialogueFinished(UDialogue* Dialogue,bool bStartingNewDialogue);
 void QueuePage();
};
