#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGDrugStateCommandlet.generated.h"

/**
 * RAW / LEASHED: what the drug state does to her health, and what the save file is allowed to keep.
 *
 * Read-only. There is nothing to write into an asset here - the penalty lives entirely in C++ knobs
 * on her presentation component - so this commandlet only reports and asserts.
 *
 * It covers the AuxPump charge too: that lives on the same component and is the other half of what
 * the drug state decides.
 *
 *   -run=VTGDrugState             Inspect + Tests (the default)
 *   -run=VTGDrugState -Inspect    the knobs and the numbers they currently produce
 *   -run=VTGDrugState -Tests      the regression, in a temporary game world
 *   -run=VTGDrugState -ApplyCues  write: seed the leakage's DT_CombatStateCues row if it is missing
 */
UCLASS()
class UVTGDrugStateCommandlet : public UCommandlet
{
	GENERATED_BODY()
  public:
	UVTGDrugStateCommandlet();
	virtual int32 Main(const FString &Params) override;
};

/**
 * Counts the pump's announcements for the regression.
 *
 * The delegates are dynamic, so they take a UFUNCTION rather than a lambda - and a test that binds
 * to them the way a Blueprint would is also checking that a Blueprint can.
 */
UCLASS()
class UVTGLeakageListener : public UObject
{
	GENERATED_BODY()
  public:
	int32 Ready = 0;
	int32 Lost = 0;
	bool bLastLeashed = false;
	bool bLastFirst = false;
	UFUNCTION() void HandleReady(bool bLeashed, bool bFirstThisSession)
	{
		++Ready;
		bLastLeashed = bLeashed;
		bLastFirst = bFirstThisSession;
	}
	UFUNCTION() void HandleLost() { ++Lost; }
	int32 Discharges = 0;
	int32 LastTargets = -1;
	UFUNCTION() void HandleDischarge(bool bLeashed, int32 TargetsHit)
	{
		++Discharges;
		bLastLeashed = bLeashed;
		LastTargets = TargetsHit;
	}
};
