#include "Story/VTGStoryChecklist.h"
#include "Save/VTGSaveCoordinator.h"
#include "UI/VTGInfoInGamePage.h"
#include "VTGLevelManagerBase.h"
#include "NarrativeComponent.h"
#include "Dialogue.h"
#include "Components/SceneComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#include "TimerManager.h"
#include "UObject/UObjectIterator.h"

namespace VTGStoryChecklist
{
const float PollInterval = 0.1f;

UVTGSaveCoordinator* Save(const UObject* WorldContextObject)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UVTGSaveCoordinator>() : nullptr;
}

/** The player's Narrative component, wherever this project hangs it. */
UNarrativeComponent* Narrative(const UWorld* World)
{
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC) return nullptr;
	for (AActor* Owner : {static_cast<AActor*>(PC), static_cast<AActor*>(PC->GetPawn()), static_cast<AActor*>(PC->PlayerState)})
		if (Owner)
			if (auto* Found = Owner->FindComponentByClass<UNarrativeComponent>()) return Found;
	return nullptr;
}

void Print(UWorld* World)
{
	auto* Coordinator = Save(World);
	if (!World || !Coordinator) return;
	int32 Count = 0;
	for (TActorIterator<AVTGStoryChecklist> It(World); It; ++It, ++Count)
	{
		UE_LOG(LogTemp, Display, TEXT("[VTGStoryChecklist] %s  concluded=%d  scene free=%d"), *It->ChecklistId.ToString(),
			It->HasConcluded(), It->IsSceneFree());
		for (const FName Item : It->Items)
			UE_LOG(LogTemp, Display, TEXT("[VTGStoryChecklist]   [%s] %s"),
				Coordinator->GetPersistentInt(UVTGStoryChecklistStatics::ItemKey(Item)) ? TEXT("x") : TEXT(" "), *Item.ToString());
	}
	if (!Count) UE_LOG(LogTemp, Display, TEXT("[VTGStoryChecklist] this level has no VTG Story Checklist actor."));
}

static FAutoConsoleCommandWithWorldAndArgs Command(
	TEXT("VTG.StoryChecklist"),
	TEXT("No argument: print every checklist in the level. \"check <Item>\": tick an item. "
		 "\"reset <ChecklistId>\": untick its items and let its conclusion play again."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		auto* Coordinator = Save(World);
		if (Coordinator && Args.Num() == 2 && Args[0] == TEXT("check"))
			UVTGStoryChecklistStatics::CheckStoryItem(World, FName(*Args[1]));
		else if (Coordinator && Args.Num() == 2 && Args[0] == TEXT("reset"))
			for (TActorIterator<AVTGStoryChecklist> It(World); It; ++It)
				if (It->ChecklistId == FName(*Args[1]))
				{
					Coordinator->SetPersistentInt(UVTGStoryChecklistStatics::ConcludedKey(It->ChecklistId), 0);
					for (const FName Item : It->Items) Coordinator->SetPersistentInt(UVTGStoryChecklistStatics::ItemKey(Item), 0);
				}
		Print(World);
	}));
} // namespace VTGStoryChecklist

// ---------------------------------------------------------------------------------------------------

FName UVTGStoryChecklistStatics::ItemKey(FName ItemId)
{
	return FName(*FString::Printf(TEXT("StoryItem.%s"), *ItemId.ToString()));
}

FName UVTGStoryChecklistStatics::ConcludedKey(FName ChecklistId)
{
	return FName(*FString::Printf(TEXT("StoryChecklist.%s"), *ChecklistId.ToString()));
}

void UVTGStoryChecklistStatics::CheckStoryItem(const UObject* WorldContextObject, FName ItemId)
{
	auto* Coordinator = VTGStoryChecklist::Save(WorldContextObject);
	if (!Coordinator || ItemId.IsNone())
	{
		UE_LOG(LogTemp, Warning, TEXT("[VTGStoryChecklist] Check Story Item ignored (item \"%s\")."), *ItemId.ToString());
		return;
	}
	Coordinator->SetPersistentInt(ItemKey(ItemId), 1);

	// A typo here is silent otherwise: the tick is stored, and no list ever completes.
	bool bListed = false;
	UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull);
	for (TActorIterator<AVTGStoryChecklist> It(World); It; ++It)
	{
		bListed |= It->Items.Contains(ItemId);
		It->Evaluate();
	}
	if (!bListed)
		UE_LOG(LogTemp, Warning, TEXT("[VTGStoryChecklist] \"%s\" was ticked, but no VTG Story Checklist in this level lists it."),
			*ItemId.ToString());
}

bool UVTGStoryChecklistStatics::IsStoryItemChecked(const UObject* WorldContextObject, FName ItemId)
{
	const auto* Coordinator = VTGStoryChecklist::Save(WorldContextObject);
	return Coordinator && Coordinator->GetPersistentInt(ItemKey(ItemId)) != 0;
}

bool UVTGStoryChecklistStatics::HasStoryChecklistConcluded(const UObject* WorldContextObject, FName ChecklistId)
{
	const auto* Coordinator = VTGStoryChecklist::Save(WorldContextObject);
	return Coordinator && Coordinator->GetPersistentInt(ConcludedKey(ChecklistId)) != 0;
}

// ---------------------------------------------------------------------------------------------------

