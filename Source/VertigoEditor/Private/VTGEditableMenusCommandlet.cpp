#include "VTGEditableMenusCommandlet.h"
#include "VTGManualLocalization.h"
#include "UI/VTGMainMenu.h"
#include "UI/VTGPauseMenu.h"
#include "UI/VTGMenuSubPage.h"
#include "UI/VTGLanguageSettingsPage.h"
#include "UI/VTGExitConfirmPage.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/ComboBoxString.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Engine/Font.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "WidgetBlueprint.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/MetaData.h"
#include "UObject/SavePackage.h"
#include "UObject/UObjectHash.h"
#include "Internationalization/TextNamespaceUtil.h"

namespace EditableMenus
{
const TCHAR* MainPath=TEXT("/Game/Widget/MainMenu/MainMenu/WBP_MainMenu");
const TCHAR* PausePath=TEXT("/Game/Widget/WBP_PauseMenu");
const TCHAR* LanguagePath=TEXT("/Game/Widget/PauseMenu/WBP_PauseLanguage");
const TCHAR* ExitPath=TEXT("/Game/Widget/PauseMenu/WBP_PauseExitConfirm");
const TCHAR* NS=TEXT("VTG.MenuUI");
struct FSeed {FString Key,English,Chinese;};
TArray<FSeed> Seeds;
FString Source(const FText& T){const auto* S=FTextInspector::GetSourceString(T);return S?*S:T.ToString();}
bool Migrated(UWidgetBlueprint* BP){return FString(BP->GetOutermost()->GetMetaData()->GetValue(BP,TEXT("VTG.EditableMenuTextRevision")))==TEXT("1");}
void Backup(UObject* O)
{
 FString File=FPackageName::LongPackageNameToFilename(O->GetOutermost()->GetName(),FPackageName::GetAssetPackageExtension());
 FString To=FPaths::ProjectSavedDir()/TEXT("Backups/EditableMenus")/FPaths::GetCleanFilename(File);
 IFileManager::Get().MakeDirectory(*FPaths::GetPath(To),true);
 if(IFileManager::Get().FileExists(*File)&&!IFileManager::Get().FileExists(*To))check(IFileManager::Get().Copy(*To,*File)==COPY_OK);
}
void Save(UWidgetBlueprint* BP)
{
 BP->GetOutermost()->GetMetaData()->SetValue(BP,TEXT("VTG.EditableMenuTextRevision"),TEXT("1"));
 FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);FCompilerResultsLog Log;
 FKismetEditorUtilities::CompileBlueprint(BP,EBlueprintCompileOptions::None,&Log);check(Log.NumErrors==0&&BP->Status!=BS_Error);
 FSavePackageArgs A;A.TopLevelFlags=RF_Public|RF_Standalone;A.SaveFlags=SAVE_NoError;
 check(UPackage::SavePackage(BP->GetOutermost(),BP,*FPackageName::LongPackageNameToFilename(BP->GetOutermost()->GetName(),FPackageName::GetAssetPackageExtension()),A));
}
FText Text(const FString& Key,const FString& English,const FString& Chinese)
{
 Seeds.Add({Key,English,Chinese});return FText::ChangeKey(NS,Key,FText::FromString(English));
}
void Label(UWidgetBlueprint* BP,const TCHAR* Name,const FString& Key,const FString& En,const FString& Zh)
{
 CastChecked<UTextBlock>(BP->WidgetTree->FindWidget(Name))->SetText(Text(Key,En,Zh));
}
void Names(TMap<FString,FText>& Values,const FString& Prefix)
{
 Values.Add(TEXT("en-US"),Text(Prefix+TEXT(".LanguageNames.English"),TEXT("English"),TEXT("English")));
 Values.Add(TEXT("zh-Hans"),Text(Prefix+TEXT(".LanguageNames.Chinese"),TEXT("简体中文"),TEXT("简体中文")));
 Values.Add(TEXT("origin"),Text(Prefix+TEXT(".LanguageNames.Origin"),TEXT("Origin (Development)"),TEXT("原文（开发）")));
}
UWidgetBlueprint* CreatePage(const TCHAR* Path,UUserWidget* Template)
{
 auto* BP=LoadObject<UWidgetBlueprint>(nullptr,Path);
 if(BP)return BP;
 FString Name=FPackageName::GetLongPackageAssetName(Path);auto* P=CreatePackage(Path);
 BP=CastChecked<UWidgetBlueprint>(FKismetEditorUtilities::CreateBlueprint(Template->GetClass(),P,*Name,BPTYPE_Normal,UWidgetBlueprint::StaticClass(),UWidgetBlueprintGeneratedClass::StaticClass()));
 BP->WidgetTree->Rename(nullptr,GetTransientPackage(),REN_DontCreateRedirectors|REN_NonTransactional);
 BP->WidgetTree=DuplicateObject<UWidgetTree>(Template->WidgetTree,BP,TEXT("WidgetTree"));
 // Native UUserWidget trees are transient. An authored Blueprint tree must survive a reload.
 TArray<UObject*> TreeObjects;GetObjectsWithOuter(BP->WidgetTree,TreeObjects,true);TreeObjects.Add(BP->WidgetTree);
 for(auto* Object:TreeObjects){Object->ClearFlags(RF_Transient|RF_DuplicateTransient|RF_TextExportTransient);Object->SetFlags(RF_Transactional);}
 BP->WidgetTree->ForEachWidget([](UWidget* W)
 {
  if(auto* B=Cast<UButton>(W))B->OnClicked.Clear();
  if(auto* C=Cast<UComboBoxString>(W)){C->OnSelectionChanged.Clear();C->OnGenerateWidgetEvent.Unbind();C->ClearOptions();}
 });
 FKismetEditorUtilities::CompileBlueprint(BP);FAssetRegistryModule::AssetCreated(BP);return BP;
}
void NormalizeLabels(UWidgetBlueprint* BP)
{
 BP->WidgetTree->ForEachWidget([&](UWidget* W)
 {
  if(auto* T=Cast<UTextBlock>(W))
  {
   auto Value=T->GetText();if(Source(Value).IsEmpty())return;
   if(Value.IsCultureInvariant()||FTextInspector::GetKey(Value).Get(FString()).IsEmpty())
    T->SetText(FText::ChangeKey(NS,BP->GetName()+TEXT(".")+T->GetName(),FText::FromString(Source(Value))));
  }
 });
}
}
UVTGEditableMenusCommandlet::UVTGEditableMenusCommandlet(){IsClient=false;IsServer=false;IsEditor=true;LogToConsole=true;}
int32 UVTGEditableMenusCommandlet::Main(const FString& Params)
{
 using namespace EditableMenus;
 const bool Apply=FParse::Param(*Params,TEXT("Apply"));FString Error;
 const TArray<const TCHAR*> PagePaths={TEXT("/Game/Widget/MainMenu/WBP_ChooseLanguage"),TEXT("/Game/Widget/MainMenu/WBP_UserAgreement"),TEXT("/Game/Widget/MainMenu/WBP_NewGameConfirm")};
 auto* Main=LoadObject<UWidgetBlueprint>(nullptr,MainPath);auto* Pause=LoadObject<UWidgetBlueprint>(nullptr,PausePath);check(Main&&Pause);
 TArray<UWidgetBlueprint*> Pages;
 if(Apply)
 {
  Backup(Main);Backup(Pause);Backup(LoadObject<UObject>(nullptr,TEXT("/Game/Widget/Loading/WBP_VTGLoadingScreen")));
  const FString Catalog=FPaths::ProjectDir()/TEXT("Localization/ManualTranslations.json");
  const FString CatalogBackup=FPaths::ProjectSavedDir()/TEXT("Backups/EditableMenus/ManualTranslations.json");
  if(!IFileManager::Get().FileExists(*CatalogBackup))check(IFileManager::Get().Copy(*CatalogBackup,*Catalog)==COPY_OK);
  // Preserve translation contents, source snapshots and approvals after the user's move.
  int32 Changed=0;
  checkf(VTGManualLocalization::RelocateAssetContexts(TEXT("/Game/ThirdPerson/Blueprints/UI/MainMenu/"),TEXT("/Game/Widget/MainMenu/MainMenu/"),Changed,Error),TEXT("%s"),*Error);
  checkf(VTGManualLocalization::RelocateAssetContexts(TEXT("/Game/ThirdPerson/Blueprints/UI/WBP_PauseMenu"),PausePath,Changed,Error),TEXT("%s"),*Error);
 }
 for(int32 I=0;I<PagePaths.Num();++I)
 {
  auto* BP=LoadObject<UWidgetBlueprint>(nullptr,PagePaths[I]);check(BP);Pages.Add(BP);
  if(Apply&&!Migrated(BP))
  {
   Backup(BP);auto* D=CastChecked<UVTGMenuSubPage>(BP->GeneratedClass->GetDefaultObject());
   FString Prefix=I==0?TEXT("ChooseLanguage"):I==1?TEXT("Agreement"):TEXT("NewGameConfirm");
   Label(BP,TEXT("PageTitle"),Prefix+TEXT(".Title"),Source(D->TitleEnglish),Source(D->TitleChinese));
   Label(BP,TEXT("PageBody"),Prefix+TEXT(".Body"),Source(D->BodyEnglish),Source(D->BodyChinese));
   Label(BP,TEXT("AcceptLabel"),Prefix+TEXT(".Accept"),Source(D->AcceptEnglish),Source(D->AcceptChinese));
   Label(BP,TEXT("CancelLabel"),Prefix+TEXT(".Back"),TEXT("Back"),TEXT("返回"));
   Names(D->LanguageNames,Prefix);NormalizeLabels(BP);Save(BP);
  }
 }
 auto* Language=LoadObject<UWidgetBlueprint>(nullptr,LanguagePath);auto* Exit=LoadObject<UWidgetBlueprint>(nullptr,ExitPath);
 if(Apply)
 {
  auto* Frame=LoadObject<UTexture2D>(nullptr,TEXT("/Game/2DArt/UI/GameOption/ExtendedUIBox"));check(Frame);
  if(!Language){auto* Template=NewObject<UVTGLanguageSettingsPage>();Template->Initialize();Template->Configure(nullptr,Frame);Language=CreatePage(LanguagePath,Template);}
  if(!Exit){auto* Template=NewObject<UVTGExitConfirmPage>();Template->Initialize();Template->Configure(nullptr,Frame,TSoftObjectPtr<UWorld>());Exit=CreatePage(ExitPath,Template);}
  if(!Migrated(Language))
  {
   Backup(Language);
   Label(Language,TEXT("SettingsBreadcrumb"),TEXT("PauseLanguage.Breadcrumb"),TEXT("PAUSE / SETTINGS"),TEXT("暂停 / 设置"));
   Label(Language,TEXT("LanguageHeading"),TEXT("PauseLanguage.Title"),TEXT("Language"),TEXT("语言"));
   Label(Language,TEXT("DisplayLanguageLabel"),TEXT("PauseLanguage.Field"),TEXT("Display Language"),TEXT("显示语言"));
   Label(Language,TEXT("LanguageHelp"),TEXT("PauseLanguage.Help"),TEXT("Changes apply immediately and are saved automatically."),TEXT("选择后立即生效并自动保存。"));
   Label(Language,TEXT("LanguageBackLabel"),TEXT("PauseLanguage.Back"),TEXT("Back"),TEXT("返回"));
   auto* D=CastChecked<UVTGLanguageSettingsPage>(Language->GeneratedClass->GetDefaultObject());Names(D->LanguageNames,TEXT("PauseLanguage"));
   D->ChangeLanguageError=Text(TEXT("PauseLanguage.Error"),TEXT("Could not change language. Please try again."),TEXT("语言切换失败，请重试。"));
   NormalizeLabels(Language);Save(Language);
  }
  if(!Migrated(Exit))
  {
   Backup(Exit);
   Label(Exit,TEXT("ExitBreadcrumb"),TEXT("PauseExit.Breadcrumb"),TEXT("PAUSE / EXIT"),TEXT("暂停 / 退出"));
   Label(Exit,TEXT("ExitHeading"),TEXT("PauseExit.Title"),TEXT("Exit Game"),TEXT("退出游戏"));
   Label(Exit,TEXT("ExitQuestion"),TEXT("PauseExit.Question"),TEXT("Where do you want to go?"),TEXT("要去哪里？"));
   Label(Exit,TEXT("ExitToMainMenuLabel"),TEXT("PauseExit.MainMenu"),TEXT("Return to Main Menu"),TEXT("返回主菜单"));
   Label(Exit,TEXT("ExitToDesktopLabel"),TEXT("PauseExit.Desktop"),TEXT("Quit to Desktop"),TEXT("退出到桌面"));
   Label(Exit,TEXT("ExitWarning"),TEXT("PauseExit.Warning"),TEXT("Progress since your last save will be lost."),TEXT("上次存档之后的进度将会丢失。"));
   Label(Exit,TEXT("ExitBackLabel"),TEXT("PauseExit.Back"),TEXT("Back"),TEXT("返回"));
   NormalizeLabels(Exit);Save(Exit);
  }
  if(FString(Language->GetOutermost()->GetMetaData()->GetValue(Language,TEXT("VTG.EditableOptionsRevision")))!=TEXT("1"))
  {
   auto* Combo=CastChecked<UComboBoxString>(Language->WidgetTree->FindWidget(TEXT("LanguageSelection")));
   Combo->Font=FSlateFontInfo(LoadObject<UFont>(nullptr,TEXT("/Game/Fonts/Noto_Sans_SC/static/NotoSansSC-Regular_Font")),22);
   Language->GetOutermost()->GetMetaData()->SetValue(Language,TEXT("VTG.EditableOptionsRevision"),TEXT("1"));Save(Language);
  }
  if(!Migrated(Main))
  {
   for(const auto& Pair:TArray<TPair<FName,FString>>{{TEXT("Button_86"),TEXT("NewGame")},{TEXT("Button"),TEXT("Continue")}})
   {
    auto* B=CastChecked<UButton>(Main->WidgetTree->FindWidget(Pair.Key));
    CastChecked<UTextBlock>(B->GetContent())->SetText(Text(TEXT("MainMenu.")+Pair.Value,Pair.Value==TEXT("NewGame")?TEXT("New Game"):TEXT("Continue"),Pair.Value==TEXT("NewGame")?TEXT("新游戏"):TEXT("继续游戏")));
   }
   Names(CastChecked<UVTGMainMenu>(Main->GeneratedClass->GetDefaultObject())->LanguageNames,TEXT("MainMenu"));NormalizeLabels(Main);Save(Main);
  }
  auto* PD=CastChecked<UVTGPauseMenu>(Pause->GeneratedClass->GetDefaultObject());PD->LanguagePageClass=Language->GeneratedClass;PD->ExitPageClass=Exit->GeneratedClass;
  NormalizeLabels(Pause);Save(Pause);
 }
 check(Language&&Exit);Pages.Add(Language);Pages.Add(Exit);Pages.Add(Main);Pages.Add(Pause);
 if(Apply)
 {
  for(auto* BP:Pages)
  {
   auto* Meta=BP->GetOutermost()->GetMetaData();
   if(FString(Meta->GetValue(BP,TEXT("VTG.EditableLanguageNamesRevision")))==TEXT("1"))continue;
   auto* Defaults=BP->GeneratedClass->GetDefaultObject();
   TMap<FString,FText>* Values=nullptr;
   if(auto* P=Cast<UVTGMainMenu>(Defaults))Values=&P->LanguageNames;
   if(auto* P=Cast<UVTGMenuSubPage>(Defaults))Values=&P->LanguageNames;
   if(auto* P=Cast<UVTGLanguageSettingsPage>(Defaults))Values=&P->LanguageNames;
   if(Values){Names(*Values,BP->GetName());Meta->SetValue(BP,TEXT("VTG.EditableLanguageNamesRevision"),TEXT("1"));Save(BP);}
  }
  for(auto* BP:Pages)
  {
   bool Changed=false;
   BP->WidgetTree->ForEachWidget([&](UWidget* W)
   {
    const FText Value=W->GetToolTipText();const FString Origin=Source(Value);
    if(!Origin.IsEmpty()&&(Value.IsCultureInvariant()||FTextInspector::GetKey(Value).Get(FString()).IsEmpty()))
    {
     W->SetToolTipText(Text(BP->GetName()+TEXT(".")+W->GetName()+TEXT(".Tooltip"),Origin,Origin==TEXT("Display Language")?TEXT("显示语言"):Origin));Changed=true;
    }
   });
   if(Changed)Save(BP);
   checkf(VTGManualLocalization::GatherAssetAndSave(BP,Error),TEXT("%s"),*Error);
  }
  for(auto* BP:Pages)BP->WidgetTree->ForEachWidget([&](UWidget* W)
  {
   const FText Tooltip=W->GetToolTipText();
   if(!Source(Tooltip).IsEmpty())
    checkf(VTGManualLocalization::ApproveDisplayText(TextNamespaceUtil::StripPackageNamespace(FTextInspector::GetNamespace(Tooltip).Get(FString())),FTextInspector::GetKey(Tooltip).Get(FString()),Error),TEXT("%s"),*Error);
   if(auto* Label=Cast<UTextBlock>(W))
   {
    const auto Value=Label->GetText();if(Source(Value).IsEmpty())return;
    const FString Namespace=TextNamespaceUtil::StripPackageNamespace(FTextInspector::GetNamespace(Value).Get(FString()));
    checkf(VTGManualLocalization::ApproveDisplayText(Namespace,FTextInspector::GetKey(Value).Get(FString()),Error),TEXT("%s"),*Error);
   }
  });
  for(const auto& S:Seeds)
  {
   checkf(VTGManualLocalization::ApproveDisplayText(NS,S.Key,Error),TEXT("%s"),*Error);
   checkf(VTGManualLocalization::SetTranslation(NS,S.Key,TEXT("en-US"),S.English,Error),TEXT("%s"),*Error);
   checkf(VTGManualLocalization::SetTranslation(NS,S.Key,TEXT("zh-Hans"),S.Chinese,Error),TEXT("%s"),*Error);
  }
  checkf(VTGManualLocalization::Compile(Error),TEXT("%s"),*Error);
 }
 for(auto* BP:Pages)check(Migrated(BP));
 auto* PD=CastChecked<UVTGPauseMenu>(Pause->GeneratedClass->GetDefaultObject());check(PD->LanguagePageClass==Language->GeneratedClass&&PD->ExitPageClass==Exit->GeneratedClass);
 UE_LOG(LogTemp,Display,TEXT("EDITABLE MENUS PASS: seven designer-authored menu assets, translated FTexts, relocated contexts, pause page classes assigned"));return 0;
}
