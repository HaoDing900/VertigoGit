#include "UI/VTGTutorial.h"
#include "K2Node_CallFunction.h"
#include "K2Node_Event.h"
#include "K2Node_IfThenElse.h"
#include "Kismet/KismetSystemLibrary.h"

/**
 * -run=VTGAlleyRepair -PoliceEarlyEnding [-VerifyOnly]
 * The one part of the "this choice can end the story early" card that Scripts/EarlyEndingHint/install.py
 * cannot do from Python: BPLM_PoliceStation's HardInitiate opens the level's VTG Tutorial Director, ahead of
 * everything else it does, so the card can show on a fresh entry and on a checkpoint load alike.
 * The table rows, the dialogue event and the director actor are that script's (verify.py reads them back).
 */
namespace PoliceEarlyEnding
{
const TCHAR* ManagerPath = TEXT("/Game/LevelNSequence/In_Level/L3PoliceStation/BPLM_PoliceStation");
const TCHAR* Mark = TEXT("VTG tutorial: open this level's Tutorial Director");

UK2Node_Event* FindHardInitiate(UEdGraph* Graph)
{
	for (UEdGraphNode* Node : Graph->Nodes)
	{
		if (auto* Event = Cast<UK2Node_Event>(Node); Event && Event->GetFunctionName() == FName(TEXT("HardInitiate")))
		{
			return Event;
		}
	}
	return nullptr;
}

UFunction* OpenFunction()
{
	return AVTGTutorialDirector::StaticClass()->FindFunctionByName(TEXT("Open"));
}

bool CallsOpen(UEdGraph* Graph)
{
	for (UEdGraphNode* Node : Graph->Nodes)
	{
		if (auto* Call = Cast<UK2Node_CallFunction>(Node); Call && Call->GetTargetFunction() == OpenFunction())
		{
			return true;
		}
	}
	return false;
}

/** Open is on the exec chain that starts at HardInitiate, not merely somewhere in the graph. */
bool OpenIsOnHardInitiate(UEdGraph* Graph)
{
	UK2Node_Event* Event = FindHardInitiate(Graph);
	if (!Event)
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
		if (auto* Call = Cast<UK2Node_CallFunction>(Node); Call && Call->GetTargetFunction() == OpenFunction())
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
	auto* Manager = LoadObject<UBlueprint>(nullptr, ManagerPath);
	check(Manager);
	UEdGraph* Graph = nullptr;
	UK2Node_Event* Initiate = nullptr;
	for (UEdGraph* Page : Manager->UbergraphPages)
	{
		if (UK2Node_Event* Found = FindHardInitiate(Page))
		{
			Graph = Page;
			Initiate = Found;
			break;
		}
	}
	checkf(Initiate, TEXT("BPLM_PoliceStation has no HardInitiate event"));
	if (!OpenIsOnHardInitiate(Graph))
	{
		checkf(!bVerify, TEXT("BPLM_PoliceStation's HardInitiate does not open the Tutorial Director"));
		checkf(!CallsOpen(Graph), TEXT("BPLM_PoliceStation already calls Open somewhere off HardInitiate; not adding a second one"));
		UEdGraphPin* Then = AlleyFix::Pin(Initiate, TEXT("then"));
		checkf(Then->LinkedTo.Num() == 1, TEXT("HardInitiate's exec pin has %d links, expected one"), Then->LinkedTo.Num());
		UEdGraphPin* Rest = Then->LinkedTo[0];
		Then->BreakAllPinLinks();

		// HardInitiate -> [director valid?] -> Open -> (what was there)
		//                        \- not valid ----------^
		// The validity check keeps the level setup running if someone deletes the director from the map.
		const int32 X = Initiate->NodePosX, Y = Initiate->NodePosY - 260;
		auto* Get = AlleyFix::Call(Graph, AVTGTutorialDirector::StaticClass()->FindFunctionByName(TEXT("GetTutorialDirector")), X, Y + 140);
		auto* Valid = AlleyFix::Call(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("IsValid")), X + 300, Y + 140);
		auto* Branch = AlleyFix::Add<UK2Node_IfThenElse>(Graph, X + 300, Y);
		Branch->AllocateDefaultPins();
		auto* Open = AlleyFix::Call(Graph, OpenFunction(), X + 600, Y);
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
		// AlleyFix::Save keeps a copy of the file as it was under Saved/QA/AlleyBefore.
		checkf(AlleyFix::Save(Manager), TEXT("could not compile and save %s"), ManagerPath);
		UE_LOG(LogTemp, Display, TEXT("POLICE EARLY ENDING: BPLM_PoliceStation HardInitiate now opens the Tutorial Director first."));
	}
	check(OpenIsOnHardInitiate(Graph));
	UE_LOG(LogTemp, Display, TEXT("POLICE EARLY ENDING PASS: BPLM_PoliceStation's HardInitiate opens the Tutorial Director."));
	return 0;
}
}
