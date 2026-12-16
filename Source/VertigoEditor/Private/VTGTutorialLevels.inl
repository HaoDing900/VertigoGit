#include "VTGLevelManagerBase.h"
#include "Combat/VTGCombatPresentation.h"

/**
 * -run=VTGAlleyRepair -TutorialLevels [-VerifyOnly | -Runtime]
 * Tutorials in every level with a fight, and the prologue's fixed Leashed state:
 *   1. the prologue BPLMs (L1 storage, L2 bar, L2 street) get Always Leashed Here,
 *   2. each BPLM listed with a map opens the Tutorial Director first thing in its HardInitiate,
 *   3. each of those maps has one VTG Tutorial Director, allowing everything.
 * The tables are Scripts/Tutorials/combat_polish.py's. Safe to run twice; a step already done is left alone.
 */
namespace TutorialLevels
{
struct FLevel
{
	const TCHAR* Manager;
	/** Null: this map already has its director and its Open call; only the prologue switch is ours. */
	const TCHAR* Map;
	bool bPrologue;
};
const FLevel Levels[] = {
	{TEXT("/Game/LevelNSequence/In_Level/L1Storage/BPLM_L1StorageA"), nullptr, true},
	{TEXT("/Game/LevelNSequence/In_Level/L2Bar/BPLM_BarBack"), TEXT("/Game/ThirdPerson/Maps/L2Bar"), true},
	{TEXT("/Game/LevelNSequence/In_Level/L2BarStreet/BPLM_L2StreetBarFight"), TEXT("/Game/ThirdPerson/Maps/Street/L2_StreetOutsideBar"), true},
	{TEXT("/Game/LevelNSequence/In_Level/SewerUnderApt/BPLM_SewerUnderApt"), TEXT("/Game/ThirdPerson/Maps/L_SewerUnderApartment"), false},
	{TEXT("/Game/LevelNSequence/In_Level/L4BlackMarket/BPLM_BlackMarket"), TEXT("/Game/ThirdPerson/Maps/Street/BlackMarketStreet"), false},
};

void Backup(const FString& PackageName, const FString& Extension)
{
	const FString File = FPackageName::LongPackageNameToFilename(PackageName, Extension);
	const FString To = FPaths::ProjectSavedDir() / TEXT("QA/TutorialLevelsBefore") / FPaths::GetCleanFilename(File);
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(To), true);
	if (!IFileManager::Get().FileExists(*To))
	{
		check(IFileManager::Get().Copy(*To, *File) == COPY_OK);
	}
}

void AddOpen(UEdGraph* Graph, UK2Node_Event* Initiate)
{
	UEdGraphPin* Then = AlleyFix::Pin(Initiate, TEXT("then"));
	checkf(Then->LinkedTo.Num() <= 1, TEXT("HardInitiate's exec pin has %d links"), Then->LinkedTo.Num());
	UEdGraphPin* Rest = Then->LinkedTo.Num() ? Then->LinkedTo[0] : nullptr;
	Then->BreakAllPinLinks();
	// HardInitiate -> [director valid?] -> Open -> (what was there); not valid skips straight to the rest,
	// so the level still sets itself up if someone deletes the director from the map.
	const int32 X = Initiate->NodePosX, Y = Initiate->NodePosY - 260;
	auto* Get = AlleyFix::Call(Graph, AVTGTutorialDirector::StaticClass()->FindFunctionByName(TEXT("GetTutorialDirector")), X, Y + 140);
	auto* Valid = AlleyFix::Call(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("IsValid")), X + 300, Y + 140);
	auto* Branch = AlleyFix::Add<UK2Node_IfThenElse>(Graph, X + 300, Y);
	Branch->AllocateDefaultPins();
	auto* Open = AlleyFix::Call(Graph, PoliceEarlyEnding::OpenFunction(), X + 600, Y);
	for (UEdGraphNode* Node : TArray<UEdGraphNode*>{Get, Valid, Open})
	{
		Node->NodeComment.Reset();
	}
	Branch->NodeComment = PoliceEarlyEnding::Mark;
	Branch->bCommentBubbleVisible = true;
	AlleyFix::Link(AlleyFix::Pin(Get, TEXT("ReturnValue")), AlleyFix::Pin(Valid, TEXT("Object")));
	AlleyFix::Link(AlleyFix::Pin(Valid, TEXT("ReturnValue")), AlleyFix::Pin(Branch, TEXT("Condition")));
	AlleyFix::Link(AlleyFix::Pin(Get, TEXT("ReturnValue")), AlleyFix::Pin(Open, TEXT("self")));
	AlleyFix::Link(Then, AlleyFix::Pin(Branch, TEXT("execute")));
	AlleyFix::Link(AlleyFix::Pin(Branch, TEXT("then")), AlleyFix::Pin(Open, TEXT("execute")));
	if (Rest)
	{
		AlleyFix::Link(AlleyFix::Pin(Open, TEXT("then")), Rest);
		AlleyFix::Link(AlleyFix::Pin(Branch, TEXT("else")), Rest);
	}
}

