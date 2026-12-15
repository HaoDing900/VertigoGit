#include "Story/VTGFreemoveDialogue.h"
#include "Save/VTGSaveCoordinator.h"
#include "UI/VTGInfoInGamePage.h"
#include "NarrativeComponent.h"
#include "DialogueSM.h"
#include "CommonInputBaseTypes.h"
#include "CommonInputSubsystem.h"
#include "UI/VTGActionHUD.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#include "TimerManager.h"
#include "UObject/UnrealType.h"
#include "UObject/UObjectIterator.h"

namespace VTGFreemove
{
const float PollInterval = 0.1f;
/** BP_Player_Sa: the style name the dialogue UI is built from, and the event that applies it. */
const TCHAR* StyleProperty = TEXT("DialogueStyle Story or Action or Cine");
const TCHAR* StyleEvent = TEXT("DialogueStyleChange");

UVTGFreemoveDialogueSubsystem* Get(const UObject* WorldContextObject)
{
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<UVTGFreemoveDialogueSubsystem>() : nullptr;
}

UNarrativeComponent* Narrative(const UWorld* World)
{
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC) return nullptr;
	for (AActor* Owner : {static_cast<AActor*>(PC), static_cast<AActor*>(PC->GetPawn()), static_cast<AActor*>(PC->PlayerState)})
		if (Owner)
			if (auto* Found = Owner->FindComponentByClass<UNarrativeComponent>()) return Found;
	return nullptr;
}

APawn* Pawn(const UWorld* World)
{
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	return PC ? PC->GetPawn() : nullptr;
}

FVector Where(const UWorld* World)
{
	const APawn* Player = Pawn(World);
	return Player ? Player->GetActorLocation() : FVector::ZeroVector;
}

FName ReadStyle(const UWorld* World)
{
	APawn* Player = Pawn(World);
	const FNameProperty* Property = Player ? FindFProperty<FNameProperty>(Player->GetClass(), StyleProperty) : nullptr;
	return Property ? Property->GetPropertyValue_InContainer(Player) : NAME_None;
}

/** The interrupting dialogue switched the UI to its own style; the line we resume on does not set it again. */
void ApplyStyle(const UWorld* World, FName Style)
{
	APawn* Player = Pawn(World);
	if (!Player || Style.IsNone()) return;
	const FNameProperty* Property = FindFProperty<FNameProperty>(Player->GetClass(), StyleProperty);
	UFunction* Event = Player->FindFunction(StyleEvent);
	if (!Property || !Event || Event->NumParms != 0)
	{
		UE_LOG(LogTemp, Verbose, TEXT("[VTGFreemove] the player pawn has no \"%s\" / %s - style not restored."), StyleProperty, StyleEvent);
		return;
	}
	Property->SetPropertyValue_InContainer(Player, Style);
	Player->ProcessEvent(Event, nullptr);
}

static FAutoConsoleCommandWithWorldAndArgs Command(
	TEXT("VTG.Freemove"),
	TEXT("Print what the freemove dialogue system is playing, queueing and waiting to resume. \"clear\" drops the queue."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (Args.Num() == 1 && Args[0] == TEXT("clear")) UVTGFreemoveDialogueSubsystem::ClearPendingFreemoveDialogues(World);
		if (auto* System = Get(World)) System->PrintState();
	}));
} // namespace VTGFreemove

// ---------------------------------------------------------------------------------------------------

UVTGFreemovePauseEvent::UVTGFreemovePauseEvent(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	// After the line: ending a dialogue from a node's end events is the one place Narrative expects it.
	EventRuntime = EEventRuntime::End;
}

void UVTGFreemovePauseEvent::ExecuteEvent_Implementation(APawn* Pawn, APlayerController* Controller, UNarrativeComponent* NarrativeComponent)
{
	if (EventRuntime != EEventRuntime::End)
	{
		UE_LOG(LogTemp, Warning, TEXT("[VTGFreemove] Short Version Ends Here must run at End, not Start - ignored."));
		return;
	}
	if (auto* System = VTGFreemove::Get(NarrativeComponent)) System->PauseHere(NarrativeComponent, StaySeconds, StayRadius, bRequireButton, PromptSeconds);
}

