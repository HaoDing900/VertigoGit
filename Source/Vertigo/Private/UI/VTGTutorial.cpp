#include "UI/VTGTutorial.h"
#include "UI/VTGUIFont.h"

#include "Blueprint/WidgetTree.h"
#include "Combat/VTGCombatComponent.h"
#include "Combat/VTGCombatStatics.h"
#include "UI/VTGEnemyIdentityComponent.h"
#include "Combat/VTGCombatPresentation.h"
#include "Combat/VTGPosture.h"
#include "Combat/VTGSpawnEmerge.h"
#include "EngineUtils.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "Components/BillboardComponent.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Engine/Font.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Texture2D.h"
#include "CommonInputBaseTypes.h"
#include "CommonInputSubsystem.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputAction.h"
#include "Kismet/GameplayStatics.h"
#include "NarrativeComponent.h"
#include "Save/VTGSaveCoordinator.h"
#include "UI/VTGInfoInGamePage.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/UObjectIterator.h"
#include "VTGLevelManagerBase.h"

namespace VTGTutorial
{
static TAutoConsoleVariable<int32> CVarEnabled(TEXT("VTG.Tutorials"), 1,
	TEXT("1 = tutorials show (default). 0 = Show Tutorial does nothing; nothing is marked seen."));

/** The save key of one tutorial's "seen" flag. */
FName SeenKey(FName TutorialId) { return FName(*(TEXT("Tutorial.") + TutorialId.ToString())); }

UVTGTutorialSubsystem* Get(const UObject* WorldContextObject)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UVTGTutorialSubsystem>() : nullptr;
}

bool IsInDialogue(AActor* Actor)
{
	auto* Narrative = Actor ? Actor->FindComponentByClass<UNarrativeComponent>() : nullptr;
	return Narrative && Narrative->IsInDialogue();
}

/** The player's Narrative component: on the controller, or else on the pawn. */
UNarrativeComponent* FindNarrative(APlayerController* PC)
{
	if (!PC)
	{
		return nullptr;
	}
	if (auto* OnController = PC->FindComponentByClass<UNarrativeComponent>())
	{
		return OnController;
	}
	return PC->GetPawn() ? PC->GetPawn()->FindComponentByClass<UNarrativeComponent>() : nullptr;
}

FSlateFontInfo Font(int32 Size)
{
	return FSlateFontInfo(VTGUIFont::Get(TEXT("Medium")), Size);
}
/** The Action side line's text: DT_RichText_NarrativeDialogue's Default row (NotoSansSC Regular, black outline 2), two sizes down at 20 so a hint does not shout. */
FSlateFontInfo LineFont()
{
	FSlateFontInfo Info(VTGUIFont::Get(TEXT("Regular")), 20);
	Info.OutlineSettings.OutlineSize = 2;
	Info.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, .8f);
	return Info;
}
constexpr float FadeSeconds = 0.25f;
constexpr const TCHAR* PlateTexture = TEXT("/Game/2DArt/UI/Merc_Line.Merc_Line");
constexpr float PlateLeft = 24.f;
/** About a third of a 1080p screen; longer text goes to a second line. */
constexpr float MaxTextWidth = 560.f;
/** Reading time: a hint stays at least this long per character, so a wrapped hint is not gone mid-sentence. */
constexpr float SecondsPerChar = 0.07f;
constexpr float ReadBase = 2.5f;
/** A size or two above the HUD key column (VTGActionHUD KeyIconHeight), so the key reads first. */
constexpr float KeyIconHeight = 72.f;
}

// ---------------------------------------------------------------------------------------------------------------
// Seen list + static entry points

void UVTGTutorialSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UVTGSaveCoordinator>();
}

UDataTable* UVTGTutorialSubsystem::GetTable()
{
	const auto* Settings = GetDefault<UVTGTutorialSettings>();
	return Settings ? Settings->Tutorials.LoadSynchronous() : nullptr;
}

const FVTGTutorialRow* UVTGTutorialSubsystem::FindRow(FName TutorialId)
{
	UDataTable* Table = GetTable();
	if (!Table || TutorialId.IsNone())
	{
		return nullptr;
	}
	const auto* Row = Table->FindRow<FVTGTutorialRow>(TutorialId, TEXT("VTGTutorial"), /*bWarnIfMissing=*/false);
	if (!Row)
	{
		UE_LOG(LogTemp, Warning, TEXT("[VTGTutorial] %s has no row \"%s\"."), *Table->GetName(), *TutorialId.ToString());
	}
	return Row;
}

bool UVTGTutorialSubsystem::IsSeen(FName TutorialId) const
{
	const auto* Save = GetGameInstance()->GetSubsystem<UVTGSaveCoordinator>();
	return Save && Save->GetPersistentInt(VTGTutorial::SeenKey(TutorialId)) != 0;
}

void UVTGTutorialSubsystem::MarkSeen(FName TutorialId)
{
	if (auto* Save = GetGameInstance()->GetSubsystem<UVTGSaveCoordinator>())
	{
		Save->SetPersistentInt(VTGTutorial::SeenKey(TutorialId), 1);
	}
}

bool UVTGTutorialSubsystem::ShowTutorial(const UObject* WorldContextObject, FName TutorialId, bool bEvenIfSeen)
{
	AVTGTutorialDirector* Director = AVTGTutorialDirector::GetTutorialDirector(WorldContextObject);
	if (!Director || !Director->IsOpen())
	{
		UE_LOG(LogTemp, Warning, TEXT("[VTGTutorial] Show Tutorial %s ignored: %s."), *TutorialId.ToString(),
			Director ? TEXT("the level's Tutorial Director is not open") : TEXT("this level has no Tutorial Director"));
		return false;
	}
	return Director->Request(TutorialId, bEvenIfSeen);
}

