#include "DialogueHistoryEvents.h"
FOnNarrativeLinePresented& OnNarrativeLinePresented()
{
    static FOnNarrativeLinePresented Event;
    return Event;
}
FOnNarrativeResponseWait& OnNarrativeResponseWait()
{
    static FOnNarrativeResponseWait Event;
    return Event;
}