FString UVTGFreemovePauseEvent::GetGraphDisplayText_Implementation()
{
	return bRequireButton
		? FString::Printf(TEXT("Freemove short version ends here (press the continue key within %.0fs / %.0f to hear the rest)"), PromptSeconds, StayRadius)
		: FString::Printf(TEXT("Freemove short version ends here (stay %.1fs within %.0f to hear the rest)"), StaySeconds, StayRadius);
}

// ---------------------------------------------------------------------------------------------------

bool UVTGFreemoveDialogueSubsystem::PlayFreemoveDialogue(const UObject* WorldContextObject, TSubclassOf<UDialogue> Dialogue,
	FName StartFromID, bool bResumeIfInterrupted, int32 Priority)
{
	auto* System = VTGFreemove::Get(WorldContextObject);
	if (!System || !Dialogue)
	{
		UE_LOG(LogTemp, Warning, TEXT("[VTGFreemove] Play Freemove Dialogue ignored: %s."), Dialogue ? TEXT("no world") : TEXT("no dialogue set"));
		return false;
	}
	FEntry Entry;
	Entry.Dialogue = Dialogue;
	Entry.OriginalStart = Entry.StartFromID = StartFromID;
	Entry.Priority = Priority;
	Entry.bResumeIfInterrupted = bResumeIfInterrupted;
	Entry.Anchor = VTGFreemove::Where(System->GetWorld());
	return System->Enqueue(Entry);
}

void UVTGFreemoveDialogueSubsystem::ClearPendingFreemoveDialogues(const UObject* WorldContextObject)
{
	if (auto* System = VTGFreemove::Get(WorldContextObject)) System->Queue.Reset();
}

bool UVTGFreemoveDialogueSubsystem::IsFreemoveDialoguePending(const UObject* WorldContextObject)
{
	const auto* System = VTGFreemove::Get(WorldContextObject);
	return System && (System->Active.IsSet() || !System->Queue.IsEmpty());
}

void UVTGFreemoveDialogueSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	UNarrativeComponent::OnDialogueAboutToBegin.AddUObject(this, &ThisClass::HandleAboutToBegin);
}

void UVTGFreemoveDialogueSubsystem::HandleAboutToBegin(UNarrativeComponent* Narrative, TSubclassOf<UDialogue> Dialogue)
{
	// One rule for every dialogue in the game: moving ones look like freemove, still ones like story.
	// A node that sets a style by hand (Cine) runs after this and wins.
	const UWorld* World = GetWorld();
	const auto* Settings = GetDefault<UVTGFreemoveSettings>();
	if (!Narrative || !Dialogue || Narrative->GetWorld() != World || !Settings->bAutoStyle || bStartingOurs) return;
	if (Settings->bLeaveStyleAloneInCombat)
		if (const UGameInstance* GI = World->GetGameInstance())
			if (const auto* Save = GI->GetSubsystem<UVTGSaveCoordinator>(); Save && Save->IsPlayerInCombat(const_cast<UWorld*>(World))) return;
	VTGFreemove::ApplyStyle(World, Dialogue->GetDefaultObject<UDialogue>()->bFreeMovement ? Settings->DialogueStyle : Settings->StillDialogueStyle);
}

void UVTGFreemoveDialogueSubsystem::Deinitialize()
{
	UNarrativeComponent::OnDialogueAboutToBegin.RemoveAll(this);
	if (auto* Narrative = Bound.Get())
	{
		Narrative->OnNPCDialogueLineStarted.RemoveDynamic(this, &ThisClass::HandleLineStarted);
		Narrative->OnNPCDialogueLineFinished.RemoveDynamic(this, &ThisClass::HandleLineFinished);
		Narrative->OnDialogueFinished.RemoveDynamic(this, &ThisClass::HandleDialogueFinished);
	}
	HidePrompt();
	Super::Deinitialize();
}

bool UVTGFreemoveDialogueSubsystem::IsCutscenePlaying() const
{
	// A cutscene, as opposed to a set-dressing loop or a prop animation: the player's input is locked
	// (Sa_LockInput) while a one-shot sequence plays.
	const APawn* Player = VTGFreemove::Pawn(GetWorld());
	if (!Player || Player->InputEnabled()) return false;
	for (TActorIterator<ALevelSequenceActor> It(GetWorld()); It; ++It)
	{
		const ULevelSequencePlayer* Sequence = It->GetSequencePlayer();
		if (Sequence && Sequence->IsPlaying() && It->PlaybackSettings.LoopCount.Value == 0) return true;
	}
	return false;
}