bool UVTGTutorialSubsystem::ShowTutorialInDialogue(const UObject* WorldContextObject, FName TutorialId, EVTGTutorialDialogueTiming Timing, bool bEvenIfSeen)
{
	AVTGTutorialDirector* Director = AVTGTutorialDirector::GetTutorialDirector(WorldContextObject);
	if (!Director || !Director->IsOpen())
	{
		UE_LOG(LogTemp, Warning, TEXT("[VTGTutorial] Show Tutorial %s ignored: %s."), *TutorialId.ToString(),
			Director ? TEXT("the level's Tutorial Director is not open") : TEXT("this level has no Tutorial Director"));
		return false;
	}
	return Director->Request(TutorialId, bEvenIfSeen, Timing);
}

void UVTGTutorialSubsystem::HideTutorialHint(const UObject* WorldContextObject, FName TutorialId)
{
	if (AVTGTutorialDirector* Director = AVTGTutorialDirector::GetTutorialDirector(WorldContextObject))
	{
		Director->HideHint(TutorialId);
	}
}

bool UVTGTutorialSubsystem::HasSeenTutorial(const UObject* WorldContextObject, FName TutorialId)
{
	auto* Self = VTGTutorial::Get(WorldContextObject);
	return Self && Self->IsSeen(TutorialId);
}

TArray<FName> UVTGTutorialSubsystem::GetSeenManualTutorials(const UObject* WorldContextObject)
{
	TArray<FName> Out;
	auto* Self = VTGTutorial::Get(WorldContextObject);
	UDataTable* Table = GetTable();
	if (!Self || !Table)
	{
		return Out;
	}
	for (const auto& Pair : Table->GetRowMap())
	{
		const auto* Row = reinterpret_cast<const FVTGTutorialRow*>(Pair.Value);
		if (Row && Row->bInManual && Self->IsSeen(Pair.Key))
		{
			Out.Add(Pair.Key);
		}
	}
	return Out;
}

TArray<FName> UVTGTutorialSubsystem::GetManualTutorials(const UObject* WorldContextObject)
{
	TArray<FName> Out;
	const auto* Self = VTGTutorial::Get(WorldContextObject);
	const bool bAll = GetDefault<UVTGTutorialSettings>()->bListUnseenInManual;
	if (const UDataTable* Table = GetTable())
	{
		for (const auto& Pair : Table->GetRowMap())
		{
			const auto* Row = reinterpret_cast<const FVTGTutorialRow*>(Pair.Value);
			if (Row && Row->bInManual && Row->Style == EVTGTutorialStyle::Card && (bAll || (Self && Self->IsSeen(Pair.Key))))
			{
				Out.Add(Pair.Key);
			}
		}
	}
	return Out;
}

void UVTGTutorialSubsystem::ResetTutorialSeen(const UObject* WorldContextObject, FName TutorialId)
{
	auto* Self = VTGTutorial::Get(WorldContextObject);
	auto* Save = Self ? Self->GetGameInstance()->GetSubsystem<UVTGSaveCoordinator>() : nullptr;
	if (!Save)
	{
		return;
	}
	if (!TutorialId.IsNone())
	{
		Save->SetPersistentInt(VTGTutorial::SeenKey(TutorialId), 0);
		return;
	}
	if (UDataTable* Table = GetTable())
	{
		for (const FName& Name : Table->GetRowNames())
		{
			Save->SetPersistentInt(VTGTutorial::SeenKey(Name), 0);
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Director: the level's switch, and everything that runs while it is open

AVTGTutorialDirector::AVTGTutorialDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	// A queue still drains while a card has the world paused and then unpauses it.
	PrimaryActorTick.bTickEvenWhenPaused = true;
	PrimaryActorTick.TickInterval = 0.1f;
	SetCanBeDamaged(false);
#if WITH_EDITORONLY_DATA
	bIsSpatiallyLoaded = false;
#endif
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
#if WITH_EDITORONLY_DATA
	if (UBillboardComponent* Sprite = CreateEditorOnlyDefaultSubobject<UBillboardComponent>(TEXT("Sprite")))
	{
		Sprite->SetupAttachment(RootComponent);
		Sprite->bIsScreenSizeScaled = true;
		// The note icon: easy to tell apart from the sub-stage starts (player icon) and plain actors.
		static ConstructorHelpers::FObjectFinderOptional<UTexture2D> Icon(TEXT("/Engine/EditorResources/S_Note"));
		if (Icon.Succeeded())
		{
			Sprite->Sprite = Icon.Get();
		}
	}
#endif
}

AVTGTutorialDirector* AVTGTutorialDirector::GetTutorialDirector(const UObject* WorldContextObject)
{
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<AVTGTutorialDirector> It(World); It; ++It)
	{
		if (IsValid(*It))
		{
			return *It;
		}
	}
	return nullptr;
}

void AVTGTutorialDirector::Open()
{
	if (bOpen)
	{
		return;
	}
	bOpen = true;
	bPrologue = false;
	for (TActorIterator<AVTGLevelManagerBase> It(GetWorld()); It; ++It)
	{
		bPrologue |= It->bAlwaysLeashed;
	}
	SetActorTickEnabled(true);
	UE_LOG(LogTemp, Log, TEXT("[VTGTutorial] %s opened."), *GetActorNameOrLabel());
}

void AVTGTutorialDirector::Close()
{
	if (!bOpen)
	{
		return;
	}
	bOpen = false;
	SetActorTickEnabled(false);
	Pending.Reset();
	PendingDuringDialogue.Reset();
	WaitingForReplies.Reset();
	BindNarrative(nullptr);
	Waiting.Reset();
	ShownCardId = NAME_None;
	ShownCard = nullptr;
	BindPlayer(nullptr);
	if (Hint.IsValid())
	{
		Hint->Dismiss();
	}
	UE_LOG(LogTemp, Log, TEXT("[VTGTutorial] %s closed."), *GetActorNameOrLabel());
}

void AVTGTutorialDirector::EndPlay(const EEndPlayReason::Type Reason)
{
	Close();
	if (Hint.IsValid())
	{
		Hint->RemoveFromParent();
	}
	Hint = nullptr;
	Super::EndPlay(Reason);
}

UVTGTutorialSubsystem* AVTGTutorialDirector::GetSeenList() const
{
	return VTGTutorial::Get(this);
}

bool AVTGTutorialDirector::IsAllowed(FName TutorialId) const
{
	return AllowedTutorials.Num() == 0 || AllowedTutorials.Contains(TutorialId);
}

bool AVTGTutorialDirector::Request(FName TutorialId, bool bEvenIfSeen, EVTGTutorialDialogueTiming Timing)
{
	const FVTGTutorialRow* Row = UVTGTutorialSubsystem::FindRow(TutorialId);
	if (!bOpen || VTGTutorial::CVarEnabled.GetValueOnGameThread() == 0 || !Row)
	{
		return false;
	}
	if (!IsAllowed(TutorialId))
	{
		UE_LOG(LogTemp, Warning, TEXT("[VTGTutorial] %s is not in %s's Allowed Tutorials."), *TutorialId.ToString(), *GetActorNameOrLabel());
		return false;
	}
	const UVTGTutorialSubsystem* SeenList = GetSeenList();
	if (!bEvenIfSeen && !Row->bShowEveryTime && SeenList && SeenList->IsSeen(TutorialId))
	{
		return false;
	}
	if (Hint.IsValid() && Hint->GetTutorialId() == TutorialId)
	{
		return true;
	}
	const bool bDialogueAllowed = GetDefault<UVTGTutorialSettings>()->bAllowDuringDialogue;
	if (Timing == EVTGTutorialDialogueTiming::WhenRepliesAppear && bDialogueAllowed && IsPlayerInDialogue())
	{
		// Held until the dialogue hands the player their options; Tick lets it go if the dialogue ends first.
		if (!Pending.Contains(TutorialId))
		{
			WaitingForReplies.AddUnique(TutorialId);
		}
		return true;
	}
	const bool bDuringDialogue = bDialogueAllowed && (Timing == EVTGTutorialDialogueTiming::Now
		|| Timing == EVTGTutorialDialogueTiming::WhenRepliesAppear
		|| (Timing == EVTGTutorialDialogueTiming::FollowRow && Row->bShowDuringDialogue));
	Pending.AddUnique(TutorialId);
	if (bDuringDialogue)
	{
		PendingDuringDialogue.Add(TutorialId);
		// Not from inside the dialogue's own call: the dialogue UI may still be about to take focus for this
		// line or these options, and the card must come after that to take it back. Next frame, not next
		// 0.1s tick, so the player cannot answer in between.
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]() { DrainPending(); }));
		}
	}
	else
	{
		PendingDuringDialogue.Remove(TutorialId);
	}
	return true;
}

