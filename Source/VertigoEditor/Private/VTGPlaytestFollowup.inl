#include "DialogueBlueprint.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "MovieSceneSection.h"
#include "K2Node_VariableGet.h"
#include "NarrativeDataTask.h"
#include "Quests/VTGEnsureQuestStateEvent.h"

namespace PlaytestFollowup
{
void Backup(UObject* Asset)
{
 const FString File=FPackageName::LongPackageNameToFilename(Asset->GetOutermost()->GetName(),FPackageName::GetAssetPackageExtension());
 const FString Dest=FPaths::ProjectSavedDir()/TEXT("QA/FollowupBefore")/(Asset->GetName()+TEXT(".uasset"));
 IFileManager::Get().MakeDirectory(*FPaths::GetPath(Dest),true);
 if(IFileManager::Get().FileExists(*File) && !IFileManager::Get().FileExists(*Dest))check(IFileManager::Get().Copy(*Dest,*File)==COPY_OK);
}
void Save(UObject* Asset)
{
 FSavePackageArgs Args;Args.TopLevelFlags=RF_Public|RF_Standalone;
 const FString File=FPackageName::LongPackageNameToFilename(Asset->GetOutermost()->GetName(),FPackageName::GetAssetPackageExtension());
 check(UPackage::SavePackage(Asset->GetOutermost(),Asset,*File,Args));
}
UDialogueNode* Node(UDialogue* D,const TCHAR* Suffix)
{for(auto* N:D->GetNodes())if(N->GetID().ToString().EndsWith(Suffix))return N;checkNoEntry();return nullptr;}
void Visibility(ULevelSequence* Sequence,bool HideAtEnd,bool Verify)
{
 auto* Scene=Sequence->GetMovieScene();int Count=0;
 for(const auto& Binding:Scene->GetBindings())
 {
  auto* P=Scene->FindPossessable(Binding.GetObjectGuid());
  if(!P || !P->GetPossessedObjectClass() || !P->GetPossessedObjectClass()->GetName().Contains(TEXT("Corvos")))continue;
  ++Count;auto* Track=Scene->FindTrack<UMovieSceneVisibilityTrack>(Binding.GetObjectGuid(),TEXT("bHidden"));
  if(!Verify)
  {
   if(!Track){Track=Scene->AddTrack<UMovieSceneVisibilityTrack>(Binding.GetObjectGuid());Track->SetPropertyNameAndPath(TEXT("bHidden"),TEXT("bHidden"));}
   Track->RemoveAllAnimationData();auto* Section=CastChecked<UMovieSceneBoolSection>(Track->CreateNewSection());Track->AddSection(*Section);
   Section->SetRange(TRange<FFrameNumber>::All());Section->EvalOptions.CompletionMode=EMovieSceneCompletionMode::KeepState;
   auto& Channel=Section->GetChannel();Channel.SetDefault(true);Channel.GetData().AddKey(Scene->GetPlaybackRange().GetLowerBoundValue(),true);
   if(HideAtEnd)
   {
    const int32 Ticks=FMath::Max(1,FFrameRate::TransformTime(FFrameTime(1),Scene->GetDisplayRate(),Scene->GetTickResolution()).RoundToFrame().Value);
    Channel.GetData().AddKey(Scene->GetPlaybackRange().GetUpperBoundValue()-FFrameNumber(Ticks+1),false);
   }
  }
  check(Track);
  auto* Settings=Cast<UVTGSequenceSettings>(Sequence->GetAssetUserDataOfClass(UVTGSequenceSettings::StaticClass()));
  if(!Settings){check(!Verify);Settings=NewObject<UVTGSequenceSettings>(Sequence);Sequence->AddAssetUserData(Settings);}
  if(!Verify){Settings->HideActorBindingsOnFinish.Remove(Binding.GetObjectGuid());if(HideAtEnd)Settings->HideActorBindingsOnFinish.AddUnique(Binding.GetObjectGuid());}
  check(Settings->HideActorBindingsOnFinish.Contains(Binding.GetObjectGuid())==HideAtEnd);
  if(!HideAtEnd && !Verify)
   for(auto* BoundTrack:Binding.GetTracks())
    if(BoundTrack->GetClass()->GetName().Contains(TEXT("Transform")) || BoundTrack->GetClass()->GetName().Contains(TEXT("SkeletalAnimation")))
     for(auto* Section:BoundTrack->GetAllSections())Section->EvalOptions.CompletionMode=EMovieSceneCompletionMode::KeepState;
 }
 check(Count>0);
}
int32 Run(bool Verify)
{
 const FString TaskPath=TEXT("/Game/Narrative/Task/DataTask/DT_PlayedDialogue");
 auto* Task=LoadObject<UNarrativeDataTask>(nullptr,*TaskPath);
 if(!Task)
 {
  check(!Verify);auto* Package=CreatePackage(*TaskPath);Task=NewObject<UNarrativeDataTask>(Package,TEXT("DT_PlayedDialogue"),RF_Public|RF_Standalone);
  Task->TaskName=TEXT("PlayedDialogue");Task->ArgumentName=TEXT("Dialogue");Task->TaskCategory=TEXT("Dialogue");Task->TaskDescription=FText::AsCultureInvariant(TEXT("Dialogue completed"));
  FAssetRegistryModule::AssetCreated(Task);Save(Task);
 }
 check(Task->TaskName==TEXT("PlayedDialogue"));
 auto* Police=LoadObject<UDialogueBlueprint>(nullptr,TEXT("/Game/Narrative/Dialogues/Levels/L3PoliceStation/L3PoliceStation_Still"));check(Police);
 if(!Verify)Backup(Police);
 auto* D=Police->DialogueTemplate;
 // Its bound graph exits the dialogue; the start-phase quest event must run first.
 if(!Verify)Node(D,TEXT("NPC_146"))->bCallBoundEventOnFinish=true;
 check(Node(D,TEXT("NPC_146"))->bCallBoundEventOnFinish);
 auto* PoliceQuestEvent=CastChecked<UVTGEnsureQuestStateEvent>(Node(D,TEXT("NPC_146"))->Events[0]);
 if(!Verify){PoliceQuestEvent->StateID=TEXT("QuestState_2");PoliceQuestEvent->bForceRequestedState=true;}
 check(PoliceQuestEvent->StateID==TEXT("QuestState_2"));
 auto* Leave=LoadObject<ULevelSequence>(nullptr,TEXT("/Game/LevelNSequence/In_Level/L3PoliceStation/NLS_L3_CorvosConv_CorvosLeave"));check(Leave);
 const FString SignedPath=TEXT("/Game/LevelNSequence/In_Level/L3PoliceStation/NLS_L3_CorvosConv_CorvosLeave_Signed");
 auto* Signed=LoadObject<ULevelSequence>(nullptr,*SignedPath);
 if(!Signed){check(!Verify);auto* Package=CreatePackage(*SignedPath);Signed=DuplicateObject<ULevelSequence>(Leave,Package,TEXT("NLS_L3_CorvosConv_CorvosLeave_Signed"));Signed->SetFlags(RF_Public|RF_Standalone);FAssetRegistryModule::AssetCreated(Signed);}
 Visibility(Signed,false,Verify);if(!Verify)Save(Signed);
 auto* Event171=Node(D,TEXT("NPC_171"))->Events[0];
 auto* SeqField=FindFProperty<FObjectPropertyBase>(Event171->GetClass(),TEXT("Level Sequence"));check(SeqField);
 if(!Verify)SeqField->SetObjectPropertyValue_InContainer(Event171,Signed);
 check(SeqField->GetObjectPropertyValue_InContainer(Event171)==Signed);
 auto* Event174=Node(D,TEXT("NPC_174"))->Events[0];
 auto* Stairs=CastChecked<ULevelSequence>(SeqField->GetObjectPropertyValue_InContainer(Event174));if(!Verify)Backup(Stairs);
 Visibility(Stairs,true,Verify);if(!Verify)Save(Stairs);
 check(SeqField->GetObjectPropertyValue_InContainer(Node(D,TEXT("NPC_185"))->Events[0])==Leave);
 UEdGraph* G=Police->UbergraphPages[0];
 auto* Move=AlleyFix::Node(G,TEXT("K2Node_CallFunction_65"));
 if(Move->FindPinChecked(TEXT("execute"))->LinkedTo[0]->GetOwningNode()->NodeComment!=TEXT("VTG hide before Corvos resets to B"))
 {
  check(!Verify);auto* Hide=AlleyFix::Call(G,AActor::StaticClass()->FindFunctionByName(TEXT("SetActorHiddenInGame")),Move->NodePosX-250,Move->NodePosY);
  Hide->NodeComment=TEXT("VTG hide before Corvos resets to B");GetDefault<UEdGraphSchema_K2>()->TrySetDefaultValue(*Hide->FindPinChecked(TEXT("bNewHidden")),TEXT("true"));
  AlleyFix::Link(AlleyFix::Node(G,TEXT("K2Node_VariableGet_23"))->FindPinChecked(TEXT("Corvos")),Hide->FindPinChecked(TEXT("self")));
  auto Sources=Move->FindPinChecked(TEXT("execute"))->LinkedTo;Move->FindPinChecked(TEXT("execute"))->BreakAllPinLinks();
  for(auto* P:Sources)AlleyFix::Link(P,Hide->FindPinChecked(TEXT("execute")));AlleyFix::Link(Hide->FindPinChecked(TEXT("then")),Move->FindPinChecked(TEXT("execute")));
 }
 if(!Verify)check(AlleyFix::Save(Police));

 auto* Market=LoadObject<UBlueprint>(nullptr,TEXT("/Game/LevelNSequence/In_Level/L4BlackMarket/BPLM_BlackMarket"));check(Market);
 if(!Verify)Backup(Market);USimpleConstructionScript* SCS=Market->SimpleConstructionScript;
 auto* Component=SCS->FindSCSNode(TEXT("BeforeAdultEntryGate"));
 if(!Component)
 {
  check(!Verify);Component=SCS->CreateNode(UVTGLevelEntrySequenceComponent::StaticClass(),TEXT("BeforeAdultEntryGate"));SCS->AddNode(Component);
  FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Market);FKismetEditorUtilities::CompileBlueprint(Market,EBlueprintCompileOptions::SkipSave);
 }
 auto* Config=CastChecked<UVTGLevelEntrySequenceComponent>(Component->ComponentTemplate);
 if(!Verify){Config->bPlayOnBeginPlay=false;Config->bSkipOnSaveResume=false;Config->StartPolicy=EVTGEntryStartPolicy::WithLoadingReveal;}
 check(!Config->bPlayOnBeginPlay && !Config->bSkipOnSaveResume && Config->StartPolicy==EVTGEntryStartPolicy::WithLoadingReveal);
 G=Market->UbergraphPages[0];auto* Play=CastChecked<UK2Node_CallFunction>(AlleyFix::Node(G,TEXT("K2Node_CallFunction_77")));
 if(Play->FunctionReference.GetMemberName()!=TEXT("PlayEntryPlayer"))
 {
  check(!Verify);auto* Create=AlleyFix::Node(G,TEXT("K2Node_CallFunction_76"));auto* Bind=AlleyFix::Node(G,TEXT("K2Node_AssignDelegate_1"));
  Play->FindPinChecked(TEXT("self"))->BreakAllPinLinks();Play->SetFromFunction(UVTGLevelEntrySequenceComponent::StaticClass()->FindFunctionByName(TEXT("PlayEntryPlayer")));Play->ReconstructNode();
  AlleyFix::Link(Create->FindPinChecked(TEXT("ReturnValue")),Play->FindPinChecked(TEXT("InPlayer")));
  auto* Get=AlleyFix::Add<UK2Node_VariableGet>(G,Play->NodePosX-250,Play->NodePosY+200);Get->VariableReference.SetSelfMember(TEXT("BeforeAdultEntryGate"));Get->AllocateDefaultPins();
  AlleyFix::Link(Get->FindPinChecked(TEXT("BeforeAdultEntryGate")),Play->FindPinChecked(TEXT("self")));
  Create->FindPinChecked(TEXT("then"))->BreakAllPinLinks();Play->FindPinChecked(TEXT("then"))->BreakAllPinLinks();
  AlleyFix::Link(Create->FindPinChecked(TEXT("then")),Bind->FindPinChecked(TEXT("execute")));AlleyFix::Link(Bind->FindPinChecked(TEXT("then")),Play->FindPinChecked(TEXT("execute")));
 }
 if(!Verify)check(AlleyFix::Save(Market));
 auto* Overlay=LoadObject<UWidgetBlueprint>(nullptr,TEXT("/Game/Narrative/NarrativeUI/Widgets/BP_Narrative3Overlay"));check(Overlay);
 if(!Verify)Backup(Overlay);
 UEdGraph* Collapse=nullptr;
 for(UEdGraph* Graph:Overlay->FunctionGraphs)if(Graph->GetName().Replace(TEXT(" "),TEXT("")).Equals(TEXT("CollapseTextBoxNName"),ESearchCase::IgnoreCase))Collapse=Graph;
 check(Collapse);
 for(UEdGraph* Graph:Overlay->FunctionGraphs)
 {
  const FString Name=Graph->GetName().Replace(TEXT(" "),TEXT(""));
  if(Name!=TEXT("OnNPCDialogueLineStarted") && Name!=TEXT("OnPlayerDialogueLineStarted"))continue;
  auto* Entry=AlleyFix::Node(Graph,TEXT("K2Node_FunctionEntry_0"));auto* Out=Entry->FindPinChecked(TEXT("then"));
  const FString Marker=TEXT("VTG reset presentation before a new dialogue line");
  if(Out->LinkedTo[0]->GetOwningNode()->NodeComment!=Marker)
  {
   check(!Verify);auto* Reset=AlleyFix::Call(Graph,Overlay->GeneratedClass->FindFunctionByName(Collapse->GetFName()),Entry->NodePosX+200,Entry->NodePosY);Reset->NodeComment=Marker;
   auto Old=Out->LinkedTo;Out->BreakAllPinLinks();AlleyFix::Link(Out,Reset->FindPinChecked(TEXT("execute")));for(auto* P:Old)AlleyFix::Link(Reset->FindPinChecked(TEXT("then")),P);
  }
 }
 if(!Verify)check(AlleyFix::Save(Overlay));
 UE_LOG(LogTemp,Display,TEXT("FOLLOWUP PASS: quest event precedes exit; 171/172/174 visibility split with 185 preserved; BeforeAdult intro waits for reveal without resume suppression"));
 return 0;
}
}
