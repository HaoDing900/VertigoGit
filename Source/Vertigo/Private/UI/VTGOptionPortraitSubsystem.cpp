#include "UI/VTGOptionPortraitSubsystem.h"
#include "Blueprint/UserWidget.h"
#include "Components/Widget.h"
#include "Dialogue.h"
#include "DialogueHistoryEvents.h"
#include "Engine/World.h"
#include "UObject/UObjectIterator.h"

bool UVTGOptionPortraitSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UVTGOptionPortraitSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    Handle = OnNarrativeResponseWait().AddUObject(this, &UVTGOptionPortraitSubsystem::Apply);
}

void UVTGOptionPortraitSubsystem::Deinitialize()
{
    OnNarrativeResponseWait().Remove(Handle);
    Folded.Reset();
    Super::Deinitialize();
}

void UVTGOptionPortraitSubsystem::Apply(UDialogue* Dialogue, bool bOptionsUp)
{
    if (!IsValid(Dialogue) || Dialogue->GetWorld() != GetWorld())
    {
        return;
    }

    // Always undo first: options can be republished (a silent "back" option) without a line in between.
    for (const FFolded& Entry : Folded)
    {
        // Only undo our own fold. If the overlay has set the portrait since, its choice stands.
        if (UWidget* Widget = Entry.Widget.Get(); Widget && Widget->GetVisibility() == ESlateVisibility::Collapsed)
        {
            Widget->SetVisibility(Entry.Previous);
        }
    }
    Folded.Reset();

    if (!bOptionsUp || !Dialogue->ShouldFoldPortraitForOptions())
    {
        return;
    }

    static const FName OverlayClass(TEXT("BP_Narrative3Overlay_C"));
    static const FName PortraitName(TEXT("AvtProfile_Main"));
    for (TObjectIterator<UUserWidget> It; It; ++It)
    {
        if (It->IsTemplate() || It->GetWorld() != GetWorld() || It->GetClass()->GetFName() != OverlayClass)
        {
            continue;
        }
        UWidget* Portrait = It->GetWidgetFromName(PortraitName);
        if (!Portrait || Portrait->GetVisibility() == ESlateVisibility::Collapsed || Portrait->GetVisibility() == ESlateVisibility::Hidden)
        {
            continue;
        }
        Folded.Add({Portrait, Portrait->GetVisibility()});
        Portrait->SetVisibility(ESlateVisibility::Collapsed);
    }
}