bool AVTGTutorialDirector::IsPlayerInDialogue() const
{
	const UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	return PC && (VTGTutorial::IsInDialogue(PC) || VTGTutorial::IsInDialogue(PC->GetPawn()));
}

void AVTGTutorialDirector::BindNarrative(UNarrativeComponent* Narrative)
{
	if (Narrative == BoundNarrative.Get())
	{
		return;
	}
	if (UNarrativeComponent* Old = BoundNarrative.Get())
	{
		Old->OnDialogueRepliesAvailable.RemoveDynamic(this, &ThisClass::HandleRepliesAvailable);
	}
	BoundNarrative = Narrative;
	if (Narrative)
	{
		Narrative->OnDialogueRepliesAvailable.AddUniqueDynamic(this, &ThisClass::HandleRepliesAvailable);
	}
}

void AVTGTutorialDirector::HandleRepliesAvailable(UDialogue* Dialogue, const TArray<UDialogueNode_Player*>& PlayerReplies)
{
	// The options are (about to be) on screen: everything that was waiting for them goes now, over the dialogue.
	const TArray<FName> Ready = MoveTemp(WaitingForReplies);
	WaitingForReplies.Reset();
	for (const FName& Id : Ready)
	{
		Request(Id, /*bEvenIfSeen=*/true, EVTGTutorialDialogueTiming::Now);
	}
}

void AVTGTutorialDirector::HideHint(FName TutorialId)
{
	if (!TutorialId.IsNone())
	{
		Pending.Remove(TutorialId);
		PendingDuringDialogue.Remove(TutorialId);
		WaitingForReplies.Remove(TutorialId);
	}
	if (Hint.IsValid() && Hint->IsShowing() && (TutorialId.IsNone() || Hint->GetTutorialId() == TutorialId))
	{
		Hint->Dismiss();
	}
}

bool AVTGTutorialDirector::IsScreenFreeFor(bool bDuringDialogue) const
{
	UWorld* World = GetWorld();
	if (!World || World->IsPaused())
	{
		return false;
	}
	APlayerController* PC = World->GetFirstPlayerController();
	if (!PC || !PC->GetPawn())
	{
		return false;
	}
	for (TObjectIterator<UVTGInfoInGamePage> It; It; ++It)
	{
		if (It->GetWorld() == World && It->IsInViewport())
		{
			return false;
		}
	}
	if (IsPlayerInDialogue())
	{
		// A dialogue's camera shots are Level Sequences too; a tutorial let through the dialogue is let
		// through those with it.
		return bDuringDialogue && GetDefault<UVTGTutorialSettings>()->bAllowDuringDialogue;
	}
	// A cutscene owns the screen too: a fight that starts inside one teaches when it is over.
	for (TActorIterator<ALevelSequenceActor> It(World); It; ++It)
	{
		const ULevelSequencePlayer* Player = It->GetSequencePlayer();
		if (Player && Player->IsPlaying())
		{
			return false;
		}
	}
	return true;
}

