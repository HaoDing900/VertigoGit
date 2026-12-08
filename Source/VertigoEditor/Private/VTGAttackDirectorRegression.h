#pragma once
#include "Combat/VTGAttackDirector.h"

/**
 * Friend of the attack director, for its tests.
 *
 * The only thing a commandlet cannot answer for itself is whether an enemy is on screen - there is
 * no viewport to project into - so that one answer is forced, and everything else is the real code.
 */
struct FVTGAttackDirectorRegression
{
	static void ForceOnScreen(UVTGAttackDirector* Director, bool bOnScreen)
	{
		Director->ForcedOnScreen = bOnScreen;
	}
	static void UseRealScreenTest(UVTGAttackDirector* Director) { Director->ForcedOnScreen.Reset(); }
	/** Move every grant back in time, which is how a test waits without running a world. */
	static void Age(UVTGAttackDirector* Director, float Seconds)
	{
		Director->LastGrantAt -= Seconds;
		for (auto& Each : Director->Granted)
			Each.GrantedAt -= Seconds;
	}
};