void DoManager(const FLevel& Level, bool bVerify)
{
	auto* Manager = LoadObject<UBlueprint>(nullptr, Level.Manager);
	checkf(Manager && Manager->GeneratedClass, TEXT("no %s"), Level.Manager);
	bool bDirty = false;
	auto* Defaults = CastChecked<AVTGLevelManagerBase>(Manager->GeneratedClass->GetDefaultObject());
	if (Defaults->bAlwaysLeashed != Level.bPrologue)
	{
		checkf(!bVerify, TEXT("%s: Always Leashed Here should be %d"), Level.Manager, Level.bPrologue);
		Defaults->Modify();
		Defaults->bAlwaysLeashed = Level.bPrologue;
		bDirty = true;
	}
	UEdGraph* Graph = nullptr;
	UK2Node_Event* Initiate = nullptr;
	for (UEdGraph* Page : Manager->UbergraphPages)
	{
		if (UK2Node_Event* Found = PoliceEarlyEnding::FindHardInitiate(Page))
		{
			Graph = Page;
			Initiate = Found;
			break;
		}
	}
	checkf(Initiate, TEXT("%s has no HardInitiate event"), Level.Manager);
	if (Level.Map && !PoliceEarlyEnding::OpenIsOnHardInitiate(Graph))
	{
		checkf(!bVerify, TEXT("%s: HardInitiate does not open the Tutorial Director"), Level.Manager);
		checkf(!PoliceEarlyEnding::CallsOpen(Graph), TEXT("%s already calls Open off HardInitiate; not adding a second one"), Level.Manager);
		AddOpen(Graph, Initiate);
		bDirty = true;
	}
	if (bDirty)
	{
		Backup(Level.Manager, FPackageName::GetAssetPackageExtension());
		checkf(AlleyFix::Save(Manager), TEXT("could not compile and save %s"), Level.Manager);
	}
	// Read back off the recompiled class, not off what was just written.
	check(GetDefault<AVTGLevelManagerBase>(Manager->GeneratedClass)->bAlwaysLeashed == Level.bPrologue);
	// The map we did not wire opens it through its own custom event, which the exec walk does not follow.
	check(Level.Map ? PoliceEarlyEnding::OpenIsOnHardInitiate(Graph) : PoliceEarlyEnding::CallsOpen(Graph));
	check(GetDefault<AVTGLevelManagerBase>(Manager->GeneratedClass)->HardInitiateEvent == FName(TEXT("HardInitiate")));
	UE_LOG(LogTemp, Display, TEXT("TUTORIAL LEVELS %s: prologue=%d, HardInitiate opens the director%s"), *Manager->GetName(), Level.bPrologue, bDirty ? TEXT(" (changed)") : TEXT(""));
}

void DoMap(const FLevel& Level, bool bVerify)
{
	UWorld* World = UEditorLoadingAndSavingUtils::LoadMap(Level.Map);
	checkf(World, TEXT("could not load %s"), Level.Map);
	int32 Directors = 0, Managers = 0;
	FVector Where = FVector::ZeroVector;
	for (TActorIterator<AVTGTutorialDirector> It(World); It; ++It)
	{
		++Directors;
		checkf(It->AllowedTutorials.IsEmpty(), TEXT("%s: the director has an Allowed Tutorials list"), Level.Map);
	}
	for (TActorIterator<AVTGLevelManagerBase> It(World); It; ++It)
	{
		++Managers;
		Where = It->GetActorLocation() + FVector(0, 0, 120);
		checkf(It->bAlwaysLeashed == Level.bPrologue, TEXT("%s: the placed BPLM disagrees with its class about Always Leashed Here"), Level.Map);
	}
	checkf(Managers == 1, TEXT("%s has %d BPLMs"), Level.Map, Managers);
	if (Directors == 0)
	{
		checkf(!bVerify, TEXT("%s has no VTG Tutorial Director"), Level.Map);
		Backup(Level.Map, FPackageName::GetMapPackageExtension());
		auto* Director = World->SpawnActor<AVTGTutorialDirector>(Where, FRotator::ZeroRotator);
		check(Director);
		Director->SetActorLabel(TEXT("VTG_TutorialDirector"));
		checkf(UEditorLoadingAndSavingUtils::SaveMap(World, Level.Map), TEXT("could not save %s"), Level.Map);
		Directors = 1;
		UE_LOG(LogTemp, Display, TEXT("TUTORIAL LEVELS placed a director in %s at %s"), Level.Map, *Where.ToCompactString());
	}
	checkf(Directors == 1, TEXT("%s has %d directors"), Level.Map, Directors);
	UE_LOG(LogTemp, Display, TEXT("TUTORIAL LEVELS %s: one director"), Level.Map);
}

