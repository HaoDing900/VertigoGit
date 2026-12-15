#include "UI/VTGActionHUD.h"
#include "UI/VTGUIFont.h"
#include "UI/VTGInfoInGamePage.h"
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
#include "Components/Border.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "GameFramework/Pawn.h"
#include "UObject/UnrealType.h"
#include "Engine/Texture2D.h"
#include "Components/SizeBox.h"
#include "Styling/SlateBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Font.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

namespace VTGKeyColumn
{
/** Pulled toward the bottom-right corner: Punch is the bottom row, every row above is one step higher. */
constexpr float BottomTop=-84.f, Step=54.f, LabelLeft=-276.f, BadgeLeft=-121.f, LabelHeight=34.f;
/** Key glyph height. The key textures carry a lot of transparent margin: 46 leaves a clear gap between two stacked mouse glyphs at Step 54 (60 made them touch). The tutorial hint draws its key bigger (VTGTutorial KeyIconHeight). */
constexpr float KeyIconHeight=UVTGActionHUD::KeyIconHeight;
/** The label is top-aligned in its slot and Latin letters sit below the middle of the line box, so the glyph goes down this much to share the text's centre line. */
constexpr float IconNudgeY=3.f;
/** The labels, two sizes under what the Blueprint set. */
constexpr int32 LabelShrink=4;
}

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
 EnsureKeyRows();
 const auto* Combat=GetOwningPlayerPawn()?GetOwningPlayerPawn()->FindComponentByClass<UVTGCombatComponent>():nullptr;
 UInputAction* Kick=KickAction?KickAction.Get():(Combat?Combat->RightAttackAction.Get():nullptr);
 UInputAction* Switch=SwitchWeaponAction?SwitchWeaponAction.Get():(Combat?Combat->SwitchWeaponAction.Get():nullptr);
 for (const auto& Pair : {TPair<FName,UInputAction*>(TEXT("DodgeKey"),DodgeAction),TPair<FName,UInputAction*>(TEXT("PunchKey"),PunchAction),
                          TPair<FName,UInputAction*>(TEXT("KickKey"),Kick),TPair<FName,UInputAction*>(TEXT("SwitchKey"),Switch)})
  if (auto* Text=Cast<UTextBlock>(GetWidgetFromName(Pair.Key)))
  {
   auto* Icon=Cast<UImage>(GetWidgetFromName(*FString::Printf(TEXT("%sIcon"),*Pair.Key.ToString())));
   auto* Local=GetOwningLocalPlayer();auto* Device=Local?Local->GetSubsystem<UCommonInputSubsystem>():nullptr;
   FSlateBrush Brush;
   const bool HasIcon=Icon && UCommonInputPlatformSettings::Get()->TryGetInputBrush(Brush,MappedKeyForAction(Pair.Value),Device?Device->GetCurrentInputType():ECommonInputType::MouseAndKeyboard,Device?Device->GetCurrentGamepadName():NAME_None);
   if(Icon){if(HasIcon){UVTGInfoInGamePage::FixKeyBrushSize(Brush);if(Brush.ImageSize.Y>0.f)Brush.ImageSize*=VTGKeyColumn::KeyIconHeight/Brush.ImageSize.Y;Icon->SetBrush(Brush);}Icon->SetVisibility(HasIcon?ESlateVisibility::HitTestInvisible:ESlateVisibility::Collapsed);}
   Text->SetVisibility(HasIcon?ESlateVisibility::Collapsed:ESlateVisibility::HitTestInvisible);
   const auto Value=KeyForAction(Pair.Value);
   if (!Text->GetText().EqualTo(Value)) Text->SetText(Value);
  }
}
void UVTGActionHUD::PlaceKeyRow(FName Row, int32 FromBottom)
{
 using namespace VTGKeyColumn;
 const float Top=BottomTop-Step*float(FromBottom);
 if(auto* Label=GetWidgetFromName(*FString::Printf(TEXT("%sLabel"),*Row.ToString())))
  if(auto* CS=Cast<UCanvasPanelSlot>(Label->Slot))CS->SetPosition(FVector2D(LabelLeft,Top));
 if(auto* Badge=GetWidgetFromName(*FString::Printf(TEXT("%sKeyBadge"),*Row.ToString())))
  if(auto* CS=Cast<UCanvasPanelSlot>(Badge->Slot))
  {
   // As tall as the glyph and centred on the label line, so a bigger key never gets cut off.
   CS->SetPosition(FVector2D(BadgeLeft,Top+LabelHeight*.5f-KeyIconHeight*.5f+IconNudgeY));
   CS->SetSize(FVector2D(CS->GetSize().X,KeyIconHeight));
  }
}

