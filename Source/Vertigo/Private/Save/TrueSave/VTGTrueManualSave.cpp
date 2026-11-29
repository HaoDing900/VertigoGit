#include "Save/VTGSaveCoordinator.h"

// Archived player-facing true-save adapter. Autosaves still need the shared SaveToSlot world serializer.
// Enable by setting bUseFakeManualSave=false; no fake implementation calls this path as a fallback.
bool UVTGSaveCoordinator::SaveTrueManualSlot(int32 Slot,FText& Result)
{
 const bool Success=SaveToSlot(Slot,FString::Printf(TEXT("Manual Save %02d"),Slot));
 Result=Success?FText::Format(NSLOCTEXT("VTGTerminal","Success","Saved to slot {0}."),FText::AsNumber(Slot))
  :NSLOCTEXT("VTGTerminal","WriteFailed","The save could not be written. Please try again.");
 return Success;
}
