#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Misc/ConfigCacheIni.h"
#include "Containers/Ticker.h"
#include "UI/VTGLocalizationSubsystem.h"
#include "Dialogue.h"
#include "DialogueSM.h"
#include "DialogueBlueprintGeneratedClass.h"
#include "Engine/GameInstance.h"
#include "Internationalization/TextLocalizationManager.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTGL4DialogueRefreshTest,"Vertigo.Localization.L4TunnelResourceRefresh",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FVTGL4DialogueRefreshTest::RunTest(const FString&)
{
 FString Saved;const bool HadSaved=GConfig->GetString(TEXT("Vertigo.Localization"),TEXT("TextLanguage"),Saved,GGameUserSettingsIni);
 auto* Instance=NewObject<UGameInstance>();Instance->Init();
 ON_SCOPE_EXIT {Instance->Shutdown();if(HadSaved)GConfig->SetString(TEXT("Vertigo.Localization"),TEXT("TextLanguage"),*Saved,GGameUserSettingsIni);else GConfig->RemoveKey(TEXT("Vertigo.Localization"),TEXT("TextLanguage"),GGameUserSettingsIni);GConfig->Flush(false,GGameUserSettingsIni);};
 auto* Languages=Instance->GetSubsystem<UVTGLocalizationSubsystem>();check(Languages);
 auto* Class=LoadObject<UDialogueBlueprintGeneratedClass>(nullptr,TEXT("/Game/Narrative/Dialogues/Levels/L4BlackMarket/L4Tunnel_BlackMarketToClinic/L4Tunnel_BlackMarketToClinic.L4Tunnel_BlackMarketToClinic_C"));
 if(!TestNotNull(TEXT("Reported L4 Dialogue exists"),Class))return false;
 UDialogueNode* Node=nullptr;for(auto* Candidate:Class->GetDialogueTemplate()->GetNodes())if(Candidate && Candidate->GetID()==TEXT("L4Tunnel_BlackMarketToClinic_DialogueNode_NPC_12"))Node=Candidate;
 if(!TestNotNull(TEXT("Reported NPC_12 exists"),Node))return false;
 Languages->SetLanguage(TEXT("en-US"));const FString English=Node->Line.Text.ToString();
 TestTrue(TEXT("Saved English translation resolves"),English.StartsWith(TEXT("Because you don't know")));
 auto& Manager=FTextLocalizationManager::Get();Manager.RefreshResources();Manager.WaitForAsyncTasks();
 TestEqual(TEXT("Resource refresh does not change selected language"),Languages->GetLanguage(),FString(TEXT("en-US")));
 FTSTicker::GetCoreTicker().Tick(.01f);Manager.WaitForAsyncTasks();
 TestEqual(TEXT("NPC_12 recovers English after editor resource refresh"),Node->Line.Text.ToString(),English);
 Languages->SetLanguage(TEXT("origin"));const FString Chinese=Node->Line.Text.ToString();
 Manager.RefreshResources();Manager.WaitForAsyncTasks();FTSTicker::GetCoreTicker().Tick(.01f);
 TestEqual(TEXT("Origin remains original Chinese"),Node->Line.Text.ToString(),Chinese);
 return true;
}
#endif