void UVTGFreemoveDialogueSubsystem::TakeStyle()
{
	const FName Style = GetDefault<UVTGFreemoveSettings>()->DialogueStyle;
	if (Style.IsNone()) return;
	if (StyleBefore.IsNone()) StyleBefore = VTGFreemove::ReadStyle(GetWorld());
	VTGFreemove::ApplyStyle(GetWorld(), Style);
}

void UVTGFreemoveDialogueSubsystem::GiveStyleBack()
{
	// Before whatever comes next is built: Narrative announces the end of the old dialogue first.
	if (!StyleBefore.IsNone()) VTGFreemove::ApplyStyle(GetWorld(), StyleBefore);
	StyleBefore = NAME_None;
}

void UVTGFreemoveDialogueSubsystem::Tick(float DeltaTime)
{
	// A cutscene is the end of it: what is playing stops, what was waiting is forgotten.
	if ((Active.IsSet() || !Queue.IsEmpty()) && IsCutscenePlaying())
	{
		if (!Queue.IsEmpty()) UE_LOG(LogTemp, Display, TEXT("[VTGFreemove] cutscene - dropped %d waiting conversation(s)."), Queue.Num());
		Queue.Reset();
		auto* Narrative = VTGFreemove::Narrative(GetWorld());
		if (Active.IsSet() && Narrative && ActiveInstance.IsValid() && Narrative->GetCurrentDialogue() == ActiveInstance.Get())
		{
			UE_LOG(LogTemp, Display, TEXT("[VTGFreemove] cutscene - stopped %s."), *GetNameSafe(Active->Dialogue));
			TGuardValue<bool> Guard(bDropping, true);
			Narrative->ExitDialogue();
		}
	}
	// Only ever busy while a "press to hear the rest" entry is next in line.
	const bool bWaiting = !Active.IsSet() && !Queue.IsEmpty() && Queue[0].Kind == EKind::Continue && Queue[0].bNeedsButton;
	APlayerController* PC = bWaiting ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC || !IsSceneFree())
	{
		HidePrompt();
		return;
	}
	const auto* Settings = GetDefault<UVTGFreemoveSettings>();
	const ULocalPlayer* Local = PC->GetLocalPlayer();
	const auto* Device = Local ? Local->GetSubsystem<UCommonInputSubsystem>() : nullptr;
	ShowPrompt(Device && Device->GetCurrentInputType() == ECommonInputType::Gamepad);
	if (PC->WasInputKeyJustPressed(Settings->ContinueKey) || PC->WasInputKeyJustPressed(Settings->ContinueGamepadKey))
	{
		HidePrompt();
		FEntry Starting = Queue[0];
		Queue.RemoveAt(0);
		// They asked for it: from here on it is an ordinary conversation, resumed if something cuts it off.
		Starting.bNeedsButton = false;
		Start(Starting);
	}
}

