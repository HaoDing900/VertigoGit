#include "DialogueBlueprint.h"
#include "DialogueBlueprintGeneratedClass.h"
#include "Dialogue.h"
#include "DialogueSM.h"
#include "NarrativeComponent.h"
#include "NarrativeCondition.h"
#include "NarrativeDataTask.h"
#include "NarrativeSaveGame.h"
#include "Quest.h"
#include "QuestSM.h"
#include "Quests/VTGEnsureQuestStateEvent.h"
#include "K2Node_CallFunction.h"
#include "K2Node_VariableGet.h"
#include "EdGraphSchema_K2.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "Editor.h"
#include "UObject/StructOnScope.h"
#include "Internationalization/Internationalization.h"
#include "UI/VTGTerminalSavePage.h"
#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Framework/Application/SlateApplication.h"
#include "Interfaces/ISlateRHIRendererModule.h"
#include "WidgetBlueprint.h"
#include "AssetRegistry/AssetRegistryModule.h"

namespace StandaloneRepairs
{
void Save(UObject* Object)
{
 const bool Map=Object->IsA<UWorld>();
 const FString File=FPackageName::LongPackageNameToFilename(Object->GetOutermost()->GetName(),Map?FPackageName::GetMapPackageExtension():FPackageName::GetAssetPackageExtension());
 const FString Backup=FPaths::ProjectDir()/TEXT("Scripts/StandaloneDebug/Backup")/FPaths::GetCleanFilename(File);
 IFileManager::Get().MakeDirectory(*FPaths::GetPath(Backup),true);
 if(!IFileManager::Get().FileExists(*Backup))check(IFileManager::Get().Copy(*Backup,*File)==COPY_OK);
 if(auto* BP=Cast<UBlueprint>(Object))
 {
  FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
  FCompilerResultsLog Log;FKismetEditorUtilities::CompileBlueprint(BP,EBlueprintCompileOptions::SkipSave,&Log);
  checkf(!Log.NumErrors,TEXT("Compile failed: %s"),*BP->GetName());
 }
 FSavePackageArgs Args;Args.TopLevelFlags=RF_Public|RF_Standalone;
 check(UPackage::SavePackage(Object->GetOutermost(),Object,*File,Args));
}
UDialogueNode* Node(UDialogue* D,const TCHAR* Name)
{for(auto* N:D->GetNodes())if(N && N->GetFName()==Name)return N;checkNoEntry();return nullptr;}
int32 Apply(bool Verify)
{
 auto* Player=LoadObject<UBlueprint>(nullptr,TEXT("/Game/ThirdPerson/Blueprints/BP_Player_Sa"));check(Player);
 TArray<UEdGraph*> Graphs;Player->GetAllGraphs(Graphs);int32 TracePins=0;
 for(auto* G:Graphs)for(UEdGraphNode* N:G->Nodes)
  if(auto* Call=Cast<UK2Node_CallFunction>(N))if(auto* P=Call->FindPin(TEXT("DrawDebugType")))
  {if(!Verify){P->BreakAllPinLinks();P->DefaultValue=TEXT("None");}check(P->LinkedTo.IsEmpty() && P->DefaultValue==TEXT("None"));++TracePins;}
 if(!Verify)Save(Player);
 UE_LOG(LogTemp,Display,TEXT("STANDALONE_FIX trace debug disabled on %d authored trace calls"),TracePins);

 auto* Yard=LoadObject<UDialogueBlueprint>(nullptr,TEXT("/Game/Narrative/Dialogues/Levels/L5Clinic/L5ClinicYard_Still"));check(Yard);
 auto* Opening=Node(Yard->DialogueTemplate,TEXT("DialogueNode_NPC_38"));
 if(!Verify)
 {
  Opening->Events.RemoveAll([](UNarrativeEvent* E){return E && E->GetClass()->GetName()==TEXT("1PlayLevelSequence_C");});
  Opening->Line.Duration=ELineDuration::LD_Default;Opening->Line.DurationSecondsOverride=0.f;Save(Yard);
 }
 for(auto* Event:Opening->Events)check(Event->GetClass()->GetName()!=TEXT("1PlayLevelSequence_C"));
 check(Opening->Line.DurationSecondsOverride==0.f && Opening->NPCReplies.Num()==1);
 UE_LOG(LogTemp,Display,TEXT("STANDALONE_FIX Yard NPC_38 retains callbacks and successor, no duplicate intro or timed wait"));

 auto* Cond=LoadObject<UBlueprint>(nullptr,TEXT("/Game/Narrative/Cond_PlayedNode"));check(Cond);
 const FName Flag(TEXT("SavePlayedNodeHistory"));
 if(!FindFProperty<FBoolProperty>(Cond->GeneratedClass,Flag))
 {
  check(!Verify);FEdGraphPinType Type;Type.PinCategory=UEdGraphSchema_K2::PC_Boolean;
  check(FBlueprintEditorUtils::AddMemberVariable(Cond,Flag,Type,TEXT("false")));
  for(auto& V:Cond->NewVariables)if(V.VarName==Flag){V.PropertyFlags|=CPF_Edit;V.PropertyFlags&=~CPF_DisableEditOnInstance;V.Category=FText::FromString(TEXT("Save"));}
  FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Cond);FKismetEditorUtilities::CompileBlueprint(Cond,EBlueprintCompileOptions::SkipSave);
 }
 UK2Node_CallFunction* Query=nullptr;
 for(UEdGraph* G:Cond->FunctionGraphs)for(UEdGraphNode* N:G->Nodes)if(auto* Call=Cast<UK2Node_CallFunction>(N))
  if(Call->FunctionReference.GetMemberName()==TEXT("HasCompletedTask") || Call->FunctionReference.GetMemberName()==TEXT("HasPlayedDialogueNode"))Query=Call;
 check(Query);
 if(!Verify && Query->FunctionReference.GetMemberName()!=TEXT("HasPlayedDialogueNode"))
 {
  auto NameLinks=Query->FindPinChecked(TEXT("Name"))->LinkedTo;
  auto SelfLinks=Query->FindPinChecked(TEXT("self"))->LinkedTo;
  auto ReturnLinks=Query->FindPinChecked(TEXT("ReturnValue"))->LinkedTo;
  for(auto* Pin:Query->Pins)Pin->BreakAllPinLinks();
  Query->SetFromFunction(UNarrativeComponent::StaticClass()->FindFunctionByName(TEXT("HasPlayedDialogueNode")));Query->ReconstructNode();
  auto Link=[&](const TArray<UEdGraphPin*>& Pins,const TCHAR* Target){for(auto* P:Pins)check(GetDefault<UEdGraphSchema_K2>()->TryCreateConnection(P,Query->FindPinChecked(Target)));};
  Link(NameLinks,TEXT("NodeID"));Link(SelfLinks,TEXT("self"));Link(ReturnLinks,TEXT("ReturnValue"));
  auto* Get=NewObject<UK2Node_VariableGet>(Query->GetGraph());Query->GetGraph()->AddNode(Get,false,false);Get->CreateNewGuid();Get->VariableReference.SetSelfMember(Flag);Get->AllocateDefaultPins();Get->NodePosX=Query->NodePosX-260;Get->NodePosY=Query->NodePosY+180;
  check(GetDefault<UEdGraphSchema_K2>()->TryCreateConnection(Get->FindPinChecked(Flag),Query->FindPinChecked(TEXT("bSavePlayedNodeHistory"))));
 }
 if(!Verify)
 {
  const auto Pins=Query->Pins;
  for(auto* Pin:Pins)if(Pin->bOrphanedPin)Query->RemovePin(Pin);
  FBlueprintEditorUtils::SetBlueprintVariableMetaData(Cond,Flag,nullptr,TEXT("ToolTip"),TEXT("默认关闭：只记住本次运行中是否播过；开启后此 Node ID 的播放记录参与存档。关闭时忽略旧档记录。"));
  Save(Cond);
 }
 check(Query->FunctionReference.GetMemberName()==TEXT("HasPlayedDialogueNode"));
 check(!FindFProperty<FBoolProperty>(Cond->GeneratedClass,Flag)->GetPropertyValue_InContainer(Cond->GeneratedClass->GetDefaultObject()));