bool AVTGTutorialDirector::IsTriggerWanted(EVTGTutorialTrigger Trigger) const
{
	UDataTable* Table = UVTGTutorialSubsystem::GetTable();
	const UVTGTutorialSubsystem* SeenList = GetSeenList();
	if (!Table || !SeenList)
	{
		return false;
	}
	for (const auto& Pair : Table->GetRowMap())
	{
		const auto* Row = reinterpret_cast<const FVTGTutorialRow*>(Pair.Value);
		if (Row && Row->AutoTrigger == Trigger && IsAllowed(Pair.Key) && !SeenList->IsSeen(Pair.Key) && !IsInFlight(Pair.Key))
		{
			return true;
		}
	}
	return false;
}

void AVTGTutorialDirector::PollAutoTriggers(APawn* Pawn)
{
	UWorld* World = GetWorld();
	if (!Pawn || !World)
	{
		return;
	}
	if (IsTriggerWanted(EVTGTutorialTrigger::FirstCombat))
	{
		const auto* Save = World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UVTGSaveCoordinator>() : nullptr;
		if (Save && Save->IsPlayerInCombat(World))
		{
			FireAuto(EVTGTutorialTrigger::FirstCombat);
		}
	}
	if (IsTriggerWanted(EVTGTutorialTrigger::FirstWeaponPickup))
	{
		// Owned, not held: fists are always owned, so a second entry means she picked something up.
		const auto* Combat = Pawn->FindComponentByClass<UVTGCombatComponent>();
		if (Combat && Combat->GetOwnedWeapons().Num() > 1)
		{
			FireAuto(EVTGTutorialTrigger::FirstWeaponPickup);
		}
	}
	if (IsTriggerWanted(EVTGTutorialTrigger::FirstArmoredEnemy))
	{
		const float Range = GetDefault<UVTGTutorialSettings>()->ArmoredEnemyDistance;
		const FVector Here = Pawn->GetActorLocation();
		for (TObjectIterator<UVTGPostureComponent> It; It; ++It)
		{
			const AActor* Enemy = It->GetOwner();
			if (!Enemy || Enemy->GetWorld() != World || Enemy->IsHidden() || !It->IsArmored()
				|| FVector::DistSquared(Enemy->GetActorLocation(), Here) > FMath::Square(Range))
			{
				continue;
			}
			// A seed still waiting under the floor has not been met yet.
			const auto* Emerge = Enemy->FindComponentByClass<UVTGSpawnEmergeComponent>();
			if (Emerge && (Emerge->IsAsleep() || Emerge->IsEmerging()))
			{
				continue;
			}
			FireAuto(EVTGTutorialTrigger::FirstArmoredEnemy);
			break;
		}
	}
	if (IsTriggerWanted(EVTGTutorialTrigger::FirstEnemyGuard))
	{
		// Any phase but None: an enemy with bar to spare goes from guard to counter at once, between two looks.
		const float Range = GetDefault<UVTGTutorialSettings>()->EnemyAppearDistance;
		for (TObjectIterator<UVTGPostureComponent> It; It; ++It)
		{
			const AActor* Enemy = It->GetOwner();
			if (Enemy && Enemy->GetWorld() == World && It->GetGuardPhase() != EVTGGuardPhase::None
				&& FVector::DistSquared(Enemy->GetActorLocation(), Pawn->GetActorLocation()) <= FMath::Square(Range))
			{
				FireAuto(EVTGTutorialTrigger::FirstEnemyGuard);
				break;
			}
		}
	}
	if (IsTriggerWanted(EVTGTutorialTrigger::FirstEnemyAppears))
	{
		// Any enemy with an overhead bar, alive, up and near: whatever brought it out (a dialogue, the level
		// script, an Encounter) - so the story decides when, and the tutorials follow.
		const float Range = GetDefault<UVTGTutorialSettings>()->EnemyAppearDistance;
		const FVector Here = Pawn->GetActorLocation();
		for (TObjectIterator<UVTGEnemyIdentityComponent> It; It; ++It)
		{
			const AActor* Enemy = It->GetOwner();
			if (!Enemy || Enemy->GetWorld() != World || Enemy->IsHidden() || !UVTGCombatStatics::IsAlive(Enemy)
				|| FVector::DistSquared(Enemy->GetActorLocation(), Here) > FMath::Square(Range))
			{
				continue;
			}
			const auto* Emerge = Enemy->FindComponentByClass<UVTGSpawnEmergeComponent>();
			if (Emerge && (Emerge->IsAsleep() || Emerge->IsEmerging()))
			{
				continue;
			}
			FireAuto(EVTGTutorialTrigger::FirstEnemyAppears);
			break;
		}
	}
}

void AVTGTutorialDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UWorld* World = GetWorld();
	if (!bOpen || !World)
	{
		return;
	}
	APlayerController* PC = World->GetFirstPlayerController();
	BindPlayer(PC ? PC->GetPawn() : nullptr);
	if (!BoundNarrative.IsValid())
	{
		BindNarrative(VTGTutorial::FindNarrative(PC));
	}
	if (VTGTutorial::CVarEnabled.GetValueOnGameThread() != 0)
	{
		PollAutoTriggers(PC ? PC->GetPawn() : nullptr);
		PollChains();
	}
	if (Hint.IsValid() && !Hint->IsInViewport())
	{
		Hint = nullptr;
	}
	// Delays run on game time: a pause or a card (which pauses) holds them.
	if (!World->IsPaused())
	{
		TArray<FName> Due;
		for (auto& Pair : Waiting)
		{
			Pair.Value -= DeltaSeconds;
			if (Pair.Value <= 0.f)
			{
				Due.Add(Pair.Key);
			}
		}
		for (const FName& Id : Due)
		{
			Waiting.Remove(Id);
			Request(Id, false);
		}
	}
	// The card gap counts from the moment the last card went away.
	const bool bCardUp = ShownCard.IsValid() && ShownCard->IsInViewport();
	if (bCardWasUp && !bCardUp)
	{
		CardClosedAt = World->GetTimeSeconds();
	}
	bCardWasUp = bCardUp;

	// The dialogue ended without offering options: what waited for them shows now, the ordinary way.
	if (WaitingForReplies.Num() > 0 && !IsPlayerInDialogue())
	{
		const TArray<FName> Late = MoveTemp(WaitingForReplies);
		WaitingForReplies.Reset();
		for (const FName& Id : Late)
		{
			Request(Id, /*bEvenIfSeen=*/true);
		}
	}
	DrainPending();
}

