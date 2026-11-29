#include "VTGFakeManualSaveCheckCommandlet.h"
#include "Save/VTGSaveCoordinator.h"
#include "UI/VTGTerminalSaveLibrary.h"
#include "UI/VTGTerminalWidget.h"
#include "UI/VTGSequenceSkipSubsystem.h"
#include "NarrativeComponent.h"
#include "NarrativeUIInputComponent.h"
#include "NarrativeSaveGame.h"
#include "Dialogue.h"
#include "Engine/GameInstance.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "Framework/Application/SlateApplication.h"
#include "Interfaces/ISlateRHIRendererModule.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "MovieScene.h"
#include "Tracks/MovieSceneAudioTrack.h"
#include "Tracks/MovieSceneSubTrack.h"
#include "Sections/MovieSceneAudioSection.h"
#include "Sections/MovieSceneSubSection.h"
#include "Channels/MovieSceneChannelProxy.h"
#include "MovieSceneTracksComponentTypes.h"
#include "EntitySystem/BuiltInComponentTypes.h"
#include "EntitySystem/MovieSceneEntitySystemLinker.h"
#include "EntitySystem/MovieSceneEntitySystemTask.h"
#include "EntitySystem/MovieSceneInstanceRegistry.h"
#include "EntitySystem/MovieSceneSequenceInstance.h"
#include "Evaluation/MovieSceneEvaluationTemplateInstance.h"
#include "Sound/SoundWave.h"