void UVTGActionHUD::EnsureKeyRows()
{
 if(bKeyRowsBuilt || !WidgetTree)return;
 auto* Root=Cast<UCanvasPanel>(WidgetTree->RootWidget);
 auto* PunchLabel=Cast<UTextBlock>(GetWidgetFromName(TEXT("PunchLabel")));
 auto* PunchBadge=Cast<UBorder>(GetWidgetFromName(TEXT("PunchKeyBadge")));
 auto* PunchKey=Cast<UTextBlock>(GetWidgetFromName(TEXT("PunchKey")));
 auto* PunchIcon=GetWidgetFromName(TEXT("PunchKeyIcon"));
 auto* PunchScale=PunchIcon?Cast<UScaleBox>(PunchIcon->GetParent()):nullptr;
 if(!Root || !PunchLabel || !PunchBadge || !PunchKey)return;
 bKeyRowsBuilt=true;
 const auto* LabelSlot=Cast<UCanvasPanelSlot>(PunchLabel->Slot);
 const auto* BadgeSlot=Cast<UCanvasPanelSlot>(PunchBadge->Slot);
 // Same shape as the Blueprint's rows, so RefreshHints and PlaceKeyRow treat all four alike.
 auto Build=[&](const TCHAR* Row,const FText& Text)
 {
  auto* Label=WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(),*FString::Printf(TEXT("%sLabel"),Row));
  Label->SetFont(PunchLabel->GetFont());Label->SetColorAndOpacity(PunchLabel->GetColorAndOpacity());
  Label->SetShadowOffset(PunchLabel->GetShadowOffset());Label->SetShadowColorAndOpacity(PunchLabel->GetShadowColorAndOpacity());
  Label->SetJustification(ETextJustify::Right);Label->SetText(Text);
  if(auto* CS=Root->AddChildToCanvas(Label);CS && LabelSlot){CS->SetLayout(LabelSlot->GetLayout());CS->SetZOrder(LabelSlot->GetZOrder());}
  auto* Badge=WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(),*FString::Printf(TEXT("%sKeyBadge"),Row));
  Badge->SetBrush(PunchBadge->Background);Badge->SetBrushColor(PunchBadge->GetBrushColor());Badge->SetPadding(PunchBadge->GetPadding());
  Badge->SetHorizontalAlignment(PunchBadge->GetHorizontalAlignment());Badge->SetVerticalAlignment(PunchBadge->GetVerticalAlignment());
  if(auto* CS=Root->AddChildToCanvas(Badge);CS && BadgeSlot){CS->SetLayout(BadgeSlot->GetLayout());CS->SetZOrder(BadgeSlot->GetZOrder());}
  auto* Stack=WidgetTree->ConstructWidget<UOverlay>();Badge->SetContent(Stack);
  auto* Key=WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(),*FString::Printf(TEXT("%sKey"),Row));
  Key->SetFont(PunchKey->GetFont());Key->SetColorAndOpacity(PunchKey->GetColorAndOpacity());
  Key->SetShadowOffset(PunchKey->GetShadowOffset());Key->SetShadowColorAndOpacity(PunchKey->GetShadowColorAndOpacity());
  auto* Scale=WidgetTree->ConstructWidget<UScaleBox>();
  if(PunchScale){Scale->SetStretch(PunchScale->GetStretch());Scale->SetStretchDirection(PunchScale->GetStretchDirection());}
  auto* Icon=WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(),*FString::Printf(TEXT("%sKeyIcon"),Row));
  Scale->SetContent(Icon);
  for(UWidget* Child:{static_cast<UWidget*>(Key),static_cast<UWidget*>(Scale)})
   if(auto* OS=Stack->AddChildToOverlay(Child)){OS->SetHorizontalAlignment(HAlign_Center);OS->SetVerticalAlignment(VAlign_Center);}
 };
 Build(TEXT("Kick"),NSLOCTEXT("VTG.ActionHUD","Kick","Kick"));
 Build(TEXT("Switch"),NSLOCTEXT("VTG.ActionHUD","Switch","Switch"));
 PlaceKeyRow(TEXT("Punch"),0);PlaceKeyRow(TEXT("Kick"),1);PlaceKeyRow(TEXT("Dodge"),2);PlaceKeyRow(TEXT("Switch"),3);
 // The same treatment for the Blueprint's rows and the built ones: smaller labels, and the key glyph at its own
 // size (KeyIconHeight), set against the label's side of the badge instead of floating in the middle of it.
 auto RowFont=[](const TCHAR* Row){return FCString::Strcmp(Row,TEXT("Switch"))==0?LoadObject<UFont>(nullptr,TEXT("/Game/Fonts/Noto_Sans_SC/static/NotoSansSC-Medium_Font")):VTGUIFont::Get(TEXT("Medium"));};
 for(const TCHAR* Row:{TEXT("Punch"),TEXT("Kick"),TEXT("Dodge"),TEXT("Switch")})
 {
  if(auto* Label=Cast<UTextBlock>(GetWidgetFromName(*FString::Printf(TEXT("%sLabel"),Row))))
  {
   FSlateFontInfo Font=Label->GetFont();const float Was=Font.Size;Font.Size=FMath::Max(8.f,float(Font.Size)-VTGKeyColumn::LabelShrink);
   // Whatever the Blueprint's text block was left on. The weapon switch row keeps Noto, like the weapon dial.
   if(auto* Face=RowFont(Row)){Font.FontObject=Face;Font.TypefaceFontName=NAME_None;}
   Label->SetFont(Font);
   UE_LOG(LogTemp,Log,TEXT("[VTGActionHUD] %s label %.0f -> %.0f"),Row,Was,float(Font.Size));
  }
  if(auto* Icon=GetWidgetFromName(*FString::Printf(TEXT("%sKeyIcon"),Row)))
   if(auto* Scale=Cast<UScaleBox>(Icon->GetParent()))
   {
    Scale->SetStretch(EStretch::None);
    if(auto* OS=Cast<UOverlaySlot>(Scale->Slot))OS->SetHorizontalAlignment(HAlign_Left);
   }
  if(auto* Key=Cast<UTextBlock>(GetWidgetFromName(*FString::Printf(TEXT("%sKey"),Row))))
  {
   if(auto* OS=Cast<UOverlaySlot>(Key->Slot))OS->SetHorizontalAlignment(HAlign_Left);
   FSlateFontInfo Font=Key->GetFont();
   if(auto* Face=RowFont(Row)){Font.FontObject=Face;Font.TypefaceFontName=NAME_None;Key->SetFont(Font);}
  }
 }
 for(const TCHAR* Name:{TEXT("SwitchLabel"),TEXT("SwitchKeyBadge")})
  if(auto* W=GetWidgetFromName(Name))W->SetVisibility(bSwitchRowShown?ESlateVisibility::HitTestInvisible:ESlateVisibility::Collapsed);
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
/**
 * Laid out on a 1080p screen, bottom left, from the mock-up: the mercury crescent, the picture of the weapon in
 * hand inside its curve, the held name large just right of the arc with the diamond marker on it, the carried
 * ones smaller underneath. All in dial space; the dial's top left is the wheel's top left.
 */
