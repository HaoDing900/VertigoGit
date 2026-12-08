#pragma once
#include "CoreMinimal.h"
#include "Combat/VTGCombatPresentation.h"
#include "VTGActionHUD.generated.h"
class UInputAction;
class UCanvasPanel;
class UTextBlock;
UCLASS()
class VERTIGO_API UVTGActionHUD : public UVTGPlayerHearts
{
 GENERATED_BODY()
public:
 UPROPERTY(EditDefaultsOnly, Category="Combat Hints") TObjectPtr<UInputAction> DodgeAction;
 UPROPERTY(EditDefaultsOnly, Category="Combat Hints") TObjectPtr<UInputAction> PunchAction;
 /** The switch button, for the key shown on the weapon dial. */
 UPROPERTY(EditDefaultsOnly, Category="Combat Hints") TObjectPtr<UInputAction> SwitchWeaponAction;
 void RefreshHints();
 void RefreshBloodOverlay(bool bInCombat);
 /**
  * The weapon dial, bottom left: every weapon she owns, the one in hand picked out, and the key that
  * moves between them. Nothing but her fists owned and it is not drawn at all - it would be a dial
  * with one position and a key that does nothing.
  *
  * It is built into this widget, so the story lock collapsing the HUD takes the dial with it and
  * there is no second place that has to remember to hide it.
  */
 void RefreshWeapons(APawn* Pawn);
 FKey MappedKeyForAction(const UInputAction* Action) const;
 FText KeyForAction(const UInputAction* Action) const;
private:
 friend struct FVTGWeaponHUDRegression;
 void EnsureWeaponWidgets();
 /** One row per owned weapon, rebuilt only when the set of weapons or the one in hand changes. */
 void BuildWeaponRows(const TArray<uint8>& Owned, uint8 Equipped, const class UEnum* Names);
 UPROPERTY(Transient) TObjectPtr<UCanvasPanel> WeaponBox;
 UPROPERTY(Transient) TArray<TObjectPtr<UTextBlock>> WeaponRows;
 UPROPERTY(Transient) TObjectPtr<UTextBlock> WeaponHint;
 TArray<uint8> ShownWeapons;
 int32 ShownEquipped = INDEX_NONE;
};
