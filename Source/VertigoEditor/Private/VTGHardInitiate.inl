#include "VTGHardInitiateProbe.h"
#include "VTGGameInstanceBase.h"
#include "Save/VTGSaveTypes.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "VTGSubStageStart.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/EngineBaseTypes.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "EdGraphSchema_K2.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Save/VTGSaveCoordinator.h"

/**
 * The hard initiate contract: called exactly once per level entry, on every way in, including the
 * checkpoint resume that skips OnStageBegin entirely.
 *
 * Disk-free and subsystem-free. GI->GetSubsystem returns null in a harness world, which is on
 * purpose here: it exercises the path where no save coordinator answers, and that path must still
 * set the level up rather than quietly lose it. The OnSlotLoaded ordering against a real restore
 * needs the live coordinator and is not covered - see the note in the PASS line.
 */
struct FVTGHardInitiateRegression
{
 static AVTGHardInitiateProbe* Place(UWorld* World,FName Event)
 {
  auto* Probe=World->SpawnActor<AVTGHardInitiateProbe>();
  check(Probe);
  Probe->HardInitiateEvent=Event;
  return Probe;
 }
 /** One tick is all a next-tick timer needs; more of them prove the one-shot guard. */
 static void Pump(UWorld* World,int32 Times=1)
 {
  // FTimerManager::Tick no-ops when it has already run this frame, and a commandlet never advances
  // the frame counter on its own - without this every pump after the first would do nothing and the
  // "fires only once" assertions below would pass without testing anything.
  for(int32 I=0;I<Times;++I){++GFrameCounter;World->GetTimerManager().Tick(.016f);}
 }

