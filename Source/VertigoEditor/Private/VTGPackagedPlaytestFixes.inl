#include "Components/CanvasPanelSlot.h"
#include "Components/SizeBox.h"
#include "Components/SizeBoxSlot.h"

namespace PackagedPlaytestFixes
{
int32 Run(bool VerifyOnly)
{
 auto* BP=LoadObject<UBlueprint>(nullptr,TEXT("/Game/LevelNSequence/In_Level/SewerUnderApt/BPLM_SewerUnderApt"));
 auto* Loading=LoadObject<UWidgetBlueprint>(nullptr,TEXT("/Game/Widget/Loading/WBP_VTGLoadingScreen"));
 if(!BP || !Loading || !Loading->WidgetTree)return 1;
 UEdGraph* Graph=FBlueprintEditorUtils::FindEventGraph(BP);
 auto* Entrance=AlleyFix::Node(Graph,TEXT("K2Node_CallFunction_38"));
 if(CastChecked<UK2Node_CallFunction>(Entrance)->FunctionReference.GetMemberName()!=TEXT("L3_SaPosition_Entrance"))return 2;
 auto* Then=Entrance->FindPinChecked(UEdGraphSchema_K2::PN_Then);
 UK2Node_CallFunction* SaveNode=nullptr;
 for(UEdGraphNode* N:Graph->Nodes)
  if(auto* Call=Cast<UK2Node_CallFunction>(N);Call && Call->FunctionReference.GetMemberName()==TEXT("SaveMapEntryNow"))SaveNode=Call;
 if(!SaveNode && !VerifyOnly)
 {
  const auto Next=Then->LinkedTo;
  SaveNode=AlleyFix::Call(Graph,AVTGLevelManagerBase::StaticClass()->FindFunctionByName(TEXT("SaveMapEntryNow")),Entrance->NodePosX+250,Entrance->NodePosY+100);
  SaveNode->NodeComment=TEXT("Safe Sewer entrance: save slot 10 after positioning, before player input or story playback.");
  Then->BreakAllPinLinks();
  AlleyFix::Link(Then,SaveNode->FindPinChecked(UEdGraphSchema_K2::PN_Execute));
  for(auto* NextPin:Next)AlleyFix::Link(SaveNode->FindPinChecked(UEdGraphSchema_K2::PN_Then),NextPin);
 }
 if(!SaveNode || !Then->LinkedTo.Contains(SaveNode->FindPinChecked(UEdGraphSchema_K2::PN_Execute)))return 3;
 auto* Body=Cast<UTextBlock>(Loading->WidgetTree->FindWidget(TEXT("TipText")));
 auto* Box=Body?Cast<USizeBox>(Body->GetParent()):nullptr;
 auto* Canvas=Box?Cast<UCanvasPanelSlot>(Box->Slot):nullptr;
 auto* Padding=Body?Cast<USizeBoxSlot>(Body->Slot):nullptr;
 auto* WrapProperty=FindFProperty<FFloatProperty>(UTextBlock::StaticClass(),TEXT("WrapTextAt"));
 if(!Body || !Canvas || !Padding || !WrapProperty || Canvas->GetSize().X<=0)return 4;
 const float WrapWidth=Canvas->GetSize().X-Padding->GetPadding().GetTotalSpaceAlong<Orient_Horizontal>();
 if(!VerifyOnly)
 {
  Body->SetAutoWrapText(false);
  WrapProperty->SetPropertyValue_InContainer(Body,WrapWidth);
  const FString BackupRoot=FPaths::ProjectSavedDir()/TEXT("QA/PackagedPlaytestBefore");
  IFileManager::Get().MakeDirectory(*BackupRoot,true);
  for(UBlueprint* Asset:{BP,static_cast<UBlueprint*>(Loading)})
  {
   const FString Source=FPackageName::LongPackageNameToFilename(Asset->GetOutermost()->GetName(),FPackageName::GetAssetPackageExtension());
   const FString Backup=BackupRoot/(Asset->GetName()+TEXT(".uasset"));
   if(!IFileManager::Get().FileExists(*Backup) && IFileManager::Get().Copy(*Backup,*Source)!=COPY_OK)return 5;
   if(!AlleyFix::Save(Asset))return 6;
  }
 }
 if(Body->GetAutoWrapText() || !FMath::IsNearlyEqual(Body->GetWrapTextAt(),WrapWidth,.1f))return 7;
 UE_LOG(LogTemp,Display,TEXT("PACKAGED_PLAYTEST_FIXES PASS: Sewer entrance save wired before input; news wraps at authored %.2f units without first-paint auto-wrap."),WrapWidth);
 return 0;
}
}
