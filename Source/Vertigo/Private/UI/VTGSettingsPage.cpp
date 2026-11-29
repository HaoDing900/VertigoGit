#include "UI/VTGSettingsPage.h"
#include "UI/VTGMenuSubPage.h"
#include "UI/VTGMouseSettings.h"
#include "Audio/VTGAudioSettings.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Slider.h"
#include "Components/ComboBoxString.h"
#include "Components/TextBlock.h"
#include "InputCoreTypes.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameUserSettings.h"
#include "Engine/World.h"
#include "Components/ButtonSlot.h"
#include "Brushes/SlateColorBrush.h"
#include "Engine/Texture2D.h"

void UVTGSettingsPage::BuildDefaultLayout(UWidgetTree* Tree)
{
 UVTGMenuSubPage::BuildDefaultLayout(Tree);
 auto* Title=CastChecked<UTextBlock>(Tree->FindWidget(TEXT("PageTitle")));
 Title->SetText(NSLOCTEXT("VTG.Settings","Title","Settings"));
 CastChecked<UTextBlock>(Tree->FindWidget(TEXT("Breadcrumb")))->SetText(NSLOCTEXT("VTG.Settings","Breadcrumb","SETTINGS"));
 auto* Body=Tree->FindWidget(TEXT("BodyScroll"));auto* Panel=CastChecked<UCanvasPanel>(Body->GetParent());Body->RemoveFromParent();
 Tree->FindWidget(TEXT("PageLanguage"))->RemoveFromParent();Tree->FindWidget(TEXT("PageAccept"))->RemoveFromParent();
 auto Place=[Panel](UWidget* Widget,FVector2D Position,FVector2D Size){auto* Slot=Panel->AddChildToCanvas(Widget);Slot->SetPosition(Position);Slot->SetSize(Size);};
 auto Label=[&](const TCHAR* Name,FText Text,FVector2D Position,FVector2D Size){
  auto* Value=Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(),Name);Value->SetFont(Title->GetFont());auto Font=Value->GetFont();Font.Size=22;Value->SetFont(Font);
  Value->SetColorAndOpacity(Title->GetColorAndOpacity());Value->SetText(Text);Value->SetAutoWrapText(true);Place(Value,Position,Size);return Value;
 };
 auto* Reference=CastChecked<UButton>(Tree->FindWidget(TEXT("PageCancel")));
 auto* Language=Tree->ConstructWidget<UButton>(UButton::StaticClass(),TEXT("SettingsLanguage"));Language->SetStyle(Reference->GetStyle());
 auto* LanguageLabel=Label(TEXT("SettingsLanguageLabel"),NSLOCTEXT("VTG.Settings","Language","Language"),{100,280},{740,64});
 LanguageLabel->SetAutoWrapText(false);LanguageLabel->SetJustification(ETextJustify::Center);
 LanguageLabel->RemoveFromParent();Language->SetContent(LanguageLabel);Place(Language,{100,280},{740,64});
 Label(TEXT("MouseSensitivityLabel"),NSLOCTEXT("VTG.Settings","MouseSensitivity","Mouse Sensitivity"),{100,380},{580,44});
 auto* Number=Label(TEXT("MouseSensitivityValue"),FText::AsCultureInvariant(TEXT("1.00x")),{690,380},{150,44});Number->SetJustification(ETextJustify::Right);
 auto* Slider=Tree->ConstructWidget<USlider>(USlider::StaticClass(),TEXT("MouseSensitivitySlider"));Slider->SetMinValue(.25f);Slider->SetMaxValue(3.f);Slider->SetStepSize(.05f);Slider->SetValue(1.f);Place(Slider,{100,440},{740,48});
 auto* Help=Label(TEXT("SettingsHelp"),NSLOCTEXT("VTG.Settings","Help","Changes apply immediately and are saved automatically."),{100,520},{740,72});auto Font=Help->GetFont();Font.Size=18;Help->SetFont(Font);
 auto* BackLabel=CastChecked<UTextBlock>(Tree->FindWidget(TEXT("CancelLabel")));BackLabel->SetAutoWrapText(false);BackLabel->SetText(NSLOCTEXT("VTG.Settings","Back","Back"));
 AddDisplayModeLayout(Tree);
 AddAudioLayout(Tree);
 AddScreenLayout(Tree);
}
void UVTGSettingsPage::AddAudioLayout(UWidgetTree* Tree)
{
 if(Tree->FindWidget(TEXT("ScreenContent"))){AddScreenLayout(Tree);return;}
 UVTGMenuSubPage::RemoveBackdrop(Tree);
 auto* Reference=CastChecked<UTextBlock>(Tree->FindWidget(TEXT("MouseSensitivityLabel")));
 auto* Panel=CastChecked<UCanvasPanel>(Reference->GetParent());
 auto Place=[Panel](UWidget* Widget,FVector2D Position,FVector2D Size)
 {auto* Slot=Cast<UCanvasPanelSlot>(Widget->Slot);if(!Slot)Slot=Panel->AddChildToCanvas(Widget);Slot->SetPosition(Position);Slot->SetSize(Size);};
 auto MakeLabel=[&](const TCHAR* Name,FText Text){
  auto* Label=Cast<UTextBlock>(Tree->FindWidget(Name));
  if(!Label){Label=Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(),Name);Label->SetFont(Reference->GetFont());Label->SetColorAndOpacity(Reference->GetColorAndOpacity());Label->SetText(Text);}
  return Label;
 };
 Place(Tree->FindWidget(TEXT("SettingsLanguage")),{100,265},{740,50});
 Place(Tree->FindWidget(TEXT("DisplayModeLabel")),{100,329},{280,40});
 Place(Tree->FindWidget(TEXT("DisplayModeSelection")),{400,320},{440,50});
 Place(Reference,{100,384},{580,38});
 Place(Tree->FindWidget(TEXT("MouseSensitivityValue")),{690,384},{150,38});
 Place(Tree->FindWidget(TEXT("MouseSensitivitySlider")),{100,424},{740,36});
 auto* Label=MakeLabel(TEXT("MasterVolumeLabel"),NSLOCTEXT("VTG.Settings","MasterVolume","Master Volume"));Place(Label,{100,474},{580,38});
 auto* Value=MakeLabel(TEXT("MasterVolumeValue"),FText::AsCultureInvariant(TEXT("80%")));Value->SetJustification(ETextJustify::Right);Place(Value,{690,474},{150,38});
 auto* Slider=Cast<USlider>(Tree->FindWidget(TEXT("MasterVolumeSlider")));
 if(!Slider){Slider=Tree->ConstructWidget<USlider>(USlider::StaticClass(),TEXT("MasterVolumeSlider"));Slider->SetMinValue(0);Slider->SetMaxValue(1);Slider->SetStepSize(.01f);Slider->SetValue(UVTGAudioSettings::UnitySliderValue);}
 Place(Slider,{100,514},{740,36});
 Place(Tree->FindWidget(TEXT("SettingsHelp")),{100,566},{740,48});
}
void UVTGSettingsPage::AddDisplayModeLayout(UWidgetTree* Tree)
{
 if(Tree->FindWidget(TEXT("ScreenContent"))){AddScreenLayout(Tree);return;}
 auto* Language=Tree->FindWidget(TEXT("SettingsLanguage"));auto* Panel=CastChecked<UCanvasPanel>(Language->GetParent());
 auto Place=[Panel](UWidget* Widget,FVector2D Position,FVector2D Size)
 {auto* CanvasSlot=Cast<UCanvasPanelSlot>(Widget->Slot);if(!CanvasSlot)CanvasSlot=Panel->AddChildToCanvas(Widget);CanvasSlot->SetPosition(Position);CanvasSlot->SetSize(Size);};
 Place(Language,{100,270},{740,56});
 Place(Tree->FindWidget(TEXT("MouseSensitivityLabel")),{100,436},{580,44});
 Place(Tree->FindWidget(TEXT("MouseSensitivityValue")),{690,436},{150,44});
 Place(Tree->FindWidget(TEXT("MouseSensitivitySlider")),{100,486},{740,44});
 Place(Tree->FindWidget(TEXT("SettingsHelp")),{100,550},{740,56});
 auto* Label=Cast<UTextBlock>(Tree->FindWidget(TEXT("DisplayModeLabel")));
 if(!Label)
 {
  Label=Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(),TEXT("DisplayModeLabel"));
  auto* Reference=CastChecked<UTextBlock>(Tree->FindWidget(TEXT("MouseSensitivityLabel")));Label->SetFont(Reference->GetFont());Label->SetColorAndOpacity(Reference->GetColorAndOpacity());
  Label->SetText(NSLOCTEXT("VTG.Settings","DisplayMode","Display Mode"));Label->SetAutoWrapText(false);
 }
 Place(Label,{100,355},{280,44});
 auto* Combo=Cast<UComboBoxString>(Tree->FindWidget(TEXT("DisplayModeSelection")));
 if(!Combo)
 {
  Combo=Tree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(),TEXT("DisplayModeSelection"));
  Combo->Font=Label->GetFont();Combo->SetContentPadding(FMargin(16,8));Combo->SetMaxListHeight(200);Combo->SetEnableGamepadNavigationMode(true);
  auto Style=Combo->GetWidgetStyle();auto* Button=CastChecked<UButton>(Language);Style.ComboButtonStyle.ButtonStyle=Button->GetStyle();Style.ComboButtonStyle.MenuBorderBrush=FSlateColorBrush(FLinearColor(.035f,.07f,.08f,1));Style.ComboButtonStyle.DownArrowImage.TintColor=FSlateColor(FLinearColor(.9f,.95f,.95f));Combo->SetWidgetStyle(Style);
 }
 Place(Combo,{400,344},{440,56});
}
void UVTGSettingsPage::AddScreenLayout(UWidgetTree* Tree)
{
 auto* Language=CastChecked<UButton>(Tree->FindWidget(TEXT("SettingsLanguage")));
 auto* Panel=CastChecked<UCanvasPanel>(Language->GetParent());
 auto Place=[](UCanvasPanel* Parent,UWidget* Widget,FVector2D Position,FVector2D Size)
 {if(Widget->GetParent()!=Parent)Widget->RemoveFromParent();auto* Slot=Cast<UCanvasPanelSlot>(Widget->Slot);if(!Slot)Slot=Parent->AddChildToCanvas(Widget);Slot->SetPosition(Position);Slot->SetSize(Size);};
 auto* Screen=Cast<UButton>(Tree->FindWidget(TEXT("SettingsScreen")));
 if(!Screen)
 {
  Screen=Tree->ConstructWidget<UButton>(UButton::StaticClass(),TEXT("SettingsScreen"));Screen->SetStyle(Language->GetStyle());
  auto* Label=Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(),TEXT("SettingsScreenLabel"));
  auto* Reference=CastChecked<UTextBlock>(Tree->FindWidget(TEXT("SettingsLanguageLabel")));Label->SetFont(Reference->GetFont());Label->SetColorAndOpacity(Reference->GetColorAndOpacity());
  Label->SetText(NSLOCTEXT("VTG.Settings","Screen","Screen"));Label->SetJustification(ETextJustify::Center);Screen->SetContent(Label);
 }
 Place(Panel,Screen,{100,320},{740,50});
 auto* Content=Cast<UCanvasPanel>(Tree->FindWidget(TEXT("ScreenContent")));
 if(!Content){Content=Tree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(),TEXT("ScreenContent"));Place(Panel,Content,{0,0},{940,620});}
 Content->SetVisibility(ESlateVisibility::Collapsed);
 auto MakeLabel=[&](const TCHAR* Name,FText Text,UTextBlock* Reference)
 {
  auto* Label=Cast<UTextBlock>(Tree->FindWidget(Name));if(!Label){Label=Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(),Name);Label->SetFont(Reference->GetFont());Label->SetColorAndOpacity(Reference->GetColorAndOpacity());Label->SetText(Text);}return Label;
 };
 Place(Content,MakeLabel(TEXT("ScreenTitle"),NSLOCTEXT("VTG.Settings","Screen","Screen"),CastChecked<UTextBlock>(Tree->FindWidget(TEXT("PageTitle")))),{100,142},{740,70});
 Place(Content,Tree->FindWidget(TEXT("DisplayModeLabel")),{100,289},{280,44});
 auto* Display=CastChecked<UComboBoxString>(Tree->FindWidget(TEXT("DisplayModeSelection")));Place(Content,Display,{400,280},{440,56});
 Place(Content,MakeLabel(TEXT("QualityLabel"),NSLOCTEXT("VTG.Settings","Quality","Graphics Quality"),CastChecked<UTextBlock>(Tree->FindWidget(TEXT("DisplayModeLabel")))),{100,389},{280,44});
 auto* Quality=Cast<UComboBoxString>(Tree->FindWidget(TEXT("QualitySelection")));
 if(!Quality){Quality=Tree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(),TEXT("QualitySelection"));Quality->Font=Display->GetFont();Quality->SetWidgetStyle(Display->GetWidgetStyle());Quality->SetItemStyle(Display->GetItemStyle());Quality->SetContentPadding(FMargin(16,8));Quality->SetMaxListHeight(320);Quality->SetEnableGamepadNavigationMode(true);}
 Place(Content,Quality,{400,380},{440,56});
 Place(Content,MakeLabel(TEXT("ScreenHelp"),NSLOCTEXT("VTG.Settings","Help","Changes apply immediately and are saved automatically."),CastChecked<UTextBlock>(Tree->FindWidget(TEXT("SettingsHelp")))),{100,480},{740,72});
}
void UVTGSettingsPage::NativeConstruct()
{
 Super::NativeConstruct();SetIsFocusable(true);
 ApplySliderStyle(WidgetTree);
 UVTGMenuSubPage::RemoveBackdrop(WidgetTree);
 auto* Volume=CastChecked<USlider>(GetWidgetFromName(TEXT("MasterVolumeSlider")));
 Volume->SetValue(UVTGAudioSettings::VolumeToSlider(UVTGAudioSettings::GetVolume()));ChangeVolume(Volume->GetValue());
 Volume->OnValueChanged.AddUniqueDynamic(this,&ThisClass::ChangeVolume);
 for(const TCHAR* Name:{TEXT("SettingsLanguage"),TEXT("MouseSensitivitySlider"),TEXT("PageCancel")})GetWidgetFromName(Name)->SetIsEnabled(true);
 CastChecked<UButton>(GetWidgetFromName(TEXT("SettingsLanguage")))->OnClicked.AddUniqueDynamic(this,&ThisClass::OpenLanguage);
 CastChecked<UButton>(GetWidgetFromName(TEXT("SettingsScreen")))->OnClicked.AddUniqueDynamic(this,&ThisClass::OpenScreen);
 CastChecked<UButton>(GetWidgetFromName(TEXT("PageCancel")))->OnClicked.AddUniqueDynamic(this,&ThisClass::CloseSettings);
 auto* Slider=CastChecked<USlider>(GetWidgetFromName(TEXT("MouseSensitivitySlider")));
 Slider->SetValue(UVTGMouseSettings::GetSensitivity());ChangeSensitivity(Slider->GetValue());
 Slider->OnValueChanged.AddUniqueDynamic(this,&ThisClass::ChangeSensitivity);
 auto* Display=CastChecked<UComboBoxString>(GetWidgetFromName(TEXT("DisplayModeSelection")));
 Display->OnGenerateWidgetEvent.BindDynamic(this,&ThisClass::GenerateDisplayModeOption);
 {
  TGuardValue<bool> Guard(bUpdatingDisplayMode,true);Display->ClearOptions();for(const TCHAR* Mode:{TEXT("Fullscreen"),TEXT("Windowed"),TEXT("Borderless")})Display->AddOption(Mode);
  auto* Settings=UGameUserSettings::GetGameUserSettings();const auto Mode=Settings?Settings->GetFullscreenMode():EWindowMode::Fullscreen;
  Display->SetSelectedOption(Mode==EWindowMode::Fullscreen?TEXT("Fullscreen"):Mode==EWindowMode::Windowed?TEXT("Windowed"):TEXT("Borderless"));
 }
 Display->SetIsEnabled(!IsPIE());Display->OnSelectionChanged.AddUniqueDynamic(this,&ThisClass::ChangeDisplayMode);
 auto* Quality=CastChecked<UComboBoxString>(GetWidgetFromName(TEXT("QualitySelection")));
 Quality->OnGenerateWidgetEvent.BindDynamic(this,&ThisClass::GenerateQualityOption);
 {
  TGuardValue<bool> Guard(bUpdatingDisplayMode,true);Quality->ClearOptions();
  for(const TCHAR* Name:{TEXT("Low"),TEXT("Mid"),TEXT("High"),TEXT("Epic"),TEXT("Cinematic")})Quality->AddOption(Name);
  auto* Settings=UGameUserSettings::GetGameUserSettings();const int32 Level=Settings?Settings->GetOverallScalabilityLevel():2;
  // Preserve externally customized settings until the player chooses a preset.
  if(Level<0)Quality->AddOption(TEXT("Custom"));
  Quality->SetSelectedOption(Level>=0?Quality->GetOptionAtIndex(FMath::Clamp(Level,0,4)):TEXT("Custom"));
 }
 Quality->OnSelectionChanged.AddUniqueDynamic(this,&ThisClass::ChangeQuality);
 auto* Language=GetWidgetFromName(TEXT("SettingsLanguage"));auto* Back=GetWidgetFromName(TEXT("PageCancel"));auto* Screen=GetWidgetFromName(TEXT("SettingsScreen"));
 Language->SetNavigationRuleExplicit(EUINavigation::Down,Screen);Screen->SetNavigationRuleExplicit(EUINavigation::Up,Language);Screen->SetNavigationRuleExplicit(EUINavigation::Down,Slider);Slider->SetNavigationRuleExplicit(EUINavigation::Up,Screen);
 Display->SetNavigationRuleExplicit(EUINavigation::Down,Quality);Quality->SetNavigationRuleExplicit(EUINavigation::Up,IsPIE()?Back:Display);Quality->SetNavigationRuleExplicit(EUINavigation::Down,Back);Display->SetNavigationRuleExplicit(EUINavigation::Up,Back);
 Slider->SetNavigationRuleExplicit(EUINavigation::Down,Volume);Volume->SetNavigationRuleExplicit(EUINavigation::Up,Slider);
 Volume->SetNavigationRuleExplicit(EUINavigation::Down,Back);Back->SetNavigationRuleExplicit(EUINavigation::Up,Volume);

}
void UVTGSettingsPage::ApplySliderStyle(UWidgetTree* Tree)
{
 auto* Texture=LoadObject<UTexture2D>(nullptr,TEXT("/Game/2DArt/UI/CrystalCapsule"));check(Texture);
 auto Style=GetDefault<USlider>()->GetWidgetStyle();
 Style.BarThickness=2.f;
 FSlateBrush Bar=FSlateColorBrush(FLinearColor::White);Bar.ImageSize=FVector2D(16,2);
 Style.NormalBarImage=Style.HoveredBarImage=Style.DisabledBarImage=Bar;
 FSlateBrush Thumb;Thumb.SetResourceObject(Texture);Thumb.DrawAs=ESlateBrushDrawType::Image;
 Thumb.ImageSize=Style.NormalThumbImage.ImageSize*3.f;Thumb.TintColor=FSlateColor(FLinearColor::White);
 Style.NormalThumbImage=Style.HoveredThumbImage=Style.DisabledThumbImage=Thumb;
 for(const TCHAR* Name:{TEXT("MouseSensitivitySlider"),TEXT("MasterVolumeSlider")})if(auto* Slider=Cast<USlider>(Tree->FindWidget(Name)))
 {Slider->SetWidgetStyle(Style);Slider->SetSliderBarColor(FLinearColor::White);Slider->SetSliderHandleColor(FLinearColor::White);}
}
bool UVTGSettingsPage::IsPIE() const{return GetWorld() && GetWorld()->WorldType==EWorldType::PIE;}
UWidget* UVTGSettingsPage::GenerateDisplayModeOption(FString Mode)
{
 auto* Label=WidgetTree->ConstructWidget<UTextBlock>();Label->SetFont(CastChecked<UComboBoxString>(GetWidgetFromName(TEXT("DisplayModeSelection")))->GetFont());Label->SetColorAndOpacity(FSlateColor(FLinearColor(.9f,.95f,.95f)));
 Label->SetText(DisplayModeNames.Contains(Mode)?DisplayModeNames[Mode]:FText::AsCultureInvariant(Mode));return Label;
}
void UVTGSettingsPage::ChangeDisplayMode(FString Mode,ESelectInfo::Type Type)
{
 if(bUpdatingDisplayMode || IsPIE() || Type==ESelectInfo::OnNavigation || Type==ESelectInfo::Direct)return;
 auto* Settings=UGameUserSettings::GetGameUserSettings();if(!Settings)return;
 EWindowMode::Type WindowMode;
 if(Mode==TEXT("Fullscreen"))WindowMode=EWindowMode::Fullscreen;
 else if(Mode==TEXT("Windowed"))WindowMode=EWindowMode::Windowed;
 else if(Mode==TEXT("Borderless"))WindowMode=EWindowMode::WindowedFullscreen;
 else return;
 Settings->SetFullscreenMode(WindowMode);Settings->ApplyResolutionSettings(false);Settings->ConfirmVideoMode();Settings->SaveSettings();
}
void UVTGSettingsPage::ChangeSensitivity(float Value)
{
 UVTGMouseSettings::SetSensitivity(Value);
 CastChecked<UTextBlock>(GetWidgetFromName(TEXT("MouseSensitivityValue")))->SetText(FText::AsCultureInvariant(FString::Printf(TEXT("%.2fx"),UVTGMouseSettings::GetSensitivity())));
}
void UVTGSettingsPage::OpenLanguage()
{
 if(!LanguagePageClass || LanguagePage)return;
 LanguagePage=CreateWidget<UVTGMenuSubPage>(this,LanguagePageClass);
 if(!LanguagePage)return;
 LanguagePage->bShowCancel=true;
 LanguagePage->OnAccepted.AddUniqueDynamic(this,&ThisClass::CloseLanguage);LanguagePage->OnCancelled.AddUniqueDynamic(this,&ThisClass::CloseLanguage);
 auto* Root=CastChecked<UCanvasPanel>(WidgetTree->RootWidget);
 auto* PageSlot=Root->AddChildToCanvas(LanguagePage);PageSlot->SetAnchors(FAnchors(0,0,1,1));PageSlot->SetOffsets(FMargin(0));PageSlot->SetZOrder(20);
 HiddenForLanguage.Empty();
 // Keep the settings card's artwork under the language content, but hide its text/controls.
 // The reusable first-run language page may rely on its host for the card frame.
 auto* Frame=GetWidgetFromName(TEXT("PageFrame"));auto* Contents=CastChecked<UCanvasPanel>(Frame->GetParent());
 for(auto* Child:Contents->GetAllChildren())if(Child!=Frame){HiddenForLanguage.Add(Child,Child->GetVisibility());Child->SetVisibility(ESlateVisibility::Collapsed);}
 GetWidgetFromName(TEXT("SettingsLanguage"))->SetIsEnabled(false);GetWidgetFromName(TEXT("MouseSensitivitySlider"))->SetIsEnabled(false);GetWidgetFromName(TEXT("PageCancel"))->SetIsEnabled(false);
 GetWidgetFromName(TEXT("DisplayModeSelection"))->SetIsEnabled(false);
 LanguagePage->TakeWidget();
 // Reuse the existing language page in a settings context, including when opened from Pause.
 CastChecked<UTextBlock>(LanguagePage->GetWidgetFromName(TEXT("Breadcrumb")))->SetText(CastChecked<UTextBlock>(GetWidgetFromName(TEXT("Breadcrumb")))->GetText());
 LanguagePage->FocusPage();
}
void UVTGSettingsPage::CloseLanguage()
{
 if(LanguagePage){LanguagePage->RemoveFromParent();LanguagePage=nullptr;}
 for(auto& Pair:HiddenForLanguage)if(Pair.Key.IsValid())Pair.Key->SetVisibility(Pair.Value);
 HiddenForLanguage.Empty();
 for(const TCHAR* Name:{TEXT("SettingsLanguage"),TEXT("MouseSensitivitySlider"),TEXT("PageCancel")})GetWidgetFromName(Name)->SetIsEnabled(true);
 GetWidgetFromName(TEXT("DisplayModeSelection"))->SetIsEnabled(!IsPIE());
 FocusPage();
}
void UVTGSettingsPage::ChangeVolume(float Value)
{
 UVTGAudioSettings::SetVolume(UVTGAudioSettings::SliderToVolume(Value));
 CastChecked<UTextBlock>(GetWidgetFromName(TEXT("MasterVolumeValue")))->SetText(FText::AsCultureInvariant(FString::Printf(TEXT("%d%%"),FMath::RoundToInt(UVTGAudioSettings::VolumeToSlider(UVTGAudioSettings::GetVolume())*100.f))));
}
void UVTGSettingsPage::OpenScreen()
{
 if(bScreenOpen || LanguagePage)return;
 bScreenOpen=true;HiddenForScreen.Empty();
 auto* Content=GetWidgetFromName(TEXT("ScreenContent"));auto* Panel=CastChecked<UCanvasPanel>(Content->GetParent());
 for(auto* Child:Panel->GetAllChildren())if(Child!=Content && Child!=GetWidgetFromName(TEXT("PageFrame")) && Child!=GetWidgetFromName(TEXT("Breadcrumb")) && Child!=GetWidgetFromName(TEXT("PageCancel")))
 {HiddenForScreen.Add(Child,Child->GetVisibility());Child->SetVisibility(ESlateVisibility::Collapsed);}
 Content->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
 auto* Back=GetWidgetFromName(TEXT("PageCancel"));Back->SetNavigationRuleExplicit(EUINavigation::Up,GetWidgetFromName(TEXT("QualitySelection")));
 Back->SetNavigationRuleExplicit(EUINavigation::Down,GetWidgetFromName(IsPIE()?TEXT("QualitySelection"):TEXT("DisplayModeSelection")));
 GetWidgetFromName(IsPIE()?TEXT("QualitySelection"):TEXT("DisplayModeSelection"))->SetKeyboardFocus();
}
void UVTGSettingsPage::CloseScreen()
{
 bScreenOpen=false;GetWidgetFromName(TEXT("ScreenContent"))->SetVisibility(ESlateVisibility::Collapsed);
 for(auto& Pair:HiddenForScreen)if(Pair.Key.IsValid())Pair.Key->SetVisibility(Pair.Value);HiddenForScreen.Empty();
 auto* Back=GetWidgetFromName(TEXT("PageCancel"));Back->SetNavigationRuleExplicit(EUINavigation::Up,GetWidgetFromName(TEXT("MasterVolumeSlider")));Back->SetNavigationRuleExplicit(EUINavigation::Down,GetWidgetFromName(TEXT("SettingsLanguage")));
 GetWidgetFromName(TEXT("SettingsScreen"))->SetKeyboardFocus();
}
UWidget* UVTGSettingsPage::GenerateQualityOption(FString Quality)
{
 auto* Label=WidgetTree->ConstructWidget<UTextBlock>();Label->SetFont(CastChecked<UComboBoxString>(GetWidgetFromName(TEXT("QualitySelection")))->GetFont());Label->SetColorAndOpacity(FSlateColor(FLinearColor(.9f,.95f,.95f)));
 Label->SetText(QualityNames.Contains(Quality)?QualityNames[Quality]:FText::AsCultureInvariant(Quality));return Label;
}
void UVTGSettingsPage::ChangeQuality(FString Quality,ESelectInfo::Type Type)
{
 if(bUpdatingDisplayMode || Type==ESelectInfo::OnNavigation || Type==ESelectInfo::Direct)return;
 auto* Combo=CastChecked<UComboBoxString>(GetWidgetFromName(TEXT("QualitySelection")));const int32 Level=Combo->FindOptionIndex(Quality);if(Level<0 || Level>4)return;
 if(auto* Settings=UGameUserSettings::GetGameUserSettings()){Settings->SetOverallScalabilityLevel(Level);Settings->ApplyNonResolutionSettings();Settings->SaveSettings();}
}
void UVTGSettingsPage::CloseSettings(){HandleBack();}
bool UVTGSettingsPage::HandleBack()
{
 if(auto* Display=Cast<UComboBoxString>(GetWidgetFromName(TEXT("DisplayModeSelection")));Display && Display->IsOpen())
 {FSlateApplication::Get().DismissAllMenus();Display->SetKeyboardFocus();return true;}
 if(auto* Quality=Cast<UComboBoxString>(GetWidgetFromName(TEXT("QualitySelection")));Quality && Quality->IsOpen())
 {FSlateApplication::Get().DismissAllMenus();Quality->SetKeyboardFocus();return true;}
 if(LanguagePage)
 {
  auto* Combo=Cast<UComboBoxString>(LanguagePage->GetWidgetFromName(TEXT("PageLanguage")));
  if(Combo && Combo->IsOpen()){FSlateApplication::Get().DismissAllMenus();return true;}
  CloseLanguage();
 }
 else if(bScreenOpen)CloseScreen();
 else OnBackRequested.Broadcast();
 return true;
}
void UVTGSettingsPage::FocusPage(){GetWidgetFromName(TEXT("SettingsLanguage"))->SetKeyboardFocus();}
FReply UVTGSettingsPage::NativeOnPreviewKeyDown(const FGeometry& Geometry,const FKeyEvent& Event)
{
 if(Event.GetKey()==EKeys::Escape||Event.GetKey()==EKeys::Gamepad_FaceButton_Right)
 {if(!Event.IsRepeat())HandleBack();return FReply::Handled();}
 return Super::NativeOnPreviewKeyDown(Geometry,Event);
}
void UVTGSettingsPage::NativeDestruct(){if(LanguagePage){LanguagePage->RemoveFromParent();LanguagePage=nullptr;}Super::NativeDestruct();}