void AVTGTutorialDirector::DrainPending()
{
	if (!bOpen || Pending.Num() == 0)
	{
		return;
	}
	// First in line that may go now: a card held by the gap, or one waiting for the dialogue to end, does
	// not hold up what is behind it.
	for (int32 i = 0; i < Pending.Num(); ++i)
	{
		const FName Next = Pending[i];
		const bool bDuringDialogue = PendingDuringDialogue.Contains(Next);
		if (!IsScreenFreeFor(bDuringDialogue))
		{
			continue;
		}
		const FVTGTutorialRow* Row = UVTGTutorialSubsystem::FindRow(Next);
		if (!Row)
		{
			Pending.RemoveAt(i);
			PendingDuringDialogue.Remove(Next);
			return;
		}
		if (CanShowNow(*Row, bDuringDialogue))
		{
			Pending.RemoveAt(i);
			PendingDuringDialogue.Remove(Next);
			ShowNow(Next, *Row);
			return;
		}
	}
}

bool AVTGTutorialDirector::CanShowNow(const FVTGTutorialRow& Row, bool bDuringDialogue) const
{
	if (Row.Style == EVTGTutorialStyle::Hint)
	{
		// One hint at a time.
		return !(Hint.IsValid() && Hint->IsShowing());
	}
	// A card that explains this very line of dialogue cannot wait out a gap: the line would be gone.
	if (bDuringDialogue || Row.bIgnoreCardGap)
	{
		return true;
	}
	const float Gap = GetDefault<UVTGTutorialSettings>()->MinSecondsBetweenCards;
	return GetWorld() && GetWorld()->GetTimeSeconds() - CardClosedAt >= Gap;
}

void AVTGTutorialDirector::ShowNow(FName TutorialId, const FVTGTutorialRow& Row)
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC)
	{
		return;
	}
	if (UVTGTutorialSubsystem* SeenList = GetSeenList())
	{
		SeenList->MarkSeen(TutorialId);
	}
	UE_LOG(LogTemp, Log, TEXT("[VTGTutorial] Showing %s (%s)."), *TutorialId.ToString(),
		Row.Style == EVTGTutorialStyle::Card ? TEXT("card") : TEXT("hint"));
	if (Row.Style == EVTGTutorialStyle::Card)
	{
		if (Hint.IsValid())
		{
			Hint->Dismiss();
		}
		TArray<FName> CardPages;
		CardPages.Add(Row.CardPage.IsNone() ? TutorialId : Row.CardPage);
		for (const FName& More : Row.MorePages)
		{
			if (!More.IsNone())
			{
				CardPages.Add(More);
			}
		}
		ShownCard = UVTGInfoInGamePage::ShowInfoPages(PC, CardPages, GetDefault<UVTGTutorialSettings>()->CardZOrder);
		ShownCardId = TutorialId;
		return;
	}
	if (!Hint.IsValid())
	{
		Hint = CreateWidget<UVTGTutorialHint>(PC, UVTGTutorialHint::StaticClass(), TEXT("VTGTutorialHint"));
	}
	if (Hint.IsValid())
	{
		if (!Hint->IsInViewport())
		{
			Hint->AddToViewport(50);
		}
		Hint->Present(TutorialId, Row);
	}
}

void AVTGTutorialDirector::BindPlayer(APawn* Pawn)
{
	auto* Presentation = Pawn ? Pawn->FindComponentByClass<UVTGPlayerPresentationComponent>() : nullptr;
	if (Presentation == BoundPresentation.Get())
	{
		return;
	}
	if (auto* Old = BoundPresentation.Get())
	{
		Old->OnElectricalLeakageReady.RemoveDynamic(this, &ThisClass::HandleLeakage);
		Old->OnPerfectDodge.RemoveDynamic(this, &ThisClass::HandlePerfectDodge);
	}
	BoundPresentation = Presentation;
	if (Presentation)
	{
		Presentation->OnElectricalLeakageReady.AddUniqueDynamic(this, &ThisClass::HandleLeakage);
		Presentation->OnPerfectDodge.AddUniqueDynamic(this, &ThisClass::HandlePerfectDodge);
	}
}

void AVTGTutorialDirector::FireAuto(EVTGTutorialTrigger Trigger)
{
	UDataTable* Table = UVTGTutorialSubsystem::GetTable();
	if (!Table || !bOpen)
	{
		return;
	}
	for (const auto& Pair : Table->GetRowMap())
	{
		const auto* Row = reinterpret_cast<const FVTGTutorialRow*>(Pair.Value);
		if (Row && Row->AutoTrigger == Trigger)
		{
			FireRow(Pair.Key, *Row);
		}
	}
}

bool AVTGTutorialDirector::IsOnScreen(FName TutorialId) const
{
	if (TutorialId.IsNone())
	{
		return false;
	}
	if (Hint.IsValid() && Hint->IsShowing() && Hint->GetTutorialId() == TutorialId)
	{
		return true;
	}
	return ShownCardId == TutorialId && ShownCard.IsValid() && ShownCard->IsInViewport();
}

