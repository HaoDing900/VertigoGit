#include "K2Node_CustomEvent.h"
#include "K2Node_AssignDelegate.h"
#include "VTGLevelManagerBase.h"
#include "VTGClinicFix.h"
#include "QuestSM.h"

namespace PlaytestRevision
{
int32 Run(bool Verify)
{
 auto* Clinic=LoadObject<UDialogueBlueprint>(nullptr,TEXT("/Game/Narrative/Dialogues/Levels/L5Clinic/L5Clinic_Still"));check(Clinic);
 if(!Verify)PlaytestFollowup::Backup(Clinic);
 // The reminder must activate the button objective, not the success state it leads to.
 for(const TCHAR* Suffix:{TEXT("NPC_232"),TEXT("NPC_356")})
 {
  auto* Event=CastChecked<UVTGEnsureQuestStateEvent>(PlaytestFollowup::Node(Clinic->DialogueTemplate,Suffix)->Events[0]);
  if(!Verify)Event->StateID=TEXT("QuestState_3");check(Event->StateID==TEXT("QuestState_3"));
 }
 if(!Verify)check(AlleyFix::Save(Clinic));
 const FString TaskPath=TEXT("/Game/Narrative/Task/DataTask/DT_ClinicExamButton");
 auto* Task=LoadObject<UNarrativeDataTask>(nullptr,*TaskPath);
 if(!Task){check(!Verify);auto* Package=CreatePackage(*TaskPath);Task=NewObject<UNarrativeDataTask>(Package,TEXT("DT_ClinicExamButton"),RF_Public|RF_Standalone);Task->TaskName=TEXT("ClinicExamButton");Task->ArgumentName=TEXT("Button");FAssetRegistryModule::AssetCreated(Task);PlaytestFollowup::Save(Task);}
 auto* QBP=LoadObject<UBlueprint>(nullptr,TEXT("/Game/Narrative/Dialogues/Levels/L5Clinic/Q_L5Clinic"));check(QBP);
 auto* QT=FindObject<UObject>(QBP,TEXT("QuestTemplate"));auto* Branch=FindObject<UQuestBranch>(QT,TEXT("QuestBranch_78"));check(Branch && Branch->QuestTasks.Num()==1);
 auto* Objective=Branch->QuestTasks[0];auto* DataField=FindFProperty<FObjectPropertyBase>(Objective->GetClass(),TEXT("DataTask"));auto* ArgField=FindFProperty<FStrProperty>(Objective->GetClass(),TEXT("Argument"));check(DataField && ArgField);
 if(!Verify){PlaytestFollowup::Backup(QBP);DataField->SetObjectPropertyValue_InContainer(Objective,Task);ArgField->SetPropertyValue_InContainer(Objective,TEXT("Pressed"));check(AlleyFix::Save(QBP));}
 check(DataField->GetObjectPropertyValue_InContainer(Objective)==Task && ArgField->GetPropertyValue_InContainer(Objective)==TEXT("Pressed"));
 auto* Manager=LoadObject<UBlueprint>(nullptr,TEXT("/Game/LevelNSequence/In_Level/L5Clinic/BPLM_Clinic"));check(Manager);
 UEdGraph* MG=Manager->UbergraphPages[0];const FString ButtonMarker=TEXT("VTG complete actual Clinic exam button objective");UEdGraphNode* Complete=nullptr;
 for(UEdGraphNode* N:MG->Nodes)if(N->NodeComment==ButtonMarker)Complete=N;
 if(!Complete){check(!Verify);PlaytestFollowup::Backup(Manager);UEdGraphNode* Destroy=nullptr;
  // Find by the existing repair marker; generated node names are not a stable API.
  for(UEdGraphNode* N:MG->Nodes)if(N->NodeComment==TEXT("Destroy consumed Clinic exam button"))Destroy=N;
  check(Destroy);auto* Out=Destroy->FindPinChecked(TEXT("then"));auto Dest=Out->LinkedTo;Out->BreakAllPinLinks();
  Complete=AlleyFix::Call(MG,UVTGClinicButtonEvent::StaticClass()->FindFunctionByName(TEXT("CompleteExamButtonObjective")),Destroy->NodePosX+200,Destroy->NodePosY+150);Complete->NodeComment=ButtonMarker;
  AlleyFix::Link(AlleyFix::Node(MG,TEXT("K2Node_VariableGet_36"))->FindPinChecked(TEXT("Narrative")),Complete->FindPinChecked(TEXT("Component")));AlleyFix::Link(Out,Complete->FindPinChecked(TEXT("execute")));for(auto* P:Dest)AlleyFix::Link(Complete->FindPinChecked(TEXT("then")),P);check(AlleyFix::Save(Manager));
 }

 auto* Yard=LoadObject<UBlueprint>(nullptr,TEXT("/Game/LevelNSequence/In_Level/L5Clinic/ShoppingCenterYard/BPLM_ShoppingCenter_ClinicYard"));check(Yard);
 if(!Verify)PlaytestFollowup::Backup(Yard);
 USimpleConstructionScript* SCS=Yard->SimpleConstructionScript;auto* Component=SCS->FindSCSNode(TEXT("YardIntroGate"));
 if(!Component)
 {
  check(!Verify);Component=SCS->CreateNode(UVTGLevelEntrySequenceComponent::StaticClass(),TEXT("YardIntroGate"));SCS->AddNode(Component);
  FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Yard);FKismetEditorUtilities::CompileBlueprint(Yard,EBlueprintCompileOptions::SkipSave);
 }
 auto* Config=CastChecked<UVTGLevelEntrySequenceComponent>(Component->ComponentTemplate);
 auto* Intro=LoadObject<ULevelSequence>(nullptr,TEXT("/Game/LevelNSequence/In_Level/L5Clinic/ShoppingCenterYard/LS_L5ClinicYard_IntroMay"));check(Intro);
 if(!Verify){Config->EntrySequence=Intro;Config->bPlayOnBeginPlay=false;Config->bSkipOnSaveResume=false;Config->StartPolicy=EVTGEntryStartPolicy::AfterLoadingReveal;Config->bEvaluateOpeningShotBeforeReveal=false;Config->PlaybackSettings.bRestoreState=false;}
 check(Config->EntrySequence==Intro && !Config->bPlayOnBeginPlay && Config->StartPolicy==EVTGEntryStartPolicy::AfterLoadingReveal && !Config->bEvaluateOpeningShotBeforeReveal);
 UEdGraph* G=Yard->UbergraphPages[0];const FString Marker=TEXT("VTG Yard opening before first dialogue");
 UK2Node_CallFunction* Play=nullptr;for(UEdGraphNode* N:G->Nodes)if(N->NodeComment==Marker)Play=CastChecked<UK2Node_CallFunction>(N);
 if(!Play)
 {
  check(!Verify);auto* Before=AlleyFix::Node(G,TEXT("K2Node_CallFunction_36"));auto* Delay=AlleyFix::Node(G,TEXT("K2Node_CallFunction_30"));
  Before->FindPinChecked(TEXT("then"))->BreakAllPinLinks();
  auto* Gate=AlleyFix::Add<UK2Node_IfThenElse>(G,Before->NodePosX+300,Before->NodePosY);Gate->AllocateDefaultPins();
  auto* Loaded=AlleyFix::Call(G,AVTGLevelManagerBase::StaticClass()->FindFunctionByName(TEXT("DidEnterFromLoad")),Gate->NodePosX-150,Gate->NodePosY+150);
  AlleyFix::Link(Before->FindPinChecked(TEXT("then")),Gate->FindPinChecked(TEXT("execute")));AlleyFix::Link(Loaded->FindPinChecked(TEXT("ReturnValue")),Gate->FindPinChecked(TEXT("Condition")));
  AlleyFix::Link(Gate->FindPinChecked(TEXT("then")),Delay->FindPinChecked(TEXT("execute")));
  auto* Get=AlleyFix::Add<UK2Node_VariableGet>(G,Gate->NodePosX+100,Gate->NodePosY+200);Get->VariableReference.SetSelfMember(TEXT("YardIntroGate"));Get->AllocateDefaultPins();
  auto* Create=AlleyFix::Call(G,UVTGLevelEntrySequenceComponent::StaticClass()->FindFunctionByName(TEXT("CreateEntryPlayer")),Gate->NodePosX+300,Gate->NodePosY);
  auto* Bind=AlleyFix::Add<UK2Node_AssignDelegate>(G,Create->NodePosX+300,Create->NodePosY);Bind->SetFromProperty(FindFProperty<FMulticastDelegateProperty>(UMovieSceneSequencePlayer::StaticClass(),TEXT("OnFinished")),false,UMovieSceneSequencePlayer::StaticClass());Bind->AllocateDefaultPins();
  auto* Finished=AlleyFix::Add<UK2Node_CustomEvent>(G,Bind->NodePosX,Bind->NodePosY+300);Finished->CustomFunctionName=TEXT("VTG_YardIntroFinished");Finished->AllocateDefaultPins();
  Play=AlleyFix::Call(G,UVTGLevelEntrySequenceComponent::StaticClass()->FindFunctionByName(TEXT("PlayEntryPlayer")),Bind->NodePosX+300,Bind->NodePosY);Play->NodeComment=Marker;
  AlleyFix::Link(Get->FindPinChecked(TEXT("YardIntroGate")),Create->FindPinChecked(TEXT("self")));AlleyFix::Link(Get->FindPinChecked(TEXT("YardIntroGate")),Play->FindPinChecked(TEXT("self")));
  AlleyFix::Link(Gate->FindPinChecked(TEXT("else")),Create->FindPinChecked(TEXT("execute")));AlleyFix::Link(Create->FindPinChecked(TEXT("then")),Bind->FindPinChecked(TEXT("execute")));AlleyFix::Link(Bind->FindPinChecked(TEXT("then")),Play->FindPinChecked(TEXT("execute")));
  AlleyFix::Link(Create->FindPinChecked(TEXT("ReturnValue")),Bind->FindPinChecked(TEXT("self")));AlleyFix::Link(Create->FindPinChecked(TEXT("ReturnValue")),Play->FindPinChecked(TEXT("InPlayer")));AlleyFix::Link(Finished->FindPinChecked(TEXT("OutputDelegate")),Bind->FindPinChecked(TEXT("Delegate")));
  AlleyFix::Link(Finished->FindPinChecked(TEXT("then")),Delay->FindPinChecked(TEXT("execute")));
 }
 check(Play->FunctionReference.GetMemberName()==TEXT("PlayEntryPlayer"));if(!Verify)check(AlleyFix::Save(Yard));
 UE_LOG(LogTemp,Display,TEXT("REVISION REPAIR PASS: Clinic 232/356 target objective state 3; Yard intro bound before play, waits until loading disappears, first dialogue follows finish; save resume keeps existing continuation."));return 0;
}
}
