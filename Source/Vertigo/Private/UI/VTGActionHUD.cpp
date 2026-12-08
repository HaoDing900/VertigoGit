#include "UI/VTGActionHUD.h"
#include "Combat/VTGCombatComponent.h"
#include "Components/TextBlock.h"
#include "CommonInputSubsystem.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "Engine/LocalPlayer.h"
#include "Components/Image.h"
#include "CommonInputBaseTypes.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "GameFramework/Pawn.h"
#include "UObject/UnrealType.h"

FKey UVTGActionHUD::MappedKeyForAction(const UInputAction* Action) const
{
 auto* Local=GetOwningLocalPlayer();
 auto* Input=Local ? Local->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
 auto* Device=Local ? Local->GetSubsystem<UCommonInputSubsystem>() : nullptr;
 const bool bGamepad=Device && Device->GetCurrentInputType()==ECommonInputType::Gamepad;
 if (Input && Action)
  for (const auto& Key : Input->QueryKeysMappedToAction(Action))
   if (Key.IsGamepadKey()==bGamepad)
    return Key;
 return EKeys::Invalid;
}
FText UVTGActionHUD::KeyForAction(const UInputAction* Action) const
{
 const FKey Key=MappedKeyForAction(Action);
 if(Key.IsValid())
   {
    if (Key==EKeys::LeftMouseButton) return FText::FromString(TEXT("LMB"));
    if (Key==EKeys::RightMouseButton) return FText::FromString(TEXT("RMB"));
    if (Key==EKeys::LeftControl || Key==EKeys::RightControl) return FText::FromString(TEXT("Ctrl"));
    if (Key==EKeys::LeftShift || Key==EKeys::RightShift) return FText::FromString(TEXT("Shift"));
    if (Key==EKeys::Gamepad_RightTrigger || Key==EKeys::Gamepad_RightTriggerAxis) return FText::FromString(TEXT("RT"));
    if (Key==EKeys::Gamepad_LeftTrigger || Key==EKeys::Gamepad_LeftTriggerAxis) return FText::FromString(TEXT("LT"));
    if (Key==EKeys::Gamepad_RightShoulder) return FText::FromString(TEXT("RB"));
    if (Key==EKeys::Gamepad_LeftShoulder) return FText::FromString(TEXT("LB"));
    return Key.GetDisplayName();
   }
 return FText::FromString(TEXT("—"));
}
void UVTGActionHUD::RefreshHints()
{
 for (const auto& Pair : {TPair<FName,UInputAction*>(TEXT("DodgeKey"),DodgeAction),TPair<FName,UInputAction*>(TEXT("PunchKey"),PunchAction)})
  if (auto* Text=Cast<UTextBlock>(GetWidgetFromName(Pair.Key)))
  {
   auto* Icon=Cast<UImage>(GetWidgetFromName(*FString::Printf(TEXT("%sIcon"),*Pair.Key.ToString())));
   auto* Local=GetOwningLocalPlayer();auto* Device=Local?Local->GetSubsystem<UCommonInputSubsystem>():nullptr;
   FSlateBrush Brush;
   const bool HasIcon=Icon && UCommonInputPlatformSettings::Get()->TryGetInputBrush(Brush,MappedKeyForAction(Pair.Value),Device?Device->GetCurrentInputType():ECommonInputType::MouseAndKeyboard,Device?Device->GetCurrentGamepadName():NAME_None);
   if(Icon){if(HasIcon)Icon->SetBrush(Brush);Icon->SetVisibility(HasIcon?ESlateVisibility::HitTestInvisible:ESlateVisibility::Collapsed);}
   Text->SetVisibility(HasIcon?ESlateVisibility::Collapsed:ESlateVisibility::HitTestInvisible);
   const auto Value=KeyForAction(Pair.Value);
   if (!Text->GetText().EqualTo(Value)) Text->SetText(Value);
  }
}
void UVTGActionHUD::RefreshBloodOverlay(bool bInCombat)
{
 if(auto* Blood=GetWidgetFromName(TEXT("BloodOverlay")))
  Blood->SetVisibility(bInCombat && Health>0 && MaxHealth>0 && Health/MaxHealth<=.15f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

// =================================================================================================
//  The weapon dial
// =================================================================================================

namespace VTGWeaponDial
{
constexpr float RowHeight=22.f;
constexpr int32 MaxRows=6;
/** Dim for a weapon she is carrying but not holding, full for the one in her hands. */
const FLinearColor Held(.93f,.90f,.78f,1.f), Carried(.78f,.77f,.71f,.45f), Hint(.78f,.77f,.71f,.70f);
}

void UVTGActionHUD::EnsureWeaponWidgets()
{
 using namespace VTGWeaponDial;
 if(WeaponBox || !WidgetTree)return;
 auto* Root=Cast<UCanvasPanel>(WidgetTree->RootWidget);if(!Root)return;
 WeaponBox=WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(),TEXT("WeaponDial"));
 auto* BoxSlot=Root->AddChildToCanvas(WeaponBox);
 // Bottom left, above the screen edge, clear of the hearts on the other side.
 BoxSlot->SetAnchors(FAnchors(0,1));BoxSlot->SetPosition(FVector2D(48,-(RowHeight*(MaxRows+1)+28)));
 BoxSlot->SetSize(FVector2D(230,RowHeight*(MaxRows+1)));
 auto Label=[&](FName Name,float Y,const FLinearColor& Colour,int32 Size)
 {
  auto* Text=WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(),Name);
  auto Font=Text->GetFont();Font.Size=Size;Font.OutlineSettings.OutlineSize=1;Text->SetFont(Font);
  Text->SetColorAndOpacity(FSlateColor(Colour));
  auto* Slot=WeaponBox->AddChildToCanvas(Text);Slot->SetPosition(FVector2D(0,Y));Slot->SetSize(FVector2D(230,RowHeight));
  return Text;
 };
 for(int32 Row=0;Row<MaxRows;++Row)
  WeaponRows.Add(Label(*FString::Printf(TEXT("WeaponDialRow%d"),Row),float(Row)*RowHeight,Carried,13));
 WeaponHint=Label(TEXT("WeaponDialHint"),float(MaxRows)*RowHeight,Hint,11);
 WeaponBox->SetVisibility(ESlateVisibility::Collapsed);
}