bool AVTGTutorialDirector::IsInFlight(FName TutorialId) const
{
	return Pending.Contains(TutorialId) || Waiting.Contains(TutorialId) || WaitingForReplies.Contains(TutorialId) || IsOnScreen(TutorialId);
}

void AVTGTutorialDirector::FireRow(FName TutorialId, const FVTGTutorialRow& Row)
{
	const UVTGTutorialSubsystem* SeenList = GetSeenList();
	if (!bOpen || !IsAllowed(TutorialId) || IsInFlight(TutorialId) || (SeenList && SeenList->IsSeen(TutorialId)))
	{
		return;
	}
	if (Row.Delay > 0.f)
	{
		Waiting.Add(TutorialId, Row.Delay);
		return;
	}
	Request(TutorialId, false);
}

void AVTGTutorialDirector::PollChains()
{
	UDataTable* Table = UVTGTutorialSubsystem::GetTable();
	const UVTGTutorialSubsystem* SeenList = GetSeenList();
	if (!Table || !SeenList)
	{
		return;
	}
	for (const auto& Pair : Table->GetRowMap())
	{
		const auto* Row = reinterpret_cast<const FVTGTutorialRow*>(Pair.Value);
		// "Closed" is: seen, and not on screen or still in line. Looking rather than waiting for a close
		// event keeps a chain whole across a reload - if the one before was seen in an earlier session,
		// this one simply follows on.
		if (Row && Row->AutoTrigger == EVTGTutorialTrigger::AfterTutorial && !Row->After.IsNone()
			&& SeenList->IsSeen(Row->After) && !IsInFlight(Row->After))
		{
			FireRow(Pair.Key, *Row);
		}
	}
}

void AVTGTutorialDirector::HandleLeakage(bool bLeashed, bool bFirstThisSession)
{
	// "First" is the seen flag's job, so a leakage after a reload still teaches if it was never seen.
	FireAuto(EVTGTutorialTrigger::FirstLeakage);
	// The prologue plays before the first pill, so its card must not name either state.
	FireAuto(bPrologue ? EVTGTutorialTrigger::FirstLeakagePrologue
		: bLeashed ? EVTGTutorialTrigger::FirstLeakageLeashed : EVTGTutorialTrigger::FirstLeakageRaw);
}

void AVTGTutorialDirector::HandlePerfectDodge(float HealthRestored)
{
	FireAuto(EVTGTutorialTrigger::FirstPerfectDodge);
}


static FAutoConsoleCommandWithWorldAndArgs GVTGTutorialCommand(TEXT("VTG.Tutorial"),
	TEXT("VTG.Tutorial <Id> : show a tutorial even if seen.  VTG.Tutorial reset : forget every seen tutorial.  ")
	TEXT("VTG.Tutorial now <Id> : show it even while a dialogue is running.  VTG.Tutorial seen <Id> : mark one seen without showing it (skips it, starts what is chained after it).  VTG.Tutorial open : open this level's Tutorial Director, or a temporary one if the level has none (testing)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (Args.Num() == 0 || !World)
		{
			return;
		}
		if (Args[0].Equals(TEXT("reset"), ESearchCase::IgnoreCase))
		{
			UVTGTutorialSubsystem::ResetTutorialSeen(World, NAME_None);
			return;
		}
		if (Args[0].Equals(TEXT("seen"), ESearchCase::IgnoreCase) && Args.Num() > 1)
		{
			// Mark one as seen without showing it: skips it, and starts whatever is chained after it.
			if (UVTGTutorialSubsystem* SeenList = VTGTutorial::Get(World))
			{
				SeenList->MarkSeen(FName(*Args[1]));
			}
			return;
		}
		if (Args[0].Equals(TEXT("open"), ESearchCase::IgnoreCase))
		{
			AVTGTutorialDirector* Director = AVTGTutorialDirector::GetTutorialDirector(World);
			if (!Director)
			{
				Director = World->SpawnActor<AVTGTutorialDirector>();
			}
			if (Director)
			{
				Director->Open();
			}
			return;
		}
		if (Args[0].Equals(TEXT("now"), ESearchCase::IgnoreCase) && Args.Num() > 1)
		{
			// Over a running dialogue, whatever the row says: for trying a card on top of a conversation.
			UVTGTutorialSubsystem::ShowTutorialInDialogue(World, FName(*Args[1]), EVTGTutorialDialogueTiming::Now, /*bEvenIfSeen=*/true);
			return;
		}
		UVTGTutorialSubsystem::ShowTutorial(World, FName(*Args[0]), /*bEvenIfSeen=*/true);
	}));