struct FVTGFakeManualSaveRegression
{
 static void Run(UGameInstance* GI)
 {
  auto* S=NewObject<UVTGSaveCoordinator>(GI);S->CurrentRunId=FGuid::NewGuid();
  // Isolated QA indices, never normal player slots 0..11.
  const int32 Base=FMath::RandRange(100000,900000);S->AutoSaveSlot=Base;S->StoryAutoSaveSlot=Base+10;S->MaxSlots=Base+12;
  for(int32 I=0;I<12;++I)check(!UGameplayStatics::DoesSaveGameExist(S->ManifestSlotName(Base+I),0) && !UGameplayStatics::DoesSaveGameExist(S->SaveSlotName(Base+I),0));
  auto Seed=[&](int32 Slot,int32 Order)
  {
   auto* Data=NewObject<UVTGSaveGame>();Data->Meta.SlotIndex=Slot;Data->Meta.RunId=S->CurrentRunId;Data->Meta.bIsValid=true;
   Data->Meta.LevelName=TEXT("L2Bar");Data->Meta.Stage=FName(*FString::Printf(TEXT("Stage_%d"),Order));Data->Meta.SaveTimeUtc=FDateTime(2026,1,Order);
   Data->PlayerData={uint8(Order),42};Data->bHasPlayerTransform=true;Data->PlayerTransform.SetLocation(FVector(Order,123,456));
   Data->bHasTerminalHealth=true;Data->TerminalHealth=Order;Data->PersistentInts.Add(TEXT("Snapshot"),Order);Data->ProgressByMap.Add(TEXT("PreviousMap"));
   check(UGameplayStatics::SaveGameToSlot(Data,S->SaveSlotName(Slot),0));auto* M=NewObject<UVTGSlotManifest>();M->Meta=Data->Meta;check(UGameplayStatics::SaveGameToSlot(M,S->ManifestSlotName(Slot),0));
   auto* N=NewObject<UNarrativeSaveGame>();N->MasterTaskList.Add(TEXT("fixture"),Order);check(UGameplayStatics::SaveGameToSlot(N,S->NarrativeSaveName(Slot),0));
   return Data;
  };
  Seed(Base,1);auto* Auto=Seed(Base+10,3);Seed(Base+11,2);FText Result;
  S->SetPersistentInt(TEXT("Snapshot"),999); // Current live progress must never enter a fake save.
  check(S->SaveFakeManualSlot(Base+1,Result));auto* Manual=S->ReadSlotSnapshot(Base+1);check(Manual);
  check(Manual->Meta.SourceAutoSlot==Base+10 && Manual->Meta.SlotIndex==Base+1 && Manual->Meta.SaveTimeUtc==Auto->Meta.SaveTimeUtc && Manual->Meta.bIsFakeManualSave);
  check(Manual->PlayerData==Auto->PlayerData && Manual->TerminalHealth==3 && Manual->PersistentInts[TEXT("Snapshot")]==3 && Manual->ProgressByMap.Contains(TEXT("PreviousMap")));
  auto* CopiedNarrative=CastChecked<UNarrativeSaveGame>(UGameplayStatics::LoadGameFromSlot(S->ReadNarrativeSaveName(Base+1),0));check(CopiedNarrative->MasterTaskList[TEXT("fixture")]==3);
  check(!S->ReadSlotSnapshot(Base+10)->Meta.bIsFakeManualSave && S->ReadSlotSnapshot(Base+10)->Meta.SlotIndex==Base+10);
  Seed(Base,4);check(S->ReadSlotSnapshot(Base+1)->TerminalHealth==3); // Source rotation cannot mutate a manual copy.
  const FString OldPayload=S->ReadSlotManifest(Base+1)->PayloadSaveName;
#if WITH_DEV_AUTOMATION_TESTS
  for(const FString& Failure:{TEXT("payload"),TEXT("narrative"),TEXT("previous"),TEXT("manifest")})
  {
   S->FakeSaveFailWriteForTest=[&,Failure](const FString& Name)
   {
    if(Failure==TEXT("manifest"))return Name==S->ManifestSlotName(Base+1);
    if(Failure==TEXT("previous"))return Name.EndsWith(TEXT("_Previous"));
    if(Failure==TEXT("narrative"))return Name.EndsWith(TEXT("_Narrative"));
    return Name.StartsWith(TEXT("VTG_Manual_")) && !Name.EndsWith(TEXT("_Narrative"));
   };
   check(!S->SaveFakeManualSlot(Base+1,Result));check(S->ReadSlotSnapshot(Base+1)->TerminalHealth==3 && S->ReadSlotManifest(Base+1)->PayloadSaveName==OldPayload);
  }
  S->FakeSaveFailWriteForTest=nullptr;
#endif
  check(S->SaveFakeManualSlot(Base+1,Result));check(S->ReadSlotSnapshot(Base+1)->TerminalHealth==4);
  const FString OrphanPayload=S->ReadSlotManifest(Base+1)->PayloadSaveName;
  const FString OrphanNarrative=S->ReadSlotManifest(Base+1)->NarrativePayloadSaveName;
  // An unreadable primary index recovers the previous complete snapshot, including its Narrative payload.
  check(UGameplayStatics::SaveGameToSlot(NewObject<UVTGSaveGame>(),S->ManifestSlotName(Base+1),0));
  check(S->ReadSlotSnapshot(Base+1)->TerminalHealth==3 && S->DoesSlotExist(Base+1));
  check(CastChecked<UNarrativeSaveGame>(UGameplayStatics::LoadGameFromSlot(S->ReadNarrativeSaveName(Base+1),0))->MasterTaskList[TEXT("fixture")]==3);
  // Corrupt Narrative in the newest auto must select the next complete autosave.
  Seed(Base+11,5);check(UGameplayStatics::SaveGameToSlot(NewObject<UVTGSlotManifest>(),S->NarrativeSaveName(Base+11),0));
  check(S->SaveFakeManualSlot(Base+2,Result));check(S->ReadSlotSnapshot(Base+2)->TerminalHealth==4);
  auto* Legacy=Seed(Base+11,6);Legacy->Meta.RunId.Invalidate();check(UGameplayStatics::SaveGameToSlot(Legacy,S->SaveSlotName(Base+11),0));
  auto* LegacyManifest=NewObject<UVTGSlotManifest>();LegacyManifest->Meta=Legacy->Meta;check(UGameplayStatics::SaveGameToSlot(LegacyManifest,S->ManifestSlotName(Base+11),0));
  check(S->ReadSlotSnapshot(Base+11) && !S->ReadSlotSnapshot(Base+11)->Meta.RunId.IsValid());
  check(S->SaveFakeManualSlot(Base+2,Result) && S->ReadSlotSnapshot(Base+2)->TerminalHealth==4);
  const FGuid Run=S->CurrentRunId;S->BeginNewGame();check(!S->SaveFakeManualSlot(Base+2,Result));check(S->ReadSlotSnapshot(Base+2)->TerminalHealth==4);S->CurrentRunId=Run;
  // The archived true-save adapter remains callable and creates a fresh world snapshot.
  check(S->SaveTrueManualSlot(Base+3,Result));check(!S->ReadSlotSnapshot(Base+3)->Meta.bIsFakeManualSave && S->ReadSlotSnapshot(Base+3)->PersistentInts.FindRef(TEXT("Snapshot"))==0); // BeginNewGame cleared live flags.
  // Delete owned QA generations plus fixed-format fixture files; no real save slots are touched.
  for(int32 I=0;I<12;++I)S->DeleteSlot(Base+I);
  UGameplayStatics::DeleteGameInSlot(OrphanPayload,0);UGameplayStatics::DeleteGameInSlot(OrphanNarrative,0);
  UE_LOG(LogTemp,Display,TEXT("PLAYER_SAFETY PASS fake save: newest complete autosave, immutable world/Narrative copies, four write-failure rollbacks, previous-index recovery, run isolation, archived true-save adapter"));
 }
};