void UVTGFreemoveDialogueSubsystem::ShowPrompt(bool bGamepad)
{
	if (Prompt && bPromptGamepad == bGamepad) return;
	HidePrompt();
	UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
	if (!Viewport) return;
	const auto* Settings = GetDefault<UVTGFreemoveSettings>();
	const FKey Key = bGamepad ? Settings->ContinueGamepadKey : Settings->ContinueKey;
	const ULocalPlayer* Local = GetWorld()->GetFirstLocalPlayerFromController();
	const auto* Device = Local ? Local->GetSubsystem<UCommonInputSubsystem>() : nullptr;
	PromptBrush = FSlateBrush();
	bPromptHasIcon = UCommonInputPlatformSettings::Get()->TryGetInputBrush(PromptBrush, Key,
		bGamepad ? ECommonInputType::Gamepad : ECommonInputType::MouseAndKeyboard,
		Device ? Device->GetCurrentGamepadName() : FName(TEXT("Generic")));
	// No entry in the controller data: the keyboard glyphs are named after their key (T_R_Key_Dark).
	if (!bPromptHasIcon && !bGamepad)
		if (UTexture2D* Glyph = LoadObject<UTexture2D>(nullptr, *FString::Printf(
			TEXT("/Game/Inventory/InventoryXBased/UMG/Textures/Controls/PC/T_%s_Key_Dark"), *Key.GetFName().ToString()), nullptr, LOAD_NoWarn))
		{
			PromptBrush.SetResourceObject(Glyph);
			PromptBrush.DrawAs = ESlateBrushDrawType::Image;
			bPromptHasIcon = true;
		}
	if (bPromptHasIcon)
	{
		// The same key size as the HUD key column and the skip-cutscene hint; width from the texture's own shape.
		const float Height = UVTGActionHUD::KeyIconHeight;
		float Width = Height;
		if (const auto* Glyph = Cast<UTexture2D>(PromptBrush.GetResourceObject()); Glyph && Glyph->GetSizeY() > 0)
			Width = Height * float(Glyph->GetSizeX()) / float(Glyph->GetSizeY());
		PromptBrush.ImageSize = FVector2D(Width, Height);
	}
	bPromptGamepad = bGamepad;

	// The tutorial hint's line font: NotoSansSC Regular 20, black outline 2.
	FSlateFontInfo Font(LoadObject<UFont>(nullptr, TEXT("/Game/Fonts/Noto_Sans_SC/static/NotoSansSC-Regular_Font")), 20);
	if (!Font.FontObject) Font = FCoreStyle::GetDefaultFontStyle("Regular", 20);
	Font.OutlineSettings.OutlineSize = 2;
	Font.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, .8f);
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	if (bPromptHasIcon)
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SImage).Image(&PromptBrush)];
	else // No icon for this key: say its name instead of showing nothing.
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center)
			[SNew(STextBlock).Font(Font).Text(FText::Format(INVTEXT("[{0}]"), Key.GetDisplayName(false)))];
	Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0, 0, 0)
		[SNew(STextBlock).Font(Font).Text(NSLOCTEXT("VTGFreemove", "ContinuePrompt", "Continue"))];

	Prompt = SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(FMargin(0, 0, 0, 180))[Row];
	Prompt->SetVisibility(EVisibility::HitTestInvisible);
	PromptViewport = Viewport;
	Viewport->AddViewportWidgetContent(Prompt.ToSharedRef(), 50);
}

void UVTGFreemoveDialogueSubsystem::HidePrompt()
{
	if (Prompt && PromptViewport.IsValid()) PromptViewport->RemoveViewportWidgetContent(Prompt.ToSharedRef());
	Prompt.Reset();
	PromptViewport.Reset();
}

void UVTGFreemoveDialogueSubsystem::PrintState() const
{
	const FVector Here = VTGFreemove::Where(GetWorld());
	auto Describe = [&Here](const FEntry& E)
	{
		const TCHAR* Kind = E.Kind == EKind::Fresh ? TEXT("queued") : E.Kind == EKind::Resume ? TEXT("to resume")
			: E.bNeedsButton ? TEXT("rest, if the player presses the key") : TEXT("rest, if the player stays");
		return FString::Printf(TEXT("%s: %s from %s  (asked for %s, resume=%d, resumed %d time(s), %.0f away)"), Kind, *GetNameSafe(E.Dialogue),
			*E.StartFromID.ToString(), *E.OriginalStart.ToString(), E.bResumeIfInterrupted, E.Resumes, FVector::Dist(Here, E.Anchor));
	};
	UE_LOG(LogTemp, Display, TEXT("[VTGFreemove] playing: %s%s"), Active.IsSet() ? *Describe(*Active) : TEXT("nothing"),
		bActiveIsBridge ? TEXT("  [bridge line]") : TEXT(""));
	for (const FEntry& E : Queue) UE_LOG(LogTemp, Display, TEXT("[VTGFreemove]   %s"), *Describe(E));
	UE_LOG(LogTemp, Display, TEXT("[VTGFreemove] scene free=%d  gap passed=%d"), IsSceneFree(), GapPassed());
}

void UVTGFreemoveDialogueSubsystem::Bind(UNarrativeComponent* Narrative)
{
	if (!Narrative || Bound.Get() == Narrative) return;
	Bound = Narrative;
	Narrative->OnNPCDialogueLineStarted.AddUniqueDynamic(this, &ThisClass::HandleLineStarted);
	Narrative->OnNPCDialogueLineFinished.AddUniqueDynamic(this, &ThisClass::HandleLineFinished);
	Narrative->OnDialogueFinished.AddUniqueDynamic(this, &ThisClass::HandleDialogueFinished);
}