// Why a key icon does not show: prints each step of the lookup the HUD, the hint and the info page all share.
static FAutoConsoleCommandWithWorldAndArgs GVTGKeyIconsCommand(TEXT("VTG.KeyIcons"),
	TEXT("VTG.KeyIcons : log the mapped keys and icon lookup for the combat input actions."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		const ULocalPlayer* Local = PC ? PC->GetLocalPlayer() : nullptr;
		auto* Input = Local ? Local->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
		auto* Device = Local ? Local->GetSubsystem<UCommonInputSubsystem>() : nullptr;
		const ECommonInputType Type = Device ? Device->GetCurrentInputType() : ECommonInputType::MouseAndKeyboard;
		const FName Pad = Device ? Device->GetCurrentGamepadName() : NAME_None;
		UE_LOG(LogTemp, Display, TEXT("[VTGKeyIcons] local=%d enhanced=%d device=%d type=%d gamepad=%s platform=%s"), Local != nullptr,
			Input != nullptr, Device != nullptr, (int32)Type, *Pad.ToString(), *UCommonInputPlatformSettings::Get()->GetName());
		for (const TCHAR* Name : {TEXT("IA_Fire"), TEXT("IA_AttackRight"), TEXT("IA_Dodge"), TEXT("IA_SwitchWeapon"), TEXT("IA_Sprint")})
		{
			const FString Path = FString::Printf(TEXT("/Game/ThirdPerson/Input/Actions/%s.%s"), Name, Name);
			const auto* Action = LoadObject<UInputAction>(nullptr, *Path);
			TArray<FKey> Keys = (Input && Action) ? Input->QueryKeysMappedToAction(Action) : TArray<FKey>();
			FString KeyList;
			for (const FKey& Key : Keys)
			{
				FSlateBrush Brush;
				const bool bFound = UCommonInputPlatformSettings::Get()->TryGetInputBrush(Brush, Key, Type, Pad);
				KeyList += FString::Printf(TEXT(" %s->%s(%s size=%s draw=%d tint=%s)"), *Key.ToString(), bFound ? TEXT("icon") : TEXT("none"),
					*GetNameSafe(Brush.GetResourceObject()), *Brush.ImageSize.ToString(), (int32)Brush.DrawAs, *Brush.TintColor.GetSpecifiedColor().ToString());
			}
			UE_LOG(LogTemp, Display, TEXT("[VTGKeyIcons] %s action=%d keys=%d:%s"), Name, Action != nullptr, Keys.Num(), *KeyList);
		}
	}));

// ---------------------------------------------------------------------------------------------------------------
// Hint widget

TSharedRef<SWidget> UVTGTutorialHint::RebuildWidget()
{
	if (!WidgetTree)
	{
		WidgetTree = NewObject<UWidgetTree>(this, TEXT("WidgetTree"));
	}
	if (!WidgetTree->RootWidget)
	{
		auto* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
		WidgetTree->RootWidget = Canvas;
		Canvas->SetVisibility(ESlateVisibility::HitTestInvisible);

		// The look of the Action-style side line in BP_Narrative3Overlay (SideDialogueContainer): the Merc_Line
		// plate - black fading out to the right between two mercury lines - and the dialogue's own text style.
		// Built here rather than reusing that widget, so changing the overlay never moves the hint.
		auto* Plate = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("TutorialHintPlate"));
		auto* PlateSlot = Canvas->AddChildToCanvas(Plate);
		// Left edge, a little below the middle: clear of the hearts above and the combat camera's subject.
		PlateSlot->SetAnchors(FAnchors(0.f, 0.62f));
		PlateSlot->SetAlignment(FVector2D(0.f, 0.5f));
		PlateSlot->SetPosition(FVector2D(VTGTutorial::PlateLeft, 0.f));
		PlateSlot->SetAutoSize(true);

		auto* Back = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("TutorialHintBack"));
		if (UTexture2D* Merc = LoadObject<UTexture2D>(nullptr, VTGTutorial::PlateTexture))
		{
			Back->SetBrushFromTexture(Merc, /*bMatchSize=*/false);
		}
		else
		{
			Back->SetColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.55f));
		}
		if (auto* BackSlot = Plate->AddChildToOverlay(Back))
		{
			BackSlot->SetHorizontalAlignment(HAlign_Fill);
			BackSlot->SetVerticalAlignment(VAlign_Fill);
		}

		auto* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("TutorialHintRow"));
		if (auto* RowSlot = Plate->AddChildToOverlay(Row))
		{
			// Inside the two mercury lines (about 10% in from top and bottom of the texture), and clear of the
			// fade on the right so the end of the text still sits on dark.
			RowSlot->SetPadding(FMargin(36.f, 30.f, 110.f, 30.f));
			RowSlot->SetVerticalAlignment(VAlign_Center);
		}

		Picture = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("TutorialHintPicture"));
		Picture->SetVisibility(ESlateVisibility::Collapsed);
		if (auto* PictureSlot = Row->AddChildToHorizontalBox(Picture))
		{
			PictureSlot->SetVerticalAlignment(VAlign_Center);
			PictureSlot->SetPadding(FMargin(0, 0, 20, 0));
		}

		auto* KeyBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("TutorialHintKeyBox"));
		KeyBox->SetMinDesiredWidth(VTGTutorial::KeyIconHeight);
		KeyBox->SetHeightOverride(VTGTutorial::KeyIconHeight);
		auto* KeyStack = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("TutorialHintKeyStack"));
		KeyBox->SetContent(KeyStack);
		KeyIcon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("TutorialHintKeyIcon"));
		KeyText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TutorialHintKeyText"));
		KeyText->SetFont(VTGTutorial::Font(18));
		KeyText->SetColorAndOpacity(FSlateColor(FLinearColor(.55f, .73f, .76f, 1.f)));
		KeyText->SetJustification(ETextJustify::Center);
		for (UWidget* Child : {static_cast<UWidget*>(KeyIcon), static_cast<UWidget*>(KeyText)})
		{
			if (auto* ChildSlot = KeyStack->AddChildToOverlay(Child))
			{
				ChildSlot->SetHorizontalAlignment(HAlign_Center);
				ChildSlot->SetVerticalAlignment(VAlign_Center);
			}
		}
		if (auto* KeySlot = Row->AddChildToHorizontalBox(KeyBox))
		{
			KeySlot->SetVerticalAlignment(VAlign_Center);
			KeySlot->SetPadding(FMargin(0, 0, 16, 0));
		}

		Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TutorialHintLabel"));
		Label->SetFont(VTGTutorial::LineFont());
		Label->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 1.f, 1.f, .85f)));
		// Long text wraps instead of running off the screen: the width cap below is where it breaks.
		Label->SetAutoWrapText(true);
		auto* LabelBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("TutorialHintLabelBox"));
		LabelBox->SetMaxDesiredWidth(VTGTutorial::MaxTextWidth);
		LabelBox->SetContent(Label);
		if (auto* LabelSlot = Row->AddChildToHorizontalBox(LabelBox))
		{
			LabelSlot->SetVerticalAlignment(VAlign_Center);
		}
	}
	return Super::RebuildWidget();
}

