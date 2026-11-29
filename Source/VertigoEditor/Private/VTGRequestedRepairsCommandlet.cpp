#include "VTGRequestedRepairsCommandlet.h"
#include "Engine/Blueprint.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/InheritableComponentHandler.h"
#include "WidgetBlueprint.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Widget.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Audio/VTGAudioSettings.h"
#include "UI/VTGSettingsPage.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "UObject/UnrealType.h"
#include "UObject/SavePackage.h"
#include "Misc/PackageName.h"
#include "HAL/FileManager.h"
#include "VTGManualLocalization.h"
#include "UI/VTGBossHealthBarComponent.h"
#include "Internationalization/TextNamespaceUtil.h"
#include "VTGMailReadingComponent.h"
#include "EdGraphSchema_K2.h"
#include "K2Node_CallFunction.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_Self.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"

namespace RequestedRepairs
{
void Backup(UObject* Object)
{
 const FString Source=FPackageName::LongPackageNameToFilename(Object->GetOutermost()->GetName(),FPackageName::GetAssetPackageExtension());
 const FString Target=FPaths::ProjectSavedDir()/TEXT("RequestedRepairs/Backup")/Object->GetOutermost()->GetName().RightChop(1)+TEXT(".uasset");
 IFileManager::Get().MakeDirectory(*FPaths::GetPath(Target),true);
 if(!IFileManager::Get().FileExists(*Target))check(IFileManager::Get().Copy(*Target,*Source,false)==COPY_OK);
}
void Save(UObject* Object)
{
 if(auto* B=Cast<UBlueprint>(Object)){FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(B);FCompilerResultsLog Log;FKismetEditorUtilities::CompileBlueprint(B,EBlueprintCompileOptions::SkipSave,&Log);checkf(!Log.NumErrors,TEXT("Compile failed: %s"),*B->GetName());}
 FSavePackageArgs Args;Args.TopLevelFlags=RF_Public|RF_Standalone;
 check(UPackage::SavePackage(Object->GetOutermost(),Object,*FPackageName::LongPackageNameToFilename(Object->GetOutermost()->GetName(),FPackageName::GetAssetPackageExtension()),Args));
}
void Inspect(UObject* Object)
{
 for(TFieldIterator<FProperty> It(Object->GetClass());It;++It)
 {
  const FString Name=It->GetName();
  if(!Name.Contains(TEXT("Health")) && !Name.Contains(TEXT("Stat")) && !Name.Contains(TEXT("Attribute")) && !Name.Contains(TEXT("EnemyDisplay")))continue;
  FString Value;It->ExportText_InContainer(0,Value,Object,Object,Object,PPF_None);
  UE_LOG(LogTemp,Display,TEXT("REPAIR_INSPECT %s %s=%s"),*Object->GetPathName(),*Name,*Value);
 }
}
UActorComponent* Component(UBlueprint* B,FName Name,bool Editable)
{
 for(auto* Class=B->GeneratedClass.Get();Class;Class=Cast<UBlueprintGeneratedClass>(Class->GetSuperClass()))
  if(auto* Parent=Cast<UBlueprint>(Class->ClassGeneratedBy))if(Parent->SimpleConstructionScript)
   for(auto* Node:Parent->SimpleConstructionScript->GetAllNodes())if(Node->GetVariableName()==Name)
   {
    if(!Editable || Parent==B)return Node->GetActualComponentTemplate(CastChecked<UBlueprintGeneratedClass>(B->GeneratedClass));
    auto* Handler=B->GetInheritableComponentHandler(true);FComponentKey Key(Node);
    auto* Override=Handler->GetOverridenComponentTemplate(Key);return Override?Override:Handler->CreateOverridenComponentTemplate(Key);
   }
 checkNoEntry();return nullptr;
}
void Translate(const FText& Text,const FString& English,const FString& Chinese)
{
 FString Error;const FString NS=TextNamespaceUtil::StripPackageNamespace(FTextInspector::GetNamespace(Text).Get(FString())),Key=FTextInspector::GetKey(Text).Get(FString());
 checkf(VTGManualLocalization::ApproveDisplayText(NS,Key,Error) && VTGManualLocalization::SetTranslation(NS,Key,TEXT("en-US"),English,Error) && VTGManualLocalization::SetTranslation(NS,Key,TEXT("zh-Hans"),Chinese,Error),TEXT("%s"),*Error);
}
}
UVTGRequestedRepairsCommandlet::UVTGRequestedRepairsCommandlet(){IsEditor=true;IsClient=false;IsServer=false;LogToConsole=true;}
int32 UVTGRequestedRepairsCommandlet::Main(const FString& Params)
{
 if(FParse::Param(*Params,TEXT("SettingsSliders")))
 {
  auto* Settings=LoadObject<UWidgetBlueprint>(nullptr,TEXT("/Game/Widget/Settings/WBP_Settings"));check(Settings);
  RequestedRepairs::Backup(Settings);
  UVTGSettingsPage::ApplySliderStyle(Settings->WidgetTree);
  CastChecked<USlider>(Settings->WidgetTree->FindWidget(TEXT("MasterVolumeSlider")))->SetValue(UVTGAudioSettings::UnitySliderValue);
  CastChecked<UTextBlock>(Settings->WidgetTree->FindWidget(TEXT("MasterVolumeValue")))->SetText(FText::AsCultureInvariant(TEXT("80%")));
  RequestedRepairs::Save(Settings);
  UE_LOG(LogTemp,Display,TEXT("SETTINGS_SLIDERS_APPLIED: doubled capsule handles; unity gain at 80 percent"));return 0;
 }
 using namespace RequestedRepairs;
 if(FParse::Param(*Params,TEXT("AlleyCamera")))
 {
  auto* B=LoadObject<UBlueprint>(nullptr,TEXT("/Game/LevelNSequence/In_Level/SaApartment/BPLM_AptAlley"));check(B);Backup(B);
  auto* Graph=FBlueprintEditorUtils::FindEventGraph(B);check(Graph);
  auto* PC=LoadClass<UObject>(nullptr,TEXT("/Game/ThirdPerson/PC_Game_VTG.PC_Game_VTG_C"));check(PC);
  const auto* Schema=GetDefault<UEdGraphSchema_K2>();
  auto Link=[&](UEdGraphPin* A,UEdGraphPin* Z){check(A && Z && Schema->TryCreateConnection(A,Z));};
  for(const TCHAR* Index:{TEXT("8"),TEXT("4")})
  {
   const FName Name(*FString::Printf(TEXT("VTG_AlleyCachePossessedSa_%s"),Index));bool Installed=false;UK2Node_CallFunction* Change=nullptr;
   for(UEdGraphNode* Node:Graph->Nodes){Installed|=Node->GetFName()==Name;if(Node->GetName()==FString(TEXT("K2Node_CallFunction_"))+Index)Change=Cast<UK2Node_CallFunction>(Node);}
   if(Installed)continue;check(Change && Change->FunctionReference.GetMemberName()==TEXT("ChangeCamera"));
   auto* Set=NewObject<UK2Node_VariableSet>(Graph,Name);Graph->AddNode(Set,false,false);Set->CreateNewGuid();Set->VariableReference.SetExternalMember(TEXT("Sa"),PC);Set->AllocateDefaultPins();Set->NodePosX=Change->NodePosX-250;Set->NodePosY=Change->NodePosY-160;
   auto* Pawn=NewObject<UK2Node_VariableGet>(Graph);Graph->AddNode(Pawn,false,false);Pawn->CreateNewGuid();Pawn->VariableReference.SetSelfMember(TEXT("Player Pawn"));Pawn->AllocateDefaultPins();Pawn->NodePosX=Set->NodePosX-200;Pawn->NodePosY=Set->NodePosY+160;
   check(Change->FindPin(TEXT("self"))->LinkedTo.Num()==1);Link(Change->FindPin(TEXT("self"))->LinkedTo[0],Set->FindPin(TEXT("self")));Link(Pawn->FindPin(TEXT("Player Pawn")),Set->FindPin(TEXT("Sa")));
   auto* Execute=Change->FindPin(TEXT("execute"));const auto Previous=Execute->LinkedTo;Execute->BreakAllPinLinks();for(auto* Before:Previous)Link(Before,Set->FindPin(TEXT("execute")));Link(Set->FindPin(TEXT("then")),Execute);
   Set->NodeComment=TEXT("HardInitiate runs before the controller's delayed possession cache. Resolve Sa before ChangeCamera so startup cannot fall back to third person.");Set->bCommentBubbleVisible=true;
  }
  Save(B);UE_LOG(LogTemp,Display,TEXT("REQUESTED_ALLEY_CAMERA PASS: cache the possessed Sa before both fixed camera entry events"));return 0;
 }
 if(FParse::Param(*Params,TEXT("MailContinuation")))
 {
  auto* B=LoadObject<UBlueprint>(nullptr,TEXT("/Game/LevelNSequence/In_Level/SaApartment/BPLM_SaApartment"));check(B);Backup(B);
  UEdGraph* Graph=FBlueprintEditorUtils::FindEventGraph(B);check(Graph);
  UK2Node_CustomEvent* Open=nullptr;UK2Node_IfThenElse* Accepted=nullptr;bool Installed=false;
  for(UEdGraphNode* Node:Graph->Nodes)
  {
   if(auto* E=Cast<UK2Node_CustomEvent>(Node))if(E->CustomFunctionName==TEXT("OpenNote_L3UlisesHistory"))Open=E;
   if(Node->GetFName()==TEXT("VTG_NoteMailDialogueAccepted"))Accepted=Cast<UK2Node_IfThenElse>(Node);
   if(Node->GetFName()==TEXT("VTG_ExpectUlisesMailContinuation"))Installed=true;
  }
  check(Open && Accepted);
  if(!Installed)
  {
   const auto* Schema=GetDefault<UEdGraphSchema_K2>();
   auto Call=[&](const TCHAR* NodeName,const TCHAR* Method,int X,int Y){auto* N=NewObject<UK2Node_CallFunction>(Graph,NodeName);Graph->AddNode(N,false,false);N->CreateNewGuid();N->SetFromFunction(UVTGMailReadingComponent::StaticClass()->FindFunctionByName(Method));N->AllocateDefaultPins();N->NodePosX=X;N->NodePosY=Y;return N;};
   auto* Expect=Call(TEXT("VTG_ExpectUlisesMailContinuation"),TEXT("ExpectStoryNoteMailContinuation"),Open->NodePosX+240,Open->NodePosY-160);
   auto* Reader=NewObject<UK2Node_VariableGet>(Graph);Graph->AddNode(Reader,false,false);Reader->CreateNewGuid();Reader->VariableReference.SetSelfMember(TEXT("Player Pawn"));Reader->AllocateDefaultPins();Reader->NodePosX=Expect->NodePosX-160;Reader->NodePosY=Expect->NodePosY+160;
   auto* Self=NewObject<UK2Node_Self>(Graph);Graph->AddNode(Self,false,false);Self->CreateNewGuid();Self->AllocateDefaultPins();Self->NodePosX=Expect->NodePosX-160;Self->NodePosY=Expect->NodePosY+260;
   auto Link=[&](UEdGraphPin* A,UEdGraphPin* Z){check(A && Z && Schema->TryCreateConnection(A,Z));};
   Link(Reader->FindPin(TEXT("Player Pawn")),Expect->FindPin(TEXT("Reader")));Link(Self->FindPin(TEXT("self")),Expect->FindPin(TEXT("Source")));
   auto* Then=Open->FindPin(TEXT("then"));const auto Old=Then->LinkedTo;Then->BreakAllPinLinks();Link(Then,Expect->FindPin(TEXT("execute")));for(auto* Next:Old)Link(Expect->FindPin(TEXT("then")),Next);
   auto* Cancel=Call(TEXT("VTG_CancelUlisesMailContinuation"),TEXT("CancelStoryNoteMailContinuation"),Accepted->NodePosX+250,Accepted->NodePosY+240);
   Link(Reader->FindPin(TEXT("Player Pawn")),Cancel->FindPin(TEXT("Reader")));const auto Failed=Accepted->GetElsePin()->LinkedTo;Accepted->GetElsePin()->BreakAllPinLinks();Link(Accepted->GetElsePin(),Cancel->FindPin(TEXT("execute")));for(auto* Next:Failed)Link(Cancel->FindPin(TEXT("then")),Next);
   Expect->NodeComment=TEXT("Ulises history returns to mail choices: keep the terminal session until the resumed dialogue accepts ownership. Final dialogue exit still closes normally.");Expect->bCommentBubbleVisible=true;
  }
  Save(B);UE_LOG(LogTemp,Display,TEXT("REQUESTED_MAIL_CONTINUATION PASS: Ulises history retains terminal until mail dialogue resumes; failure releases cleanup"));return 0;
 }
 if(FParse::Param(*Params,TEXT("Enemies")))
 {
  auto* Boss=LoadObject<UBlueprint>(nullptr,TEXT("/Game/Characters/Monster/SeaMonsterBoss/BP_Boss_SeaMonster_L3Sewer"));
  auto* Egg=LoadObject<UBlueprint>(nullptr,TEXT("/Game/Characters/Monster/SeaMonsterBoss/BP_SeaMonster_Egg"));check(Boss && Egg);Backup(Boss);Backup(Egg);
  auto* Behavior=Component(Boss,TEXT("Boss Behavior"),true);
  for(const TCHAR* Name:{TEXT("Health"),TEXT("MaxHealth")})
  {
   auto* Field=FindFProperty<FNumericProperty>(Behavior->GetClass(),Name);check(Field && Field->IsFloatingPoint());
   const double Value=Field->GetFloatingPointPropertyValue(Field->ContainerPtrToValuePtr<void>(Behavior));
   checkf(FMath::IsNearlyEqual(Value,1000.) || FMath::IsNearlyEqual(Value,700.),TEXT("Unexpected boss %s=%f; refusing repeated reduction"),Name,Value);
   Field->SetFloatingPointPropertyValue(Field->ContainerPtrToValuePtr<void>(Behavior),700.);
  }
  auto* Bar=CastChecked<UVTGBossHealthBarComponent>(Component(Boss,TEXT("BossHealthBar"),true));
  Bar->DisplayName=FText::ChangeKey(TEXT("VTG.Enemies"),TEXT("EyedBroodnest"),FText::FromString(TEXT("Eyed Broodnest")));
  auto* EggName=FindFProperty<FTextProperty>(Egg->GeneratedClass,TEXT("EnemyDisplayName"));check(EggName);
  EggName->SetPropertyValue_InContainer(Egg->GeneratedClass->GetDefaultObject(),FText::ChangeKey(TEXT("VTG.Enemies"),TEXT("MiasmaEgg"),FText::FromString(TEXT("Miasma Egg"))));
  Save(Boss);Save(Egg);FString Error;
  checkf(VTGManualLocalization::GatherAssetAndSave(Boss,Error) && VTGManualLocalization::GatherAssetAndSave(Egg,Error),TEXT("%s"),*Error);
  Translate(CastChecked<UVTGBossHealthBarComponent>(Component(Boss,TEXT("BossHealthBar"),false))->DisplayName,TEXT("Eyed Broodnest"),TEXT("目孵巢"));
  Translate(FindFProperty<FTextProperty>(Egg->GeneratedClass,TEXT("EnemyDisplayName"))->GetPropertyValue_InContainer(Egg->GeneratedClass->GetDefaultObject()),TEXT("Miasma Egg"),TEXT("瘴气卵"));
  checkf(VTGManualLocalization::Compile(Error),TEXT("%s"),*Error);
  UE_LOG(LogTemp,Display,TEXT("REQUESTED_ENEMIES PASS: boss Health/MaxHealth 1000 -> 700; Eyed Broodnest / 目孵巢; Miasma Egg / 瘴气卵"));return 0;
 }
 if(FParse::Param(*Params,TEXT("Localization")))
 {
  const FString Catalog=FPaths::ProjectDir()/TEXT("Localization/ManualTranslations.json"),Copy=FPaths::ProjectSavedDir()/TEXT("RequestedRepairs/Backup/ManualTranslations.json");
  IFileManager::Get().MakeDirectory(*FPaths::GetPath(Copy),true);if(!IFileManager::Get().FileExists(*Copy))check(IFileManager::Get().Copy(*Copy,*Catalog,false)==COPY_OK);
  FString Error;checkf(VTGManualLocalization::RecoverReviewedDialogueTranslations(Error) && VTGManualLocalization::Compile(Error),TEXT("%s"),*Error);return 0;
 }
 if(FParse::Param(*Params,TEXT("UI")))
 {
  auto* Overlay=LoadObject<UWidgetBlueprint>(nullptr,TEXT("/Game/Narrative/NarrativeUI/Widgets/BP_Narrative3Overlay"));
  auto* Settings=LoadObject<UWidgetBlueprint>(nullptr,TEXT("/Game/Widget/Settings/WBP_Settings"));check(Overlay && Settings);Backup(Overlay);Backup(Settings);
  auto* Background=Overlay->WidgetTree->FindWidget(TEXT("BottomBackgroundOfKey"));check(Background);Background->SetVisibility(ESlateVisibility::Collapsed);Save(Overlay);
  UVTGSettingsPage::ApplySliderStyle(Settings->WidgetTree);Save(Settings);
  UE_LOG(LogTemp,Display,TEXT("REQUESTED_UI PASS: prompt backdrop defaults hidden; capsule slider styles saved"));return 0;
 }
 for(const TCHAR* Path:{TEXT("/Game/Characters/Monster/SeaMonsterBoss/BP_Boss_SeaMonster_L3Sewer"),TEXT("/Game/Characters/Monster/SeaMonsterBoss/BP_SeaMonster_Egg")})
 {
  auto* B=LoadObject<UBlueprint>(nullptr,Path);check(B);Inspect(B->GeneratedClass->GetDefaultObject());
  for(auto* Class=B->GeneratedClass.Get();Class;Class=Cast<UBlueprintGeneratedClass>(Class->GetSuperClass()))
   if(auto* Parent=Cast<UBlueprint>(Class->ClassGeneratedBy))if(Parent->SimpleConstructionScript)
    for(auto* Node:Parent->SimpleConstructionScript->GetAllNodes())
    {auto* Template=Node->GetActualComponentTemplate(CastChecked<UBlueprintGeneratedClass>(B->GeneratedClass));if(Template){UE_LOG(LogTemp,Display,TEXT("REPAIR_COMPONENT %s class=%s"),*Node->GetVariableName().ToString(),*Template->GetClass()->GetPathName());Inspect(Template);}}
 }
 return 0;
}