constexpr float Left=56.f, Bottom=36.f, Width=560.f, Height=230.f;
constexpr float WheelSize=200.f;
constexpr float PictureSize=150.f, PictureX=12.f, PictureY=22.f;
constexpr float MarkerSize=30.f, MarkerX=166.f;
constexpr float NameX=206.f, HeldCentreY=86.f, HeldRowHeight=44.f;
constexpr float CarriedX=192.f, CarriedTop=110.f, CarriedRowHeight=30.f;
constexpr int32 HeldFontSize=28, CarriedFontSize=20;
constexpr int32 MaxRows=6;
/** Warm white for the weapon in her hands; the carried ones a grey with a little teal in it. */
const FLinearColor Held(.95f,.94f,.90f,1.f), Carried(.58f,.70f,.70f,.80f);
/** A soft drop shadow under all the dial's text, and a faint outline so it holds over bright floors. */
const FLinearColor Shadow(0.f,0.f,0.f,.55f), Outline(0.f,0.f,0.f,.35f);
const FVector2D ShadowOffset(2.f,3.f);
}

UVTGActionHUD::UVTGActionHUD(const FObjectInitializer& ObjectInitializer):Super(ObjectInitializer)
{
 // Keyed by E_MeleeType's display name, the same key the combat component's WeaponTrees uses.
 WeaponWheel=TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/2DArt/UI/Combat/CombatUI_WeaponRotation.CombatUI_WeaponRotation")));
 FVTGWeaponDialEntry Fist;
 Fist.Name=NSLOCTEXT("VTG.ActionHUD","Weapon.Fist","Fist");
 Fist.Picture=TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/2DArt/UI/Combat/CombatUI_Weapon_Fist.CombatUI_Weapon_Fist")));
 WeaponLooks.Add(TEXT("Fist"),Fist);
 FVTGWeaponDialEntry Hammer;
 Hammer.Name=NSLOCTEXT("VTG.ActionHUD","Weapon.Hammer","Hammer");
 Hammer.Picture=TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/2DArt/UI/Combat/CombatUI_Weapon_Hammer.CombatUI_Weapon_Hammer")));
 WeaponLooks.Add(TEXT("SmolHammer"),Hammer);
}

