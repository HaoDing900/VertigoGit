// Seed once; subsequent runs preserve Designer wording and reviewed translations.
namespace FirstRunNotice
{
int32 Install(bool Verify)
{
 const TCHAR* Path=TEXT("/Game/Widget/MainMenu/WBP_InternalTestNotice");
 auto* BP=LoadObject<UWidgetBlueprint>(nullptr,Path);const bool Created=!BP;
 struct FCopy{const TCHAR* Widget;const TCHAR* Key;const TCHAR* Source;const TCHAR* English;};
 const FCopy Copy[]={
  {TEXT("Breadcrumb"),TEXT("InternalTest.Breadcrumb"),TEXT("内部测试"),TEXT("INTERNAL PLAYTEST")},
  {TEXT("PageTitle"),TEXT("InternalTest.Title"),TEXT("Demo 内部测试说明"),TEXT("Demo Internal Test Notice")},
  {TEXT("PageBody"),TEXT("InternalTest.Body"),TEXT("本项目开发进度为第一版 Demo，仅用于内部测试。\n\n未完成的部分包括：\n• 手动存档系统的调试\n• Credit page\n• 配音\n\nMusic 来源：Ovani sound、Scattle"),TEXT("This project is at the first demo stage and is intended for internal testing only.\n\nThe following are not yet complete:\n• Debugging of the manual save system\n• Credits page\n• Voice acting\n\nMusic sources: Ovani sound, Scattle")},
  {TEXT("AcceptLabel"),TEXT("InternalTest.Continue"),TEXT("继续"),TEXT("CONTINUE")},
  {TEXT("CancelLabel"),TEXT("InternalTest.Back"),TEXT("返回"),TEXT("BACK")}
 };
 if(Created)
 {
  check(!Verify);auto* Package=CreatePackage(Path);
  BP=CastChecked<UWidgetBlueprint>(FKismetEditorUtilities::CreateBlueprint(UVTGMenuSubPage::StaticClass(),Package,TEXT("WBP_InternalTestNotice"),BPTYPE_Normal,UWidgetBlueprint::StaticClass(),UWidgetBlueprintGeneratedClass::StaticClass()));
  FAssetRegistryModule::AssetCreated(BP);UVTGMenuSubPage::BuildDefaultLayout(BP->WidgetTree);UVTGMenuSubPage::RemoveBackdrop(BP->WidgetTree);
  auto* Language=LoadObject<UWidgetBlueprint>(nullptr,TEXT("/Game/Widget/MainMenu/WBP_ChooseLanguage"));check(Language);
  CastChecked<UImage>(BP->WidgetTree->FindWidget(TEXT("PageFrame")))->SetBrush(CastChecked<UImage>(Language->WidgetTree->FindWidget(TEXT("PageFrame")))->GetBrush());
  for(const auto& Row:Copy)
  {
   auto* Text=CastChecked<UTextBlock>(BP->WidgetTree->FindWidget(Row.Widget));
   Text->SetText(FText::ChangeKey(TEXT("VTG.MenuUI"),Row.Key,FText::FromString(Row.Source)));
   auto Font=Text->GetFont();Font.Size=Text->GetFName()==TEXT("PageTitle")?28:Text->GetFName()==TEXT("PageBody")?20:Text->GetFName()==TEXT("Breadcrumb")?16:20;Text->SetFont(Font);
  }
  auto* Scroll=CastChecked<UScrollBox>(BP->WidgetTree->FindWidget(TEXT("BodyScroll")));auto* Slot=CastChecked<UCanvasPanelSlot>(Scroll->Slot);Slot->SetPosition({100,260});Slot->SetSize({740,360});
  for(const TCHAR* Button:{TEXT("PageAccept"),TEXT("PageCancel")})CastChecked<UCanvasPanelSlot>(BP->WidgetTree->FindWidget(Button)->Slot)->SetPosition({FCString::Strcmp(Button,TEXT("PageAccept"))==0?500.f:100.f,682});
  FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);FCompilerResultsLog Log;
  FKismetEditorUtilities::CompileBlueprint(BP,EBlueprintCompileOptions::None,&Log);check(Log.NumErrors==0 && BP->Status!=BS_Error);PlaytestFollowup::Save(BP);
  FString Error;checkf(VTGManualLocalization::GatherAssetAndSave(BP,Error),TEXT("%s"),*Error);
  for(const auto& Row:Copy)
  {
   checkf(VTGManualLocalization::SetReviewedTranslation(TEXT("VTG.MenuUI"),Row.Key,Row.Source,TEXT("en-US"),Row.English,Error),TEXT("%s"),*Error);
   checkf(VTGManualLocalization::SetReviewedTranslation(TEXT("VTG.MenuUI"),Row.Key,Row.Source,TEXT("zh-Hans"),Row.Source,Error),TEXT("%s"),*Error);
  }
  checkf(VTGManualLocalization::Compile(Error),TEXT("%s"),*Error);
 }
 check(BP && BP->GeneratedClass);
 auto* Menu=LoadObject<UWidgetBlueprint>(nullptr,TEXT("/Game/Widget/MainMenu/MainMenu/WBP_MainMenu"));check(Menu);
 auto* Defaults=CastChecked<UVTGMainMenu>(Menu->GeneratedClass->GetDefaultObject());
 if(!Verify && Defaults->InternalTestPageClass!=BP->GeneratedClass){PlaytestExtra::Backup(Menu);Defaults->InternalTestPageClass=BP->GeneratedClass;check(AlleyFix::Save(Menu));}
 check(Defaults->InternalTestPageClass==BP->GeneratedClass);
 UE_LOG(LogTemp,Display,TEXT("FIRST RUN NOTICE PASS: Designer-authored Chinese Origin, reviewed English/Chinese translations, first-run class assigned; existing wording preserved."));return 0;
}
}
