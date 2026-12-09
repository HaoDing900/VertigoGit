#pragma once

#include "CoreMinimal.h"

/**
 * A "Vertigo" pulldown in the level editor's main menu bar, holding the save-system switches that are
 * otherwise console-only. Right now that is one: whether a run launched from the editor writes story
 * autosaves (VTG.AutoSaveInDevRuns).
 *
 * The menu entry is a thin wrapper over the two functions below and holds no state of its own - the
 * console variable remains the single source of truth, so the checkbox and a typed console command can
 * never disagree. Those two are exposed for the regression, which tests them rather than the widget.
 */
namespace VTGSaveDevMenu
{
	void Startup();
	void Shutdown();

	/** Registers the menu. Normally deferred to UToolMenus' startup callback; called directly by tests. */
	void Register();

	/** True when a run from the editor writes story autosaves. False (the default) means it does not. */
	bool IsAutoSaveEnabled();

	/** Flips the console variable. Does nothing if the Vertigo runtime module has not registered it. */
	void SetAutoSaveEnabled(bool bEnabled);

	/** False when the console variable is missing, which greys the entry out rather than lying about it. */
	bool CanToggleAutoSave();

	/**
	 * The combat hitbox overlay, which is on by default: a master switch plus one bit per
	 * EVTGHitboxKind. Like the autosave entry above, the console variables stay the single source of
	 * truth, so a typed command and the checkboxes can never disagree.
	 */
	bool AreHitboxesVisible();
	void SetHitboxesVisible(bool bVisible);
	bool IsHitboxKindVisible(int32 Kind);
	void SetHitboxKindVisible(int32 Kind, bool bVisible);
	bool CanToggleHitboxes();

	/**
	 * Which combat camera is in force: 0 the distance her Blueprint sets, 1 the pulled-back one.
	 * Two entries rather than one checkbox, because they are a choice between cameras and a
	 * checkbox would not say what the other one is.
	 */
	int32 GetCombatCamera();
	void SetCombatCamera(int32 Which);
	bool CanToggleCombatCamera();
	/** VTG.DrugOverride: -1 follow the save, 0 force RAW, 1 force LEASHED. Deliberately not remembered. */
	int32 GetDrugOverride();
	void SetDrugOverride(int32 Which);
	bool CanSetDrugOverride();
}