void UVTGActionHUD::EnsureWeaponWidgets()
{
 using namespace VTGWeaponDial;
 if(WeaponBox || !WidgetTree)return;
 auto* Root=Cast<UCanvasPanel>(WidgetTree->RootWidget);if(!Root)return;
 WeaponBox=WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(),TEXT("WeaponDial"));
 auto* BoxSlot=Root->AddChildToCanvas(WeaponBox);
 BoxSlot->SetAnchors(FAnchors(0,1));BoxSlot->SetPosition(FVector2D(Left,-(Height+Bottom)));
 BoxSlot->SetSize(FVector2D(Width,Height));
 auto Place=[&](UWidget* W,FVector2D Pos,FVector2D Size)
 {
  auto* CS=WeaponBox->AddChildToCanvas(W);CS->SetPosition(Pos);CS->SetSize(Size);
 };

 // Back to front: wheel, weapon picture, then the words on top.
 auto* Wheel=WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(),TEXT("WeaponDialWheel"));
 if(UTexture2D* Texture=WeaponWheel.LoadSynchronous())Wheel->SetBrushFromTexture(Texture,false);
 else Wheel->SetVisibility(ESlateVisibility::Collapsed);
 Place(Wheel,FVector2D(0,0),FVector2D(WheelSize,WheelSize));
 WeaponPicture=WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(),TEXT("WeaponDialPicture"));
 Place(WeaponPicture,FVector2D(PictureX,PictureY),FVector2D(PictureSize,PictureSize));

 auto MakeText=[&](FName Name,int32 Size,const FLinearColor& Colour)
 {
  auto* Text=WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(),Name);
  FSlateFontInfo Font(LoadObject<UFont>(nullptr,TEXT("/Game/Fonts/Noto_Sans_SC/static/NotoSansSC-SemiBold_Font")),Size);
  if(!Font.FontObject)Font=Text->GetFont();
  Font.Size=Size;Font.OutlineSettings.OutlineSize=1;Font.OutlineSettings.OutlineColor=Outline;
  Text->SetFont(Font);Text->SetColorAndOpacity(FSlateColor(Colour));
  Text->SetShadowOffset(ShadowOffset);Text->SetShadowColorAndOpacity(Shadow);
  return Text;
 };

 // The diamond marker in a thin rounded frame, sitting on the arc beside the held name.
 auto* Frame=WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(),TEXT("WeaponDialMarker"));
 Frame->SetBrush(FSlateRoundedBoxBrush(FLinearColor::Transparent,4.f,FLinearColor(Held.R,Held.G,Held.B,.9f),2.f));
 Frame->SetPadding(FMargin(0));Frame->SetHorizontalAlignment(HAlign_Center);Frame->SetVerticalAlignment(VAlign_Center);
 auto* Diamond=MakeText(TEXT("WeaponDialMarkerGlyph"),12,Held);Diamond->SetText(FText::FromString(TEXT("◆")));
 Frame->SetContent(Diamond);
 Place(Frame,FVector2D(MarkerX,HeldCentreY-MarkerSize*.5f),FVector2D(MarkerSize,MarkerSize));
 HeldMarker=Frame;

 WeaponRows.Add(MakeText(TEXT("WeaponDialHeld"),HeldFontSize,Held));
 Place(WeaponRows[0],FVector2D(NameX,HeldCentreY-HeldRowHeight*.5f),FVector2D(Width-NameX,HeldRowHeight));
 for(int32 Row=1;Row<MaxRows;++Row)
 {
  auto* Text=MakeText(*FString::Printf(TEXT("WeaponDialCarried%d"),Row),CarriedFontSize,Carried);
  WeaponRows.Add(Text);
  Place(Text,FVector2D(CarriedX,CarriedTop+CarriedRowHeight*float(Row-1)),FVector2D(Width-CarriedX,CarriedRowHeight));
 }
 WeaponBox->SetVisibility(ESlateVisibility::Collapsed);
}