void UVTGFreemoveDialogueSubsystem::EnsurePolling()
{
	FTimerManager& Timers = GetWorld()->GetTimerManager();
	if (!Queue.IsEmpty() && !Timers.IsTimerActive(PollTimer))
		Timers.SetTimer(PollTimer, this, &ThisClass::Poll, VTGFreemove::PollInterval, true);
}

bool UVTGFreemoveDialogueSubsystem::GapPassed() const
{
	return GetWorld()->GetTimeSeconds() - LastEndTime >= GetDefault<UVTGFreemoveSettings>()->GapSeconds;
}

bool UVTGFreemoveDialogueSubsystem::Enqueue(const FEntry& Entry)
{
	auto Same = [&Entry](const FEntry& Other) { return Other.Dialogue == Entry.Dialogue && Other.OriginalStart == Entry.OriginalStart; };
	if ((Active.IsSet() && Same(*Active)) || Queue.ContainsByPredicate(Same)) return false;

	// Nothing in the way: start in this very call, exactly like the Begin Dialogue it replaces.
	if (!Active.IsSet() && Queue.IsEmpty() && GapPassed() && IsSceneFree())
	{
		FEntry Now = Entry;
		if (Start(Now)) return true;
	}

	// Otherwise it waits - and the newest wait wins: it is the one that belongs to where the player is now.
	const int32 MaxQueued = GetDefault<UVTGFreemoveSettings>()->MaxQueued;
	if (MaxQueued <= 0) return false;
	auto IsFresh = [](const FEntry& E) { return E.Kind == EKind::Fresh; };
	while (Queue.FilterByPredicate(IsFresh).Num() >= MaxQueued)
	{
		const int32 Oldest = Queue.IndexOfByPredicate(IsFresh);
		UE_LOG(LogTemp, Display, TEXT("[VTGFreemove] queue full - dropped %s from %s."), *GetNameSafe(Queue[Oldest].Dialogue),
			*Queue[Oldest].OriginalStart.ToString());
		Queue.RemoveAt(Oldest);
	}
	Queue.Add(Entry);
	FreeSeconds = 0.f;
	EnsurePolling();
	return true;
}

bool UVTGFreemoveDialogueSubsystem::IsSceneFree() const
{
	const UWorld* World = GetWorld();
	if (!World || World->IsPaused() || !VTGFreemove::Pawn(World)) return false;
	// Sa_LockInput (story notes, cutscenes, mail) disables the pawn's input; a chat must not start over those.
	if (!VTGFreemove::Pawn(World)->InputEnabled()) return false;
	auto* Narrative = VTGFreemove::Narrative(World);
	if (!Narrative || Narrative->GetCurrentDialogue()) return false;
	for (TObjectIterator<UVTGInfoInGamePage> It; It; ++It)
		if (It->GetWorld() == World && It->IsInViewport()) return false;
	// Nobody chats through a fight; it picks up when the fight is over.
	if (const UGameInstance* GI = World->GetGameInstance())
		if (const auto* Save = GI->GetSubsystem<UVTGSaveCoordinator>(); Save && Save->IsPlayerInCombat(const_cast<UWorld*>(World))) return false;
	return true;
}

void UVTGFreemoveDialogueSubsystem::DropStale()
{
	const UWorld* World = GetWorld();
	if (!VTGFreemove::Pawn(World)) return;
	const auto* Settings = GetDefault<UVTGFreemoveSettings>();
	const FVector Here = VTGFreemove::Where(World);
	const double Now = World->GetTimeSeconds();
	for (int32 Index = Queue.Num() - 1; Index >= 0; --Index)
	{
		const FEntry& E = Queue[Index];
		const float Distance = FVector::Dist(Here, E.Anchor);
		const float Limit = E.Kind == EKind::Continue ? E.StayRadius : Settings->DropDistance;
		const bool bTooFar = Limit > 0.f && Distance > Limit;
		const float Patience = E.Kind == EKind::Continue && E.bNeedsButton ? E.PromptSeconds : Settings->GiveUpSeconds;
		const bool bTooLate = E.Kind != EKind::Fresh && Patience > 0.f && Now - E.Since > Patience;
		if (!bTooFar && !bTooLate) continue;
		UE_LOG(LogTemp, Display, TEXT("[VTGFreemove] dropped %s from %s: %s."), *GetNameSafe(E.Dialogue), *E.StartFromID.ToString(),
			bTooFar ? TEXT("the player left") : TEXT("waited too long"));
		Queue.RemoveAt(Index);
	}
}

