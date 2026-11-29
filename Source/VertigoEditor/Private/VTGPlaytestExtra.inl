#include "Sound/SoundWave.h"
#include "Animation/AnimSequence.h"
#include "Sound/SoundAttenuation.h"
#include "Animation/AnimNotifies/AnimNotify_PlaySound.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Components/ScrollBox.h"
#include "Components/CanvasPanel.h"
#include "Components/VerticalBox.h"
#include "Engine/Font.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/Image.h"
#include "UI/VTGMainMenu.h"
#include "UI/VTGMenuSubPage.h"
#include "VTGManualLocalization.h"
#include "QuestBlueprint.h"
#include "QuestBlueprintGeneratedClass.h"
#include "NarrativeQuestDetailsExtension.h"

namespace PlaytestExtra
{
int32 GraphRegression()
{
 auto* BP=LoadObject<UQuestBlueprint>(nullptr,TEXT("/Game/Narrative/Dialogues/Levels/L3PoliceStation/Q_L3PoliceOffice"));check(BP);
 auto* Branch=BP->QuestTemplate->GetBranch(TEXT("QuestBranch_0"));check(Branch);
 auto* Expected=GetQuestBranchGraphDestination(Branch);check(Expected);const FName ExpectedID=Expected->GetID();
 auto* Wrong=BP->QuestTemplate->GetState(TEXT("QuestState_3"));check(Wrong && Wrong!=Expected);
 Branch->DestinationState=Wrong;
 FCompilerResultsLog Log;FKismetEditorUtilities::CompileBlueprint(BP,EBlueprintCompileOptions::SkipSave,&Log);check(Log.NumErrors==0);
 auto* Runtime=CastChecked<UQuestBlueprintGeneratedClass>(BP->GeneratedClass)->GetQuestTemplate();
 check(BP->QuestTemplate->GetBranch(TEXT("QuestBranch_0"))->DestinationState->GetID()==ExpectedID);
 check(Runtime->GetBranch(TEXT("QuestBranch_0"))->DestinationState->GetID()==ExpectedID);
 UE_LOG(LogTemp,Display,TEXT("QUEST GRAPH COMPILE PASS: deliberately corrupted branch destination 3 repaired from visible graph to %s in authoring and runtime templates; no asset saved."),*ExpectedID.ToString());return 0;
}
void Backup(UObject* Asset)
{
 const FString Package=Asset->GetOutermost()->GetName();
 const FString File=FPackageName::LongPackageNameToFilename(Package,FPackageName::GetAssetPackageExtension());
 const FString Dest=FPaths::ProjectSavedDir()/TEXT("QA/ExtraBefore")/(Package.RightChop(1)+TEXT(".uasset"));
 IFileManager::Get().MakeDirectory(*FPaths::GetPath(Dest),true);
 if(!IFileManager::Get().FileExists(*Dest))check(IFileManager::Get().Copy(*Dest,*File)==COPY_OK);
}
int32 Run(bool Verify)
{
 const FString AttPath=TEXT("/Game/SFX/SaFootstep/Settings/SA_CinematicFootsteps");
 auto* Att=LoadObject<USoundAttenuation>(nullptr,*AttPath);
 if(!Att){check(!Verify);auto* Package=CreatePackage(*AttPath);Att=NewObject<USoundAttenuation>(Package,TEXT("SA_CinematicFootsteps"),RF_Public|RF_Standalone);FAssetRegistryModule::AssetCreated(Att);}
 if(!Verify){auto& S=Att->Attenuation;S.bAttenuate=true;S.bSpatialize=true;S.DistanceAlgorithm=EAttenuationDistanceModel::Logarithmic;S.AttenuationShape=EAttenuationShape::Sphere;S.AttenuationShapeExtents=FVector(80,0,0);S.FalloffDistance=1200;PlaytestFollowup::Save(Att);}
 check(Att->Attenuation.bAttenuate && Att->Attenuation.bSpatialize && Att->Attenuation.FalloffDistance==1200);
 check(Att->Attenuation.Evaluate(FTransform::Identity,FVector(0,0,0))>.99f);
 check(Att->Attenuation.Evaluate(FTransform::Identity,FVector(5000,0,0))==0.f);
 auto& Registry=FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();Registry.SearchAllAssets(true);
 int32 Waves=0,Changed=0;
 for(const TCHAR* Folder:{TEXT("/Game/SFX/FootstepAndFoleySounds/Footsteps"),TEXT("/Game/SFX/Footsteps_Volume_02"),TEXT("/Game/SFX/SaFootstep")})
 {
  TArray<FAssetData> Assets;Registry.GetAssetsByPath(FName(Folder),Assets,true);
  for(const auto& Asset:Assets)if(Asset.AssetClassPath==USoundWave::StaticClass()->GetClassPathName())
  {
   TArray<FName> Referencers;Registry.GetReferencers(Asset.PackageName,Referencers);bool UsedByAnimation=false;
   for(const auto& Ref:Referencers){TArray<FAssetData> Users;Registry.GetAssetsByPackageName(Ref,Users);for(const auto& User:Users)if(User.AssetClassPath.GetAssetName()==TEXT("AnimSequence") || User.AssetClassPath.GetAssetName()==TEXT("AnimMontage")){UsedByAnimation=true;break;}if(UsedByAnimation)break;}
   if(!UsedByAnimation)continue;
   if(auto* Wave=Cast<USoundWave>(Asset.GetAsset()))
   {
    // Preserve authored overrides. PlaySound notifies automatically use the wave's settings.
    if(!Wave->GetAttenuationSettingsToApply()){check(!Verify);Backup(Wave);Wave->AttenuationSettings=Att;PlaytestFollowup::Save(Wave);++Changed;}
    check(Wave->GetAttenuationSettingsToApply());++Waves;
   }
  }
 }
 auto* Walk=LoadObject<UAnimSequence>(nullptr,TEXT("/Game/LevelNSequence/In_Level/L3PoliceStation/ANM/ANM_Corvos_Walk_Fwd"));check(Walk);int32 Steps=0;
 for(const auto& Event:Walk->Notifies)if(auto* Notify=Cast<UAnimNotify_PlaySound>(Event.Notify))if(Notify->Sound){check(Notify->Sound->GetAttenuationSettingsToApply());++Steps;}
 check(Steps==2);UE_LOG(LogTemp,Display,TEXT("FOOTSTEP ATTENUATION PASS: %d waves inspected, %d missing settings repaired; both actual Corvos notifies attenuate. Shared radius 80+1200 cm."),Waves,Changed);

 auto* Police=LoadObject<UDialogueBlueprint>(nullptr,TEXT("/Game/Narrative/Dialogues/Levels/L3PoliceStation/L3PoliceStation_Still"));check(Police);
 auto* QuestEvent=CastChecked<UVTGEnsureQuestStateEvent>(PlaytestFollowup::Node(Police->DialogueTemplate,TEXT("NPC_146"))->Events[0]);
 if(!Verify){Backup(Police);QuestEvent->StateID=TEXT("QuestState_2");QuestEvent->bForceRequestedState=true;check(AlleyFix::Save(Police));}
 check(QuestEvent->StateID==TEXT("QuestState_2") && QuestEvent->bForceRequestedState);
 if(!Verify){auto* QBP=LoadObject<UBlueprint>(nullptr,TEXT("/Game/Narrative/Dialogues/Levels/L3PoliceStation/Q_L3PoliceOffice"));check(QBP);Backup(QBP);check(AlleyFix::Save(QBP));}

 auto* BP=LoadObject<UWidgetBlueprint>(nullptr,TEXT("/Game/Widget/MainMenu/WBP_UserAgreement"));auto* Language=LoadObject<UWidgetBlueprint>(nullptr,TEXT("/Game/Widget/MainMenu/WBP_ChooseLanguage"));check(BP && Language);
 if(!Verify)
 {
  Backup(BP);UWidgetTree* Tree=BP->WidgetTree;
  auto* Title=CastChecked<UTextBlock>(Tree->FindWidget(TEXT("PageTitle")));auto* Panel=CastChecked<UCanvasPanel>(Title->GetParent());
  TArray<TSharedPtr<FJsonValue>> Translations;
  auto Localized=[&](const FString& Key,const FString& English,const FString& Chinese)
  {
   auto Row=MakeShared<FJsonObject>();Row->SetStringField(TEXT("namespace"),TEXT("VTG.MenuUI"));Row->SetStringField(TEXT("key"),Key);Row->SetStringField(TEXT("source"),English);Row->SetStringField(TEXT("culture"),TEXT("zh-Hans"));Row->SetStringField(TEXT("text"),Chinese);Translations.Add(MakeShared<FJsonValueObject>(Row));
   return FText::ChangeKey(TEXT("VTG.MenuUI"),Key,FText::FromString(English));
  };
  auto Place=[](UWidget* W,FVector2D Pos,FVector2D Size){auto* Slot=CastChecked<UCanvasPanelSlot>(W->Slot);Slot->SetPosition(Pos);Slot->SetSize(Size);};
  Title->SetText(Localized(TEXT("Agreement.V2.Title"),TEXT("Disclaimer and User Agreement"),TEXT("免责声明与用户协议")));auto Font=Title->GetFont();Font.Size=28;Title->SetFont(Font);
  auto* Scroll=CastChecked<UScrollBox>(Tree->FindWidget(TEXT("BodyScroll")));Place(Scroll,{100,260},{740,320});Scroll->SetAlwaysShowScrollbar(true);
  auto* OldBody=CastChecked<UTextBlock>(Tree->FindWidget(TEXT("PageBody")));Scroll->ClearChildren();
  auto* Sections=Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(),TEXT("AgreementSections"));Scroll->AddChild(Sections);
  FString JSON;TArray<TSharedPtr<FJsonValue>> Rows;check(FFileHelper::LoadFileToString(JSON,*(FPaths::ProjectDir()/TEXT("Scripts/PlaytestFollowup/AgreementContent.json"))));check(FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(JSON),Rows) && Rows.Num()==3);
  for(int32 I=0;I<Rows.Num();++I)
  {
   auto Row=Rows[I]->AsObject();
   for(int32 Part=0;Part<2;++Part)
   {
    auto* Text=I==0 && Part==1?OldBody:Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(),FName(*FString::Printf(TEXT("AgreementSection%d_%d"),I,Part)));
    auto Style=Title->GetFont();Style.Size=Part?17:20;Style.FontObject=LoadObject<UFont>(nullptr,Part?TEXT("/Game/Fonts/Noto_Sans_SC/static/NotoSansSC-Regular_Font"):TEXT("/Game/Fonts/Noto_Sans_SC/static/NotoSansSC-SemiBold_Font"));Text->SetFont(Style);Text->SetAutoWrapText(true);Text->SetColorAndOpacity(FSlateColor(FLinearColor(.9f,.95f,.95f)));
    Text->SetText(Localized(FString::Printf(TEXT("Agreement.V2.Section%d.%s"),I,Part?TEXT("Body"):TEXT("Heading")),Row->GetStringField(Part?TEXT("body"):TEXT("heading")),Row->GetStringField(Part?TEXT("bodyChinese"):TEXT("headingChinese"))));
    Sections->AddChildToVerticalBox(Text)->SetPadding(FMargin(0,Part?4:12,16,Part?16:0));
   }
  }
  auto* Footer=Cast<UTextBlock>(Tree->FindWidget(TEXT("AgreementAcknowledgement")));if(!Footer){Footer=Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(),TEXT("AgreementAcknowledgement"));Panel->AddChildToCanvas(Footer);}
  Footer->SetFont(FSlateFontInfo(LoadObject<UFont>(nullptr,TEXT("/Game/Fonts/Noto_Sans_SC/static/NotoSansSC-Regular_Font")),16));Footer->SetAutoWrapText(true);Footer->SetColorAndOpacity(FSlateColor(FLinearColor(.72f,.77f,.77f)));
  Footer->SetText(Localized(TEXT("Agreement.V2.Acknowledgement"),TEXT("By continuing, you acknowledge the above notice and agree to the User Agreement."),TEXT("继续即表示您已知悉上述提示，并同意用户协议。")));Place(Footer,{100,604},{740,54});
  for(bool Accept:{false,true})
  {
   auto* Button=Tree->FindWidget(Accept?TEXT("PageAccept"):TEXT("PageCancel"));Place(Button,{Accept?500.f:100.f,682},{340,58});
   auto* Label=CastChecked<UTextBlock>(Tree->FindWidget(Accept?TEXT("AcceptLabel"):TEXT("CancelLabel")));auto Style=Label->GetFont();Style.Size=20;Label->SetFont(Style);Label->SetText(Localized(Accept?TEXT("Agreement.V2.Accept"):TEXT("Agreement.V2.Exit"),Accept?TEXT("ACCEPT"):TEXT("EXIT"),Accept?TEXT("接受"):TEXT("退出")));
  }
  CastChecked<UImage>(Tree->FindWidget(TEXT("PageFrame")))->SetBrush(CastChecked<UImage>(Language->WidgetTree->FindWidget(TEXT("PageFrame")))->GetBrush());UVTGMenuSubPage::RemoveBackdrop(Tree);
  auto* Defaults=CastChecked<UVTGMenuSubPage>(BP->GeneratedClass->GetDefaultObject());Defaults->bUserAgreement=true;Defaults->bShowCancel=true;Defaults->TitleEnglish=Title->GetText();Defaults->TitleChinese=FText::AsCultureInvariant(TEXT("免责声明与用户协议"));
  check(AlleyFix::Save(BP));
  auto* Menu=LoadObject<UWidgetBlueprint>(nullptr,TEXT("/Game/Widget/MainMenu/MainMenu/WBP_MainMenu"));check(Menu);Backup(Menu);CastChecked<UVTGMainMenu>(Menu->GeneratedClass->GetDefaultObject())->AgreementVersion=2;check(AlleyFix::Save(Menu));
  FString Output;check(FJsonSerializer::Serialize(Translations,TJsonWriterFactory<>::Create(&Output)));check(FFileHelper::SaveStringToFile(Output,*(FPaths::ProjectDir()/TEXT("Scripts/PlaytestFollowup/AgreementReviewed.zh-Hans.json"))));
 }
 check(CastChecked<UVTGMenuSubPage>(BP->GeneratedClass->GetDefaultObject())->bUserAgreement);
 check(CastChecked<UTextBlock>(BP->WidgetTree->FindWidget(TEXT("PageTitle")))->GetFont().Size==28);
 check(CastChecked<UTextBlock>(BP->WidgetTree->FindWidget(TEXT("PageBody")))->GetFont().Size==17);
 check(BP->WidgetTree->FindWidget(TEXT("AgreementAcknowledgement")));
 UE_LOG(LogTemp,Display,TEXT("EXTRA REPAIR PASS: fixed autosave typography; explicit police State 2; distance-limited footstep waves; version-2 bilingual scrollable agreement with fixed acknowledgement and ACCEPT/EXIT."));return 0;
}
}
