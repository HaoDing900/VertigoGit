#include "UI/VTGTutorial.h"
#include "DialogueBlueprint.h"
#include "FileHelpers.h"
#include "EngineUtils.h"
#include "K2Node_CallFunction.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_IfThenElse.h"
#include "Kismet/KismetSystemLibrary.h"

/**
 * -run=VTGAlleyRepair -AptPillTutorial [-Dump | -VerifyOnly]
 * Wires the LeashOrRaw tutorial card into SaApartment:
 *   1. a VTG Tutorial Director in the map,
 *   2. BPLM_SaApartment's HardInitiate opens it (before the stage switch, so every stage has it),
 *   3. the dialogue line the Leashed / Raw replies hang off asks for the card when those replies appear.
 * -Dump only prints the pill conversation; -VerifyOnly checks the three without writing.
 */
namespace AptPillTutorial
{
const TCHAR* MapPath = TEXT("/Game/ThirdPerson/Maps/SaApartment/SaApartment");
const TCHAR* ManagerPath = TEXT("/Game/LevelNSequence/In_Level/SaApartment/BPLM_SaApartment");
const TCHAR* DialoguePath = TEXT("/Game/Narrative/Dialogues/Levels/L3SaApartment_Day1/L3_SaApartmentD1");
/** Where BPLM_SaApartment's TakeMedicine? starts the pill conversation. */
const TCHAR* PillEntry = TEXT("NPC_80");
/** The two lines the dialogue's own graph turns into Set Leashed / Set Raw. */
const TCHAR* LeashedLine = TEXT("NPC_91");
const TCHAR* RawLine = TEXT("NPC_103");
const FName TutorialId(TEXT("LeashOrRaw"));
const TCHAR* DirectorLabel = TEXT("VTG_TutorialDirector");
const TCHAR* Mark = TEXT("VTG tutorial: open this level's Tutorial Director");

FString Short(const UDialogueNode* Node)
{
	return Node ? Node->GetID().ToString().Replace(TEXT("L3_SaApartmentD1_"), TEXT("")) : TEXT("(none)");
}

/** Depth-first from the pill's first line, so the print reads in the order the player meets it. */
void Print(const UDialogueNode* Node, int32 Depth, TSet<const UDialogueNode*>& Seen)
{
	if (!Node || Depth > 14)
	{
		return;
	}
	const FString Pad = FString::ChrN(Depth * 2, TEXT(' '));
	const auto* Player = Cast<UDialogueNode_Player>(Node);
	UE_LOG(LogTemp, Display, TEXT("PILL %s%s %s \"%s\"%s events=%d npc=%d player=%d"), *Pad, Player ? TEXT("PLAYER") : TEXT("NPC   "), *Short(Node),
		*Node->Line.Text.ToString().Left(70), TEXT(""),
		Node->Events.Num(), Node->NPCReplies.Num(), Node->PlayerReplies.Num());
	if (Seen.Contains(Node))
	{
		return;
	}
	Seen.Add(Node);
	for (const UDialogueNode_NPC* Next : Node->NPCReplies)
	{
		Print(Next, Depth + 1, Seen);
	}
	for (const UDialogueNode_Player* Next : Node->PlayerReplies)
	{
		Print(Next, Depth + 1, Seen);
	}
}

int32 Dump()
{
	auto* BP = LoadObject<UDialogueBlueprint>(nullptr, DialoguePath);
	check(BP && BP->DialogueTemplate);
	TSet<const UDialogueNode*> Seen;
	Print(PlaytestFollowup::Node(BP->DialogueTemplate, PillEntry), 0, Seen);
	return 0;
}

void Backup(const FString& PackageName, const FString& Extension)
{
	const FString File = FPackageName::LongPackageNameToFilename(PackageName, Extension);
	const FString To = FPaths::ProjectSavedDir() / TEXT("QA/AptPillTutorialBefore") / FPaths::GetCleanFilename(File);
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(To), true);
	if (!IFileManager::Get().FileExists(*To))
	{
		check(IFileManager::Get().Copy(*To, *File) == COPY_OK);
	}
}

/**
 * The line the first Leashed / Raw choice hangs off: walking on from the pill's first line, the first one
 * that offers the player replies. Found by shape rather than by name, and then checked to be the one whose
 * two branches end in the Set Leashed and Set Raw lines - if the conversation is ever rebuilt so that is no
 * longer true, this refuses instead of putting the card somewhere wrong.
 */