struct FVTGInputAudioSaveRegression
{
 static void Run(UGameInstance* GI)
 {
  using namespace UE::MovieScene;
  auto* W=GI->GetWorld();auto* PC=W->SpawnActor<APlayerController>();W->AddController(PC);auto* Pawn=W->SpawnActor<ACharacter>();PC->Possess(Pawn);
  check(UVTGTerminalSaveLibrary::CanUseTerminalInput(Pawn));
  auto* N=NewObject<UNarrativeComponent>(PC);N->RegisterComponent();N->CurrentDialogue=NewObject<UDialogue>(N);
  check(!UVTGTerminalSaveLibrary::CanUseTerminalInput(Pawn) && !UVTGTerminalSaveLibrary::TryAcceptTerminalInput(Pawn));N->CurrentDialogue=nullptr;
  auto* Input=UNarrativeUIInputComponent::GetOrCreate(PC);auto* Modal=NewObject<UNarrativeSaveGame>(PC);Input->Acquire(Modal);
  check(!UVTGTerminalSaveLibrary::CanUseTerminalInput(Pawn));Input->Release(Modal);
  auto* Terminal=NewObject<UVTGTerminalWidget>(PC);Input->Acquire(Terminal);check(UVTGTerminalSaveLibrary::CanUseTerminalInput(Pawn));Input->Release(Terminal);
  auto Make=[&](){auto* Seq=NewObject<ULevelSequence>(W);Seq->Initialize();Seq->GetMovieScene()->SetTickResolutionDirectly(FFrameRate(24,1));Seq->GetMovieScene()->SetPlaybackRange(0,240);return Seq;};
  auto* Root=Make();auto* Child=Make();auto* Sound=NewObject<USoundWave>(W);Sound->Duration=10;
  auto Audio=[&](ULevelSequence* Seq,float Volume){auto* T=Seq->GetMovieScene()->AddTrack<UMovieSceneAudioTrack>();auto* A=CastChecked<UMovieSceneAudioSection>(T->CreateNewSection());A->SetSound(Sound);A->SetRange(TRange<FFrameNumber>(0,240));A->GetChannelProxy().GetChannel<FMovieSceneFloatChannel>(0)->SetDefault(Volume);T->AddSection(*A);return A;};
  auto* RootAudio=Audio(Root,.8f);auto* ChildAudio=Audio(Child,.4f);auto* SubTrack=Root->GetMovieScene()->AddTrack<UMovieSceneSubTrack>();auto* Sub=NewObject<UMovieSceneSubSection>(SubTrack);Sub->SetSequence(Child);Sub->SetRange(TRange<FFrameNumber>(0,240));SubTrack->AddSection(*Sub);
  ALevelSequenceActor* Actor=nullptr;auto* P1=ULevelSequencePlayer::CreateLevelSequencePlayer(W,Root,FMovieSceneSequencePlaybackSettings(),Actor);auto* P2=ULevelSequencePlayer::CreateLevelSequencePlayer(W,Root,FMovieSceneSequencePlaybackSettings(),Actor);
  auto* Skip=GI->GetSubsystem<UVTGSequenceSkipSubsystem>();
  auto Evaluate=[&](int32 Frame,bool Muted)
  {
   P1->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(FFrameTime(Frame),EUpdatePositionMethod::Jump));P2->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(FFrameTime(Frame),EUpdatePositionMethod::Jump));
   auto* Linker=P1->GetEvaluationTemplate().GetEntitySystemLinker();int32 Count=0;
   FEntityTaskBuilder().Read(FBuiltInComponentTypes::Get()->InstanceHandle).Read(FMovieSceneTracksComponentTypes::Get()->Audio).Read(FBuiltInComponentTypes::Get()->DoubleResult[0]).Iterate_PerEntity(&Linker->EntityManager,[&](FInstanceHandle H,const FMovieSceneAudioComponentData& A,double Volume)
   {
    auto* Player=Linker->GetInstanceRegistry()->GetInstance(H).GetPlayer()->AsUObject();if(Player!=P1 && Player!=P2)return;
    const double Base=A.Section==RootAudio?.8:.4;check(A.Section==RootAudio || A.Section==ChildAudio);
    check(FMath::IsNearlyEqual(Volume,Player==P1 && Muted?0.:Base,.0001));++Count;
   });check(Count==4);
  };
  Evaluate(1,false);Skip->Targets.Add(P1);Skip->Phase=UVTGSequenceSkipSubsystem::EPhase::FadeToBlack;Evaluate(2,false);
  Skip->Phase=UVTGSequenceSkipSubsystem::EPhase::FastForward;Evaluate(3,true);Skip->Cancel();Evaluate(4,false);
  P1->Play();check(!UVTGTerminalSaveLibrary::CanUseTerminalInput(Pawn));P1->Stop();check(UVTGTerminalSaveLibrary::CanUseTerminalInput(Pawn));P2->Stop();
  UE_LOG(LogTemp,Display,TEXT("PLAYER_SAFETY PASS Tab gate: dialogue/modal/cutscene blocked, terminal owner/gameplay allowed; accelerated player root+child audio muted, same-asset other player unaffected, cancel restores gain"));
 }
};

UVTGFakeManualSaveCheckCommandlet::UVTGFakeManualSaveCheckCommandlet(){IsEditor=true;IsClient=false;IsServer=false;LogToConsole=true;}
int32 UVTGFakeManualSaveCheckCommandlet::Main(const FString&)
{
 if(!FSlateApplication::IsInitialized())FSlateApplication::InitializeAsStandaloneApplication(FModuleManager::LoadModuleChecked<ISlateRHIRendererModule>(TEXT("SlateRHIRenderer")).CreateSlateRHIRenderer());
 auto* GI=NewObject<UGameInstance>(GEngine);GI->AddToRoot();GI->InitializeStandalone();
 FVTGFakeManualSaveRegression::Run(GI);FVTGInputAudioSaveRegression::Run(GI);
 auto* W=GI->GetWorld();GI->Shutdown();W->DestroyWorld(false);GEngine->DestroyWorldContext(W);GI->RemoveFromRoot();return 0;
}
