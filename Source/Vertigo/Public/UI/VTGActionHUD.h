#pragma once
#include "CoreMinimal.h"
#include "Combat/VTGCombatPresentation.h"
#include "VTGActionHUD.generated.h"
class UInputAction;
class UCanvasPanel;
class UImage;
class UTextBlock;
class UTexture2D;

/** How one weapon looks on the dial. */
USTRUCT(BlueprintType)
struct VERTIGO_API FVTGWeaponDialEntry
{
 GENERATED_BODY()
 /** 武器盘上显示的名字。空着 = 用枚举的显示名。 */
 UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Weapon Dial", meta=(DisplayName="显示名 / Name"))
 FText Name;
 /** 拿在手里时，垫在字下面的武器图。 */
 UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Weapon Dial", meta=(DisplayName="武器图 / Picture"))
 TSoftObjectPtr<UTexture2D> Picture;
};

UCLASS()
class VERTIGO_API UVTGActionHUD : public UVTGPlayerHearts
{
 GENERATED_BODY()
public:
 UVTGActionHUD(const FObjectInitializer& ObjectInitializer);
 /** Key glyph height in the bottom-right column. The skip-cutscene hint draws its key the same size. */
 static constexpr float KeyIconHeight = 46.f;
 UPROPERTY(EditDefaultsOnly, Category="Combat Hints") TObjectPtr<UInputAction> DodgeAction;
 UPROPERTY(EditDefaultsOnly, Category="Combat Hints") TObjectPtr<UInputAction> PunchAction;
 /** The switch button, for the key shown on the weapon dial. */
 UPROPERTY(EditDefaultsOnly, Category="Combat Hints") TObjectPtr<UInputAction> SwitchWeaponAction;
 /** The kick (right button). Empty: the combat component's Right Attack Action. */
 UPROPERTY(EditDefaultsOnly, Category="Combat Hints") TObjectPtr<UInputAction> KickAction;
 /**
  * 每把武器在武器盘上的样子。键 = E_MeleeType 的显示名（和 Combat 组件的 WeaponTrees 用同一个键，
  * 所以不要为了改显示名去改枚举——改这里的 Name）。
  */
 UPROPERTY(EditDefaultsOnly, Category="Weapon Dial", meta=(DisplayName="武器外观 / Weapons"))
 TMap<FName, FVTGWeaponDialEntry> WeaponLooks;
 /** 武器盘的底图（水银弯月）。 */
 UPROPERTY(EditDefaultsOnly, Category="Weapon Dial", meta=(DisplayName="武器盘底图 / Wheel"))
 TSoftObjectPtr<UTexture2D> WeaponWheel;
 void RefreshHints();
 void RefreshBloodOverlay(bool bInCombat);
 /**
  * The weapon dial, bottom left: the wheel, the picture of the weapon in hand, its name large, the
  * others she carries smaller below. Nothing but her fists owned and it is not drawn at all.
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
 /**
  * Bottom right, top to bottom: Switch (only with two weapons or more), Dodge, Kick, Punch. Dodge and Punch
  * are the Blueprint's own widgets; Kick and Switch are built here in the same shape and placed in the column.
  */
 void EnsureKeyRows();
 void PlaceKeyRow(FName Row, int32 FromBottom);
 bool bKeyRowsBuilt = false;
 bool bSwitchRowShown = false;
 /** Rebuilt only when the set of weapons or the one in hand changes. */
 void BuildWeaponRows(const TArray<uint8>& Owned, uint8 Equipped, const class UEnum* Names);
 UPROPERTY(Transient) TObjectPtr<UCanvasPanel> WeaponBox;
 UPROPERTY(Transient) TObjectPtr<UImage> WeaponPicture;
 /** Row 0 is the weapon in hand (large, with the marker); the rest are the carried ones. */
 UPROPERTY(Transient) TArray<TObjectPtr<UTextBlock>> WeaponRows;
 UPROPERTY(Transient) TObjectPtr<UWidget> HeldMarker;
 TArray<uint8> ShownWeapons;
 int32 ShownEquipped = INDEX_NONE;
};
