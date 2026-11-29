#include "Engine/AssetManager.h"
#include "Engine/Level.h"
#include "Engine/LevelScriptBlueprint.h"
#include "UObject/GarbageCollection.h"
#include "UObject/UObjectHash.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "LevelSequence.h"
#include "Internationalization/Regex.h"

// Read-only release audit. The manifest is independent of MapsToCook so an
// accidentally excluded mainline map cannot pass just because it is NeverCook.
int32 AuditDemoRelease()
{
 auto& Registry=FAssetRegistryModule::GetRegistry();
 Registry.SearchAllAssets(true);
 UAssetManager::Get().UpdateManagementDatabase(true);
 FString Report;
 int32 Errors=0;
 auto Log=[&](const FString& Line){Report+=Line+TEXT("\n");};
 TArray<FString> Manifest,Entries,NeverEntries,AlwaysEntries;
 if(!FFileHelper::LoadFileToStringArray(Manifest,*(FPaths::ProjectConfigDir()/TEXT("DemoReleaseMaps.txt"))))return 1;
 Manifest.RemoveAll([](const FString& Line){return Line.TrimStartAndEnd().IsEmpty() || Line.StartsWith(TEXT("#"));});
 for(auto& Map:Manifest)Map=Map.TrimStartAndEnd();
 const TCHAR* Section=TEXT("/Script/UnrealEd.ProjectPackagingSettings");
 GConfig->GetArray(Section,TEXT("MapsToCook"),Entries,GGameIni);
 GConfig->GetArray(Section,TEXT("DirectoriesToNeverCook"),NeverEntries,GGameIni);
 GConfig->GetArray(Section,TEXT("DirectoriesToAlwaysCook"),AlwaysEntries,GGameIni);
 TSet<FName> Selected,Seen;
 TArray<FName> Queue;
 TMap<FName,FName> Parent;
 for(const auto& Entry:Entries){FString Path;if(FParse::Value(*Entry,TEXT("FilePath="),Path))Selected.Add(FName(*Path));}
 auto Never=[&](FName Package)
 {
  if(UAssetManager::Get().GetPackageCookRule(Package)==EPrimaryAssetCookRule::NeverCook)return true;
  for(const auto& Entry:NeverEntries){FString Path;if(FParse::Value(*Entry,TEXT("Path="),Path) && (Package.ToString()==Path || Package.ToString().StartsWith(Path+TEXT("/"))))return true;}
  return false;
 };
 auto Add=[&](FName Package,FName From)
 {
  if(!Seen.Contains(Package)){Seen.Add(Package);Queue.Add(Package);Parent.Add(Package,From);}
 };
 if(Manifest.Num()!=15 || Selected.Num()!=15){++Errors;Log(TEXT("ERROR expected exactly 15 entry maps"));}
 for(const auto& Map:Manifest)
 {
  const FName Package(*Map);
  TArray<FAssetData> Assets;Registry.GetAssetsByPackageName(Package,Assets);
  const bool Valid=Assets.ContainsByPredicate([](const FAssetData& A){return A.AssetClassPath==UWorld::StaticClass()->GetClassPathName() && !A.IsRedirector();});
  if(!Valid || !Selected.Contains(Package) || Never(Package)){++Errors;Log(TEXT("ERROR entry map missing, excluded, or invalid: ")+Map);}
  else Log(TEXT("ENTRY OK ")+Map);
  Add(Package,NAME_None);
 }
 for(FName Package:Selected)if(!Manifest.Contains(Package.ToString())){++Errors;Log(TEXT("ERROR unexpected entry map ")+Package.ToString());}
 bool CookAll=false;GConfig->GetBool(Section,TEXT("bCookAll"),CookAll,GGameIni);
 if(CookAll){++Errors;Log(TEXT("ERROR CookAll overrides the release map list"));}
 FString DefaultMap;GConfig->GetString(TEXT("/Script/EngineSettings.GameMapsSettings"),TEXT("GameDefaultMap"),DefaultMap,GEngineIni);
 if(Manifest.IsEmpty() || FPackageName::ObjectPathToPackageName(DefaultMap)!=Manifest[0]){++Errors;Log(TEXT("ERROR GameDefaultMap does not match manifest entry"));}

 // Include existing always-cook directories as audit roots.
 for(const auto& Entry:AlwaysEntries)
 {
  FString Path;if(!FParse::Value(*Entry,TEXT("Path="),Path))continue;
  TArray<FAssetData> Assets;Registry.GetAssetsByPath(FName(*Path),Assets,true);
  for(const auto& Asset:Assets)Add(Asset.PackageName,NAME_None);
 }
 // Native string loads and config soft paths are candidates, not proof that a
 // package is cooked. Scan runtime code only; never include editor repair code.
 TArray<FString> SourceFiles,ConfigFiles;
 IFileManager::Get().FindFilesRecursive(SourceFiles,*(FPaths::ProjectDir()/TEXT("Source/Vertigo")),TEXT("*.cpp"),true,false);
 for(const TCHAR* Name:{TEXT("DefaultGame.ini"),TEXT("DefaultEngine.ini"),TEXT("DefaultInput.ini")})ConfigFiles.Add(FPaths::ProjectConfigDir()/Name);
 SourceFiles.Append(ConfigFiles);
 const FRegexPattern Pattern(TEXT("/Game/[A-Za-z0-9_./-]+"));
 TSet<FName> Dynamic;
 for(const auto& File:SourceFiles)
 {
  FString Text;if(!FFileHelper::LoadFileToString(Text,*File))continue;
  // Packaging and editor startup paths are not runtime load roots.
  TArray<FString> Lines;Text.ParseIntoArrayLines(Lines);
  for(const auto& Line:Lines)
  {
   if(Line.Contains(TEXT("PrimaryAsset")) || Line.Contains(TEXT("MapsToCook")) || Line.Contains(TEXT("DirectoriesTo")) || Line.Contains(TEXT("EditorStartupMap")))continue;
   FRegexMatcher Matcher(Pattern,Line);
   while(Matcher.FindNext())
   {
    const FString Path=Matcher.GetCaptureGroup(0);
    const FName Package(*FPackageName::ObjectPathToPackageName(Path));
    TArray<FAssetData> Assets;Registry.GetAssetsByPackageName(Package,Assets);
    if(!Assets.IsEmpty())
    {
     Dynamic.Add(Package);Add(Package,NAME_None);
     Log(TEXT("DYNAMIC CANDIDATE ")+Package.ToString()+TEXT(" | ")+File);
    }
    else Log(TEXT("UNRESOLVED STRING ")+Path+TEXT(" | ")+File);
   }
  }
 }
 // Fonts are also assembled from a weight string at runtime.
 TArray<FAssetData> Fonts;Registry.GetAssetsByPath(FName(TEXT("/Game/Fonts/Noto_Sans_SC/static")),Fonts,true);
 for(const auto& Font:Fonts){Dynamic.Add(Font.PackageName);Add(Font.PackageName,NAME_None);}

 int32 ExcludedEdges=0;
 for(int32 Index=0;Index<Queue.Num();++Index)
 {
  const FName Package=Queue[Index];
  if(Never(Package)){Log(TEXT("EXCLUDED ROOT ")+Package.ToString());continue;}
  TArray<FName> Dependencies;Registry.GetDependencies(Package,Dependencies);
  for(FName Dependency:Dependencies)
  {
   const FString Name=Dependency.ToString();
   if(!Name.StartsWith(TEXT("/Game/")) && !Name.StartsWith(TEXT("/InventorySystemX/")) && !Name.StartsWith(TEXT("/Narrative")))continue;
   if(Never(Dependency))
   {
    TArray<FName> Hard,Game;
    Registry.GetDependencies(Package,Hard,UE::AssetRegistry::EDependencyCategory::Package,UE::AssetRegistry::EDependencyQuery::Hard);
    Registry.GetDependencies(Package,Game,UE::AssetRegistry::EDependencyCategory::Package,UE::AssetRegistry::EDependencyQuery::Game);
    ++ExcludedEdges;Log(FString::Printf(TEXT("EXCLUDED DEPENDENCY %s -> %s | hard=%d game=%d"),*Package.ToString(),*Name,Hard.Contains(Dependency),Game.Contains(Dependency)));
    continue;
   }
   Add(Dependency,Package);
  }
 }
 int32 ExtraMaps=0;
 for(FName Package:Queue)
 {
  TArray<FAssetData> Assets;Registry.GetAssetsByPackageName(Package,Assets);
  if(Assets.ContainsByPredicate([](const FAssetData& A){return A.AssetClassPath==UWorld::StaticClass()->GetClassPathName() && !A.IsRedirector();}) && !Selected.Contains(Package))
  {
   ++ExtraMaps;Log(TEXT("DEPENDENT MAP ")+Package.ToString()+TEXT(" | from ")+Parent.FindRef(Package).ToString());
  }
  Log(TEXT("PACKAGE ")+Package.ToString()+TEXT(" | from ")+Parent.FindRef(Package).ToString());
 }
 Log(FString::Printf(TEXT("SUMMARY entries=%d selected=%d manifestErrors=%d packages=%d dynamicCandidates=%d excludedEdges=%d extraMaps=%d"),Manifest.Num(),Selected.Num(),Errors,Queue.Num(),Dynamic.Num(),ExcludedEdges,ExtraMaps));
 const FString Output=FPaths::ProjectSavedDir()/TEXT("QA/DemoReleaseAudit.txt");
 IFileManager::Get().MakeDirectory(*FPaths::GetPath(Output),true);
 if(!FFileHelper::SaveStringToFile(Report,*Output))return 1;
 UE_LOG(LogTemp,Display,TEXT("DEMO RELEASE entries=%d errors=%d packages=%d excludedEdges=%d extraMaps=%d report=%s"),Manifest.Num(),Errors,Queue.Num(),ExcludedEdges,ExtraMaps,*Output);
 return Errors?1:0;
}
int32 InspectMapRoutes()
{
 FString Out;
 TArray<FString> MapFiles;IFileManager::Get().FindFilesRecursive(MapFiles,*(FPaths::ProjectContentDir()/TEXT("ThirdPerson/Maps")),TEXT("*.umap"),true,false);
 TArray<FString> MapNames;for(const auto& File:MapFiles)MapNames.Add(FPaths::GetBaseFilename(File));
 auto IsMap=[&](FString Value){for(const auto& Name:MapNames)if(Value==Name || Value.EndsWith(TEXT("/")+Name) || Value.Contains(TEXT("/")+Name+TEXT(".")))return true;return false;};
 auto InspectBP=[&](UBlueprint* BP)
 {
  if(!BP)return;
  TArray<UEdGraph*> Graphs;BP->GetAllGraphs(Graphs);
  for(auto* G:Graphs)for(UEdGraphNode* N:G->Nodes)for(auto* P:N->Pins)
   if(IsMap(P->DefaultValue) || (P->DefaultObject && P->DefaultObject->IsA<UWorld>()))
    Out+=FString::Printf(TEXT("BP %s | %s | %s | %s=%s %s\n"),*BP->GetPathName(),*G->GetName(),*N->GetNodeTitle(ENodeTitleType::ListView).ToString(),*P->PinName.ToString(),*P->DefaultValue,*GetPathNameSafe(P->DefaultObject));
 };
 auto InspectObject=[&](UObject* Object)
 {
  for(TFieldIterator<FProperty> P(Object->GetClass());P;++P)
  {
   if(P->GetFName()==TEXT("ActorLabel"))continue;
   if(!P->IsA<FNameProperty>() && !P->IsA<FStrProperty>() && !P->IsA<FSoftObjectProperty>() && !P->IsA<FStructProperty>())continue;
   FString Value;P->ExportText_InContainer(0,Value,Object,Object,Object,PPF_None);
   if(IsMap(Value))Out+=FString::Printf(TEXT("OBJECT %s | %s=%s\n"),*Object->GetPathName(),*P->GetName(),*Value.Left(1200));
  }
 };
 TArray<FString> Dialogues;IFileManager::Get().FindFilesRecursive(Dialogues,*(FPaths::ProjectContentDir()/TEXT("Narrative/Dialogues/Levels")),TEXT("*.uasset"),true,false);
 for(const auto& File:Dialogues)
 {
  FString Package;FPackageName::TryConvertFilenameToLongPackageName(File,Package);
  auto* BP=LoadObject<UBlueprint>(nullptr,*Package);if(!BP)continue;InspectBP(BP);
  TArray<UObject*> Children;GetObjectsWithOuter(BP->GetOutermost(),Children,true);
  for(auto* Object:Children)InspectObject(Object);
 }
 TArray<FAssetData> Sequences;
 FAssetRegistryModule::GetRegistry().GetAssetsByClass(ULevelSequence::StaticClass()->GetClassPathName(),Sequences);
 for(const auto& Asset:Sequences)
 {
  if(!Asset.PackageName.ToString().StartsWith(TEXT("/Game/LevelNSequence/")))continue;
  UObject* Object=Asset.GetAsset();if(!Object)continue;
  if(auto* Property=FindFProperty<FObjectPropertyBase>(Object->GetClass(),TEXT("DirectorBlueprint")))
   InspectBP(Cast<UBlueprint>(Property->GetObjectPropertyValue_InContainer(Object)));
 }
 TArray<FString> BPFiles;IFileManager::Get().FindFilesRecursive(BPFiles,*(FPaths::ProjectContentDir()/TEXT("LevelNSequence")),TEXT("BPLM*.uasset"),true,false);
 BPFiles.Add(FPaths::ProjectContentDir()/TEXT("ThirdPerson/Blueprints/UI/MainMenu/WBP_MainMenu.uasset"));
 BPFiles.Add(FPaths::ProjectContentDir()/TEXT("ThirdPerson/Blueprints/BP_Player_Sa.uasset"));
 for(const auto& File:BPFiles){FString Package;FPackageName::TryConvertFilenameToLongPackageName(File,Package);InspectBP(LoadObject<UBlueprint>(nullptr,*Package));}
 for(const auto& File:MapFiles)
 {
  FString Package;FPackageName::TryConvertFilenameToLongPackageName(File,Package);
  auto* World=LoadObject<UWorld>(nullptr,*Package);if(!World || !World->PersistentLevel)continue;
  InspectBP(World->PersistentLevel->GetLevelScriptBlueprint(true));
  for(AActor* Actor:World->PersistentLevel->Actors)
  {
   if(!Actor)continue;
   InspectObject(Actor);
   if(auto* BP=Cast<UBlueprint>(Actor->GetClass()->ClassGeneratedBy)) InspectBP(BP);
   for(TFieldIterator<FProperty> P(Actor->GetClass());P;++P)
   {
    if(!P->IsA<FNameProperty>() && !P->IsA<FStrProperty>() && !P->IsA<FSoftObjectProperty>())continue;
    FString Value;P->ExportText_InContainer(0,Value,Actor,Actor,Actor,PPF_None);
    if(IsMap(Value))Out+=FString::Printf(TEXT("MAP %s | Actor %s | %s=%s\n"),*Package,*Actor->GetName(),*P->GetName(),*Value);
   }
  }
  UE_LOG(LogTemp,Display,TEXT("ROUTES inspected %s"),*Package);
 }
 FFileHelper::SaveStringToFile(Out,*(FPaths::ProjectSavedDir()/TEXT("QA/PlayableMapRoutes.txt")));
 return 0;
}

