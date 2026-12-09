#include "VTGSaveDevMenu.h"
#include "ToolMenus.h"
#include "Framework/Commands/UIAction.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CoreMisc.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Textures/SlateIcon.h"

#define LOCTEXT_NAMESPACE "VTGSaveDevMenu"

namespace VTGSaveDevMenu
{
namespace
{
	FDelegateHandle StartupHandle;

	const TCHAR* const AutoSaveVariable = TEXT("VTG.AutoSaveInDevRuns");
	const FName MainMenuSection(TEXT("VTGProject"));

	const TCHAR* const ShowHitboxVariable = TEXT("VTG.ShowHitboxes");
	const TCHAR* const HitboxKindsVariable = TEXT("VTG.ShowHitboxes.Kinds");
	const TCHAR* const CombatCameraVariable = TEXT("VTG.CombatCamera");
	const TCHAR* const CombatCameraArmVariable = TEXT("VTG.CombatCamera.Arm");
	const TCHAR* const DrugOverrideVariable = TEXT("VTG.DrugOverride");

	// Same shape as the autosave entry: looked up on use, never cached, so the menu owns no state.
	IConsoleVariable* FindVariable(const TCHAR* Name)
	{
		return IConsoleManager::Get().FindConsoleVariable(Name);
	}

	// Hue, not brightness, is what tells these apart in the world; the labels say the same thing so
	// a screenshot can be read without the menu open.
	struct FHitboxKindEntry
	{
		int32 Bit;
		const TCHAR* Id;
		const TCHAR* Label;
	};
	const FHitboxKindEntry HitboxKinds[] = {
		{0, TEXT("VTGHitboxPlayerAttack"), TEXT("Player attacks (green)")},
		{1, TEXT("VTGHitboxEnemyAttack"), TEXT("Enemy attacks (red)")},
		{2, TEXT("VTGHitboxHazard"), TEXT("Lingering hazards (yellow)")},
		{3, TEXT("VTGHitboxContact"), TEXT("Bodies and contact (cyan)")},
		{4, TEXT("VTGHitboxInvulnerable"), TEXT("Sa invulnerable (magenta)")},
	};

	// Looked up on use, never cached. The variable lives in the Vertigo runtime module as a file-static,
	// so the console registry is the only way to reach it from here - which is the right coupling: this
	// menu owns no state and cannot drift from what the console reports.
	IConsoleVariable* FindAutoSaveVariable()
	{
		return IConsoleManager::Get().FindConsoleVariable(AutoSaveVariable);
	}