void UVTGFreemoveDialogueSubsystem::Poll()
{
	if (Active.IsSet()) { FreeSeconds = 0.f; return; }
	DropStale();
	if (Queue.IsEmpty())
	{
		GetWorld()->GetTimerManager().ClearTimer(PollTimer);
		return;
	}
	const auto* Settings = GetDefault<UVTGFreemoveSettings>();
	const bool bFree = IsSceneFree();
	FreeSeconds = bFree ? FreeSeconds + VTGFreemove::PollInterval : 0.f;

	FEntry& Head = Queue[0];
	// Waiting for the continue key: Tick owns that one.
	if (Head.Kind == EKind::Continue && Head.bNeedsButton) return;
	const float Needed = Head.Kind == EKind::Resume ? Settings->ResumeDelay : Head.Kind == EKind::Continue ? Head.StaySeconds : Settings->QueueDelay;
	const bool bWaited = FreeSeconds + KINDA_SMALL_NUMBER >= FMath::Max(Needed, 0.3f) || (bSkipDelayOnce && bFree);
	if (!bWaited || (Head.Kind == EKind::Fresh && !GapPassed())) return;
	bSkipDelayOnce = false;
	FreeSeconds = 0.f;

	// Cut off mid-conversation: say "where was I" first. The entry stays at the head for the turn after.
	if (Head.Kind == EKind::Resume && Head.bWantsBridge)
	{
		Head.bWantsBridge = false;
		if (StartBridge(Head)) return;
	}
	FEntry Starting = Head;
	if (Start(Starting)) Queue.RemoveAt(0);
}

bool UVTGFreemoveDialogueSubsystem::StartBridge(FEntry& Entry)
{
	const auto* Settings = GetDefault<UVTGFreemoveSettings>();
	UClass* Bridge = Settings->BridgeStartIDs.IsEmpty() ? nullptr : Settings->BridgeDialogue.LoadSynchronous();
	auto* Narrative = VTGFreemove::Narrative(GetWorld());
	if (!Bridge || !Narrative) return false;
	Bind(Narrative);
	TakeStyle();

	Active = Entry;
	ActiveInstance.Reset();
	bActiveIsBridge = true;
	FDialoguePlayParams Params;
	Params.StartFromID = Settings->BridgeStartIDs[FMath::RandHelper(Settings->BridgeStartIDs.Num())];
	Params.Priority = Entry.Priority;
	const bool bBegan = [&] { TGuardValue<bool> Ours(bStartingOurs, true); return Narrative->BeginDialogue(Bridge, Params); }();
	if (!bBegan || !Narrative->GetCurrentDialogue())
	{
		Active.Reset();
		bActiveIsBridge = false;
		GiveStyleBack();
		return false;
	}
	ActiveInstance = Narrative->GetCurrentDialogue();
	return true;
}

bool UVTGFreemoveDialogueSubsystem::Start(FEntry& Entry)
{
	UWorld* World = GetWorld();
	auto* Narrative = VTGFreemove::Narrative(World);
	if (!Narrative) return false;
	Bind(Narrative);
	TakeStyle();

	// Set before Begin Dialogue: the first line can start inside that call.
	Active = Entry;
	ActiveInstance.Reset();
	LastNode.Reset();
	bActiveIsBridge = false;
	bLastLineFinished = bOnLastLine = false;
	FDialoguePlayParams Params;
	Params.StartFromID = Entry.StartFromID;
	Params.Priority = Entry.Priority;
	const bool bBegan = [&] { TGuardValue<bool> Ours(bStartingOurs, true); return Narrative->BeginDialogue(Entry.Dialogue, Params); }();
	if (!bBegan)
	{
		Active.Reset();
		GiveStyleBack();
		return false;
	}
	// Over before it began (nothing playable from that node): nothing to look after.
	if (!Narrative->GetCurrentDialogue()) { Active.Reset(); GiveStyleBack(); }
	else if (Active.IsSet()) ActiveInstance = Narrative->GetCurrentDialogue();
	return true;
}