 auto* MapPackage=LoadPackage(nullptr,TEXT("/Game/ThirdPerson/Maps/MainMenu/M_MainMenu"),LOAD_None);check(MapPackage);
 auto* Map=UWorld::FindWorldInPackage(MapPackage);check(Map);ACharacter* MenuSa=nullptr;
 for(AActor* A:Map->PersistentLevel->Actors)if(A && A->GetName()==TEXT("BP_Cine_Sa_C_1"))MenuSa=CastChecked<ACharacter>(A);
 check(MenuSa);auto* Movement=MenuSa->GetCharacterMovement();check(Movement);
 if(!Verify)
 {
  Movement->GravityScale=0.f;Movement->DefaultLandMovementMode=MOVE_None;Movement->DefaultWaterMovementMode=MOVE_None;
  Movement->SetMovementMode(MOVE_None);Movement->Velocity=FVector::ZeroVector;
  MenuSa->GetRootComponent()->ComponentVelocity=FVector::ZeroVector;
  MenuSa->GetMesh()->SetVisibility(true);MenuSa->GetMesh()->SetHiddenInGame(false);MenuSa->SetActorHiddenInGame(false);
  auto* Idle=FindFProperty<FObjectPropertyBase>(MenuSa->GetClass(),TEXT("IdleAnim"));check(Idle);
  Idle->SetObjectPropertyValue_InContainer(MenuSa,LoadObject<UObject>(nullptr,TEXT("/Game/Characters/Sa/Anm/MainMenu/ANM_Redo_MainMenu_Sit")));
  Save(Map);
 }
 check(Movement->GravityScale==0.f && Movement->DefaultLandMovementMode==MOVE_None);
 UE_LOG(LogTemp,Display,TEXT("STANDALONE_FIX menu seated Sa has an authored idle and no pre-freeze gravity drift"));

