#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGEditionCommandlet.generated.h"

/**
 * Demo / full game wiring (see Docs/DemoEdition.zh-CN.md).
 *
 * -run=VTGEdition            read-only: checks every piece is in place. Exit 1 if anything is missing.
 * -run=VTGEdition -Apply     write: puts the missing pieces in (safe to run twice), then checks.
 *
 * The pieces:
 *   - the five smart Blueprints carry the tick boxes Gone In Demo / Demo Only
 *   - alley dialogue: the "don't look" reply is full-game only; the hole line ends the demo; in the
 *     demo the old-case conversation follows the last line of the conflict
 *   - BPLM_BlackMarket: in the demo the mural no longer opens the alley exit
 */
UCLASS()
class UVTGEditionCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGEditionCommandlet();
    virtual int32 Main(const FString& Params) override;
};