	void BuildVertigoMenu(UToolMenu* Menu)
	{
		if (!Menu)
		{
			return;
		}
		// AddSection, not FindOrAddSection: this delegate runs each time the submenu is opened, on a
		// freshly built menu, and only AddSection takes the heading text.
		FToolMenuSection& Section = Menu->AddSection(TEXT("VTGSaveSystem"), LOCTEXT("SaveSection", "Save System"));
		Section.AddMenuEntry(
			TEXT("VTGAutoSaveInDevRuns"),
			LOCTEXT("AutoSaveLabel", "Autosave in editor runs"),
			LOCTEXT("AutoSaveTooltip",
				"Off by default: Play, Simulate and Standalone do not write story autosaves (slots 10/11), "
				"so tuning level sequences cannot churn your save files or leave the main menu's Continue "
				"pointing at a test.\n\n"
				"Turn it on to exercise autosaving from the editor, exactly as a packaged build does. "
				"Manual terminal saves and the slot 0 combat checkpoint always write either way.\n\n"
				"The menu choice is remembered for this project on this computer, including editor Standalone runs. "
				"The console variable VTG.AutoSaveInDevRuns can override it for the current process."),
			FSlateIcon(),
			FUIAction(
				FExecuteAction::CreateLambda([] { SetAutoSaveEnabled(!IsAutoSaveEnabled()); }),
				FCanExecuteAction::CreateStatic(&CanToggleAutoSave),
				FIsActionChecked::CreateStatic(&IsAutoSaveEnabled)),
			EUserInterfaceActionType::ToggleButton);

		FToolMenuSection& Hitboxes = Menu->AddSection(TEXT("VTGHitboxes"), LOCTEXT("HitboxSection", "Combat Hitboxes"));
		Hitboxes.AddMenuEntry(
			TEXT("VTGShowHitboxes"),
			LOCTEXT("ShowHitboxesLabel", "Show hitboxes"),
			LOCTEXT("ShowHitboxesTooltip",
				"On by default. Draws combat volumes in the world so they can be compared against the "
				"effects that stand for them - a hitbox its VFX does not fill is a hitbox the player "
				"cannot read, and that stays invisible until it is drawn.\n\n"
				"Hue says what the volume is and to whom; a dim shape is armed or telegraphed, a bright "
				"one is dealing damage this instant.\n\n"
				"Console: VTG.ShowHitboxes. Shipping builds compile the drawing out entirely."),
			FSlateIcon(),
			FUIAction(
				FExecuteAction::CreateLambda([] { SetHitboxesVisible(!AreHitboxesVisible()); }),
				FCanExecuteAction::CreateStatic(&CanToggleHitboxes),
				FIsActionChecked::CreateStatic(&AreHitboxesVisible)),
			EUserInterfaceActionType::ToggleButton);
		for (const FHitboxKindEntry& Kind : HitboxKinds)
		{
			const int32 Bit = Kind.Bit;
			Hitboxes.AddMenuEntry(
				FName(Kind.Id),
				FText::FromString(Kind.Label),
				LOCTEXT("HitboxKindTooltip", "Which kinds the overlay draws. Console: VTG.ShowHitboxes.Kinds, one bit each."),
				FSlateIcon(),
				FUIAction(
					FExecuteAction::CreateLambda([Bit] { SetHitboxKindVisible(Bit, !IsHitboxKindVisible(Bit)); }),
					FCanExecuteAction::CreateLambda([] { return CanToggleHitboxes() && AreHitboxesVisible(); }),
					FIsActionChecked::CreateLambda([Bit] { return IsHitboxKindVisible(Bit); })),
				EUserInterfaceActionType::ToggleButton);
		}

		FToolMenuSection& Cameras = Menu->AddSection(TEXT("VTGCombatCamera"), LOCTEXT("CameraSection", "Combat Camera"));
		struct FCameraChoice
		{
			int32 Which;
			const TCHAR* Id;
			const TCHAR* Label;
			const TCHAR* Tip;
		};
		const FCameraChoice Choices[] = {
			{0, TEXT("VTGCombatCamera0"), TEXT("1 - over the shoulder (200)"),
			 TEXT("In a fight: her Blueprint's own Action Cam - a 200cm arm with the over-the-shoulder offset.\n\n"
			      "Out of a fight it is always the StoryMode camera (300, centred), whichever is picked here.")},
			{1, TEXT("VTGCombatCamera1"), TEXT("2 - pulled back (550) - default"),
			 TEXT("In a fight: the arm held at VTG.CombatCamera.Arm (550), still with the shoulder offset. "
			      "This is what the game ships with.\n\nOut of a fight it eases back to the StoryMode camera "
			      "(300, centred). Change the number at the console without leaving this setting.")},
		};
		for (const FCameraChoice& Choice : Choices)
		{
			const int32 Which = Choice.Which;
			Cameras.AddMenuEntry(
				FName(Choice.Id),
				FText::FromString(Choice.Label),
				FText::FromString(Choice.Tip),
				FSlateIcon(),
				FUIAction(
					FExecuteAction::CreateLambda([Which] { SetCombatCamera(Which); }),
					FCanExecuteAction::CreateStatic(&CanToggleCombatCamera),
					FIsActionChecked::CreateLambda([Which] { return GetCombatCamera() == Which; })),
				EUserInterfaceActionType::RadioButton);
		}

		FToolMenuSection& Drug = Menu->AddSection(TEXT("VTGDrugState"), LOCTEXT("DrugSection", "Drug State (combat test)"));
		struct FDrugChoice
		{
			int32 Which;
			const TCHAR* Id;
			const TCHAR* Label;
		};
		const FDrugChoice DrugChoices[] = {
			{-1, TEXT("VTGDrugFollow"), TEXT("Follow the save (Leashed?) - default")},
			{1, TEXT("VTGDrugLeashed"), TEXT("Force LEASHED")},
			{0, TEXT("VTGDrugRaw"), TEXT("Force RAW")},
		};
		for (const FDrugChoice& Choice : DrugChoices)
		{
			const int32 Which = Choice.Which;
			Drug.AddMenuEntry(
				FName(Choice.Id),
				FText::FromString(Choice.Label),
				LOCTEXT("DrugTooltip",
					"Which pill the combat systems think she took: rusty hearts, the AuxPump's discharge route.\n\n"
					"Only combat reads this. The GameInstance's Leashed? is never written, so saves keep the real "
					"choice and story Blueprints that read Leashed? still follow it.\n\n"
					"Takes effect next frame, mid-fight too (the pump empties, as on a real change). Resets to "
					"'Follow the save' every editor session; an orange line on screen says when it is forced.\n\n"
					"Console: VTG.DrugOverride -1 / 0 / 1 - use that in Standalone, which is a separate process."),
				FSlateIcon(),
				FUIAction(
					FExecuteAction::CreateLambda([Which] { SetDrugOverride(Which); }),
					FCanExecuteAction::CreateStatic(&CanSetDrugOverride),
					FIsActionChecked::CreateLambda([Which] { return GetDrugOverride() == Which; })),
				EUserInterfaceActionType::RadioButton);
		}
	}
}

int32 GetDrugOverride()
{
	const IConsoleVariable* Variable = FindVariable(DrugOverrideVariable);
	const int32 Value = Variable ? Variable->GetInt() : -1;
	return Value == 0 || Value == 1 ? Value : -1;
}

void SetDrugOverride(int32 Which)
{
	// No ini write, unlike the switches above: a forced pill left on from yesterday would read as a bug.
	if (IConsoleVariable* Variable = FindVariable(DrugOverrideVariable))
		Variable->Set(Which, ECVF_SetByConsole);
}

bool CanSetDrugOverride()
{
	return FindVariable(DrugOverrideVariable) != nullptr;
}

bool IsAutoSaveEnabled()
{
	const IConsoleVariable* Variable = FindAutoSaveVariable();
	return Variable && Variable->GetInt() != 0;
}

void SetAutoSaveEnabled(bool bEnabled)
{
	// SetByConsole, so this behaves exactly as typing the command does and an ini default does not win.
	if (IConsoleVariable* Variable = FindAutoSaveVariable())
	{
		Variable->Set(bEnabled ? 1 : 0, ECVF_SetByConsole);
		if (!IsRunningCommandlet())
		{
			const FString Preferences=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Config/VertigoSaveTesting.ini"));
			GConfig->SetBool(TEXT("Vertigo.SaveTesting"), TEXT("AutoSaveInDevRuns"), bEnabled, Preferences);
			GConfig->Flush(false, Preferences);
		}
	}
}

bool CanToggleAutoSave()
{
	return FindAutoSaveVariable() != nullptr;
}

bool AreHitboxesVisible()
{
	const IConsoleVariable* Variable = FindVariable(ShowHitboxVariable);
	// Absent means the runtime module is not loaded yet, and the overlay's own default is on.
	return !Variable || Variable->GetInt() != 0;
}

void SetHitboxesVisible(bool bVisible)
{
	if (IConsoleVariable* Variable = FindVariable(ShowHitboxVariable))
	{
		Variable->Set(bVisible ? 1 : 0, ECVF_SetByConsole);
		if (!IsRunningCommandlet())
		{
			const FString Preferences=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Config/VertigoSaveTesting.ini"));
			GConfig->SetBool(TEXT("Vertigo.Debug"), TEXT("ShowHitboxes"), bVisible, Preferences);
			GConfig->Flush(false, Preferences);
		}
	}
}

bool IsHitboxKindVisible(int32 Kind)
{
	const IConsoleVariable* Variable = FindVariable(HitboxKindsVariable);
	const int32 Mask = Variable ? Variable->GetInt() : 0x1f;
	return (Mask & (1 << Kind)) != 0;
}

void SetHitboxKindVisible(int32 Kind, bool bVisible)
{
	IConsoleVariable* Variable = FindVariable(HitboxKindsVariable);
	if (!Variable)
	{
		return;
	}
	const int32 Mask = bVisible ? (Variable->GetInt() | (1 << Kind)) : (Variable->GetInt() & ~(1 << Kind));
	Variable->Set(Mask, ECVF_SetByConsole);
	if (!IsRunningCommandlet())
	{
		const FString Preferences=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Config/VertigoSaveTesting.ini"));
		GConfig->SetInt(TEXT("Vertigo.Debug"), TEXT("HitboxKinds"), Mask, Preferences);
		GConfig->Flush(false, Preferences);
	}
}

bool CanToggleHitboxes()
{
	return FindVariable(ShowHitboxVariable) != nullptr;
}

int32 GetCombatCamera()
{
	const IConsoleVariable* Variable = FindVariable(CombatCameraVariable);
	// Absent means the runtime module is not loaded yet, and the camera's own default is the
	// authored one.
	return Variable ? Variable->GetInt() : 0;
}

void SetCombatCamera(int32 Which)
{
	if (IConsoleVariable* Variable = FindVariable(CombatCameraVariable))
	{
		Variable->Set(Which, ECVF_SetByConsole);
		if (!IsRunningCommandlet())
		{
			const FString Preferences=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Config/VertigoSaveTesting.ini"));
			GConfig->SetInt(TEXT("Vertigo.Debug"), TEXT("CombatCamera"), Which, Preferences);
			GConfig->Flush(false, Preferences);
		}
	}
}

bool CanToggleCombatCamera()
{
	return FindVariable(CombatCameraVariable) != nullptr;
}

void Register()
{
	UToolMenus* Menus = UToolMenus::Get();
	if (!Menus)
	{
		return;
	}
	UToolMenu* MainMenu = Menus->ExtendMenu(TEXT("LevelEditor.MainMenu"));
	if (!MainMenu)
	{
		return;
	}
	// Its own named section, not the main menu's unnamed one: Shutdown removes the section by name, and
	// removing NAME_None would take the engine's own entries with it.
	FToolMenuSection& Section = MainMenu->FindOrAddSection(MainMenuSection);
	FToolMenuEntry& Entry = Section.AddSubMenu(
		TEXT("Vertigo"),
		LOCTEXT("VertigoMenu", "Vertigo"),
		LOCTEXT("VertigoMenuTooltip", "Vertigo project switches."),
		FNewToolMenuDelegate::CreateStatic(&BuildVertigoMenu));
	// Before Help, so it sits at the end of the bar next to the project's own concerns rather than
	// between two engine menus.
	Entry.InsertPosition = FToolMenuInsert(TEXT("Help"), EToolMenuInsertType::Before);
}

void Startup()
{
	if (IsRunningCommandlet())
	{
		return;
	}
	bool bEnabled = false;
	const FString Preferences=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Config/VertigoSaveTesting.ini"));
	if (GConfig->GetBool(TEXT("Vertigo.SaveTesting"), TEXT("AutoSaveInDevRuns"), bEnabled, Preferences))
		if (auto* Variable = FindAutoSaveVariable()) Variable->Set(bEnabled ? 1 : 0, ECVF_SetByProjectSetting);
	int32 Kinds = 0;
	if (GConfig->GetInt(TEXT("Vertigo.Debug"), TEXT("HitboxKinds"), Kinds, Preferences))
		if (auto* Variable = FindVariable(HitboxKindsVariable)) Variable->Set(Kinds, ECVF_SetByProjectSetting);
	bool bHitboxes = true;
	if (GConfig->GetBool(TEXT("Vertigo.Debug"), TEXT("ShowHitboxes"), bHitboxes, Preferences))
		if (auto* Variable = FindVariable(ShowHitboxVariable)) Variable->Set(bHitboxes ? 1 : 0, ECVF_SetByProjectSetting);
	int32 Camera = 0;
	if (GConfig->GetInt(TEXT("Vertigo.Debug"), TEXT("CombatCamera"), Camera, Preferences))
		if (auto* Variable = FindVariable(CombatCameraVariable)) Variable->Set(Camera, ECVF_SetByProjectSetting);
	StartupHandle = UToolMenus::RegisterStartupCallback(
		FSimpleMulticastDelegate::FDelegate::CreateStatic(&Register));
}

void Shutdown()
{
	UToolMenus::UnRegisterStartupCallback(StartupHandle);
	StartupHandle.Reset();
	if (UObjectInitialized() && UToolMenus::IsToolMenuUIEnabled())
	{
		UToolMenus::Get()->RemoveSection(TEXT("LevelEditor.MainMenu"), MainMenuSection);
	}
}
}

#undef LOCTEXT_NAMESPACE
