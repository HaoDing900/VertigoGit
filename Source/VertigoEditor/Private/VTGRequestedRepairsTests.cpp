#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Internationalization/TextLocalizationManager.h"
#include "Internationalization/TextLocalizationResource.h"
#include "WidgetBlueprint.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Slider.h"
#include "Engine/Texture2D.h"
#include "VTGManualLocalization.h"
#include "UObject/Package.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Dialogue.h"
#include "DialogueSM.h"
#include "HAL/FileManager.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTGRequestedSliderTest,"Vertigo.Settings.CapsuleSliders",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FVTGRequestedSliderTest::RunTest(const FString&)
{
 auto* B=LoadObject<UWidgetBlueprint>(nullptr,TEXT("/Game/Widget/Settings/WBP_Settings"));if(!TestNotNull(TEXT("Settings asset loads"),B))return false;
 auto* Mouse=CastChecked<USlider>(B->WidgetTree->FindWidget(TEXT("MouseSensitivitySlider")));auto* Sound=CastChecked<USlider>(B->WidgetTree->FindWidget(TEXT("MasterVolumeSlider")));
 auto* Texture=LoadObject<UTexture2D>(nullptr,TEXT("/Game/2DArt/UI/CrystalCapsule"));
 const auto Expected=GetDefault<USlider>()->GetWidgetStyle().NormalThumbImage.ImageSize*3.f;
 for(auto* Slider:{Mouse,Sound})
 {
  const auto& Style=Slider->GetWidgetStyle();TestEqual(TEXT("Horizontal rails have the same two-pixel thickness"),Style.BarThickness,2.f);
  TestTrue(TEXT("Capsule is the actual slider handle"),Style.NormalThumbImage.GetResourceObject()==Texture && Style.HoveredThumbImage.GetResourceObject()==Texture);
  TestTrue(TEXT("Handle dimensions are twice the previous capsule size"),FVector2D(Style.NormalThumbImage.ImageSize).Equals(FVector2D(Expected)));
 }
 TestTrue(TEXT("Both rails share identical brush sizes"),Mouse->GetWidgetStyle().NormalBarImage.ImageSize==Sound->GetWidgetStyle().NormalBarImage.ImageSize);
 return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTGBarPublishedTranslationsTest,"Vertigo.Localization.BarReviewedCoverage",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FVTGBarPublishedTranslationsTest::RunTest(const FString&)
{
 FString Json;check(FFileHelper::LoadFileToString(Json,*(FPaths::ProjectDir()/TEXT("Localization/ManualTranslations.json"))));TSharedPtr<FJsonObject> Root;check(FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),Root));
 auto& Manager=FTextLocalizationManager::Get();const bool Preview=Manager.IsGameLocalizationPreviewEnabled();const FString Previous=Manager.GetConfiguredGameLocalizationPreviewLanguage();
 ON_SCOPE_EXIT {if(Preview)Manager.EnableGameLocalizationPreview(Previous);else Manager.DisableGameLocalizationPreview();Manager.WaitForAsyncTasks();};
 Manager.EnableGameLocalizationPreview(TEXT("en-US"));Manager.WaitForAsyncTasks();int32 Count=0;bool Has26=false,Has44=false;
 for(const auto& Row:Root->GetArrayField(TEXT("entries")))
 {
  const auto Entry=Row->AsObject();const FString Context=Entry->GetStringField(TEXT("context"));if(!Context.StartsWith(TEXT("/Game/Narrative/Dialogues/Levels/L2BarNStreetOutside/L2_Bar_NPC.")))continue;
  const TSharedPtr<FJsonObject>* English=nullptr;auto Translations=Entry->GetObjectField(TEXT("translations"));if(!Translations->TryGetObjectField(TEXT("en-US"),English))continue;
  const FString Source=Entry->GetStringField(TEXT("source")),Translation=(*English)->GetStringField(TEXT("text"));
  if(!Context.Contains(TEXT("DialogueTemplate.")) || Translation.IsEmpty() || Translation==Source || (*English)->GetStringField(TEXT("reviewedSource"))!=Source || !Entry->GetStringField(TEXT("lockReason")).IsEmpty())continue;
  TestTrue(*FString::Printf(TEXT("Saved reviewed translation is published: %s"),*Context),Entry->GetBoolField(TEXT("approvedDisplayText")));
  const auto Text=FText::ChangeKey(Entry->GetStringField(TEXT("namespace")),Entry->GetStringField(TEXT("key")),FText::FromString(Source));
  TestEqual(*FString::Printf(TEXT("Compiled English matches the saved translation: %s"),*Context),Text.ToString(),Translation);
  Has26|=Context.Contains(TEXT("DialogueNode_NPC_26 :"));Has44|=Context.Contains(TEXT("DialogueNode_NPC_44 :"));++Count;
 }
 TestTrue(TEXT("Both reported nodes are covered"),Has26 && Has44);AddInfo(FString::Printf(TEXT("Verified %d reviewed English fields across the real L2 Bar dialogue"),Count));return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTGLocalizationFreshnessTest,"Vertigo.Localization.AuthoritativeSourceAndFreshness",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FVTGLocalizationFreshnessTest::RunTest(const FString&)
{
 const FString Directory=FPaths::ProjectSavedDir()/TEXT("Automation/LocalizationFreshness")/FGuid::NewGuid().ToString();VTGManualLocalization::SetTestStorageDirectory(Directory);
 ON_SCOPE_EXIT {VTGManualLocalization::SetTestStorageDirectory(FString());};
 auto* Package=CreatePackage(*(TEXT("/Temp/VTG_Freshness_")+FGuid::NewGuid().ToString(EGuidFormats::Digits)));
 auto* B=FKismetEditorUtilities::CreateBlueprint(UDialogue::StaticClass(),Package,TEXT("DialogueAuthoring"),BPTYPE_Normal,UBlueprint::StaticClass(),UBlueprintGeneratedClass::StaticClass());
 auto* Source=NewObject<UDialogue>(B,TEXT("DialogueTemplate"));auto* Node=NewObject<UDialogueNode_NPC>(Source);Node->Line.Text=FText::ChangeKey(TEXT("VTG.Freshness"),TEXT("Line"),FText::FromString(TEXT("New authored line")));
 auto* Compiled=NewObject<UDialogue>(B->GeneratedClass,TEXT("DialogueTemplate"));auto* Old=NewObject<UDialogueNode_NPC>(Compiled);Old->Line.Text=FText::ChangeKey(TEXT("VTG.Freshness"),TEXT("Line"),FText::FromString(TEXT("Old compiled line")));
 FString Error;TestTrue(TEXT("Gather ignores stale generated dialogue copies"),VTGManualLocalization::GatherAssetAndSave(B,Error));
 TestTrue(TEXT("Authoritative source can be approved without false conflicts"),VTGManualLocalization::ApproveDisplayText(TEXT("VTG.Freshness"),TEXT("Line"),Error));
 TestTrue(TEXT("Reviewed translation saves"),VTGManualLocalization::SetTranslation(TEXT("VTG.Freshness"),TEXT("Line"),TEXT("en-US"),TEXT("First translation"),Error));
 TestTrue(TEXT("Initial resources compile"),VTGManualLocalization::Compile(Error));
 TestTrue(TEXT("A later user rewrite saves"),VTGManualLocalization::SetTranslation(TEXT("VTG.Freshness"),TEXT("Line"),TEXT("en-US"),TEXT("Latest user translation"),Error));
 IFileManager::Get().SetTimeStamp(*(Directory/TEXT("Resources/en-US/Vertigo.locres")),FDateTime::UtcNow()-FTimespan::FromSeconds(10));
 TestTrue(TEXT("PIE freshness check publishes the latest saved edit"),VTGManualLocalization::CompileIfOutdated(Error));
 FTextLocalizationResource Resource;TestTrue(TEXT("Updated English resource loads"),Resource.LoadFromFile(Directory/TEXT("Resources/en-US/Vertigo.locres"),0));
 FTextLocalizationManager::Get().UpdateFromLocalizationResource(Resource);
 TestEqual(TEXT("Compiled resource contains the user's latest rewrite"),Node->Line.Text.ToString(),FString(TEXT("Latest user translation")));
 FString Catalog;FFileHelper::LoadFileToString(Catalog,*(Directory/TEXT("ManualTranslations.json")));
 TestTrue(TEXT("The user's rewrite is retained"),Catalog.Contains(TEXT("Latest user translation")));
 TestFalse(TEXT("Compiled template never becomes the catalog Origin"),Catalog.Contains(TEXT("Old compiled line")));
 Package->SetDirtyFlag(false);if(!Error.IsEmpty())AddInfo(Error);return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTGHistoryNoteRewriteTest,"Vertigo.Localization.HistoryNoteUserRewrites",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FVTGHistoryNoteRewriteTest::RunTest(const FString&)
{
 FString Json;check(FFileHelper::LoadFileToString(Json,*(FPaths::ProjectDir()/TEXT("Localization/ManualTranslations.json"))));TSharedPtr<FJsonObject> Root;check(FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),Root));
 auto& Manager=FTextLocalizationManager::Get();const bool Preview=Manager.IsGameLocalizationPreviewEnabled();const FString Previous=Manager.GetConfiguredGameLocalizationPreviewLanguage();
 ON_SCOPE_EXIT {if(Preview)Manager.EnableGameLocalizationPreview(Previous);else Manager.DisableGameLocalizationPreview();Manager.WaitForAsyncTasks();};
 for(const TCHAR* Culture:{TEXT("en-US"),TEXT("zh-Hans")})
 {
  Manager.EnableGameLocalizationPreview(Culture);Manager.WaitForAsyncTasks();int32 Count=0;
  for(const auto& Row:Root->GetArrayField(TEXT("entries")))
  {
   const auto E=Row->AsObject();if(!E->GetStringField(TEXT("context")).Contains(TEXT("PDA_L3_Apt_UlisesHistoryMessage.PDA_L3_Apt_UlisesHistoryMessage : Pages[")))continue;
   const FString Source=E->GetStringField(TEXT("source"));const TSharedPtr<FJsonObject>* Translation=nullptr;FString Expected=Source;
   if(E->GetObjectField(TEXT("translations"))->TryGetObjectField(Culture,Translation))if(!(*Translation)->GetStringField(TEXT("text")).IsEmpty())Expected=(*Translation)->GetStringField(TEXT("text"));
   const FText Text=FText::ChangeKey(E->GetStringField(TEXT("namespace")),E->GetStringField(TEXT("key")),FText::FromString(Source));
   TestEqual(TEXT("History page displays the user's current saved rewrite or intentional Origin fallback"),Text.ToString(),Expected);++Count;
  }
  TestEqual(TEXT("Both history pages are verified in each language"),Count,2);
 }
 return true;
}
#endif
