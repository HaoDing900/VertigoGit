#include "Misc/AutomationTest.h"
#include "Blueprint/UserWidget.h"
#include "Components/Widget.h"
#include "Dialogue.h"
#include "DialogueBlueprintGeneratedClass.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "NarrativeComponent.h"
#include "UI/VTGOptionPortraitSubsystem.h"
#include "VTGDialoguePlaybackTest.h"

#if WITH_DEV_AUTOMATION_TESTS
/**
 * Reply options fold the main portrait only for the speakers a dialogue lists (default: Sa), and the
 * portrait returns when the options go away. Uses the real BP_Narrative3Overlay so a renamed widget fails here.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTGOptionPortraitTest, "Vertigo.Dialogue.OptionPortraitFold", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FVTGOptionPortraitTest::RunTest(const FString&)
{
    UClass* OverlayClass = LoadObject<UClass>(nullptr, TEXT("/Game/Narrative/NarrativeUI/Widgets/BP_Narrative3Overlay.BP_Narrative3Overlay_C"));
    if (!TestNotNull(TEXT("Real overlay class"), OverlayClass))
        return false;
    TestTrue(TEXT("Every dialogue folds Sa by default"), GetDefault<UDialogue>()->PortraitsHiddenDuringOptions == TArray<FName>{FName(TEXT("Sa"))});
    auto* RealDialogue = LoadObject<UDialogueBlueprintGeneratedClass>(nullptr, TEXT("/Game/Narrative/Dialogues/Levels/L2BarNStreetOutside/L2_Bar_NPC.L2_Bar_NPC_C"));
    if (TestNotNull(TEXT("Real dialogue class"), RealDialogue))
        TestTrue(TEXT("An existing dialogue asset inherits the Sa default"), GetDefault<UDialogue>(RealDialogue)->PortraitsHiddenDuringOptions.Contains(FName(TEXT("Sa"))));

    auto* Package = CreatePackage(*(TEXT("/Game/VTG_Test_OptionPortrait_") + FGuid::NewGuid().ToString(EGuidFormats::Digits)));
    Package->SetPackageFlags(PKG_PlayInEditor);
    const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
    UWorld* World = UWorld::CreateWorld(EWorldType::PIE, false, TEXT("OptionPortrait"), Package, true, ERHIFeatureLevel::Num, &Init);
    ON_SCOPE_EXIT { World->DestroyWorld(false); Package->SetDirtyFlag(false); };

    auto* Subsystem = World->GetSubsystem<UVTGOptionPortraitSubsystem>();
    if (!TestNotNull(TEXT("Subsystem exists in a play world"), Subsystem))
        return false;
    UUserWidget* Overlay = CreateWidget<UUserWidget>(World, OverlayClass);
    UWidget* Portrait = Overlay ? Overlay->GetWidgetFromName(TEXT("AvtProfile_Main")) : nullptr;
    if (!TestNotNull(TEXT("Overlay has AvtProfile_Main"), Portrait))
        return false;

    AActor* Actor = World->SpawnActor<AActor>();
    auto* Component = NewObject<UNarrativeComponent>(Actor);
    auto* Dialogue = NewObject<UVTGDialoguePlaybackTest>(Actor);
    Dialogue->Prepare(Component, true);
    auto* SpeakerField = FindFProperty<FStructProperty>(UDialogue::StaticClass(), TEXT("CurrentSpeaker"));
    if (!TestNotNull(TEXT("CurrentSpeaker field"), SpeakerField))
        return false;
    auto SetSpeaker = [&](const TCHAR* ID) { SpeakerField->ContainerPtrToValuePtr<FSpeakerInfo>(Dialogue)->SpeakerID = FName(ID); };

    // Last line was Sa: fold while options are up, return afterwards with the visibility it had.
    Portrait->SetVisibility(ESlateVisibility::HitTestInvisible);
    SetSpeaker(TEXT("Sa"));
    Subsystem->Apply(Dialogue, true);
    TestEqual(TEXT("Sa portrait folds when options appear"), Portrait->GetVisibility(), ESlateVisibility::Collapsed);
    Subsystem->Apply(Dialogue, false);
    TestEqual(TEXT("Portrait returns exactly as it was"), Portrait->GetVisibility(), ESlateVisibility::HitTestInvisible);
    TestFalse(TEXT("Nothing left folded"), Subsystem->IsFolding());

    // Last line was an NPC: untouched.
    SetSpeaker(TEXT("ID_Bolt"));
    Subsystem->Apply(Dialogue, true);
    TestEqual(TEXT("NPC portrait stays beside the response picture"), Portrait->GetVisibility(), ESlateVisibility::HitTestInvisible);
    Subsystem->Apply(Dialogue, false);

    // The list is per dialogue: swap Sa out for another character.
    Dialogue->PortraitsHiddenDuringOptions = {FName(TEXT("ID_Bolt"))};
    Subsystem->Apply(Dialogue, true);
    TestEqual(TEXT("A different listed speaker folds"), Portrait->GetVisibility(), ESlateVisibility::Collapsed);
    Subsystem->Apply(Dialogue, false);
    SetSpeaker(TEXT("Sa"));
    Subsystem->Apply(Dialogue, true);
    TestEqual(TEXT("Sa no longer folds once removed from the list"), Portrait->GetVisibility(), ESlateVisibility::HitTestInvisible);
    Subsystem->Apply(Dialogue, false);

    // If the overlay re-shows the portrait itself while options are up, its choice is not overwritten later.
    Dialogue->PortraitsHiddenDuringOptions = {FName(TEXT("Sa"))};
    Subsystem->Apply(Dialogue, true);
    Portrait->SetVisibility(ESlateVisibility::Visible);
    Subsystem->Apply(Dialogue, false);
    TestEqual(TEXT("Overlay's own later choice stands"), Portrait->GetVisibility(), ESlateVisibility::Visible);

    // A portrait that was already hidden is left alone and not "restored" to visible.
    Portrait->SetVisibility(ESlateVisibility::Hidden);
    Subsystem->Apply(Dialogue, true);
    Subsystem->Apply(Dialogue, false);
    TestEqual(TEXT("Already hidden portrait stays hidden"), Portrait->GetVisibility(), ESlateVisibility::Hidden);
    return true;
}
#endif