 static int32 Run()
 {
  const auto Init=UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
  auto* World=UWorld::CreateWorld(EWorldType::Game,false,TEXT("HardInitiateWorld"),nullptr,true,ERHIFeatureLevel::Num,&Init);
  check(World);
  auto& Context=GEngine->CreateNewWorldContext(EWorldType::Game);Context.SetCurrentWorld(World);
  auto* GI=NewObject<UVTGGameInstanceBase>();World->SetGameInstance(GI);Context.OwningGameInstance=GI;
  // AActor::ProcessEvent refuses to run script until the world says its actors are initialised, so
  // without this every hard initiate would report "called" and do nothing - exactly the silent
  // failure under test.
  World->InitializeActorsForPlay(FURL());

  // ---- A normal arrival ------------------------------------------------------------------------
  {
   auto* Probe=Place(World,TEXT("ProbeInitiate"));
   Probe->DispatchBeginPlay();
   check(Probe->Initiates==0);        // not during BeginPlay: a restore would still be in flight
   Pump(World);
   check(Probe->Initiates==1);
   check(Probe->SawFromLoad.Num()==1 && Probe->SawFromLoad[0]==false);
   check(!Probe->DidEnterFromLoad());
   // ---- and only once, however long the level runs ---------------------------------------------
   Pump(World,8);
   check(Probe->Initiates==1);
  }

  // ---- A checkpoint resume: OnStageBegin is skipped, setup must happen anyway -------------------
  {
   auto* Probe=Place(World,TEXT("ProbeInitiate"));
   FVTGLevelProgressRecord Record;
   Record.EncounterResumeEvent=TEXT("ProbeResume");   // this is what suppresses OnStageBegin
   Probe->RestoreLevelProgress(Record);
   check(Probe->HasRestoredLevelProgress());
   Probe->DispatchBeginPlay();
   Pump(World,4);
   check(Probe->Initiates==1);                        // the whole point of the mechanism
   check(Probe->SawFromLoad.Num()==1 && Probe->SawFromLoad[0]==true);
   check(Probe->DidEnterFromLoad());
  }

  // ---- Opting out: a BPLM that never made the event is untouched --------------------------------
  {
   auto* Probe=Place(World,NAME_None);
   Probe->DispatchBeginPlay();
   Pump(World,4);
   check(Probe->Initiates==0 && Probe->Resumes==0);
   check(!Probe->RunHardInitiate());
  }

  // ---- A name that resolves to nothing is loud, not silent --------------------------------------
  // Reflection by name fails quietly, and quietly losing level setup is the bug this whole mechanism
  // exists to prevent - so a typo or a renamed event must refuse rather than pretend.
  // Both cases below are MEANT to log an Error, so mute the category across them: otherwise this
  // regression always exits non-zero and the exit code stops meaning anything.
  const ELogVerbosity::Type WasVerbose=LogTemp.GetVerbosity();
  LogTemp.SetVerbosity(ELogVerbosity::Fatal);
  {
   auto* Probe=Place(World,TEXT("ProbeInitiateTypo"));
   Probe->DispatchBeginPlay();
   Pump(World,4);
   check(Probe->Initiates==0);
   check(!Probe->RunHardInitiate());
  }
  {
   auto* Probe=Place(World,TEXT("ProbeWithParameter"));
   Probe->DispatchBeginPlay();
   Pump(World,4);
   check(Probe->BadCalls==0);                         // wrong shape is refused, not called blind
   check(!Probe->RunHardInitiate());
  }
  LogTemp.SetVerbosity(WasVerbose);

  // ---- Driving it by hand is allowed, and is the only way to run it twice ------------------------
  {
   auto* Probe=Place(World,TEXT("ProbeInitiate"));
   Probe->DispatchBeginPlay();
   Pump(World);
   check(Probe->Initiates==1);
   check(Probe->RunHardInitiate());
   check(Probe->Initiates==2);                        // explicit, so the one-shot guard does not apply
   Pump(World,4);
   check(Probe->Initiates==2);                        // and the base class still does not fire again
  }

  // ---- Sub-stages -------------------------------------------------------------------------------
  // The sub-stage is the "rebuild from here" marker. Two things have to hold or it is worthless:
  // it must survive the save, and it must already be in place when the hard initiate reads it.
  {
   auto* Probe=Place(World,TEXT("ProbeInitiate"));
   check(Probe->GetSubStage().IsNone());              // nothing authored = the stage's normal setup

   // Recording and saving are separate: there is no coordinator in this world, so no autosave can be
   // scheduled - and the sub-stage must be recorded all the same, or a checkpoint taken while saving
   // is unavailable would rebuild from the wrong place.
   check(!Probe->StoryCheckpoint(TEXT("L5.Corridor")));
   check(Probe->GetSubStage()==TEXT("L5.Corridor"));

   // An empty pin is a mistake, and must not quietly wipe the marker that is already there.
   const ELogVerbosity::Type Was=LogTemp.GetVerbosity();LogTemp.SetVerbosity(ELogVerbosity::Fatal);
   check(!Probe->StoryCheckpoint(NAME_None));
   LogTemp.SetVerbosity(Was);
   check(Probe->GetSubStage()==TEXT("L5.Corridor"));

   FVTGLevelProgressRecord Record;
   Probe->CaptureLevelProgress(Record);
   check(Record.SubStage==TEXT("L5.Corridor"));

   Probe->ClearSubStage();
   check(Probe->GetSubStage().IsNone());

   // ---- and it is there before the hard initiate looks ------------------------------------------
   auto* Loaded=Place(World,TEXT("ProbeInitiate"));
   Loaded->RestoreLevelProgress(Record);
   check(Loaded->GetSubStage()==TEXT("L5.Corridor"));
   Loaded->DispatchBeginPlay();
   Pump(World,4);
   check(Loaded->Initiates==1);
   check(Loaded->SawSubStage.Num()==1 && Loaded->SawSubStage[0]==TEXT("L5.Corridor"));
  }
  {
   // A save written before sub-stages existed has no field at all; that reads as None, which is the
   // stage's normal setup - so old saves keep behaving exactly as they did.
   auto* Probe=Place(World,TEXT("ProbeInitiate"));
   Probe->RestoreLevelProgress(FVTGLevelProgressRecord());
   check(Probe->GetSubStage().IsNone());
   Probe->DispatchBeginPlay();
   Pump(World,4);
   check(Probe->SawSubStage.Num()==1 && Probe->SawSubStage[0].IsNone());
  }

  // ---- Sub-stage start: a load at a sub-stage puts Sa on its marker; nothing else moves her ------
  {
   FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
   auto* PC=World->SpawnActor<APlayerController>(APlayerController::StaticClass(),FTransform::Identity,Spawn);
   auto* Sa=World->SpawnActor<ACharacter>(ACharacter::StaticClass(),FTransform::Identity,Spawn);
   check(PC&&Sa);PC->Possess(Sa);
   check(UGameplayStatics::GetPlayerPawn(World,0)==Sa);
   const FVector Spot(1200,-300,150);
   auto* Start=World->SpawnActor<AVTGSubStageStart>(AVTGSubStageStart::StaticClass(),FTransform(FRotator(0,90,0),Spot),Spawn);
   Start->SubStage=TEXT("L5.Corridor");
   auto* Off=World->SpawnActor<AVTGSubStageStart>(AVTGSubStageStart::StaticClass(),FTransform(FVector(-999,0,0)),Spawn);
   Off->SubStage=TEXT("L5.Corridor");Off->bEnabled=false;                       // switched off: never used
   auto Reset=[&]{Sa->SetActorLocationAndRotation(FVector::ZeroVector,FRotator::ZeroRotator);PC->SetControlRotation(FRotator::ZeroRotator);};
   auto Enter=[&](const FVTGLevelProgressRecord* Record){
    auto* Probe=Place(World,TEXT("ProbeInitiate"));
    if(Record)Probe->RestoreLevelProgress(*Record);
    Probe->DispatchBeginPlay();Pump(World,4);
    check(Probe->Initiates==1);
   };
   FVTGLevelProgressRecord AtCorridor;AtCorridor.SubStage=TEXT("L5.Corridor");

   Reset();Enter(&AtCorridor);                                                  // load at the sub-stage
   check(Sa->GetActorLocation().Equals(Spot,1.f));
   check(FMath::IsNearlyEqual(Sa->GetActorRotation().Yaw,90.f,.5f));
   check(FMath::IsNearlyEqual(PC->GetControlRotation().Yaw,90.f,.5f));          // the camera turns too

   Reset();Enter(nullptr);                                                      // normal arrival
   check(Sa->GetActorLocation().IsNearlyZero(1.f));
   Start->bEnabled=false;Reset();Enter(&AtCorridor);                            // only start switched off
   check(Sa->GetActorLocation().IsNearlyZero(1.f));                             // stays where the save had her
   Start->bEnabled=true;
   FVTGLevelProgressRecord Resume=AtCorridor;Resume.EncounterResumeEvent=TEXT("ProbeResume");
   Reset();Enter(&Resume);                                                      // combat checkpoint: its own respawn
   check(Sa->GetActorLocation().IsNearlyZero(1.f));
   FVTGLevelProgressRecord Elsewhere;Elsewhere.SubStage=TEXT("L5.NoMarker");
   Reset();Enter(&Elsewhere);                                                   // no marker for it
   check(Sa->GetActorLocation().IsNearlyZero(1.f));

   // ---- Gone In Sub-Stages: a smart actor listing the loaded sub-stage removes itself, unsaved --
   // A throwaway Blueprint with the same variable the five smart actor Blueprints carry.
   UBlueprint* SmartBP=FKismetEditorUtilities::CreateBlueprint(AActor::StaticClass(),GetTransientPackage(),TEXT("BPA_GoneInProbe"),BPTYPE_Normal,UBlueprint::StaticClass(),UBlueprintGeneratedClass::StaticClass());
   FEdGraphPinType Names;Names.PinCategory=UEdGraphSchema_K2::PC_Name;Names.ContainerType=EPinContainerType::Array;
   check(FBlueprintEditorUtils::AddMemberVariable(SmartBP,AVTGSubStageStart::GoneInSubStagesProperty,Names));
   FKismetEditorUtilities::CompileBlueprint(SmartBP,EBlueprintCompileOptions::SkipGarbageCollection);
   auto* List=FindFProperty<FArrayProperty>(SmartBP->GeneratedClass,AVTGSubStageStart::GoneInSubStagesProperty);check(List);
   auto PlaceSmart=[&](TArray<FName> Gone){
    AActor* Actor=World->SpawnActor<AActor>(SmartBP->GeneratedClass,FTransform::Identity,Spawn);check(Actor);
    *List->ContainerPtrToValuePtr<TArray<FName>>(Actor)=MoveTemp(Gone);
    return Actor;
   };
   AActor* PassedTrigger=PlaceSmart({TEXT("L5.Corridor"),TEXT("L5.Boss")});   // used up before the corridor
   AActor* LaterTrigger=PlaceSmart({TEXT("L5.Boss")});                         // still ahead in the corridor
   AActor* PlainTrigger=PlaceSmart({});                                         // nothing filled in
   Reset();Enter(nullptr);                                                      // normal arrival: nobody goes
   check(IsValid(PassedTrigger)&&IsValid(LaterTrigger)&&IsValid(PlainTrigger));
   Reset();Enter(&AtCorridor);
   check(!IsValid(PassedTrigger)&&IsValid(LaterTrigger)&&IsValid(PlainTrigger));
   check(PassedTrigger->ActorHasTag(UVTGSaveCoordinator::NoSaveDestroyTag));    // the save does not record it
   check(AVTGSubStageStart::RemoveActorsGoneIn(World,NAME_None)==0);
  }

  World->DestroyWorld(false);GEngine->DestroyWorldContext(World);
  UE_LOG(LogTemp,Display,TEXT("SUB-STAGE START PASS: loading at a sub-stage puts the possessed pawn on its enabled VTG Sub-Stage Start, body and control rotation facing its yaw; a normal arrival, a combat checkpoint resume, a sub-stage with no marker, and a marker switched off all leave her where she was; an actor whose Gone In Sub-Stages lists the loaded sub-stage removes itself without being saved, while one listing only later sub-stages, one with an empty list, and every actor on a normal arrival stay."));
  UE_LOG(LogTemp,Display,TEXT("HARD INITIATE PASS: fires exactly once per level entry and not during BeginPlay; fires on a checkpoint resume that skips OnStageBegin, reporting DidEnterFromLoad; an unset name is a clean opt-out; a missing or parameterised name is refused rather than called; RunHardInitiate drives it by hand without disarming the one-shot; a sub-stage is recorded even when no autosave can be scheduled, rides the progress record, is readable by the time the hard initiate runs, and reads as None out of a save written before it existed. Not covered here: ordering against a live save restore's OnSlotLoaded, which needs the real coordinator."));
  return 0;
 }
};