UDialogueNode* ChoiceLine(UDialogue* Dialogue)
{
	auto Reaches = [](const UDialogueNode* From, const UDialogueNode* Target)
	{
		TSet<const UDialogueNode*> Seen;
		TArray<const UDialogueNode*> Open{From};
		while (Open.Num() > 0)
		{
			const UDialogueNode* Node = Open.Pop();
			if (!Node || Seen.Contains(Node))
			{
				continue;
			}
			if (Node == Target)
			{
				return true;
			}
			Seen.Add(Node);
			for (const UDialogueNode_NPC* Next : Node->NPCReplies) { Open.Add(Next); }
			for (const UDialogueNode_Player* Next : Node->PlayerReplies) { Open.Add(Next); }
		}
		return false;
	};
	UDialogueNode* Node = PlaytestFollowup::Node(Dialogue, PillEntry);
	for (int32 Steps = 0; Node && Node->PlayerReplies.Num() == 0 && Steps < 32; ++Steps)
	{
		checkf(Node->NPCReplies.Num() == 1, TEXT("%s forks before any choice; the pill conversation changed shape"), *Short(Node));
		Node = Node->NPCReplies[0];
	}
	checkf(Node && Node->PlayerReplies.Num() == 2, TEXT("no two-way choice found after %s"), PillEntry);
	const UDialogueNode* Leashed = PlaytestFollowup::Node(Dialogue, LeashedLine);
	const UDialogueNode* Raw = PlaytestFollowup::Node(Dialogue, RawLine);
	// Each branch can back out to the start, so "reaches" alone is true of both; what tells them apart is
	// which of the two it gets to WITHOUT going back through the choice line itself.
	auto Direct = [&](const UDialogueNode_Player* Reply, const UDialogueNode* Target)
	{
		TSet<const UDialogueNode*> Seen{Node};
		TArray<const UDialogueNode*> Open{Reply};
		while (Open.Num() > 0)
		{
			const UDialogueNode* At = Open.Pop();
			if (!At || Seen.Contains(At))
			{
				continue;
			}
			if (At == Target)
			{
				return true;
			}
			Seen.Add(At);
			for (const UDialogueNode_NPC* Next : At->NPCReplies) { Open.Add(Next); }
			for (const UDialogueNode_Player* Next : At->PlayerReplies) { Open.Add(Next); }
		}
		return false;
	};
	const bool bFirstLeashed = Direct(Node->PlayerReplies[0], Leashed) && !Direct(Node->PlayerReplies[0], Raw);
	const bool bSecondRaw = Direct(Node->PlayerReplies[1], Raw) && !Direct(Node->PlayerReplies[1], Leashed);
	const bool bFirstRaw = Direct(Node->PlayerReplies[0], Raw) && !Direct(Node->PlayerReplies[0], Leashed);
	const bool bSecondLeashed = Direct(Node->PlayerReplies[1], Leashed) && !Direct(Node->PlayerReplies[1], Raw);
	checkf((bFirstLeashed && bSecondRaw) || (bFirstRaw && bSecondLeashed), TEXT("%s's two replies are not the Leashed / Raw choice"), *Short(Node));
	(void)Reaches;
	return Node;
}

UVTGShowTutorialEvent* FindEvent(UDialogueNode* Node)
{
	for (UNarrativeEvent* Event : Node->Events)
	{
		if (auto* Show = Cast<UVTGShowTutorialEvent>(Event); Show && Show->TutorialId == TutorialId)
		{
			return Show;
		}
	}
	return nullptr;
}

UK2Node_CallFunction* FindOpenCall(UEdGraph* Graph)
{
	for (UEdGraphNode* Node : Graph->Nodes)
	{
		if (auto* Call = Cast<UK2Node_CallFunction>(Node); Call && Call->GetTargetFunction()
			&& Call->GetTargetFunction() == AVTGTutorialDirector::StaticClass()->FindFunctionByName(TEXT("Open")))
		{
			return Call;
		}
	}
	return nullptr;
}

UK2Node_CustomEvent* FindHardInitiate(UEdGraph* Graph)
{
	for (UEdGraphNode* Node : Graph->Nodes)
	{
		if (auto* Event = Cast<UK2Node_CustomEvent>(Node); Event && Event->CustomFunctionName == FName(TEXT("HardInitiate")))
		{
			return Event;
		}
	}
	return nullptr;
}

