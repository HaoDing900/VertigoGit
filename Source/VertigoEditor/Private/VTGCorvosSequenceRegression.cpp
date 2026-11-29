#include "VTGNoteInputTestFixture.h"
#include "UI/VTGSequenceDialogue.h"
#include "NarrativeUIInputComponent.h"
#include "NarrativeComponent.h"
#include "NarrativeEvent.h"
#include "DialogueBlueprint.h"
#include "DialogueBlueprintGeneratedClass.h"
#include "DialogueSM.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "GameFramework/Character.h"
#include "Components/SkeletalMeshComponent.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "MovieScene.h"
#include "UObject/UnrealType.h"
#include "Quests/VTGEnsureQuestStateEvent.h"
#include "Quest.h"
#include "QuestSM.h"
#include "NarrativeDataTask.h"
#include "VTGClinicFix.h"

bool VTGVerifyCorvosSequenceRegression()
{
 TGuardValue<bool> Scripts(GAllowActorScriptExecutionInEditor,true);
 auto Expect=[](bool OK,const TCHAR* Label){checkf(OK,TEXT("%s"),Label);UE_LOG(LogTemp,Display,TEXT("CORVOS_REGRESSION PASS %s"),Label);};
 const auto Init=UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
 auto* W=UWorld::CreateWorld(EWorldType::Game,false,TEXT("CorvosSequenceRegression"),nullptr,true,ERHIFeatureLevel::Num,&Init);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
 auto* GI=NewObject<UGameInstance>();W->SetGameInstance(GI);GEngine->GetWorldContextFromWorldChecked(W).OwningGameInstance=GI;GI->Init();
 FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 auto* SaClass=LoadClass<ACharacter>(nullptr,TEXT("/Game/ThirdPerson/Blueprints/BP_Player_Sa.BP_Player_Sa_C"));auto* CorvosClass=LoadClass<ACharacter>(nullptr,TEXT("/Game/Characters/NPC/Corvos/BP_Corvos_NPC.BP_Corvos_NPC_C"));check(SaClass && CorvosClass);
 auto* Sa=W->SpawnActor<ACharacter>(SaClass,FTransform::Identity,Spawn);auto* Corvos=W->SpawnActor<ACharacter>(CorvosClass,FTransform::Identity,Spawn);check(Sa && Corvos);
 auto* PC=W->SpawnActor<AVTGPlayerController>();PC->Possess(Sa);W->AddController(PC);
 auto* N=Sa->FindComponentByClass<UNarrativeComponent>();check(N);auto* Current=FindFProperty<FObjectPropertyBase>(N->GetClass(),TEXT("CurrentDialogue"));check(Current);
 auto Begin=[&](){auto* D=NewObject<UVTGNoteInputTestDialogue>(N);D->OwningComp=N;D->bCanBeExited=false;Current->SetObjectPropertyValue_InContainer(N,D);D->Start(PC);return D;};
 auto* BP=LoadObject<UDialogueBlueprint>(nullptr,TEXT("/Game/Narrative/Dialogues/Levels/L3PoliceStation/L3PoliceStation_Still"));check(BP);
 auto* Template=CastChecked<UDialogueBlueprintGeneratedClass>(BP->GeneratedClass)->GetDialogueTemplate();UDialogueNode* Node=nullptr;
 for(auto* Item:Template->GetNodes())if(Item->GetID()==TEXT("L3PoliceStation_Still_DialogueNode_NPC_6"))Node=Item;check(Node);
 UNarrativeEvent* EventTemplate=nullptr;for(auto* E:Node->Events)if(E && E->GetClass()->GetName()==TEXT("1PlayLevelSequence_C"))EventTemplate=E;check(EventTemplate);
 auto* Sequence=LoadObject<ULevelSequence>(nullptr,TEXT("/Game/LevelNSequence/In_Level/L3PoliceStation/NLS_L3_CorvosConv_SaApproach"));check(Sequence);
 auto* SequenceProperty=FindFProperty<FObjectPropertyBase>(EventTemplate->GetClass(),TEXT("Level Sequence"));check(SequenceProperty);
 Expect(SequenceProperty->GetObjectPropertyValue_InContainer(EventTemplate)==Sequence,TEXT("Actual Corvos NPC_6 uses 1PlayLevelSequence with the reported SaApproach asset"));
 // Bind this process's actors in memory only. No map, Sequence or dialogue asset is saved.
 for(int32 I=0;I<Sequence->GetMovieScene()->GetPossessableCount();++I)
 {
  auto& B=Sequence->GetMovieScene()->GetPossessable(I);
  if(B.GetParent().IsValid())continue;
  AActor* Actor=B.GetPossessedObjectClass()==SaClass?Sa:B.GetPossessedObjectClass()==CorvosClass?Corvos:nullptr;
  if(Actor){Sequence->UnbindPossessableObjects(B.GetGuid());Sequence->BindPossessableObject(B.GetGuid(),*Actor,W);}
 }
 auto* D=Begin();Expect(PC->IsMoveInputIgnored() && PC->IsLookInputIgnored(),TEXT("Dialogue owns player movement/look input before its event starts"));
 auto* Event=DuplicateObject<UNarrativeEvent>(EventTemplate,D);Event->ExecuteEvent(Sa,PC,N);
 auto* Player=N->GetDialogueLevelSequencePlayer();auto* Actor=Player?Cast<ALevelSequenceActor>(Player->GetOuter()):nullptr;
 Expect(Player && Actor && Player->IsPlaying() && N->GetCurrentDialogue()==D,TEXT("Actual Narrative event starts Corvos Sequence without exiting its owning dialogue"));
 Expect(Actor->ActorHasTag(TEXT("Narrative.DialogueShot")) && !UVTGSequenceDialogueGate::ShouldEndDialogue(Actor),TEXT("Narrative event player is protected before the entry hook can fire"));
 Actor->Tags.Add(UVTGSequenceDialogueGate::EndDialogueTag);
 Expect(!UVTGSequenceDialogueGate::ShouldEndDialogue(Actor),TEXT("Explicit exit opt-in cannot override Narrative sequence protection"));
 Actor->Tags.Remove(TEXT("Narrative.DialogueShot"));
 Expect(!UVTGSequenceDialogueGate::ShouldEndDialogue(Actor),TEXT("Authoritative Narrative player ownership protects even a missing tag"));
 for(int I=0;I<25;++I)Player->Update(1.f/30.f);
 Expect(Player->IsPlaying() && Player->GetCurrentTime().AsSeconds()>.7 && N->GetCurrentDialogue()==D,TEXT("Corvos Sequence is still playing partway through instead of being torn down"));
 Expect(PC->IsMoveInputIgnored() && PC->IsLookInputIgnored(),TEXT("Player control remains locked during the approach animation"));
 N->StopDialogueLevelSequence();Expect(N->GetCurrentDialogue()==D && PC->IsMoveInputIgnored(),TEXT("Stopping only the owned Sequence does not end its parent dialogue or release its input"));
 auto* Direct=N->PlayDialogueLevelSequence(Sequence,false,false,1,0,true,false,0,false);check(Direct);
 Expect(N->GetCurrentDialogue()==D && Direct->IsPlaying(),TEXT("Direct Narrative-component playback uses the same protected ownership path"));
 const double Duration=Direct->GetDuration().AsSeconds();
 Direct->Update(float(Duration+.1));
 Expect(!Direct->IsPlaying() && N->GetCurrentDialogue()==D,TEXT("Full Corvos Sequence can finish naturally without prematurely terminating its dialogue"));
 N->ForceExitDialogue();Expect(!N->GetCurrentDialogue() && !N->GetDialogueLevelSequencePlayer(),TEXT("Explicit Force Exit still cleans up its dialogue-owned Sequence"));
 // External cutscenes default OFF and require explicit opt-in.
 D=Begin();auto* External=NewObject<ULevelSequence>(W);External->Initialize();External->GetMovieScene()->SetPlaybackRange(0,240000);
 ALevelSequenceActor* ExternalActor=nullptr;auto* ExternalPlayer=ULevelSequencePlayer::CreateLevelSequencePlayer(W,External,FMovieSceneSequencePlaybackSettings(),ExternalActor);check(ExternalPlayer);
 Expect(!UVTGSequenceDialogueGate::ShouldEndDialogue(ExternalActor),TEXT("External cutscene defaults OFF"));ExternalPlayer->Play();
 Expect(N->GetCurrentDialogue()==D,TEXT("Default-OFF external cutscene preserves dialogue"));ExternalPlayer->Stop();
 ExternalActor->Tags.Add(UVTGSequenceDialogueGate::EndDialogueTag);ExternalPlayer->Play();
 Expect(!N->GetCurrentDialogue(),TEXT("External cutscene still force exits an old non-exitable dialogue"));ExternalPlayer->Stop();
 // The 185 branch keeps the original leave asset. Exercise Restore State:
 // hiding only inside the sequence would otherwise be undone at completion.
 auto* Leave=LoadObject<ULevelSequence>(nullptr,TEXT("/Game/LevelNSequence/In_Level/L3PoliceStation/NLS_L3_CorvosConv_CorvosLeave"));check(Leave);
 for(int32 I=0;I<Leave->GetMovieScene()->GetPossessableCount();++I)
 {
  auto& B=Leave->GetMovieScene()->GetPossessable(I);if(B.GetParent().IsValid())continue;
  AActor* Bound=B.GetPossessedObjectClass()==CorvosClass?Corvos:B.GetPossessedObjectClass()==SaClass?Sa:nullptr;
  if(Bound){Leave->UnbindPossessableObjects(B.GetGuid());Leave->BindPossessableObject(B.GetGuid(),*Bound,W);}
 }
 Corvos->SetActorHiddenInGame(false);
 FMovieSceneSequencePlaybackSettings LeaveSettings;LeaveSettings.bRestoreState=true;
 ALevelSequenceActor* LeaveActor=nullptr;auto* LeavePlayer=ULevelSequencePlayer::CreateLevelSequencePlayer(W,Leave,LeaveSettings,LeaveActor);
 UVTGSequenceDialogueGate::Install(LeaveActor);LeavePlayer->Play();
 const double LeaveDuration=LeavePlayer->GetDuration().AsSeconds();
 for(int I=0;I<int(LeaveDuration*60)+3;++I)LeavePlayer->Update(1.f/60.f);
 Expect(!LeavePlayer->IsPlaying() && Corvos->IsHidden(),TEXT("Corvos stays hidden in the same completion frame even with Restore State enabled"));
 for(const auto& Case:TArray<TPair<FString,bool>>{{TEXT("NLS_L3_CorvosConv_CorvosLeave_Signed"),false},{TEXT("NLS_L3_CorvosStairsLookBack_Signed"),true}})
 {
  auto* Clip=LoadObject<ULevelSequence>(nullptr,*(TEXT("/Game/LevelNSequence/In_Level/L3PoliceStation/")+Case.Key));check(Clip);
  for(int I=0;I<Clip->GetMovieScene()->GetPossessableCount();++I)
  {
   auto& B=Clip->GetMovieScene()->GetPossessable(I);if(B.GetParent().IsValid())continue;
   AActor* Bound=B.GetPossessedObjectClass()==CorvosClass?Corvos:B.GetPossessedObjectClass()==SaClass?Sa:nullptr;
   if(Bound){Clip->UnbindPossessableObjects(B.GetGuid());Clip->BindPossessableObject(B.GetGuid(),*Bound,W);}
  }
  Corvos->SetActorHiddenInGame(true);FMovieSceneSequencePlaybackSettings Settings;Settings.bRestoreState=false;
  ALevelSequenceActor* ClipActor=nullptr;auto* ClipPlayer=ULevelSequencePlayer::CreateLevelSequencePlayer(W,Clip,Settings,ClipActor);UVTGSequenceDialogueGate::Install(ClipActor);
  ClipPlayer->Play();ClipPlayer->Update(1.f/60.f);
  Expect(!Corvos->IsHidden(),TEXT("Signed branch reveals Corvos with the evaluated sequence pose"));
  for(int I=0;I<int(ClipPlayer->GetDuration().AsSeconds()*60)+3;++I)ClipPlayer->Update(1.f/60.f);
  Expect(Corvos->IsHidden()==Case.Value,TEXT("171 remains visible until 172; 174 hides on sequence completion"));
  if(!Case.Value){Corvos->SetActorHiddenInGame(true);Corvos->SetActorLocation(FVector(200,300,100));Expect(Corvos->IsHidden(),TEXT("172 resets location B only after hiding Corvos"));}
 }
 UDialogueNode* FinishNode=nullptr;for(auto* Item:Template->GetNodes())if(Item->GetID().ToString().EndsWith(TEXT("NPC_146")))FinishNode=Item;
 Expect(FinishNode && FinishNode->bCallBoundEventOnFinish,TEXT("146 cleanup is finish-phase so its start-phase quest event retains a component"));
 auto* QuestEvent=Cast<UVTGEnsureQuestStateEvent>(FinishNode->Events[0]);check(QuestEvent);
 N->BeginQuest(QuestEvent->Quest,TEXT("QuestState_1"));
 QuestEvent->ExecuteEvent(Sa,PC,N);
 auto* Quest=N->GetQuestInstance(QuestEvent->Quest);
 Expect(Quest && Quest->GetCurrentState() && Quest->GetCurrentState()->GetID()==TEXT("QuestState_2"),TEXT("146 reaches actual QuestState_2 from the existing police quest"));
 Expect(QuestEvent->GetQuestStateOptions().Contains(TEXT("QuestState_2")),TEXT("Quest State dropdown uses actual IDs"));
 if(auto* Later=Quest->GetState(TEXT("QuestState_3")))
 {
  struct FStateArgs{UQuestState* NewState;};FStateArgs Args{Later};Quest->ProcessEvent(Quest->FindFunctionChecked(TEXT("EnterState")),&Args);
  Expect(Quest->GetCurrentState()==Later,TEXT("Police regression starts from actual later State 3"));
  QuestEvent->ExecuteEvent(Sa,PC,N);
  Expect(Quest->GetCurrentState()->GetID()==TEXT("QuestState_2"),TEXT("Explicit police request 2 returns from state 3 even when state 2 was previously reached"));
 }
 auto* ClinicBP=LoadObject<UDialogueBlueprint>(nullptr,TEXT("/Game/Narrative/Dialogues/Levels/L5Clinic/L5Clinic_Still"));check(ClinicBP);
 auto* ClinicTemplate=CastChecked<UDialogueBlueprintGeneratedClass>(ClinicBP->GeneratedClass)->GetDialogueTemplate();
 UDialogueNode* ClinicNode=nullptr;for(auto* Item:ClinicTemplate->GetNodes())if(Item->GetID().ToString().EndsWith(TEXT("NPC_356")))ClinicNode=Item;check(ClinicNode);
 auto* ClinicEvent=Cast<UVTGEnsureQuestStateEvent>(ClinicNode->Events[0]);check(ClinicEvent);
 Expect(ClinicEvent->StateID==TEXT("QuestState_3"),TEXT("Clinic NPC_356 configured for actual state ID 3"));
 ClinicEvent->ExecuteEvent(Sa,PC,N);auto* Clinic=N->GetQuestInstance(ClinicEvent->Quest);
 Expect(Clinic && Clinic->GetCurrentState()->GetID()==TEXT("QuestState_3"),TEXT("Clinic 356 starts at 3 and does not immediately advance to 6"));
 ClinicEvent->ExecuteEvent(Sa,PC,N);
 Expect(Clinic->GetCurrentState()->GetID()==TEXT("QuestState_3"),TEXT("Clinic repeated event preserves state 3"));
 UDialogueNode* ButtonNode=nullptr;for(auto* Item:ClinicTemplate->GetNodes())if(Item->GetID().ToString().EndsWith(TEXT("NPC_232")))ButtonNode=Item;check(ButtonNode);
 auto* ButtonEvent=CastChecked<UVTGEnsureQuestStateEvent>(ButtonNode->Events[0]);ButtonEvent->ExecuteEvent(Sa,PC,N);
 Expect(ButtonEvent->StateID==TEXT("QuestState_3") && Clinic->GetCurrentState()->GetID()==TEXT("QuestState_3"),TEXT("Clinic 232 button reminder keeps objective active instead of succeeding quest"));
 UVTGClinicButtonEvent::CompleteExamButtonObjective(N);
 Expect(Clinic->GetCurrentState()->GetID()==TEXT("QuestState_6") && Clinic->GetQuestCompletion()==EQuestCompletion::QC_Succeded,TEXT("Clinic button task, not dialogue 356 or 232, completes branch 78 into state 6"));
 ClinicEvent->ExecuteEvent(Sa,PC,N);
 Expect(Clinic->GetCurrentState()->GetID()==TEXT("QuestState_6"),TEXT("Clinic completed quest remains completed on dialogue replay"));
 GI->Shutdown();W->DestroyWorld(false);GEngine->DestroyWorldContext(W);return true;
}
