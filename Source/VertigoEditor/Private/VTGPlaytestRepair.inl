#include "LevelSequence.h"
#include "K2Node_VariableSet.h"
#include "UI/VTGSequenceSettings.h"
#include "MovieScene.h"
#include "Tracks/MovieSceneVisibilityTrack.h"
#include "Sections/MovieSceneBoolSection.h"
#include "Loading/VTGLevelEntrySequenceComponent.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"

namespace PlaytestRepair
{
// Guard BEFORE locking input, changing camera or hiding the terminal.
void GuardMail(UBlueprint* BP, UEdGraph* G, UEdGraphNode* Entry, UEdGraphPin* Player, bool Verify)
{
 const FString Marker=TEXT("VTG mail validity: do not enter reading without a dialogue");
 auto* Out=Entry->FindPinChecked(TEXT("then"));
 if(Out->LinkedTo.Num()==1 && Out->LinkedTo[0]->GetOwningNode()->NodeComment==Marker)return;
 check(!Verify);
 auto* Valid=AlleyFix::Call(G,UVTGTerminalSaveLibrary::StaticClass()->FindFunctionByName(TEXT("HasReadableMail")),Entry->NodePosX+100,Entry->NodePosY+200);
 AlleyFix::Link(Player,Valid->FindPinChecked(TEXT("Player")));
 auto* Branch=AlleyFix::Add<UK2Node_IfThenElse>(G,Entry->NodePosX+300,Entry->NodePosY);Branch->AllocateDefaultPins();Branch->NodeComment=Marker;
 const auto Old=Out->LinkedTo;Out->BreakAllPinLinks();AlleyFix::Link(Out,Branch->FindPinChecked(TEXT("execute")));
 AlleyFix::Link(Valid->FindPinChecked(TEXT("ReturnValue")),Branch->FindPinChecked(TEXT("Condition")));
 for(auto* P:Old)AlleyFix::Link(Branch->FindPinChecked(TEXT("then")),P);
}
int32 Run(bool Verify)
{
 auto* BP=LoadObject<UBlueprint>(nullptr,TEXT("/Game/ThirdPerson/Blueprints/BP_Player_Sa"));check(BP);
 UEdGraph* G=BP->UbergraphPages[0];
 auto* Self=AlleyFix::Node(G,TEXT("K2Node_Self_12"))->FindPinChecked(TEXT("self"));
 auto* MailBranch=AlleyFix::Node(G,TEXT("K2Node_IfThenElse_57"));
 auto* MailCondition=MailBranch->FindPinChecked(TEXT("Condition"));
 if(MailCondition->LinkedTo[0]->GetOwningNode()->NodeComment!=TEXT("VTG unread mail requires a dialogue"))
 {
  check(!Verify);auto* Old=MailCondition->LinkedTo[0];MailCondition->BreakAllPinLinks();
  auto* Valid=AlleyFix::Call(G,UVTGTerminalSaveLibrary::StaticClass()->FindFunctionByName(TEXT("HasReadableMail")),MailBranch->NodePosX-500,MailBranch->NodePosY+200);
  AlleyFix::Link(Self,Valid->FindPinChecked(TEXT("Player")));
  auto* Both=AlleyFix::Call(G,UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")),MailBranch->NodePosX-200,MailBranch->NodePosY+200);Both->NodeComment=TEXT("VTG unread mail requires a dialogue");
  AlleyFix::Link(Old,Both->FindPinChecked(TEXT("A")));AlleyFix::Link(Valid->FindPinChecked(TEXT("ReturnValue")),Both->FindPinChecked(TEXT("B")));AlleyFix::Link(Both->FindPinChecked(TEXT("ReturnValue")),MailCondition);
 }
 GuardMail(BP,G,AlleyFix::Node(G,TEXT("K2Node_CustomEvent_12")),Self,Verify);
 GuardMail(BP,G,AlleyFix::Node(G,TEXT("K2Node_CustomEvent_29")),Self,Verify);
 // A failed BeginDialogue must run the same cleanup as a completed mail.
 auto* Begin=AlleyFix::Node(G,TEXT("K2Node_CallFunction_277"));
 if(Begin->FindPinChecked(TEXT("then"))->LinkedTo.IsEmpty())
 {
  check(!Verify);
  auto* Branch=AlleyFix::Add<UK2Node_IfThenElse>(G,Begin->NodePosX+350,Begin->NodePosY);Branch->AllocateDefaultPins();
  auto* Cleanup=AlleyFix::Call(G,UVTGTerminalSaveLibrary::StaticClass()->FindFunctionByName(TEXT("RecoverFailedMailOpen")),Begin->NodePosX+650,Begin->NodePosY+200);
  AlleyFix::Link(Self,Cleanup->FindPinChecked(TEXT("Player")));
  AlleyFix::Link(Begin->FindPinChecked(TEXT("then")),Branch->FindPinChecked(TEXT("execute")));
  AlleyFix::Link(Begin->FindPinChecked(TEXT("ReturnValue")),Branch->FindPinChecked(TEXT("Condition")));
  AlleyFix::Link(Branch->FindPinChecked(TEXT("else")),Cleanup->FindPinChecked(TEXT("execute")));
 }
 auto* FailureBranch=Begin->FindPinChecked(TEXT("then"))->LinkedTo[0]->GetOwningNode();
 auto* Failure=CastChecked<UK2Node_CallFunction>(FailureBranch->FindPinChecked(TEXT("else"))->LinkedTo[0]->GetOwningNode());
 if(Failure->FunctionReference.GetMemberName()!=TEXT("RecoverFailedMailOpen"))
 {check(!Verify);Failure->SetFromFunction(UVTGTerminalSaveLibrary::StaticClass()->FindFunctionByName(TEXT("RecoverFailedMailOpen")));Failure->ReconstructNode();AlleyFix::Link(Self,Failure->FindPinChecked(TEXT("Player")));}
 if(!Verify)check(AlleyFix::Save(BP));

 // The Mail page must not hide its parent after rejecting an empty-mail read.
 auto* Mail=LoadObject<UBlueprint>(nullptr,TEXT("/Game/Inventory/InventoryXBased/UMG/TabSwitcher/InTabWidget/WB_TabWidget_Mail"));check(Mail);
 G=Mail->UbergraphPages[0];
 auto* GetPlayer=AlleyFix::Node(G,TEXT("K2Node_CallFunction_12"));
 GuardMail(Mail,G,GetPlayer,GetPlayer->FindPinChecked(TEXT("ReturnValue")),Verify);
 if(!Verify)check(AlleyFix::Save(Mail));

 auto* Sequence=LoadObject<ULevelSequence>(nullptr,TEXT("/Game/LevelNSequence/In_Level/L3PoliceStation/NLS_L3_CorvosConv_CorvosLeave"));check(Sequence);
 auto* Scene=Sequence->GetMovieScene();int32 Patched=0;
 for(const auto& Binding:Scene->GetBindings())
 {
  auto* Possessable=Scene->FindPossessable(Binding.GetObjectGuid());
  if(!Possessable || !Possessable->GetPossessedObjectClass() || !Possessable->GetPossessedObjectClass()->GetName().Contains(TEXT("Corvos")))continue;
  auto* Track=Scene->FindTrack<UMovieSceneVisibilityTrack>(Binding.GetObjectGuid(),TEXT("bHidden"));
  if(!Track)
  {
   check(!Verify);Track=Scene->AddTrack<UMovieSceneVisibilityTrack>(Binding.GetObjectGuid());Track->SetPropertyNameAndPath(TEXT("bHidden"),TEXT("bHidden"));
   auto* Section=CastChecked<UMovieSceneBoolSection>(Track->CreateNewSection());Track->AddSection(*Section);
   Section->SetRange(TRange<FFrameNumber>::All());Section->EvalOptions.CompletionMode=EMovieSceneCompletionMode::KeepState;
   auto& Channel=Section->GetChannel();Channel.SetDefault(true);
   const auto Range=Scene->GetPlaybackRange();
   Channel.GetData().AddKey(Range.GetLowerBoundValue(),true);
   const FFrameNumber Last=Range.GetUpperBoundValue()-FFrameNumber(1);
   // Hide for the last display frame, before camera/transform state is restored.
   const int32 FrameTicks=FMath::Max(1,FFrameRate::TransformTime(FFrameTime(1),Scene->GetDisplayRate(),Scene->GetTickResolution()).RoundToFrame().Value);
   Channel.GetData().AddKey(Last-FFrameNumber(FrameTicks),false);
  }
  ++Patched;
  auto* Settings=Cast<UVTGSequenceSettings>(Sequence->GetAssetUserDataOfClass(UVTGSequenceSettings::StaticClass()));
  if(!Settings){check(!Verify);Settings=NewObject<UVTGSequenceSettings>(Sequence);Sequence->AddAssetUserData(Settings);}
  if(!Verify)Settings->HideActorBindingsOnFinish.AddUnique(Binding.GetObjectGuid());
  check(Settings->HideActorBindingsOnFinish.Contains(Binding.GetObjectGuid()));
 }
 check(Patched>0);
 if(!Verify)
 {
  FSavePackageArgs Args;Args.TopLevelFlags=RF_Public|RF_Standalone;
  const FString File=FPackageName::LongPackageNameToFilename(Sequence->GetOutermost()->GetName(),TEXT(".uasset"));
  const FString Backup=FPaths::ProjectSavedDir()/TEXT("QA/PlaytestBefore/CorvosLeave.uasset");IFileManager::Get().MakeDirectory(*FPaths::GetPath(Backup),true);
  if(!IFileManager::Get().FileExists(*Backup))check(IFileManager::Get().Copy(*Backup,*File)==COPY_OK);
  check(UPackage::SavePackage(Sequence->GetOutermost(),Sequence,*File,Args));
 }
 auto* Tunnel=LoadObject<UBlueprint>(nullptr,TEXT("/Game/LevelNSequence/In_Level/L4Tunnel_NearMarket/BPLM_Tunnel_NearMarket"));check(Tunnel);
 G=Tunnel->UbergraphPages[0];auto* Play=AlleyFix::Node(G,TEXT("K2Node_CallFunction_33"));auto* Policy=AlleyFix::Node(G,TEXT("K2Node_VariableSet_4"));
 if(Play->FindPinChecked(TEXT("then"))->LinkedTo.Contains(Policy->FindPinChecked(TEXT("execute"))))
 {
  check(!Verify);auto Sources=Play->FindPinChecked(TEXT("execute"))->LinkedTo;auto Destinations=Policy->FindPinChecked(TEXT("then"))->LinkedTo;
  Play->FindPinChecked(TEXT("execute"))->BreakAllPinLinks();Play->FindPinChecked(TEXT("then"))->BreakAllPinLinks();Policy->FindPinChecked(TEXT("then"))->BreakAllPinLinks();
  GetDefault<UEdGraphSchema_K2>()->TrySetDefaultValue(*Policy->FindPinChecked(TEXT("StartPolicy")),TEXT("WithLoadingReveal"));
  for(auto* P:Sources)AlleyFix::Link(P,Policy->FindPinChecked(TEXT("execute")));
  AlleyFix::Link(Policy->FindPinChecked(TEXT("then")),Play->FindPinChecked(TEXT("execute")));
  for(auto* P:Destinations)AlleyFix::Link(Play->FindPinChecked(TEXT("then")),P);
 }
 check(Policy->FindPinChecked(TEXT("StartPolicy"))->DefaultValue==TEXT("WithLoadingReveal"));
 UK2Node_VariableSet* Warm=nullptr;
 for(UEdGraphNode* N:G->Nodes)if(auto* Set=Cast<UK2Node_VariableSet>(N);Set && Set->VariableReference.GetMemberName()==TEXT("bEvaluateOpeningShotBeforeReveal"))Warm=Set;
 if(!Warm)
 {
  check(!Verify);Warm=AlleyFix::Add<UK2Node_VariableSet>(G,Policy->NodePosX+250,Policy->NodePosY);
  Warm->VariableReference.SetExternalMember(TEXT("bEvaluateOpeningShotBeforeReveal"),UVTGLevelEntrySequenceComponent::StaticClass());Warm->AllocateDefaultPins();
  GetDefault<UEdGraphSchema_K2>()->TrySetDefaultValue(*Warm->FindPinChecked(TEXT("bEvaluateOpeningShotBeforeReveal")),TEXT("true"));
  AlleyFix::Link(AlleyFix::Node(G,TEXT("K2Node_VariableGet_17"))->FindPinChecked(TEXT("VTGLevelEntrySequence")),Warm->FindPinChecked(TEXT("self")));
  Policy->FindPinChecked(TEXT("then"))->BreakAllPinLinks();AlleyFix::Link(Policy->FindPinChecked(TEXT("then")),Warm->FindPinChecked(TEXT("execute")));AlleyFix::Link(Warm->FindPinChecked(TEXT("then")),Play->FindPinChecked(TEXT("execute")));
 }
 if(!Verify)check(AlleyFix::Save(Tunnel));
 UE_LOG(LogTemp,Display,TEXT("PLAYTEST REPAIR PASS: empty mail guarded before camera/input/UI mutations; failed dialogue cleans up; Corvos leave visibility retained; tunnel opening shot evaluated under loading cover"));
 return 0;
}
}