/** The Open call is on the exec chain that starts at HardInitiate (not just somewhere in the graph). */
bool OpenIsOnHardInitiate(UEdGraph* Graph)
{
	UK2Node_CustomEvent* Event = FindHardInitiate(Graph);
	UK2Node_CallFunction* Open = FindOpenCall(Graph);
	if (!Event || !Open)
	{
		return false;
	}
	TSet<UEdGraphNode*> Seen;
	TArray<UEdGraphNode*> Walk{Event};
	while (Walk.Num() > 0)
	{
		UEdGraphNode* Node = Walk.Pop();
		if (Seen.Contains(Node))
		{
			continue;
		}
		if (Node == Open)
		{
			return true;
		}
		Seen.Add(Node);
		for (UEdGraphPin* Pin : Node->Pins)
		{
			if (Pin->Direction == EGPD_Output && Pin->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec)
			{
				for (UEdGraphPin* Linked : Pin->LinkedTo) { Walk.Add(Linked->GetOwningNode()); }
			}
		}
	}
	return false;
}

int32 Run(bool bVerify)
{
	// The card itself: without the row the event would ask for nothing.
	const FVTGTutorialRow* Row = UVTGTutorialSubsystem::FindRow(TutorialId);
	checkf(Row && Row->Style == EVTGTutorialStyle::Card && Row->MorePages.Num() == 1, TEXT("DT_Tutorials has no two-page %s row; run Scripts/Tutorials/leash_raw_card.py"), *TutorialId.ToString());

	// ---- 3. The dialogue line (first: saving a Blueprint is safest before a map is loaded) ---------------
	auto* DialogueBP = LoadObject<UDialogueBlueprint>(nullptr, DialoguePath);
	check(DialogueBP && DialogueBP->DialogueTemplate);
	UDialogueNode* Choice = ChoiceLine(DialogueBP->DialogueTemplate);
	UVTGShowTutorialEvent* Event = FindEvent(Choice);
	if (!Event)
	{
		checkf(!bVerify, TEXT("%s has no VTG Show Tutorial (%s) event"), *Short(Choice), *TutorialId.ToString());
		Backup(DialoguePath, FPackageName::GetAssetPackageExtension());
		Choice->Modify();
		Event = NewObject<UVTGShowTutorialEvent>(Choice, NAME_None, RF_Transactional);
		Event->TutorialId = TutorialId;
		Event->Timing = EVTGTutorialDialogueTiming::WhenRepliesAppear;
		Event->EventRuntime = EEventRuntime::Start;
		// A tutorial is remembered by its own seen flag; refiring it on load would not show it twice, but
		// there is nothing to refire for either.
		Event->bRefireOnLoad = false;
		Choice->Events.Add(Event);
		checkf(AlleyFix::Save(DialogueBP), TEXT("could not compile and save %s"), DialoguePath);
		UE_LOG(LogTemp, Display, TEXT("APT PILL TUTORIAL: added VTG Show Tutorial (%s, when replies appear) to %s."), *TutorialId.ToString(), *Short(Choice));
	}
	check(Event->Timing == EVTGTutorialDialogueTiming::WhenRepliesAppear && Event->EventRuntime == EEventRuntime::Start);

	// ---- 2. BPLM_SaApartment: HardInitiate opens the director --------------------------------------------
	auto* Manager = LoadObject<UBlueprint>(nullptr, ManagerPath);
	check(Manager);
	UEdGraph* Graph = FBlueprintEditorUtils::FindEventGraph(Manager);
	check(Graph);
	UK2Node_CustomEvent* Initiate = FindHardInitiate(Graph);
	checkf(Initiate, TEXT("BPLM_SaApartment has no HardInitiate event"));
	if (!OpenIsOnHardInitiate(Graph))
	{
		checkf(!bVerify, TEXT("BPLM_SaApartment's HardInitiate does not open the Tutorial Director"));
		checkf(!FindOpenCall(Graph), TEXT("BPLM_SaApartment already calls Open somewhere off HardInitiate; not adding a second one"));
		Backup(ManagerPath, FPackageName::GetAssetPackageExtension());
		UEdGraphPin* Then = AlleyFix::Pin(Initiate, TEXT("then"));
		checkf(Then->LinkedTo.Num() == 1, TEXT("HardInitiate's exec pin has %d links, expected the one stage switch"), Then->LinkedTo.Num());
		UEdGraphPin* Rest = Then->LinkedTo[0];
		Then->BreakAllPinLinks();

		// HardInitiate -> [director valid?] -> Open -> (the stage switch that was there)
		//                        \- not valid ----------^
		// Before the switch, so every stage of this level has its tutorials on, checkpoint loads included.
		// The validity check keeps the level setup running if someone deletes the director from the map.
		const int32 X = Initiate->NodePosX, Y = Initiate->NodePosY + 260;
		auto* Get = AlleyFix::Call(Graph, AVTGTutorialDirector::StaticClass()->FindFunctionByName(TEXT("GetTutorialDirector")), X, Y + 140);
		auto* Valid = AlleyFix::Call(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("IsValid")), X + 300, Y + 140);
		auto* Branch = AlleyFix::Add<UK2Node_IfThenElse>(Graph, X + 300, Y);
		Branch->AllocateDefaultPins();
		auto* Open = AlleyFix::Call(Graph, AVTGTutorialDirector::StaticClass()->FindFunctionByName(TEXT("Open")), X + 600, Y);
		for (UEdGraphNode* Node : TArray<UEdGraphNode*>{Get, Valid, Open})
		{
			Node->NodeComment.Reset();
		}
		Branch->NodeComment = Mark;
		Branch->bCommentBubbleVisible = true;
		AlleyFix::Link(AlleyFix::Pin(Get, TEXT("ReturnValue")), AlleyFix::Pin(Valid, TEXT("Object")));
		AlleyFix::Link(AlleyFix::Pin(Valid, TEXT("ReturnValue")), AlleyFix::Pin(Branch, TEXT("Condition")));
		AlleyFix::Link(AlleyFix::Pin(Get, TEXT("ReturnValue")), AlleyFix::Pin(Open, TEXT("self")));
		AlleyFix::Link(Then, AlleyFix::Pin(Branch, TEXT("execute")));
		AlleyFix::Link(AlleyFix::Pin(Branch, TEXT("then")), AlleyFix::Pin(Open, TEXT("execute")));
		AlleyFix::Link(AlleyFix::Pin(Open, TEXT("then")), Rest);
		AlleyFix::Link(AlleyFix::Pin(Branch, TEXT("else")), Rest);
		checkf(AlleyFix::Save(Manager), TEXT("could not compile and save %s"), ManagerPath);
		UE_LOG(LogTemp, Display, TEXT("APT PILL TUTORIAL: BPLM_SaApartment HardInitiate now opens the Tutorial Director before its stage switch."));
	}
	check(OpenIsOnHardInitiate(Graph));

	// ---- 1. The director in the map ----------------------------------------------------------------------
	UWorld* World = UEditorLoadingAndSavingUtils::LoadMap(MapPath);
	checkf(World, TEXT("could not load %s"), MapPath);
	AVTGTutorialDirector* Director = nullptr;
	int32 Directors = 0;
	for (TActorIterator<AVTGTutorialDirector> It(World); It; ++It)
	{
		Director = *It;
		++Directors;
	}
	if (!Director)
	{
		checkf(!bVerify, TEXT("SaApartment has no VTG Tutorial Director"));
		Backup(MapPath, FPackageName::GetMapPackageExtension());
		// Beside the level manager, so the two "this level's rules" actors are found together.
		FVector Where = FVector::ZeroVector;
		for (TActorIterator<AVTGLevelManagerBase> It(World); It; ++It)
		{
			if (const USceneComponent* Root = It->GetRootComponent())
			{
				Where = Root->GetRelativeLocation() + FVector(0, 0, 120);
			}
			break;
		}
		Director = World->SpawnActor<AVTGTutorialDirector>(Where, FRotator::ZeroRotator);
		check(Director);
		Director->SetActorLabel(DirectorLabel);
		checkf(UEditorLoadingAndSavingUtils::SaveMap(World, MapPath), TEXT("could not save %s"), MapPath);
		Directors = 1;
		UE_LOG(LogTemp, Display, TEXT("APT PILL TUTORIAL: placed %s in SaApartment at %s."), DirectorLabel, *Where.ToCompactString());
	}
	checkf(Directors == 1, TEXT("SaApartment has %d Tutorial Directors; only the first is used"), Directors);
	checkf(Director->IsAllowed(TutorialId), TEXT("the director's Allowed Tutorials leaves %s out"), *TutorialId.ToString());

	UE_LOG(LogTemp, Display, TEXT("APT PILL TUTORIAL PASS: SaApartment has one VTG Tutorial Director that allows %s; BPLM_SaApartment's HardInitiate opens it ahead of the stage switch; the line the Leashed / Raw choice hangs off (%s) asks for the two-page card when its replies appear."),
		*TutorialId.ToString(), *Short(Choice));
	return 0;
}
}
