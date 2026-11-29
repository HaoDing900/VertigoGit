// Kept separate from the original asset installer: this migration preserves authored layout/content.
static int32 PolishMenuPages(bool Apply)
{
 const TCHAR* Names[]={TEXT("WBP_ChooseLanguage"),TEXT("WBP_UserAgreement"),TEXT("WBP_NewGameConfirm")};
 for(int32 I=0;I<3;++I)
 {
  FString Path=FString(TEXT("/Game/Widget/MainMenu/"))+Names[I];
  auto* BP=LoadObject<UWidgetBlueprint>(nullptr,*Path);check(BP);
  auto* Meta=BP->GetOutermost()->GetMetaData();
  const bool Migrated=FString(Meta->GetValue(BP,TEXT("VTG.MenuTypographyRevision")))==TEXT("1");
  if(Apply&&!Migrated)
  {
   FString File=FPackageName::LongPackageNameToFilename(Path,FPackageName::GetAssetPackageExtension());
   FString Backup=FPaths::ProjectDir()/TEXT("Scripts/MainMenuPolish/Backup")/FPaths::GetCleanFilename(File);
   IFileManager::Get().MakeDirectory(*FPaths::GetPath(Backup),true);
   if(!IFileManager::Get().FileExists(*Backup))check(IFileManager::Get().Copy(*Backup,*File)==COPY_OK);
   BP->WidgetTree->ForEachWidget([&](UWidget* W)
   {
    if(auto* Label=Cast<UTextBlock>(W))
    {
     if(Label->GetFName()==TEXT("Breadcrumb"))return;
     auto Font=Label->GetFont();int32 Before=Font.Size;
     Font.Size=FMath::Max(1,Before-((I==0&&Label->GetFName()==TEXT("PageTitle"))?4:2));Label->SetFont(Font);
     UE_LOG(LogTemp,Display,TEXT("MENU POLISH %s.%s: %d -> %d"),Names[I],*Label->GetName(),Before,static_cast<int32>(Font.Size));
    }
    if(auto* Combo=Cast<UComboBoxString>(W)){auto Font=Combo->GetFont();Font.Size=FMath::Max(1,Font.Size-2);Combo->Font=Font;}
   });
   Meta->SetValue(BP,TEXT("VTG.MenuTypographyRevision"),TEXT("1"));
   if(!PersistMenu(BP))return 20;
  }
  check(FString(Meta->GetValue(BP,TEXT("VTG.MenuTypographyRevision")))==TEXT("1"));
  check(CastChecked<UTextBlock>(BP->WidgetTree->FindWidget(TEXT("Breadcrumb")))->GetFont().Size==16);
 }
 auto* Menu=LoadObject<UWidgetBlueprint>(nullptr,TEXT("/Game/Widget/MainMenu/MainMenu/WBP_MainMenu"));check(Menu);
 auto* Defaults=CastChecked<UVTGMainMenu>(Menu->GeneratedClass->GetDefaultObject());
 check(Defaults->NewGameSequence&&Defaults->NewGameSequence->GetName()==TEXT("LS_MainMenu_SaSitToStand"));
 UE_LOG(LogTemp,Display,TEXT("MENU POLISH PASS: persisted typography migration, MAIN MENU unchanged, stand-up sequence reference"));
 return 0;
}