 // Recompile the affected dialogue against the updated condition and verify the reported option's links.
 auto* L4=LoadObject<UDialogueBlueprint>(nullptr,TEXT("/Game/Narrative/Dialogues/Levels/L4BlackMarket/L4_BlackMarketInvestigation_Still_MainInvestigation"));check(L4);
 if(!Verify)Save(L4);
 auto* Choice=Node(CastChecked<UDialogueBlueprintGeneratedClass>(L4->GeneratedClass)->GetDialogueTemplate(),TEXT("BP_DialogueNode_Player_VTG_C_12"));
 check(Choice->NPCReplies.Num()==1 && Choice->NPCReplies[0]->GetFName()==TEXT("DialogueNode_NPC_16"));
 check(Choice->Conditions.Num()==1 && Choice->Conditions[0]->bNot);
 UE_LOG(LogTemp,Display,TEXT("STANDALONE_FIX L4 choice_12 links to NPC_16; session-only played-node condition by default"));
 auto* Clinic=LoadObject<UDialogueBlueprint>(nullptr,TEXT("/Game/Narrative/Dialogues/Levels/L5Clinic/L5Clinic_Still"));check(Clinic);
 const TPair<const TCHAR*,const TCHAR*> Targets[]={
  {TEXT("DialogueNode_NPC_81"),TEXT("QuestState_2")},
  {TEXT("DialogueNode_NPC_232"),TEXT("QuestState_6")},
  {TEXT("DialogueNode_NPC_356"),TEXT("QuestState_6")}};
 for(const auto& Pair:Targets)
 {
  auto* Event=CastChecked<UVTGEnsureQuestStateEvent>(Node(Clinic->DialogueTemplate,Pair.Key)->Events[0]);
  if(!Verify){Event->StateID=Pair.Value;Event->bForceRequestedState=true;}
  check(Event->StateID==Pair.Value && Event->bForceRequestedState);
 }
 if(!Verify)Save(Clinic);
 auto* Overlay=LoadObject<UWidgetBlueprint>(nullptr,TEXT("/Game/Narrative/NarrativeUI/Widgets/BP_Narrative3Overlay"));check(Overlay);
 UEdGraph* StateGraph=nullptr;for(UEdGraph* G:Overlay->FunctionGraphs)if(G->GetName()==TEXT("On Quest New State"))StateGraph=G;check(StateGraph);
 TArray<UK2Node_VariableGet*> Old;
 for(UEdGraphNode* N:StateGraph->Nodes)if(auto* Get=Cast<UK2Node_VariableGet>(N))if(Get->VariableReference.GetMemberName()==TEXT("Branches") || Get->VariableReference.GetMemberName()==TEXT("StateNodeType"))Old.Add(Get);
 if(!Verify)
 {
  for(auto* Get:Old)
  {
   const bool IsBranches=Get->VariableReference.GetMemberName()==TEXT("Branches");
   auto Inputs=Get->FindPinChecked(TEXT("self"))->LinkedTo;auto Outputs=Get->FindPinChecked(IsBranches?TEXT("Branches"):TEXT("StateNodeType"))->LinkedTo;
   auto* Call=NewObject<UK2Node_CallFunction>(StateGraph);StateGraph->AddNode(Call,false,false);Call->CreateNewGuid();
   Call->SetFromFunction(UQuestState::StaticClass()->FindFunctionByName(IsBranches?TEXT("GetPresentationBranches"):TEXT("GetPresentationStateType")));Call->AllocateDefaultPins();Call->NodePosX=Get->NodePosX;Call->NodePosY=Get->NodePosY;
   for(auto* P:Get->Pins)P->BreakAllPinLinks();
   for(auto* P:Inputs)check(GetDefault<UEdGraphSchema_K2>()->TryCreateConnection(P,Call->FindPinChecked(TEXT("self"))));
   for(auto* P:Outputs)check(GetDefault<UEdGraphSchema_K2>()->TryCreateConnection(P,Call->FindPinChecked(TEXT("ReturnValue"))));
   FBlueprintEditorUtils::RemoveNode(Overlay,Get,true);
  }
  Save(Overlay);
 }
 else check(Old.IsEmpty());
 int32 PresentationCalls=0,TypeCalls=0;for(UEdGraphNode* N:StateGraph->Nodes)if(auto* Call=Cast<UK2Node_CallFunction>(N)){if(Call->FunctionReference.GetMemberName()==TEXT("GetPresentationBranches"))++PresentationCalls;if(Call->FunctionReference.GetMemberName()==TEXT("GetPresentationStateType"))++TypeCalls;}
 check(PresentationCalls==2 && TypeCalls==1);
 UE_LOG(LogTemp,Display,TEXT("STANDALONE_FIX notification UI uses incoming stage content; Clinic NPC_81 state 2 displays room objective, NPC_232/356 state 6 displays button objective"));
 return 0;
}