void UVTGCheckStoryItemEvent::ExecuteEvent_Implementation(APawn* Pawn, APlayerController* Controller, UNarrativeComponent* NarrativeComponent)
{
	const UObject* Context = Pawn ? static_cast<UObject*>(Pawn) : Controller ? static_cast<UObject*>(Controller) : NarrativeComponent;
	UVTGStoryChecklistStatics::CheckStoryItem(Context, ItemId);
}

FString UVTGCheckStoryItemEvent::GetGraphDisplayText_Implementation()
{
	return FString::Printf(TEXT("Check story item: %s"), *ItemId.ToString());
}

// ---------------------------------------------------------------------------------------------------

AVTGStoryChecklist::AVTGStoryChecklist()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

bool AVTGStoryChecklist::AreAllItemsChecked() const
{
	if (Items.IsEmpty()) return false;
	for (const FName Item : Items)
		if (!UVTGStoryChecklistStatics::IsStoryItemChecked(this, Item)) return false;
	return true;
}

bool AVTGStoryChecklist::HasConcluded() const
{
	return UVTGStoryChecklistStatics::HasStoryChecklistConcluded(this, ChecklistId);
}

void AVTGStoryChecklist::BeginPlay()
{
	Super::BeginPlay();
	if (ChecklistId.IsNone() || Items.IsEmpty())
		UE_LOG(LogTemp, Error, TEXT("[VTGStoryChecklist] %s needs a Checklist Id and at least one item."), *GetName());
	// A save taken between the last tick and the conclusion comes back here with the list complete.
	Evaluate();
}

void AVTGStoryChecklist::EndPlay(const EEndPlayReason::Type Reason)
{
	GetWorldTimerManager().ClearTimer(PollTimer);
	Super::EndPlay(Reason);
}

void AVTGStoryChecklist::Evaluate()
{
	if (!HasActorBegunPlay() || ChecklistId.IsNone() || GetWorldTimerManager().IsTimerActive(PollTimer)) return;
	if (HasConcluded() || !AreAllItemsChecked()) return;
	FreeSeconds = 0.f;
	GetWorldTimerManager().SetTimer(PollTimer, this, &AVTGStoryChecklist::Poll, VTGStoryChecklist::PollInterval, true);
}

bool AVTGStoryChecklist::IsSceneFree() const
{
	const UWorld* World = GetWorld();
	if (!World || World->IsPaused()) return false;
	const APlayerController* PC = World->GetFirstPlayerController();
	// Sa_LockInput (story notes, cutscenes, mail) disables the pawn's input; nothing starts over those.
	if (!PC || !PC->GetPawn() || !PC->GetPawn()->InputEnabled()) return false;
	if (auto* Narrative = VTGStoryChecklist::Narrative(World); !Narrative || Narrative->GetCurrentDialogue()) return false;
	for (TObjectIterator<UVTGInfoInGamePage> It; It; ++It)
		if (It->GetWorld() == World && It->IsInViewport()) return false;
	return true;
}

void AVTGStoryChecklist::Poll()
{
	// The beat has to be uninterrupted: a dialogue that chains straight into another one restarts it.
	FreeSeconds = IsSceneFree() ? FreeSeconds + VTGStoryChecklist::PollInterval : 0.f;
	if (FreeSeconds + KINDA_SMALL_NUMBER < FMath::Max(PauseBeforeConclusion, 0.3f)) return;
	GetWorldTimerManager().ClearTimer(PollTimer);
	Conclude();
}

void AVTGStoryChecklist::Conclude()
{
	auto* Coordinator = VTGStoryChecklist::Save(this);
	if (!Coordinator) return;
	// Mark first: anything the conclusion triggers must already see "concluded".
	Coordinator->SetPersistentInt(UVTGStoryChecklistStatics::ConcludedKey(ChecklistId), 1);
	OnConcluded.Broadcast(ChecklistId);

	if (!LevelManagerEvent.IsNone())
	{
		bool bCalled = false;
		for (TActorIterator<AVTGLevelManagerBase> It(GetWorld()); It && !bCalled; ++It)
			if (UFunction* Event = It->FindFunction(LevelManagerEvent); Event && Event->NumParms == 0)
			{
				It->ProcessEvent(Event, nullptr);
				bCalled = true;
			}
		if (!bCalled)
			UE_LOG(LogTemp, Error, TEXT("[VTGStoryChecklist] %s: no level manager has a parameterless event \"%s\"."),
				*ChecklistId.ToString(), *LevelManagerEvent.ToString());
	}

	if (!ConclusionDialogue) return;
	FDialoguePlayParams Params;
	Params.StartFromID = StartFromID;
	Params.Priority = Priority;
	auto* Narrative = VTGStoryChecklist::Narrative(GetWorld());
	if (!Narrative || !Narrative->BeginDialogue(ConclusionDialogue, Params))
	{
		// Something else took the scene in the same frame. Not concluded after all - wait for the next gap.
		UE_LOG(LogTemp, Warning, TEXT("[VTGStoryChecklist] %s: conclusion dialogue did not start, will try again."),
			*ChecklistId.ToString());
		Coordinator->SetPersistentInt(UVTGStoryChecklistStatics::ConcludedKey(ChecklistId), 0);
		Evaluate();
	}
}