void UVTGActionHUD::BuildWeaponRows(const TArray<uint8>& Owned, uint8 Equipped, const UEnum* Names)
{
 auto LookOf=[&](uint8 Weapon)->const FVTGWeaponDialEntry*
 {
  return Names?WeaponLooks.Find(FName(*Names->GetDisplayNameTextByValue(int64(Weapon)).ToString())):nullptr;
 };
 auto NameOf=[&](uint8 Weapon)
 {
  const FVTGWeaponDialEntry* Look=LookOf(Weapon);
  if(Look && !Look->Name.IsEmpty())return Look->Name;
  return Names?Names->GetDisplayNameTextByValue(int64(Weapon)):FText::AsNumber(Weapon);
 };
 // Row 0: the one in her hands. Below it: the rest, in enum order.
 TArray<uint8> Order{Equipped};
 for(uint8 Weapon:Owned)if(Weapon!=Equipped)Order.Add(Weapon);
 for(int32 Row=0;Row<WeaponRows.Num();++Row)
 {
  UTextBlock* Text=WeaponRows[Row];if(!Text)continue;
  if(Row>=Order.Num()){Text->SetVisibility(ESlateVisibility::Collapsed);continue;}
  Text->SetText(NameOf(Order[Row]));
  Text->SetVisibility(ESlateVisibility::HitTestInvisible);
 }
 if(WeaponPicture)
 {
  const FVTGWeaponDialEntry* Look=LookOf(Equipped);
  UTexture2D* Texture=Look?Look->Picture.LoadSynchronous():nullptr;
  if(Texture)WeaponPicture->SetBrushFromTexture(Texture,false);
  WeaponPicture->SetVisibility(Texture?ESlateVisibility::HitTestInvisible:ESlateVisibility::Collapsed);
 }
}

void UVTGActionHUD::RefreshWeapons(APawn* Pawn)
{
 const auto* Combat=Pawn?Pawn->FindComponentByClass<UVTGCombatComponent>():nullptr;
 const TArray<uint8> Owned=Combat?Combat->GetOwnedWeapons():TArray<uint8>();
 const uint8 Equipped=Combat?Combat->GetEquippedWeapon():0;
 // The switch row in the key column follows the dial: one weapon, nothing to switch to.
 bSwitchRowShown=Owned.Num()>=2;
 for(const TCHAR* Name:{TEXT("SwitchLabel"),TEXT("SwitchKeyBadge")})
  if(auto* W=GetWidgetFromName(Name))W->SetVisibility(bSwitchRowShown?ESlateVisibility::HitTestInvisible:ESlateVisibility::Collapsed);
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

// Testing the dial without walking to a pickup: grant a weapon by its E_MeleeType value (1 = the hammer).
static FAutoConsoleCommandWithWorldAndArgs GVTGGiveWeaponCommand(TEXT("VTG.GiveWeapon"),
 TEXT("VTG.GiveWeapon <value> : add that E_MeleeType weapon to what Sa owns (1 = hammer). Does not equip it."),
 FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args,UWorld* World)
 {
  APlayerController* PC=World?World->GetFirstPlayerController():nullptr;
  auto* Combat=PC && PC->GetPawn()?PC->GetPawn()->FindComponentByClass<UVTGCombatComponent>():nullptr;
  if(Combat)Combat->GrantWeapon(uint8(Args.Num()>0?FCString::Atoi(*Args[0]):1));
 }));
