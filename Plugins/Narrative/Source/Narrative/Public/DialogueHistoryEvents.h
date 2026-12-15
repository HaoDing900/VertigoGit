#pragma once
#include "CoreMinimal.h"
class UNarrativeComponent;
// Notification after variable substitution and before UI callbacks can skip/replace the line.
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnNarrativeLinePresented, UNarrativeComponent*, const FText&, const FText&);
NARRATIVE_API FOnNarrativeLinePresented& OnNarrativeLinePresented();

class UDialogue;
// Fired whenever a dialogue starts or stops waiting on the player's reply options (true = options are up).
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnNarrativeResponseWait, UDialogue*, bool);
NARRATIVE_API FOnNarrativeResponseWait& OnNarrativeResponseWait();