int32 Test()
{
 FEditorScriptExecutionGuard ScriptGuard;
 // Commandlets do not perform the game's full registry scan before initializing GI subsystems.
 FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get().ScanPathsSynchronous({TEXT("/Narrative/DefaultTasks")},true);
 if(!FSlateApplication::IsInitialized())FSlateApplication::InitializeAsStandaloneApplication(FModuleManager::LoadModuleChecked<ISlateRHIRendererModule>(TEXT("SlateRHIRenderer")).CreateSlateRHIRenderer());
 auto* GI=NewObject<UGameInstance>(GEngine);GI->InitializeStandalone();auto* W=GI->GetWorld();
 auto* PC=W->SpawnActor<APlayerController>();W->AddController(PC);auto* Pawn=W->SpawnActor<ACharacter>();PC->Possess(Pawn);
 auto MakeComp=[&](){auto* Owner=W->SpawnActor<APlayerController>();W->AddController(Owner);auto* C=NewObject<UNarrativeComponent>(Owner);C->RegisterComponent();return C;};
 auto* C=NewObject<UNarrativeComponent>(PC);C->RegisterComponent();
 auto* QClass=LoadClass<UQuest>(nullptr,TEXT("/Game/Narrative/Dialogues/Levels/L5Clinic/Q_L5Clinic.Q_L5Clinic_C"));check(QClass);
 check(!QClass->GetDefaultObject<UQuest>()->bSaveQuestProgress && !QClass->GetDefaultObject<UQuest>()->bAutoAdvanceFromTasks);
 // Place the pawn exactly at state 1's authored destination: the arrival task used to advance immediately.
 Pawn->SetActorLocation(FVector(244.842511,-93.942952,156.779054));
 auto* Event=NewObject<UVTGEnsureQuestStateEvent>();Event->Quest=QClass;Event->StateID=TEXT("QuestState_1");
 Event->ExecuteEvent(Pawn,PC,C);auto* Q=C->GetQuestInstance(QClass);check(Q && Q->GetCurrentState()->GetID()==TEXT("QuestState_1"));
 check(Q->GetCurrentState()->Branches.Num()==1 && Q->GetCurrentState()->Branches[0]->GetID()==TEXT("QuestBranch_0"));
 check(Q->GetCurrentState()->GetPresentationBranches().Num()==1 && Q->GetCurrentState()->GetPresentationBranches()[0]->GetID()==TEXT("QuestBranch_1"));
 for(auto* Task:Q->GetCurrentState()->Branches[0]->QuestTasks)Task->ProcessEvent(Task->FindFunctionChecked(TEXT("CompleteTask")),nullptr);
 check(Q->GetCurrentState()->GetID()==TEXT("QuestState_1"));
 Event->StateID=TEXT("QuestState_2");Event->ExecuteEvent(Pawn,PC,C);check(Q->GetCurrentState()->GetID()==TEXT("QuestState_2"));
 check(Q->GetCurrentState()->GetPresentationBranches().Num()==1 && Q->GetCurrentState()->GetPresentationBranches()[0]->GetID()==TEXT("QuestBranch_0"));
 Event->StateID=TEXT("QuestState_6");Event->ExecuteEvent(Pawn,PC,C);check(Q->GetCurrentState()->GetPresentationBranches().Num()==1 && Q->GetCurrentState()->GetPresentationBranches()[0]->GetID()==TEXT("QuestBranch_78"));
 check(Q->GetQuestCompletion()==EQuestCompletion::QC_Started && Q->GetCurrentState()->GetPresentationStateType()==EStateNodeType::Regular);
 Event->StateID=TEXT("QuestState_1");Event->ExecuteEvent(Pawn,PC,C);check(Q->GetCurrentState()->GetID()==TEXT("QuestState_1"));
 Event->ExecuteEvent(Pawn,PC,C);check(Q->GetCurrentState()->GetID()==TEXT("QuestState_1"));
 UE_LOG(LogTemp,Display,TEXT("STANDALONE_TEST PASS exact states 1 -> 2 -> 6 -> 1 -> 1; displayed branches 1/0/78 match selected stage, tasks cannot auto-advance"));

 const FString NodeID=TEXT("L4_BlackMarketInvestigation_Still_BP_DialogueNode_Player_VTG_C_12");
 auto* ChoiceClass=LoadObject<UDialogueBlueprintGeneratedClass>(nullptr,TEXT("/Game/Narrative/Dialogues/Levels/L4BlackMarket/L4_BlackMarketInvestigation_Still_MainInvestigation.L4_BlackMarketInvestigation_Still_MainInvestigation_C"));
 auto* Choice=Node(ChoiceClass->GetDialogueTemplate(),TEXT("BP_DialogueNode_Player_VTG_C_12"));auto* Condition=Choice->Conditions[0];
 check(Condition->CheckCondition(Pawn,PC,C)==false); // Raw condition: has played. bNot is applied by AreConditionsMet.
 check(Choice->AreConditionsMet(Pawn,PC,C));
 check(C->CompleteNarrativeDataTask(TEXT("PlayDialogueNode"),NodeID));check(C->HasPlayedDialogueNode(NodeID,false));
 check(!Choice->AreConditionsMet(Pawn,PC,C));
 // Save only to a unique QA slot and remove that exact generated file on completion.
 const FString SaveName=TEXT("VTG_QA_Standalone_")+FGuid::NewGuid().ToString(EGuidFormats::Digits);
 check(C->Save(SaveName,0));
 auto* Data=CastChecked<UNarrativeSaveGame>(UGameplayStatics::LoadGameFromSlot(SaveName,0));
 check(Data->SavedQuests.IsEmpty());for(const auto& Item:Data->MasterTaskList)check(!Item.Key.StartsWith(TEXT("playdialoguenode_")));
 auto* Fresh=MakeComp();check(Fresh->Load(SaveName,0));check(!Fresh->GetQuestInstance(QClass) && !Fresh->HasPlayedDialogueNode(NodeID,false));
 check(Choice->AreConditionsMet(Pawn,PC,Fresh));
 // Old saves carrying quest and played-node history must also be ignored with both switches off.
 FNarrativeSavedQuest Legacy;Legacy.QuestClass=QClass;Legacy.CurrentStateID=TEXT("QuestState_2");Data->SavedQuests.Add(Legacy);
 Data->MasterTaskList.Add(TEXT("playdialoguenode_")+NodeID.ToLower(),1);check(UGameplayStatics::SaveGameToSlot(Data,SaveName,0));
 auto* LegacyComp=MakeComp();check(LegacyComp->Load(SaveName,0));check(!LegacyComp->GetQuestInstance(QClass));check(!LegacyComp->HasPlayedDialogueNode(NodeID,false));
 check(LegacyComp->HasPlayedDialogueNode(NodeID,true));check(!LegacyComp->HasPlayedDialogueNode(NodeID,false));
 UE_LOG(LogTemp,Display,TEXT("STANDALONE_TEST PASS L4 first choice allowed, repeat hidden; default save omits quests/node history; legacy save ignored when off"));
 // Both opt-in paths still round-trip.
 auto* Defaults=QClass->GetDefaultObject<UQuest>();Defaults->bSaveQuestProgress=true;Q->bSaveQuestProgress=true;
 check(C->HasPlayedDialogueNode(NodeID,true));check(C->Save(SaveName,0));auto* Persist=MakeComp();check(Persist->Load(SaveName,0));
 check(Persist->GetQuestInstance(QClass) && Persist->GetQuestInstance(QClass)->GetCurrentState()->GetID()==TEXT("QuestState_1"));
 check(Persist->HasPlayedDialogueNode(NodeID,true) && !Persist->HasPlayedDialogueNode(NodeID,false));
 Defaults->bSaveQuestProgress=false;Q->bSaveQuestProgress=false;check(UGameplayStatics::DeleteGameInSlot(SaveName,0));
 UE_LOG(LogTemp,Display,TEXT("STANDALONE_TEST PASS opt-in quest and played-node save/load round-trip"));

 // Real save-page text widgets must stay identical after changing display culture.
 auto* Page=NewObject<UVTGTerminalSavePage>(PC);Page->TakeWidget();
 auto* Date=CastChecked<UTextBlock>(Page->GetWidgetFromName(TEXT("SaveDetailDate")));
 check(Date->GetFont().Size==13); // Detail body remains 19.
 check(CastChecked<UTextBlock>(Page->GetWidgetFromName(TEXT("SaveDetails")))->GetFont().Size==19);
 const auto Time=FDateTime(2025,11,8,14,30);
 FString Expected;
 for(const TCHAR* Language:{TEXT("en-US"),TEXT("zh-Hans")})
 {
  FInternationalization::Get().SetCurrentCulture(Language);
  const auto Value=UVTGTerminalSavePage::FormatSaveTimestamp(Time).ToString();
  check(Value.Len()==18 && Value[4]=='/' && Value[7]=='/' && Value[10]==' ' && Value[13]==':' && (Value.EndsWith(TEXT("AM")) || Value.EndsWith(TEXT("PM"))));
  if(!Expected.IsEmpty())check(Value==Expected);Expected=Value;
 }
 UE_LOG(LogTemp,Display,TEXT("STANDALONE_TEST PASS date=%s in English and Chinese; date font 19 -> 13, body 19"),*Expected);
 GI->Shutdown();W->DestroyWorld(false);GEngine->DestroyWorldContext(W);
 return 0;
}
}
