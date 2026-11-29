#include "UI/VTGMenuSubPage.h"
#include "UI/VTGLocalizationSubsystem.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ComboBoxString.h"
#include "Components/Image.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "InputCoreTypes.h"
#include "Brushes/SlateColorBrush.h"

void UVTGMenuSubPage::BuildDefaultLayout(UWidgetTree* Tree)
{
 auto* Root=Tree->ConstructWidget<UCanvasPanel>(); Tree->RootWidget=Root;
 auto* Shade=Tree->ConstructWidget<UBorder>(); Shade->SetBrushColor(FLinearColor(0,0,0,.65f));
 auto* S=Root->AddChildToCanvas(Shade);S->SetAnchors(FAnchors(0,0,1,1));S->SetOffsets(FMargin(0));
 auto* Scale=Tree->ConstructWidget<UScaleBox>();Scale->SetStretch(EStretch::ScaleToFit);Scale->SetStretchDirection(EStretchDirection::DownOnly);
 S=Root->AddChildToCanvas(Scale);S->SetAnchors(FAnchors(0,0,1,1));S->SetOffsets(FMargin(24));
 auto* Size=Tree->ConstructWidget<USizeBox>();Size->SetWidthOverride(940);Size->SetHeightOverride(800);Scale->SetContent(Size);
 CastChecked<UScaleBoxSlot>(Size->Slot)->SetHorizontalAlignment(HAlign_Center);CastChecked<UScaleBoxSlot>(Size->Slot)->SetVerticalAlignment(VAlign_Center);
 auto* Panel=Tree->ConstructWidget<UCanvasPanel>();Size->SetContent(Panel);
 auto Place=[&](UWidget* W,FVector2D Pos,FVector2D Dims){auto* Slot=Panel->AddChildToCanvas(W);Slot->SetPosition(Pos);Slot->SetSize(Dims);};
 auto* Art=Tree->ConstructWidget<UImage>(UImage::StaticClass(),TEXT("PageFrame"));Art->SetBrushFromTexture(LoadObject<UTexture2D>(nullptr,TEXT("/Game/2DArt/UI/GameOption/ExtendedUIBox")));Art->SetVisibility(ESlateVisibility::HitTestInvisible);Place(Art,{0,0},{940,800});
 auto Label=[&](const TCHAR* Name,const TCHAR* Weight,int32 Points){auto* T=Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(),Name);T->SetFont(FSlateFontInfo(LoadObject<UFont>(nullptr,*(FString(TEXT("/Game/Fonts/Noto_Sans_SC/static/NotoSansSC-"))+Weight+TEXT("_Font"))),Points));T->SetColorAndOpacity(FSlateColor(FLinearColor(.9f,.95f,.95f)));T->SetAutoWrapText(true);return T;};
 auto* Crumb=Label(TEXT("Breadcrumb"),TEXT("Medium"),16);Crumb->SetText(FText::FromString(TEXT("MAIN MENU")));Place(Crumb,{100,94},{740,30});
 Place(Label(TEXT("PageTitle"),TEXT("SemiBold"),34),{100,142},{740,70});
 auto* Line=Tree->ConstructWidget<UBorder>();Line->SetBrushColor(FLinearColor(.36f,.65f,.68f,.55f));Place(Line,{100,235},{740,1});
 auto* Scroll=Tree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(),TEXT("BodyScroll"));Scroll->SetAlwaysShowScrollbar(true);Scroll->AddChild(Label(TEXT("PageBody"),TEXT("Regular"),18));Place(Scroll,{100,270},{740,330});
 auto* Combo=Tree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(),TEXT("PageLanguage"));Place(Combo,{100,350},{740,68});
 auto Button=[&](const TCHAR* Name,const TCHAR* TextName,float X){auto* B=Tree->ConstructWidget<UButton>(UButton::StaticClass(),Name);FButtonStyle Style;Style.SetNormal(FSlateColorBrush(FLinearColor(.35f,.7f,.74f,.08f)));Style.SetHovered(FSlateColorBrush(FLinearColor(.35f,.7f,.74f,.2f)));Style.SetPressed(FSlateColorBrush(FLinearColor(.35f,.7f,.74f,.3f)));B->SetStyle(Style);auto* T=Label(TextName,TEXT("Medium"),20);T->SetJustification(ETextJustify::Center);B->SetContent(T);Place(B,{X,626},{340,62});};
 Button(TEXT("PageCancel"),TEXT("CancelLabel"),100);Button(TEXT("PageAccept"),TEXT("AcceptLabel"),500);
}
void UVTGMenuSubPage::NativePreConstruct()
{
 Super::NativePreConstruct();
 auto* L=GetGameInstance()?GetGameInstance()->GetSubsystem<UVTGLocalizationSubsystem>():nullptr;
 Refresh(L?L->GetLanguage():TEXT("en-US"));
}
void UVTGMenuSubPage::NativeConstruct()
{
 Super::NativeConstruct();SetIsFocusable(true);
 if(bLanguageSelection || bUserAgreement)RemoveBackdrop(WidgetTree);
 CastChecked<UButton>(GetWidgetFromName(TEXT("PageAccept")))->OnClicked.AddUniqueDynamic(this,&ThisClass::Accept);
 CastChecked<UButton>(GetWidgetFromName(TEXT("PageCancel")))->OnClicked.AddUniqueDynamic(this,&ThisClass::Cancel);
 auto* GI=GetGameInstance();auto* L=GI?GI->GetSubsystem<UVTGLocalizationSubsystem>():nullptr;
 auto* Combo=CastChecked<UComboBoxString>(GetWidgetFromName(TEXT("PageLanguage")));
 Combo->OnGenerateWidgetEvent.BindDynamic(this,&ThisClass::GenerateLanguageOption);
 Combo->ClearOptions();
 for(const auto& Code:UVTGLocalizationSubsystem::GetLanguages())if(Code!=TEXT("origin"))Combo->AddOption(Code);
 Combo->SetSelectedOption(L?L->GetLanguage():TEXT("en-US"));
 if(Combo->GetSelectedIndex()==INDEX_NONE&&Combo->GetOptionCount())Combo->SetSelectedIndex(0);
 Combo->OnSelectionChanged.AddUniqueDynamic(this,&ThisClass::SelectLanguage);
 if(L)L->OnLanguageChanged.AddUniqueDynamic(this,&ThisClass::Refresh);Refresh(L?L->GetLanguage():TEXT("en-US"));
}
void UVTGMenuSubPage::RemoveBackdrop(UWidgetTree* Tree)
{
 auto* Root=Tree?Cast<UCanvasPanel>(Tree->RootWidget):nullptr;if(!Root)return;
 for(auto* Child:Root->GetAllChildren())if(auto* Border=Cast<UBorder>(Child))
  if(auto* Slot=Cast<UCanvasPanelSlot>(Border->Slot))
   if(Slot->GetAnchors().Minimum==FVector2D::ZeroVector && Slot->GetAnchors().Maximum==FVector2D(1,1))
    Border->SetVisibility(ESlateVisibility::Collapsed);
}
void UVTGMenuSubPage::NativeDestruct(){if(auto* GI=GetGameInstance())if(auto* L=GI->GetSubsystem<UVTGLocalizationSubsystem>())L->OnLanguageChanged.RemoveDynamic(this,&ThisClass::Refresh);Super::NativeDestruct();}
void UVTGMenuSubPage::Refresh(const FString& Language)
{
 // Designer FTexts retain their identities; Slate refreshes translations itself.
 GetWidgetFromName(TEXT("PageLanguage"))->SetVisibility(bLanguageSelection?ESlateVisibility::Visible:ESlateVisibility::Collapsed);
 GetWidgetFromName(TEXT("PageCancel"))->SetVisibility(bShowCancel?ESlateVisibility::Visible:ESlateVisibility::Collapsed);
}
UWidget* UVTGMenuSubPage::GenerateLanguageOption(FString Option)
{
 auto* Combo=CastChecked<UComboBoxString>(GetWidgetFromName(TEXT("PageLanguage")));
 auto* Label=WidgetTree->ConstructWidget<UTextBlock>();
 Label->SetFont(Combo->GetFont());Label->SetColorAndOpacity(FSlateColor(FLinearColor::White));
 Label->SetText(LanguageNames.Contains(Option)?LanguageNames[Option]:FText::AsCultureInvariant(Option));
 return Label;
}
void UVTGMenuSubPage::SelectLanguage(FString Item,ESelectInfo::Type Type){if(Type!=ESelectInfo::OnNavigation)if(auto* GI=GetGameInstance())if(auto* L=GI->GetSubsystem<UVTGLocalizationSubsystem>())L->SetLanguage(Item);}
void UVTGMenuSubPage::Accept()
{
 if(bLanguageSelection){auto* C=CastChecked<UComboBoxString>(GetWidgetFromName(TEXT("PageLanguage")));
 auto* GI=GetGameInstance();auto* L=GI?GI->GetSubsystem<UVTGLocalizationSubsystem>():nullptr;
 if(!L || !L->SetLanguage(C->GetSelectedOption()))return;}
 OnAccepted.Broadcast();
}
void UVTGMenuSubPage::Cancel(){if(bShowCancel)OnCancelled.Broadcast();}
void UVTGMenuSubPage::FocusPage(){GetWidgetFromName(bShowCancel?TEXT("PageCancel"):bLanguageSelection?TEXT("PageLanguage"):TEXT("PageAccept"))->SetKeyboardFocus();}
FReply UVTGMenuSubPage::NativeOnKeyDown(const FGeometry& G,const FKeyEvent& E){if(E.GetKey()==EKeys::Escape||E.GetKey()==EKeys::Gamepad_FaceButton_Right){Cancel();return FReply::Handled();}return Super::NativeOnKeyDown(G,E);}