void UVTGFreemoveDialogueSubsystem::HandleLineStarted(UDialogue* Dialogue, UDialogueNode_NPC* Node, const FDialogueLine&, const FSpeakerInfo&)
{
	if (!Active.IsSet() || bActiveIsBridge || !Dialogue || !Node || Dialogue->GetClass() != Active->Dialogue.Get()) return;
	if (ActiveInstance.IsValid() && ActiveInstance.Get() != Dialogue) return;
	ActiveInstance = Dialogue;
	LastNode = Node;
	Active->StartFromID = Node->GetID();
	++Active->LinesStarted;
	bLastLineFinished = false;
	bOnLastLine = Node->NPCReplies.IsEmpty() && Node->PlayerReplies.IsEmpty();
}

void UVTGFreemoveDialogueSubsystem::HandleLineFinished(UDialogue* Dialogue, UDialogueNode_NPC*, const FDialogueLine&, const FSpeakerInfo&)
{
	if (Active.IsSet() && !bActiveIsBridge && Dialogue && Dialogue == ActiveInstance.Get()) bLastLineFinished = true;
}

void UVTGFreemoveDialogueSubsystem::PauseHere(UNarrativeComponent* Narrative, float StaySeconds, float StayRadius, bool bRequireButton, float PromptSeconds)
{
	// Only a conversation this system started; anywhere else the marker is inert and the dialogue plays through.
	if (!Narrative || !Active.IsSet() || bActiveIsBridge || !ActiveInstance.IsValid() || Narrative->GetCurrentDialogue() != ActiveInstance.Get()) return;
	const UDialogueNode_NPC* Node = LastNode.Get();
	if (!Node || Node->NPCReplies.IsEmpty() || !Node->NPCReplies[0])
	{
		UE_LOG(LogTemp, Warning, TEXT("[VTGFreemove] Short Version Ends Here on %s has no NPC line after it - ignored."),
			Node ? *Node->GetID().ToString() : TEXT("?"));
		return;
	}
	PauseNextID = Node->NPCReplies[0]->GetID();
	PauseStaySeconds = StaySeconds;
	PauseStayRadius = StayRadius;
	bPauseNeedsButton = bRequireButton;
	PausePromptSeconds = PromptSeconds;
	TGuardValue<bool> Guard(bPausing, true);
	Narrative->ExitDialogue();
}

void UVTGFreemoveDialogueSubsystem::HandleDialogueFinished(UDialogue* Dialogue, bool bStartingNewDialogue)
{
	if (!Active.IsSet() || !Dialogue || Dialogue != ActiveInstance.Get()) return;
	FEntry Entry = *Active;
	Active.Reset();
	ActiveInstance.Reset();
	FreeSeconds = 0.f;
	const UWorld* World = GetWorld();
	GiveStyleBack();

	if (bActiveIsBridge)
	{
		// The bridge line is done (or was itself cut off): the conversation it introduces goes next.
		bActiveIsBridge = false;
		bSkipDelayOnce = !bStartingNewDialogue;
		EnsurePolling();
		return;
	}

	LastEndTime = World->GetTimeSeconds();
	Entry.Anchor = VTGFreemove::Where(World);
	Entry.Since = LastEndTime;
	const auto* Settings = GetDefault<UVTGFreemoveSettings>();

	if (bDropping)
	{
		// Ended by a cutscene: not paused, not to be resumed.
	}
	else if (bPausing)
	{
		Entry.Kind = EKind::Continue;
		Entry.StartFromID = PauseNextID;
		Entry.StaySeconds = PauseStaySeconds;
		Entry.StayRadius = PauseStayRadius;
		Entry.bNeedsButton = bPauseNeedsButton;
		Entry.PromptSeconds = PausePromptSeconds;
		Entry.bWantsBridge = false;
		Queue.Insert(Entry, 0);
	}
	// Ran out on its own: the last line it started also finished, and nothing replaced it.
	else if (const bool bComplete = !bStartingNewDialogue && bLastLineFinished; !bComplete)
	{
		// On its last line there is nothing worth coming back for.
		if (Entry.bResumeIfInterrupted && Entry.Resumes < Settings->MaxResumes && !bOnLastLine)
		{
			Entry.Kind = EKind::Resume;
			++Entry.Resumes;
			// Barely begun: just start over. Further in: resume on that line, after a bridge line.
			Entry.bWantsBridge = Entry.LinesStarted > 1;
			Queue.Insert(Entry, 0);
		}
	}
	EnsurePolling();
}