/**
 * -Runtime: a hand-made world per case, no assets written. In a prologue map the GameInstance's Leashed? ends up
 * true whatever it was, and a leakage asks for the card that names neither state; elsewhere the player's own
 * choice stays put and picks its card.
 */
int32 Runtime()
{
	auto* GIClass = LoadClass<UGameInstance>(nullptr, TEXT("/Game/ThirdPerson/GameInstance/BP_VTG_GameInstance.BP_VTG_GameInstance_C"));
	check(GIClass);
	auto* Flag = FindFProperty<FBoolProperty>(GIClass, GetDefault<UVTGPlayerPresentationComponent>()->LeashedFlagName);
	check(Flag);
	struct FCase { bool bPrologue, bLeashedBefore, bLeashedAfter; const TCHAR* Card; };
	const FCase Cases[] = {{true, false, true, TEXT("AuxPump")}, {true, true, true, TEXT("AuxPump")},
		{false, true, true, TEXT("AuxPumpLeashed")}, {false, false, false, TEXT("AuxPumpRaw")}};
	int32 Failed = 0;
	for (const FCase& Case : Cases)
	{
		auto* Game = NewObject<UGameInstance>(GEngine, GIClass);
		Game->InitializeStandalone();
		UWorld* World = Game->GetWorld();
		Flag->SetPropertyValue_InContainer(Game, Case.bLeashedBefore);
		auto* Manager = World->SpawnActorDeferred<AVTGLevelManagerBase>(AVTGLevelManagerBase::StaticClass(), FTransform::Identity);
		Manager->bAlwaysLeashed = Case.bPrologue;
		Manager->FinishSpawning(FTransform::Identity);
		auto* Director = World->SpawnActor<AVTGTutorialDirector>();
		World->InitializeActorsForPlay(FURL());
		World->BeginPlay();
		if (!Manager->HasActorBegunPlay())
		{
			Manager->DispatchBeginPlay();
		}
		const bool bLeashed = Flag->GetPropertyValue_InContainer(Game);
		Director->Open();
		struct { bool bLeashed, bFirst; } Args{bLeashed, true};
		Director->ProcessEvent(Director->FindFunctionChecked(TEXT("HandleLeakage")), &Args);
		const TArray<FName> Got = Director->GetPending();
		const bool bGood = bLeashed == Case.bLeashedAfter && Got.Num() == 1 && Got[0] == FName(Case.Card);
		Failed += !bGood;
		UE_LOG(LogTemp, Display, TEXT("TUTORIAL LEVELS %s prologue=%d Leashed? %d -> %d, card %s (want %s)"), bGood ? TEXT("ok  ") : TEXT("FAIL"),
			Case.bPrologue, Case.bLeashedBefore, bLeashed, Got.Num() ? *Got[0].ToString() : TEXT("none"), Case.Card);
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	}
	UE_LOG(LogTemp, Display, TEXT("TUTORIAL LEVELS RUNTIME %s"), Failed ? TEXT("FAILED") : TEXT("PASS"));
	return Failed;
}

int32 Run(bool bVerify)
{
	// Blueprints first: saving one is safest before a map is loaded.
	for (const FLevel& Level : Levels)
	{
		DoManager(Level, bVerify);
	}
	for (const FLevel& Level : Levels)
	{
		if (Level.Map)
		{
			DoMap(Level, bVerify);
		}
	}
	UE_LOG(LogTemp, Display, TEXT("TUTORIAL LEVELS PASS"));
	return 0;
}
}
