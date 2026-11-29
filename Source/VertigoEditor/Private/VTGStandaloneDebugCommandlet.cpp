#include "VTGStandaloneDebugCommandlet.h"
#include "Engine/Blueprint.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "Engine/LevelScriptBlueprint.h"
#include "EdGraph/EdGraph.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Exporters/Exporter.h"
#include "Misc/OutputDevice.h"
#include "UObject/UnrealType.h"
#include "LevelSequenceActor.h"
#include "VTGStandaloneRepairs.inl"

UVTGStandaloneDebugCommandlet::UVTGStandaloneDebugCommandlet(){IsEditor=true;IsClient=false;IsServer=false;LogToConsole=true;}
int32 UVTGStandaloneDebugCommandlet::Main(const FString& Params)
{
 if(FParse::Param(*Params,TEXT("Test")))return StandaloneRepairs::Test();
 if(Params.Contains(TEXT("Apply")) || Params.Contains(TEXT("Verify")))return StandaloneRepairs::Apply(Params.Contains(TEXT("Verify")));
 FString Path;FParse::Value(*Params,TEXT("Asset="),Path,false);
 if(Path.Contains(TEXT(",")))
 {
  TArray<FString> Paths;Path.ParseIntoArray(Paths,TEXT(","));
  for(const auto& Item:Paths){const int32 Result=Main(TEXT("-Asset=")+Item);if(Result)return Result;}
  return 0;
 }
 auto* Package=LoadPackage(nullptr,*Path,LOAD_None);check(Package);
 auto* Object=FindObject<UObject>(Package,*FPaths::GetBaseFilename(Path));check(Object);
 FStringOutputDevice Export;if(!Object->IsA<UWorld>())UExporter::ExportToOutputDevice(nullptr,Object,nullptr,Export,TEXT("copy"),0,PPF_Copy|PPF_Delimited);
 FString Dir=FPaths::ProjectDir()/TEXT("Scripts/StandaloneDebug");IFileManager::Get().MakeDirectory(*Dir,true);
 FFileHelper::SaveStringToFile(Export,*(Dir/(Object->GetName()+TEXT(".copy"))));
 FString Graphs;
 auto DumpBP=[&](UBlueprint* BP)
 {
  if(!BP)return;
  TArray<UEdGraph*> All;BP->GetAllGraphs(All);
  for(auto* G:All)for(UEdGraphNode* N:G->Nodes)
  {
   Graphs+=G->GetName()+TEXT(" / ")+N->GetName()+TEXT(" ")+N->GetNodeTitle(ENodeTitleType::ListView).ToString()+TEXT("\n");
   for(auto* P:N->Pins)
   {
    Graphs+=FString::Printf(TEXT("  %s %s = %s %s -> "),P->Direction==EGPD_Input?TEXT("IN"):TEXT("OUT"),*P->PinName.ToString(),*P->DefaultValue,*GetPathNameSafe(P->DefaultObject));
    for(auto* L:P->LinkedTo)Graphs+=L->GetOwningNode()->GetName()+TEXT(".")+L->PinName.ToString()+TEXT(", ");
    Graphs+=TEXT("\n");
   }
  }
  if(BP->GeneratedClass)
   for(TFieldIterator<FProperty> It(BP->GeneratedClass);It;++It)
   {FString V;It->ExportText_InContainer(0,V,BP->GeneratedClass->GetDefaultObject(),BP->GeneratedClass->GetDefaultObject(),nullptr,PPF_None);Graphs+=It->GetName()+TEXT(" = ")+V+TEXT("\n");}
 };
 DumpBP(Cast<UBlueprint>(Object));
 if(auto* World=Cast<UWorld>(Object))
 {
  DumpBP(World->PersistentLevel->GetLevelScriptBlueprint(true));
  for(AActor* Actor:World->PersistentLevel->Actors)if(Actor)
  {
   Graphs+=Actor->GetPathName()+TEXT(" class=")+Actor->GetClass()->GetPathName()+FString::Printf(TEXT(" hidden=%d editorOnly=%d\n"),Actor->IsHidden(),Actor->IsEditorOnly());
   if(Actor->IsA<ALevelSequenceActor>() || Actor->GetName().Contains(TEXT("Cine_Sa")))
   {FStringOutputDevice A;UExporter::ExportToOutputDevice(nullptr,Actor,nullptr,A,TEXT("copy"),0,PPF_Copy|PPF_Delimited);Export+=A;}
  }
  FFileHelper::SaveStringToFile(Export,*(Dir/(Object->GetName()+TEXT(".copy"))));
 }
 FFileHelper::SaveStringToFile(Graphs,*(Dir/(Object->GetName()+TEXT(".graphs.txt"))));
 UE_LOG(LogTemp,Display,TEXT("STANDALONE_DEBUG exported %s"),*Path);return 0;
}