void UVTGActionHUD::BuildWeaponRows(const TArray<uint8>& Owned, uint8 Equipped, const UEnum* Names)
{
 using namespace VTGWeaponDial;
 // Bottom-up, so the dial grows away from the screen edge and the row nearest it never moves.
 const int32 Shown=FMath::Min(Owned.Num(),MaxRows);
 for(int32 Row=0;Row<WeaponRows.Num();++Row)
 {
  UTextBlock* Text=WeaponRows[Row];if(!Text)continue;
  const int32 Index=Shown-1-Row;
  if(Index<0){Text->SetVisibility(ESlateVisibility::Collapsed);continue;}
  const uint8 Weapon=Owned[Index];
  const bool bHeld=Weapon==Equipped;
  const FText Name=Names?Names->GetDisplayNameTextByValue(int64(Weapon)):FText::AsNumber(Weapon);
  Text->SetText(FText::FromString(FString::Printf(TEXT("%s %s"),bHeld?TEXT("▸"):TEXT(" "),*Name.ToString())));
  Text->SetColorAndOpacity(FSlateColor(bHeld?Held:Carried));
  Text->SetVisibility(ESlateVisibility::HitTestInvisible);
 }
 if(WeaponHint)
 {
  WeaponHint->SetText(FText::Format(NSLOCTEXT("VTG","WeaponDialSwitch","{0}  switch"),KeyForAction(SwitchWeaponAction)));
  WeaponHint->SetVisibility(ESlateVisibility::HitTestInvisible);
 }
}

void UVTGActionHUD::RefreshWeapons(APawn* Pawn)
{
 const auto* Combat=Pawn?Pawn->FindComponentByClass<UVTGCombatComponent>():nullptr;
 const TArray<uint8> Owned=Combat?Combat->GetOwnedWeapons():TArray<uint8>();
 const uint8 Equipped=Combat?Combat->GetEquippedWeapon():0;
 // One weapon is not a dial. Her fists are always owned, so this is "she has picked nothing up".
 if(Owned.Num()<2)
 {
  if(WeaponBox)WeaponBox->SetVisibility(ESlateVisibility::Collapsed);
  ShownWeapons.Reset();ShownEquipped=INDEX_NONE;
  return;
 }
 EnsureWeaponWidgets();if(!WeaponBox)return;
 if(ShownWeapons!=Owned || ShownEquipped!=int32(Equipped))
 {
  ShownWeapons=Owned;ShownEquipped=int32(Equipped);
  const auto* Weapon=FindFProperty<FByteProperty>(Pawn->GetClass(),Combat->WeaponVariable);
  BuildWeaponRows(Owned,Equipped,Weapon?Weapon->Enum:nullptr);
 }
 WeaponBox->SetVisibility(ESlateVisibility::HitTestInvisible);
}
