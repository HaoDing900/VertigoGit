#include "Audio/VTGUIFeedbackLibrary.h"
#include "Dialogue.h"
#include "DialogueSM.h"
#include "DialogueHistoryEvents.h"
#include "NarrativeComponent.h"
#include "Blueprint/UserWidget.h"
#include "Components/RichTextBlock.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"
#include "Editor.h"
#include "Framework/Application/SlateApplication.h"
#include "Interfaces/ISlateRHIRendererModule.h"

bool VTGTestDialogueLateBinding()
{
    FEditorScriptExecutionGuard Guard;
    if(!FSlateApplication::IsInitialized())FSlateApplication::InitializeAsStandaloneApplication(FModuleManager::LoadModuleChecked<ISlateRHIRendererModule>(TEXT("SlateRHIRenderer")).CreateSlateRHIRenderer());
    auto Init=UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,TEXT("DialogueBindingTest"),nullptr,true,ERHIFeatureLevel::Num,&Init);
    auto& Context=GEngine->CreateNewWorldContext(EWorldType::Game);Context.SetCurrentWorld(W);
    auto* GI=NewObject<UGameInstance>();W->SetGameInstance(GI);Context.OwningGameInstance=GI;
    check(W->SetGameMode(FURL(nullptr,TEXT("/Engine/Maps/Entry?game=/Script/Engine.GameModeBase"),TRAVEL_Absolute)));
    auto* PC=W->SpawnActor<APlayerController>();W->AddController(PC);
    auto* Local=NewObject<ULocalPlayer>(GEngine);GI->AddLocalPlayer(Local,0);PC->SetPlayer(Local);
    auto* PawnClass=LoadClass<APawn>(nullptr,TEXT("/Game/ThirdPerson/Blueprints/BP_Player_Sa.BP_Player_Sa_C"));
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Pawn=W->SpawnActor<APawn>(PawnClass,FTransform::Identity,Spawn);PC->Possess(Pawn);
    auto* NC=Pawn->FindComponentByClass<UNarrativeComponent>();check(NC);
    auto* DC=LoadClass<UDialogue>(nullptr,TEXT("/Game/Narrative/Dialogues/Levels/L5Clinic/L5Clinic_FreeMove.L5Clinic_FreeMove_C"));
    auto* UC=LoadClass<UUserWidget>(nullptr,TEXT("/Game/Narrative/NarrativeUI/Widgets/BP_Narrative3Overlay.BP_Narrative3Overlay_C"));check(DC && UC);
    bool Passed=true;auto Check=[&](bool OK,const TCHAR* Message){UE_LOG(LogTemp,Display,TEXT("BINDING TEST %s: %s"),OK?TEXT("PASS"):TEXT("FAIL"),Message);Passed&=OK;};
    int32 Presented=0;
    const auto Handle=OnNarrativeLinePresented().AddLambda([&](UNarrativeComponent* C,const FText&,const FText&){if(C==NC)++Presented;});
    FDialoguePlayParams Params;Params.StartFromID=TEXT("L5Clinic_FreeMove_DialogueNode_NPC_29");
    Check(NC->BeginDialogue(DC,Params),TEXT("Real Clinic first line starts before HUD creation"));
    auto* D=NC->GetCurrentDialogue();check(D);const auto* Node=D->GetPresentationNode();
    const FText Expected=D->GetCompletePresentationText();
    W->Tick(LEVELTICK_All,.2f);
    auto* UI=CreateWidget<UUserWidget>(PC,UC);UI->AddToRoot();
    auto* Bind=UI->FindFunctionChecked(TEXT("Bind To Component"));
    auto BindWidget=[&](){FStructOnScope Args(Bind);FindFProperty<FObjectPropertyBase>(Bind,TEXT("Component"))->SetObjectPropertyValue_InContainer(Args.GetStructMemory(),NC);UI->ProcessEvent(Bind,Args.GetStructMemory());};
    BindWidget();
    auto* Text=CastChecked<URichTextBlock>(UI->GetWidgetFromName(TEXT("Line_Side")));
    Check(Text->GetText().EqualTo(Expected),TEXT("Late-bound real widget receives NPC_29 text immediately"));
    Check(UI->GetWidgetFromName(TEXT("DialogueBox_Side"))->GetVisibility()==ESlateVisibility::HitTestInvisible,TEXT("First-line subtitle frame is visible"));
    Check(D==NC->GetCurrentDialogue() && D->GetPresentationNode()==Node,TEXT("Synchronization does not restart or advance the dialogue"));
    Check(Presented==1,TEXT("History/playback presentation is not re-broadcast"));
    BindWidget();
    Check(Text->GetText().EqualTo(Expected) && Presented==1,TEXT("Repeated binding only refreshes the widget"));
    // A new overlay created later in the same line also receives the current line.
    auto* Other=CreateWidget<UUserWidget>(PC,UC);Other->AddToRoot();
    FStructOnScope OtherArgs(Bind);FindFProperty<FObjectPropertyBase>(Bind,TEXT("Component"))->SetObjectPropertyValue_InContainer(OtherArgs.GetStructMemory(),NC);Other->ProcessEvent(Bind,OtherArgs.GetStructMemory());
    Check(CastChecked<URichTextBlock>(Other->GetWidgetFromName(TEXT("Line_Side")))->GetText().EqualTo(Expected) && Presented==1,TEXT("HUD recreation catches up without story events"));
    // An ordinary line change still uses the original delegate subscription.
    D->EndCurrentLine();
    Check(Text->GetText().EqualTo(D->GetCompletePresentationText()) && Presented==2,TEXT("Following node still updates through normal playback"));
    NC->ExitDialogue();
    const FText EndedText=Text->GetText();const ESlateVisibility EndedVisibility=Text->GetVisibility();
    UVTGUIFeedbackLibrary::SynchronizeDialogueWidget(UI,NC);
    Check(Text->GetText().EqualTo(EndedText) && Text->GetVisibility()==EndedVisibility && EndedVisibility==ESlateVisibility::Collapsed,TEXT("Binding after dialogue end cannot resurrect the old line"));
    OnNarrativeLinePresented().Remove(Handle);
    UI->RemoveFromRoot();Other->RemoveFromRoot();
    TArray<AActor*> Actors;for(AActor* A:W->PersistentLevel->Actors)if(A)Actors.Add(A);for(auto* A:Actors)W->DestroyActor(A);
    GI->RemoveLocalPlayer(Local);W->DestroyWorld(false);GEngine->DestroyWorldContext(W);
    return Passed;
}
