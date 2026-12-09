#include "VTGSaveDevMenu.h"
#include "ToolMenus.h"
#include "HAL/IConsoleManager.h"
#include "Combat/VTGHitboxDebug.h"

/**
 * The "Vertigo > Save System > Autosave in editor runs" checkbox.
 *
 * What is worth asserting is not that a widget exists but that the checkbox cannot lie: it owns no
 * state, so reading it and setting it must both go through the console variable, and a value typed at
 * the console must show up in the tick. A checkbox that drifts from the thing it claims to control is
 * worse than no checkbox, because you would stop reading the Output Log line that says what happened.
 */
struct FVTGSaveDevMenuRegression
{
	static int32 Run()
	{
		IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(TEXT("VTG.AutoSaveInDevRuns"));
		check(Variable);                                  // the menu is useless without it
		check(VTGSaveDevMenu::CanToggleAutoSave());       // ...and says so rather than greying out
		const int32 Original = Variable->GetInt();
		check(Original == 0);                             // the shipped default, asserted not assumed

		// Reading follows the variable, including a change made behind the menu's back (a typed command).
		check(!VTGSaveDevMenu::IsAutoSaveEnabled());
		Variable->Set(1, ECVF_SetByConsole);
		check(VTGSaveDevMenu::IsAutoSaveEnabled());
		Variable->Set(0, ECVF_SetByConsole);
		check(!VTGSaveDevMenu::IsAutoSaveEnabled());

		// Writing reaches the variable, which is what the save coordinator actually reads.
		VTGSaveDevMenu::SetAutoSaveEnabled(true);
		check(Variable->GetInt() == 1 && VTGSaveDevMenu::IsAutoSaveEnabled());
		VTGSaveDevMenu::SetAutoSaveEnabled(false);
		check(Variable->GetInt() == 0 && !VTGSaveDevMenu::IsAutoSaveEnabled());

		// Setting the same value twice is not a toggle - the entry's click handler negates the current
		// value, so an idempotent setter is what keeps the two in step.
		VTGSaveDevMenu::SetAutoSaveEnabled(true);
		VTGSaveDevMenu::SetAutoSaveEnabled(true);
		check(VTGSaveDevMenu::IsAutoSaveEnabled());
		VTGSaveDevMenu::SetAutoSaveEnabled(false);

		// The menu itself: registering must add the Vertigo submenu to the main menu bar, under its own
		// named section so that unregistering cannot take the engine's entries with it.
		if (UToolMenus* Menus = UToolMenus::Get())
		{
			VTGSaveDevMenu::Register();
			UToolMenu* MainMenu = Menus->FindMenu(TEXT("LevelEditor.MainMenu"));
			check(MainMenu);
			const FToolMenuSection* Section = MainMenu->FindSection(TEXT("VTGProject"));
			check(Section);
			check(Section->FindEntry(TEXT("Vertigo")));
			// Registering twice (a hot reload re-running the startup callback) must not stack entries.
			VTGSaveDevMenu::Register();
			int32 Count = 0;
			for (const FToolMenuEntry& Entry : MainMenu->FindSection(TEXT("VTGProject"))->Blocks)
				if (Entry.Name == TEXT("Vertigo")) ++Count;
			check(Count == 1);
		}

		// The hitbox overlay, same contract: the checkboxes own nothing, the console variables do.
		{
			IConsoleVariable* Show = IConsoleManager::Get().FindConsoleVariable(TEXT("VTG.ShowHitboxes"));
			IConsoleVariable* Kinds = IConsoleManager::Get().FindConsoleVariable(TEXT("VTG.ShowHitboxes.Kinds"));
			check(Show && Kinds);
			check(VTGSaveDevMenu::CanToggleHitboxes());
			const int32 WasShown = Show->GetInt();
			const int32 WasKinds = Kinds->GetInt();
			// Drawn by default: the point of the overlay is to catch a mismatch unasked.
			check(WasShown == 1);
			check(WasKinds == 0x1f);

			Show->Set(0, ECVF_SetByConsole);
			check(!VTGSaveDevMenu::AreHitboxesVisible());
			VTGSaveDevMenu::SetHitboxesVisible(true);
			check(Show->GetInt() == 1 && VTGSaveDevMenu::AreHitboxesVisible());

			// Each kind is one bit, and flipping one leaves the others exactly as they were.
			for (int32 Kind = 0; Kind < 5; ++Kind)
			{
				check(VTGSaveDevMenu::IsHitboxKindVisible(Kind));
				VTGSaveDevMenu::SetHitboxKindVisible(Kind, false);
				check(!VTGSaveDevMenu::IsHitboxKindVisible(Kind));
				check(Kinds->GetInt() == (0x1f & ~(1 << Kind)));
				VTGSaveDevMenu::SetHitboxKindVisible(Kind, true);
				check(Kinds->GetInt() == 0x1f);
			}
			// Nothing is drawn at all while the master switch is off, whatever the mask says.
			VTGSaveDevMenu::SetHitboxesVisible(false);
			check(!UVTGHitboxDebug::IsHitboxKindVisible(EVTGHitboxKind::PlayerAttack));
			VTGSaveDevMenu::SetHitboxesVisible(true);
			check(UVTGHitboxDebug::IsHitboxKindVisible(EVTGHitboxKind::PlayerAttack));

			// Hue is what tells them apart on screen, so no two kinds may share one.
			for (int32 A = 0; A < 5; ++A)
				for (int32 B = A + 1; B < 5; ++B)
					check(!UVTGHitboxDebug::HitboxKindColour(EVTGHitboxKind(A))
					           .Equals(UVTGHitboxDebug::HitboxKindColour(EVTGHitboxKind(B)), .05f));
			// Armed reads as the same colour, darker, so one glance says both what and whether.
			for (int32 Kind = 0; Kind < 5; ++Kind)
			{
				const FLinearColor Live = UVTGHitboxDebug::HitboxKindColour(EVTGHitboxKind(Kind), true);
				const FLinearColor Armed = UVTGHitboxDebug::HitboxKindColour(EVTGHitboxKind(Kind), false);
				check(Armed.GetLuminance() < Live.GetLuminance());
			}
			// The combat camera is a choice between two, not a checkbox: exactly one is ticked.
			IConsoleVariable* CameraVar = IConsoleManager::Get().FindConsoleVariable(TEXT("VTG.CombatCamera"));
			check(CameraVar && VTGSaveDevMenu::CanToggleCombatCamera());
			const int32 WasCamera = CameraVar->GetInt();
			check(WasCamera == 1);                      // the shipped default: pulled back
			VTGSaveDevMenu::SetCombatCamera(1);
			check(CameraVar->GetInt() == 1 && VTGSaveDevMenu::GetCombatCamera() == 1);
			VTGSaveDevMenu::SetCombatCamera(0);
			check(CameraVar->GetInt() == 0 && VTGSaveDevMenu::GetCombatCamera() == 0);
			CameraVar->Set(1, ECVF_SetByConsole);       // and it follows a typed command
			check(VTGSaveDevMenu::GetCombatCamera() == 1);
			CameraVar->Set(WasCamera, ECVF_SetByConsole);
			Show->Set(WasShown, ECVF_SetByConsole);
			Kinds->Set(WasKinds, ECVF_SetByConsole);
			UE_LOG(LogTemp, Display,
			       TEXT("HITBOX MENU PASS: the overlay is on by default with all five kinds, the combat camera "
			            "starts pulled back and reads back whichever was set, every kind is its own "
			            "bit and its own hue, armed draws darker than live, and the master switch wins over the "
			            "mask. The menu holds no state - it reads and writes VTG.ShowHitboxes[.Kinds]."));
		}
		{
			// Drug State: three radios over one variable, and nothing remembered between sessions.
			IConsoleVariable* Drug = IConsoleManager::Get().FindConsoleVariable(TEXT("VTG.DrugOverride"));
			check(Drug && VTGSaveDevMenu::CanSetDrugOverride());
			const int32 WasDrug = Drug->GetInt();
			check(WasDrug == -1 && VTGSaveDevMenu::GetDrugOverride() == -1);  // follows the save by default
			for (const int32 Which : {0, 1, -1})
			{
				VTGSaveDevMenu::SetDrugOverride(Which);
				check(Drug->GetInt() == Which && VTGSaveDevMenu::GetDrugOverride() == Which);
			}
			Drug->Set(0, ECVF_SetByConsole);  // and it follows a typed command
			check(VTGSaveDevMenu::GetDrugOverride() == 0);
			Drug->Set(WasDrug, ECVF_SetByConsole);
			const FString Preferences = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Config/VertigoSaveTesting.ini"));
			FString Stored;
			check(!GConfig->GetString(TEXT("Vertigo.Debug"), TEXT("DrugOverride"), Stored, Preferences));
			UE_LOG(LogTemp, Display, TEXT("DRUG MENU PASS: follow-the-save is the default, each radio sets VTG.DrugOverride and reads it back, a typed value shows in the menu, and nothing is written to the preferences ini."));
		}


		check(Variable->GetInt() == Original);
		UE_LOG(LogTemp, Display, TEXT("SAVE DEV MENU PASS: the Vertigo main-menu entry exists in its own section and does not stack on re-registration; the checkbox holds no state - it reads and writes VTG.AutoSaveInDevRuns, follows a value typed at the console, and its setter is idempotent. Default left at %d."), Original);
		return 0;
	}
};