int32 VerifyCookMapRules()
{
 FAssetRegistryModule::GetRegistry().SearchAllAssets(true);
 UAssetManager::Get().UpdateManagementDatabase(true);
 TArray<FString> Files;IFileManager::Get().FindFilesRecursive(Files,*FPaths::ProjectContentDir(),TEXT("*.umap"),true,false);
 TArray<FString> Selected;GConfig->GetArray(TEXT("/Script/UnrealEd.ProjectPackagingSettings"),TEXT("MapsToCook"),Selected,GGameIni);
 TArray<FString> ExcludedDirectories;GConfig->GetArray(TEXT("/Script/UnrealEd.ProjectPackagingSettings"),TEXT("DirectoriesToNeverCook"),ExcludedDirectories,GGameIni);
 int32 Errors=0;
 for(const auto& File:Files)
 {
  FString Package;FPackageName::TryConvertFilenameToLongPackageName(File,Package);
  const bool Included=Selected.ContainsByPredicate([&](const FString& Entry){return Entry.Contains(TEXT("\"")+Package+TEXT("\""));});
  const FAssetData Asset=FAssetRegistryModule::GetRegistry().GetAssetByObjectPath(FSoftObjectPath(Package+TEXT(".")+FPackageName::GetShortName(Package)));
  if(!Asset.IsValid()) { UE_LOG(LogTemp,Display,TEXT("MAP NOT REGISTERED %s"),*Package);continue; }
  if(Asset.IsRedirector()) { UE_LOG(LogTemp,Display,TEXT("MAP ALIAS (not a separate map) %s"),*Package);continue; }
  const auto Rule=UAssetManager::Get().GetPackageCookRule(FName(*Package));
  const bool Never=Rule==EPrimaryAssetCookRule::NeverCook || ExcludedDirectories.ContainsByPredicate([&](const FString& Entry)
  { FString Path;return FParse::Value(*Entry,TEXT("Path="),Path) && (Package==Path || Package.StartsWith(Path+TEXT("/"))); });
  if(Included==Never)++Errors;
  UE_LOG(LogTemp,Display,TEXT("MAP RULE %s included=%d nevercook=%d"),*Package,Included,Never);
 }
 UE_LOG(LogTemp,Display,TEXT("MAP RULES errors=%d"),Errors);
 return Errors?1:0;
}