void UVTGTutorialHint::Present(FName InTutorialId, const FVTGTutorialRow& Row)
{
	Unbind();
	TakeWidget(); // build the tree before filling it
	TutorialId = InTutorialId;
	Remaining = FMath::Max3(1.f, Row.HintSeconds,
		VTGTutorial::ReadBase + VTGTutorial::SecondsPerChar * Row.HintText.ToString().Len());
	FadeOut = 0.f;
	SetRenderOpacity(0.f);
	SetVisibility(ESlateVisibility::HitTestInvisible);

	const UInputAction* Action = Row.HintAction.LoadSynchronous();
	const bool bHasKey = Action || Row.HintKeyOverride.IsValid();
	if (auto* KeyBox = WidgetTree->FindWidget(TEXT("TutorialHintKeyBox")))
	{
		KeyBox->SetVisibility(bHasKey ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (bHasKey)
	{
		UVTGInfoInGamePage::ApplyKeyPromptFor(GetOwningLocalPlayer(), KeyIcon, KeyText, Action, Row.HintKeyOverride);
		// The shared prompt is sized for the info page rows; here it is KeyIconHeight tall.
		FSlateBrush Brush = KeyIcon->GetBrush();
		if (Brush.ImageSize.Y > 0.f)
		{
			Brush.ImageSize *= VTGTutorial::KeyIconHeight / Brush.ImageSize.Y;
			KeyIcon->SetBrush(Brush);
		}
	}
	Label->SetText(Row.HintText);
	if (UTexture2D* Texture = UVTGInfoInGamePage::LoadPicture(Row.HintPicture))
	{
		const float Height = FMath::Clamp(Row.HintPictureHeight, 32.f, 300.f);
		const float Width = Texture->GetSizeY() > 0 ? Height * Texture->GetSizeX() / Texture->GetSizeY() : Height;
		Picture->SetBrushFromTexture(Texture, /*bMatchSize=*/false);
		Picture->SetDesiredSizeOverride(FVector2D(Width, Height));
		Picture->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	else
	{
		Picture->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (Action && Row.bHideWhenActionPressed)
	{
		APawn* Pawn = GetOwningPlayerPawn();
		if (auto* Input = Pawn ? Cast<UEnhancedInputComponent>(Pawn->InputComponent) : nullptr)
		{
			BindingHandle = Input->BindAction(Action, ETriggerEvent::Started, this, &ThisClass::HandleActionPressed).GetHandle();
			BoundInput = Input;
		}
	}
}

void UVTGTutorialHint::HandleActionPressed()
{
	// Done it: let the line be read for a beat more, then go.
	Remaining = FMath::Min(Remaining, 0.6f);
	Unbind();
}

void UVTGTutorialHint::Dismiss()
{
	Unbind();
	TutorialId = NAME_None;
	FadeOut = 0.f;
	SetVisibility(ESlateVisibility::Collapsed);
}

void UVTGTutorialHint::Unbind()
{
	if (auto* Input = BoundInput.Get())
	{
		Input->RemoveBindingByHandle(BindingHandle);
	}
	BoundInput.Reset();
	BindingHandle = 0;
}

void UVTGTutorialHint::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	if (!IsShowing())
	{
		return;
	}
	const UWorld* World = GetWorld();
	if (World && World->IsPaused())
	{
		return; // a card or the pause menu is up: the hint's time does not run
	}
	if (Remaining > 0.f)
	{
		Remaining -= DeltaTime;
		SetRenderOpacity(FMath::Min(1.f, GetRenderOpacity() + DeltaTime / VTGTutorial::FadeSeconds));
		return;
	}
	FadeOut += DeltaTime;
	SetRenderOpacity(FMath::Clamp(1.f - FadeOut / VTGTutorial::FadeSeconds, 0.f, 1.f));
	if (FadeOut >= VTGTutorial::FadeSeconds)
	{
		Dismiss();
	}
}

void UVTGTutorialHint::NativeDestruct()
{
	Unbind();
	Super::NativeDestruct();
}

// ---------------------------------------------------------------------------------------------------------------
// Dialogue event

void UVTGShowTutorialEvent::ExecuteEvent_Implementation(APawn* Pawn, APlayerController* Controller, UNarrativeComponent* NarrativeComponent)
{
	// The director does the waiting (for the dialogue to end, or for the options), so this only has to ask.
	const UObject* Context = Controller ? static_cast<const UObject*>(Controller) : static_cast<const UObject*>(Pawn);
	if (!Context)
	{
		Context = NarrativeComponent;
	}
	AVTGTutorialDirector* Director = AVTGTutorialDirector::GetTutorialDirector(Context);
	if (Director && Director->IsOpen())
	{
		// The component this dialogue actually runs on, in case it is neither the controller's nor the pawn's.
		Director->ListenForReplies(NarrativeComponent);
	}
	UVTGTutorialSubsystem::ShowTutorialInDialogue(Context, TutorialId, Timing, bEvenIfSeen);
}

FString UVTGShowTutorialEvent::GetGraphDisplayText_Implementation()
{
	const TCHAR* When = TEXT("");
	switch (Timing)
	{
	case EVTGTutorialDialogueTiming::Now: When = TEXT(" (now)"); break;
	case EVTGTutorialDialogueTiming::WhenRepliesAppear: When = TEXT(" (when replies appear)"); break;
	case EVTGTutorialDialogueTiming::AfterDialogue: When = TEXT(" (after dialogue)"); break;
	default: break;
	}
	return FString::Printf(TEXT("Show tutorial: %s%s"), *TutorialId.ToString(), When);
}
