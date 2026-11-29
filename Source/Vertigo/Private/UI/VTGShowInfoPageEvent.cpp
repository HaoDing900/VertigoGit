#include "UI/VTGShowInfoPageEvent.h"
#include "UI/VTGInfoInGamePage.h"
#include "NarrativeComponent.h"
#include "Dialogue.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"
#include "TimerManager.h"

void UVTGShowInfoPageEvent::ExecuteEvent_Implementation(APawn* Pawn,APlayerController* PC,UNarrativeComponent* Component)
{
 if(PendingComponent.IsValid())PendingComponent->OnDialogueFinished.RemoveDynamic(this,&ThisClass::DialogueFinished);
 Player=PC?PC:Pawn?Cast<APlayerController>(Pawn->GetController()):nullptr;
 PendingComponent=Component;ExpectedDialogue=Component?Component->GetCurrentDialogue():nullptr;
 if(ExpectedDialogue.IsValid())Component->OnDialogueFinished.AddUniqueDynamic(this,&ThisClass::DialogueFinished);
 else QueuePage();
}
void UVTGShowInfoPageEvent::DialogueFinished(UDialogue* Dialogue,bool bStartingNewDialogue)
{
 if(Dialogue!=ExpectedDialogue.Get())return;
 if(PendingComponent.IsValid())PendingComponent->OnDialogueFinished.RemoveDynamic(this,&ThisClass::DialogueFinished);
 PendingComponent.Reset();ExpectedDialogue.Reset();
 if(!bStartingNewDialogue)QueuePage();
}
void UVTGShowInfoPageEvent::QueuePage()
{
 auto* PC=Player.Get();if(!PC || !PC->GetWorld())return;
 const FName ID=PageId;
 PC->GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(PC,[PC,ID](){UVTGInfoInGamePage::ShowInfoPage(PC,ID,500);}));
}
FString UVTGShowInfoPageEvent::GetGraphDisplayText_Implementation()
{return FString::Printf(TEXT("Show info page after dialogue: %s"),*PageId.ToString());}
