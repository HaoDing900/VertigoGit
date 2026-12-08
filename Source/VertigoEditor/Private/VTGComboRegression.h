#pragma once
#include "Combat/VTGCombatComponent.h"

/** Friend of the combat component, so the suite drives the same tick the game does. */
struct FVTGComboRegression
{
    static void Tick(UVTGCombatComponent* Component, float DeltaTime)
    {
        Component->TickComponent(DeltaTime, LEVELTICK_All, nullptr);
    }
    /** Hold LMB (true), let go (false), or go back to reading the real input (unset). */
    static void HoldCharge(UVTGCombatComponent* Component, TOptional<bool> Held)
    {
        Component->ChargeHeldOverride = Held;
    }
};

/** Shared between the commandlet and the tests: where the combo assets live. */
namespace VTGComboAssets
{
inline const TCHAR* PlayerBlueprint = TEXT("/Game/ThirdPerson/Blueprints/BP_Player_Sa");
inline const TCHAR* UnarmedTree = TEXT("/Game/Characters/Sa/Anm/Combat/DA_ComboTree_Unarmed");
inline const TCHAR* HammerTree = TEXT("/Game/Characters/Sa/Anm/Sa_Hammer/DA_ComboTree_Hammer");
inline const TCHAR* RightAction = TEXT("/Game/ThirdPerson/Input/Actions/IA_AttackRight");
inline const TCHAR* MoveAction = TEXT("/Game/ThirdPerson/Input/Actions/IA_Move");
inline const TCHAR* DodgeAction = TEXT("/Game/ThirdPerson/Input/Actions/IA_Dodge");
inline const TCHAR* InputContext = TEXT("/Game/ThirdPerson/Input/IMC_Shooter_May1");
inline const TCHAR* HitReact = TEXT("/Game/Characters/Sa/Anm/GetHit/AM_Sa_HitReact_F");
inline const TCHAR* DodgeMontages[] = {TEXT("/Game/Characters/Sa/Anm/Dodge/ANM_Sa_Dodge_F2_Montage"),
                                       TEXT("/Game/Characters/Sa/Anm/Dodge/ANM_Sa_Dodge_B_Montage"),
                                       TEXT("/Game/Characters/Sa/Anm/Dodge/ANM_Sa_Dodge_L_Montage"),
                                       TEXT("/Game/Characters/Sa/Anm/Dodge/ANM_Sa_Dodge_R_Montage")};
/** The weapon name the hammer tree is keyed on: E_MeleeType's display name for NewEnumerator1. */
inline const TCHAR* HammerKey = TEXT("SmolHammer");
} // namespace VTGComboAssets
