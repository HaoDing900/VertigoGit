#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGBalanceCommandlet.generated.h"

/**
 * The balance sheet: the numbers the fight actually runs on, plus the two derived numbers nobody
 * can read off an asset - TTK (how long one enemy takes to kill) and TTD (how many hits Sa
 * survives).
 *
 * The numbers live in the Blueprints (a child Blueprint's override of an inherited component
 * counts as its own). This pass also loads the combat maps and checks every placed copy against
 * its Blueprint, so "what you see when you open the Blueprint is what the game runs" stays true:
 * any map that sets its own combat number shows up in section 6.
 *
 * It also answers one question an asset cannot: whether `Posture` (the toolkit's stagger meter)
 * is driven by anything at all, or is dead weight that a new interrupt system would collide with.
 *
 * -run=VTGBalance   read-only; writes Docs/Combat/Balance.generated.md
 */
UCLASS()
class UVTGBalanceCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGBalanceCommandlet();
    virtual int32 Main(const FString& Params) override;
};
