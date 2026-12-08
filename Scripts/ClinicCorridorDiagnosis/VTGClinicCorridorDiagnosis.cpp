#include "Misc/AutomationTest.h"
#include "Dialogue.h"
#include "DialogueSM.h"
#include "DialogueBlueprint.h"
#include "DialogueBlueprintGeneratedClass.h"
#include "NarrativeComponent.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "UObject/StructOnScope.h"
#include "Editor.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Blueprint/UserWidget.h"
#include "Components/RichTextBlock.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "UObject/UnrealType.h"
#include "NarrativeDialogueDetailsExtension.h"
#include "DetailLayoutBuilder.h"
#include "PropertyEditorModule.h"
#include "IPropertyRowGenerator.h"
#include "PropertyHandle.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTGClinicCorridorDiagnosis,"Vertigo.Diagnosis.ClinicCorridor",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FVTGClinicCorridorDiagnosis::RunTest(const FString&)
{
 FEditorScriptExecutionGuard Guard;
 auto* BP=LoadObject<UDialogueBlueprint>(nullptr,TEXT("/Game/Narrative/Dialogues/Levels/L5Clinic/L5Clinic_FreeMove.L5Clinic_FreeMove"));
 auto* PawnClass=LoadClass<APawn>(nullptr,TEXT("/Game/ThirdPerson/Blueprints/BP_Player_Sa.BP_Player_Sa_C"));
 auto* UIClass=LoadClass<UUserWidget>(nullptr,TEXT("/Game/Narrative/NarrativeUI/Widgets/BP_Narrative3Overlay.BP_Narrative3Overlay_C"));
 if(!BP||!PawnClass||!UIClass){AddError(TEXT("Missing diagnosis assets"));return false;}
 const auto Init=UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false);
 auto* W=UWorld::CreateWorld(EWorldType::Game,false,TEXT("ClinicCorridorDiagnosis"),nullptr,true,ERHIFeatureLevel::Num,&Init);
 auto& Context=GEngine->CreateNewWorldContext(EWorldType::Game);Context.SetCurrentWorld(W);
 auto* GI=NewObject<UGameInstance>();W->SetGameInstance(GI);Context.OwningGameInstance=GI;
 W->SetGameMode(FURL(nullptr,TEXT("/Engine/Maps/Entry?game=/Script/Engine.GameModeBase"),TRAVEL_Absolute));
 auto* PC=W->SpawnActor<APlayerController>();W->AddController(PC);
 auto* Local=NewObject<ULocalPlayer>(GEngine);GI->AddLocalPlayer(Local,0);PC->SetPlayer(Local);
 auto* Pawn=W->SpawnActor<APawn>(PawnClass);PC->Possess(Pawn);
 auto* NC=Pawn->FindComponentByClass<UNarrativeComponent>();
 auto* UI=CreateWidget<UUserWidget>(PC,UIClass);
 UI->AddToRoot();
 auto* Bind=UI->FindFunctionChecked(TEXT("Bind To Component"));FStructOnScope BindArgs(Bind);
 FindFProperty<FObjectPropertyBase>(Bind,TEXT("Component"))->SetObjectPropertyValue_InContainer(BindArgs.GetStructMemory(),NC);UI->ProcessEvent(Bind,BindArgs.GetStructMemory());
 auto* Side=Cast<URichTextBlock>(UI->GetWidgetFromName(TEXT("Line_Side")));
 auto* Main=Cast<URichTextBlock>(UI->GetWidgetFromName(TEXT("Line_Main")));
 auto* SideBox=UI->GetWidgetFromName(TEXT("DialogueBox_Side"));
 auto* Present=UI->FindFunction(TEXT("On NPC Dialogue Line Started"));
 if(!Side||!Main||!SideBox||!Present){AddError(TEXT("Missing UI presentation function/widgets"));W->DestroyWorld(false);return false;}
 auto Run=[&](const TCHAR* Label)
 {
  FDialoguePlayParams Params;Params.StartFromID=TEXT("L5Clinic_FreeMove_DialogueNode_NPC_29");
  const bool Began=NC->BeginDialogue(BP->GeneratedClass.Get(),Params);auto* D=NC->CurrentDialogue;
  if(!Began||!D){AddError(FString::Printf(TEXT("%s Begin failed"),Label));return;}
  struct FArgs{UDialogue* Dialogue;UDialogueNode_NPC* Node;FDialogueLine Line;FSpeakerInfo Speaker;};
  const auto& Line=*FindFProperty<FStructProperty>(UDialogue::StaticClass(),TEXT("CurrentLine"))->ContainerPtrToValuePtr<FDialogueLine>(D);
  const auto& Speaker=*FindFProperty<FStructProperty>(UDialogue::StaticClass(),TEXT("CurrentSpeaker"))->ContainerPtrToValuePtr<FSpeakerInfo>(D);
  FArgs Args{D,Cast<UDialogueNode_NPC>(const_cast<UDialogueNode*>(D->GetPresentationNode())),Line,Speaker};
  UE_LOG(LogTemp,Display,TEXT("CORRIDOR %s node=%s text=%s picture=%s sideVisibility=%d boxVisibility=%d sideText=%s mainText=%s"),Label,*GetNameSafe(Args.Node),*Args.Line.Text.ToString(),*GetNameSafe(Args.Speaker.ProfilePicture),(int32)Side->GetVisibility(),(int32)SideBox->GetVisibility(),*Side->GetText().ToString(),*Main->GetText().ToString());
  TestEqual(FString(Label)+TEXT(" current node"),GetNameSafe(Args.Node),FString(TEXT("DialogueNode_NPC_29")));
  D->Deinitialize();NC->CurrentDialogue=nullptr;
 };
 Run(TEXT("original"));
 UDialogueNode* Source=nullptr;for(auto* N:BP->DialogueTemplate->GetNodes())if(N&&N->GetFName()==TEXT("DialogueNode_NPC_29"))Source=N;
 if(Source)
 {
  const FName ID=Source->GetID();TSharedPtr<IPropertyHandle> TextHandle;
  const auto Hook=GetNarrativeDialogueDetailsExtension().AddLambda([&](IDetailLayoutBuilder& Layout){TextHandle=Layout.GetProperty(TEXT("Line"),UDialogueNode::StaticClass())->GetChildHandle(TEXT("Text"));});
  auto& PropertyModule=FModuleManager::LoadModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"));
  auto Rows=PropertyModule.CreatePropertyRowGenerator(FPropertyRowGeneratorArgs());Rows->SetObjects({Source});
  GetNarrativeDialogueDetailsExtension().Remove(Hook);
  if(TextHandle)
  {
   const auto NS=FTextInspector::GetNamespace(Source->Line.Text),Key=FTextInspector::GetKey(Source->Line.Text);
   const FText Value=FText::FromString(TEXT("Diagnostic edited text"));
   TestEqual(TEXT("Real Origin property handle accepts edited text"),TextHandle->SetValue(NS.IsSet()&&Key.IsSet()?FText::ChangeKey(NS.GetValue(),Key.GetValue(),Value):Value),FPropertyAccess::Success);
  }
  Run(TEXT("edited-before-compile"));
  AddInfo(FString::Printf(TEXT("Edited text ID before=%s after=%s"),*ID.ToString(),*Source->GetID().ToString()));
  FKismetEditorUtilities::CompileBlueprint(BP);Run(TEXT("edited-and-compiled"));
 }
 UI->RemoveFromRoot();GI->RemoveLocalPlayer(Local);W->DestroyWorld(false);GEngine->DestroyWorldContext(W);BP->GetOutermost()->SetDirtyFlag(false);
 return true;
}
#endif
