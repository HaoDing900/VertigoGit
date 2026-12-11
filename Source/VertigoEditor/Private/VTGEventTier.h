#pragma once
#include "CoreMinimal.h"

class UK2Node_CustomEvent;

/**
 * Big / medium / small Custom Events in Blueprint graphs, set from the node's right-click menu
 * (Event Tier). Big: brighter pink-red title + pink dot. Medium: a pale dot. Small: unchanged (the default).
 * Stored in the node's own metadata (key VTGEventTier), so it travels with copy/paste and undo,
 * and changes nothing about what the Blueprint does.
 */
namespace VTGEventTier
{
enum class ETier : uint8 { Small, Medium, Big };

ETier Get(const UK2Node_CustomEvent* Node);
void Set(UK2Node_CustomEvent* Node, ETier Tier);

void Startup();
void Shutdown();
}
