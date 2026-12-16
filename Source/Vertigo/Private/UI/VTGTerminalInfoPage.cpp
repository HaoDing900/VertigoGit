#include "UI/VTGTerminalInfoPage.h"
#include "UI/VTGUIFont.h"

#include "Blueprint/WidgetTree.h"
#include "Components/ButtonSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "InputAction.h"
#include "UI/VTGInfoInGamePage.h"
#include "UI/VTGTutorial.h"

namespace VTGTerminalInfo
{
const FLinearColor Ink(.95f, .94f, .90f);
// Three steps: the menu (authored: 19 ExtraBold caps), then the list, then the card. Nothing in the card may be larger than the list.
constexpr int32 ListSize = 15;
constexpr int32 TitleSize = 15;
constexpr int32 BodySize = 13;
constexpr float KeyHeight = 32.f;
constexpr float MaxPictureWidth = 360.f;
/** One press of the scroll keys, in slate units. */
constexpr float ScrollStep = 60.f;
}

void UVTGTerminalInfoButton::Setup(UVTGTerminalInfoPage* InPage, int32 InIndex)
{
	Page = InPage;
	Index = InIndex;
	PRAGMA_DISABLE_DEPRECATION_WARNINGS
	IsFocusable = false;
	PRAGMA_ENABLE_DEPRECATION_WARNINGS
	OnClicked.AddUniqueDynamic(this, &UVTGTerminalInfoButton::HandleClicked);
}

void UVTGTerminalInfoButton::HandleClicked()
{
	if (Page.IsValid())
	{
		Page->SelectTutorial(Index);
	}
}

void UVTGTerminalInfoPage::NativeConstruct()
{
	Super::NativeConstruct();
	if (MenuQuest)
	{
		if (!bHasBaseStyle)
		{
			BaseStyle = MenuQuest->GetStyle();
			bHasBaseStyle = true;
		}
		MenuQuest->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleQuest);
	}
	if (MenuCharacter)
	{
		MenuCharacter->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleCharacter);
	}
	if (MenuTutorial)
	{
		MenuTutorial->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleTutorial);
	}
	SelectSection(Section);
}

void UVTGTerminalInfoPage::HandleQuest() { SelectSection(EVTGTerminalInfoSection::Quest); }
void UVTGTerminalInfoPage::HandleCharacter() { SelectSection(EVTGTerminalInfoSection::Character); }
void UVTGTerminalInfoPage::HandleTutorial() { SelectSection(EVTGTerminalInfoSection::Tutorial); }

void UVTGTerminalInfoPage::ResetForOpen()
{
	SelectedTutorial = INDEX_NONE;
	SelectSection(EVTGTerminalInfoSection::Quest);
}

void UVTGTerminalInfoPage::SelectSection(EVTGTerminalInfoSection NewSection)
{
	Section = NewSection;
	bInList = false;
	auto Show = [this](UWidget* Panel, EVTGTerminalInfoSection Which)
	{
		if (Panel)
		{
			Panel->SetVisibility(Section == Which ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
		}
	};
	Show(SectionQuest, EVTGTerminalInfoSection::Quest);
	Show(SectionCharacter, EVTGTerminalInfoSection::Character);
	Show(SectionTutorial, EVTGTerminalInfoSection::Tutorial);
	if (Section == EVTGTerminalInfoSection::Tutorial)
	{
		// Rebuilt on every visit, so a card seen since, a rebind or a switch to gamepad shows up.
		RefreshTutorials();
	}
	RefreshHighlight();
}

bool UVTGTerminalInfoPage::HandleMenuKey(const FKey& Key)
{
	const bool bUp = Key == EKeys::Up || Key == EKeys::W || Key == EKeys::Gamepad_DPad_Up || Key == EKeys::Gamepad_LeftStick_Up;
	const bool bDown = Key == EKeys::Down || Key == EKeys::S || Key == EKeys::Gamepad_DPad_Down || Key == EKeys::Gamepad_LeftStick_Down;
	const bool bLeft = Key == EKeys::Left || Key == EKeys::A || Key == EKeys::Gamepad_DPad_Left || Key == EKeys::Gamepad_LeftStick_Left;
	const bool bRight = Key == EKeys::Right || Key == EKeys::D || Key == EKeys::Gamepad_DPad_Right || Key == EKeys::Gamepad_LeftStick_Right;
	const bool bScrollUp = Key == EKeys::PageUp || Key == EKeys::Gamepad_RightStick_Up;
	const bool bScrollDown = Key == EKeys::PageDown || Key == EKeys::Gamepad_RightStick_Down;

	if (bUp || bDown)
	{
		const int32 Step = bDown ? 1 : -1;
		if (bInList)
		{
			SelectTutorial(FMath::Clamp(SelectedTutorial + Step, 0, Listed.Num() - 1));
		}
		else
		{
			const int32 Next = FMath::Clamp(int32(Section) + Step, 0, int32(EVTGTerminalInfoSection::Tutorial));
			if (Next != int32(Section))
			{
				SelectSection(EVTGTerminalInfoSection(Next));
			}
		}
		return true;
	}
	if (bLeft || bRight)
	{
		bInList = bRight && Section == EVTGTerminalInfoSection::Tutorial && Listed.Num() > 0;
		RefreshHighlight();
		return true;
	}
	if ((bScrollUp || bScrollDown) && Section == EVTGTerminalInfoSection::Tutorial && TutorialDetail)
	{
		const float Offset = TutorialDetail->GetScrollOffset() + (bScrollDown ? 1.f : -1.f) * VTGTerminalInfo::ScrollStep;
		TutorialDetail->SetScrollOffset(FMath::Clamp(Offset, 0.f, TutorialDetail->GetScrollOffsetOfEnd()));
		return true;
	}
	return false;
}

UTextBlock* UVTGTerminalInfoPage::MakeText(const FText& Value, const TCHAR* Weight, int32 Size) const
{
	auto* Text = WidgetTree->ConstructWidget<UTextBlock>();
	Text->SetText(Value);
	Text->SetFont(FSlateFontInfo(VTGUIFont::Get(Weight), Size));
	Text->SetColorAndOpacity(FSlateColor(VTGTerminalInfo::Ink));
	Text->SetAutoWrapText(true);
	return Text;
}

void UVTGTerminalInfoPage::RefreshTutorials()
{
	const FName Previous = Listed.IsValidIndex(SelectedTutorial) ? Listed[SelectedTutorial] : NAME_None;
	Listed = UVTGTutorialSubsystem::GetManualTutorials(this);
	TutorialButtons.Reset();
	if (TutorialList)
	{
		TutorialList->ClearChildren();
		for (int32 Index = 0; Index < Listed.Num(); ++Index)
		{
			const auto* Row = UVTGTutorialSubsystem::FindRow(Listed[Index]);
			FVTGInfoPageRow Page;
			UVTGInfoInGamePage::FindPageRow(Row && !Row->CardPage.IsNone() ? Row->CardPage : Listed[Index], Page);

			auto* Button = WidgetTree->ConstructWidget<UVTGTerminalInfoButton>();
			Button->Setup(this, Index);
			// A card whose page has no title still has to be selectable.
			auto* Label = MakeText(Page.Title.IsEmpty() ? FText::FromName(Listed[Index]) : Page.Title, TEXT("Medium"), VTGTerminalInfo::ListSize);
			Button->SetContent(Label);
			if (auto* LabelSlot = Cast<UButtonSlot>(Label->Slot))
			{
				LabelSlot->SetPadding(FMargin(14, 10));
				LabelSlot->SetHorizontalAlignment(HAlign_Fill);
				LabelSlot->SetVerticalAlignment(VAlign_Center);
			}
			if (auto* ButtonSlot = Cast<UScrollBoxSlot>(TutorialList->AddChild(Button)))
			{
				ButtonSlot->SetHorizontalAlignment(HAlign_Fill);
				ButtonSlot->SetPadding(FMargin(0, 0, 0, 6));
			}
			TutorialButtons.Add(Button);
		}
	}
	const bool bAny = Listed.Num() > 0;
	if (TutorialColumns)
	{
		TutorialColumns->SetVisibility(bAny ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (TutorialEmpty)
	{
		TutorialEmpty->SetVisibility(bAny ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
	const int32 Kept = Listed.IndexOfByKey(Previous);
	SelectedTutorial = bAny ? FMath::Max(Kept, 0) : INDEX_NONE;
	BuildDetail();
}

void UVTGTerminalInfoPage::SelectTutorial(int32 Index)
{
	if (!Listed.IsValidIndex(Index))
	{
		return;
	}
	bInList = true;
	if (Index != SelectedTutorial)
	{
		SelectedTutorial = Index;
		BuildDetail();
		if (TutorialList && TutorialButtons.IsValidIndex(Index))
		{
			TutorialList->ScrollWidgetIntoView(TutorialButtons[Index]);
		}
	}
	RefreshHighlight();
}

void UVTGTerminalInfoPage::BuildDetail()
{
	if (!TutorialDetail)
	{
		return;
	}
	TutorialDetail->ClearChildren();
	TutorialDetail->SetScrollOffset(0.f);
	const auto* Row = Listed.IsValidIndex(SelectedTutorial) ? UVTGTutorialSubsystem::FindRow(Listed[SelectedTutorial]) : nullptr;
	if (!Row)
	{
		return;
	}
	TArray<FName> Pages;
	Pages.Add(Row->CardPage.IsNone() ? Listed[SelectedTutorial] : Row->CardPage);
	Pages.Append(Row->MorePages);

	auto Add = [this](UWidget* Widget, const FMargin& Pad, EHorizontalAlignment Align = HAlign_Fill)
	{
		if (auto* ScrollSlot = Cast<UScrollBoxSlot>(TutorialDetail->AddChild(Widget)))
		{
			ScrollSlot->SetHorizontalAlignment(Align);
			ScrollSlot->SetPadding(Pad);
		}
	};
	// Every page of the card in one scroll: here there is no reason to page through it.
	bool bFirst = true;
	for (const FName& PageId : Pages)
	{
		FVTGInfoPageRow Page;
		if (!UVTGInfoInGamePage::FindPageRow(PageId, Page))
		{
			continue;
		}
		Add(MakeText(Page.Title, TEXT("SemiBold"), VTGTerminalInfo::TitleSize), FMargin(0, bFirst ? 0 : 26, 0, 8));
		bFirst = false;
		if (!Page.Body.IsEmpty())
		{
			Add(MakeText(Page.Body, TEXT("Regular"), VTGTerminalInfo::BodySize), FMargin(0, 0, 0, 12));
		}
		if (auto* Texture = UVTGInfoInGamePage::LoadPicture(Page.Picture); Texture && Texture->GetSizeX() > 0)
		{
			auto* Picture = WidgetTree->ConstructWidget<UImage>();
			Picture->SetBrushFromTexture(Texture);
			const float Width = FMath::Min(Page.PictureWidth, VTGTerminalInfo::MaxPictureWidth);
			Picture->SetDesiredSizeOverride(FVector2D(Width, Width * Texture->GetSizeY() / Texture->GetSizeX()));
			Add(Picture, FMargin(0, 4, 0, 12), HAlign_Left);
		}
		TArray<FVTGInfoPageLineRow> Lines;
		UVTGInfoInGamePage::CollectPageLines(PageId, Lines);
		for (const FVTGInfoPageLineRow& Line : Lines)
		{
			AddKeyLine(Line);
		}
	}
}

void UVTGTerminalInfoPage::AddKeyLine(const FVTGInfoPageLineRow& Line)
{
	auto* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	auto* KeyBox = WidgetTree->ConstructWidget<USizeBox>();
	KeyBox->SetMinDesiredWidth(VTGTerminalInfo::KeyHeight);
	KeyBox->SetHeightOverride(VTGTerminalInfo::KeyHeight);
	auto* Stack = WidgetTree->ConstructWidget<UHorizontalBox>();
	auto* Icon = WidgetTree->ConstructWidget<UImage>();
	auto* KeyText = MakeText(FText::GetEmpty(), TEXT("Medium"), VTGTerminalInfo::BodySize);
	KeyText->SetAutoWrapText(false);
	UVTGInfoInGamePage::ApplyKeyPromptFor(GetOwningLocalPlayer(), Icon, KeyText, Line.Action.LoadSynchronous(), Line.KeyOverride);
	FSlateBrush Glyph = Icon->GetBrush();
	if (Glyph.ImageSize.Y > 0.f)
	{
		Glyph.ImageSize *= VTGTerminalInfo::KeyHeight / Glyph.ImageSize.Y;
		Icon->SetBrush(Glyph);
	}
	for (UWidget* Prompt : {static_cast<UWidget*>(Icon), static_cast<UWidget*>(KeyText)})
	{
		if (auto* PromptSlot = Stack->AddChildToHorizontalBox(Prompt))
		{
			PromptSlot->SetVerticalAlignment(VAlign_Center);
		}
	}
	KeyBox->AddChild(Stack);
	if (auto* KeySlot = Row->AddChildToHorizontalBox(KeyBox))
	{
		KeySlot->SetVerticalAlignment(VAlign_Center);
	}
	if (auto* LabelSlot = Row->AddChildToHorizontalBox(MakeText(Line.Label, TEXT("Regular"), VTGTerminalInfo::BodySize)))
	{
		LabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		LabelSlot->SetVerticalAlignment(VAlign_Center);
		LabelSlot->SetPadding(FMargin(12, 0, 0, 0));
	}
	if (auto* RowSlot = Cast<UScrollBoxSlot>(TutorialDetail->AddChild(Row)))
	{
		RowSlot->SetHorizontalAlignment(HAlign_Fill);
		RowSlot->SetPadding(FMargin(0, 2, 0, 4));
	}
}

void UVTGTerminalInfoPage::Paint(UButton* Button, bool bSelected, bool bColumnActive) const
{
	if (!Button || !bHasBaseStyle)
	{
		return;
	}
	FButtonStyle Style = BaseStyle;
	if (bSelected)
	{
		const FSlateColor Tint(bColumnActive ? SelectedColor : SelectedInactiveColor);
		Style.Normal.TintColor = Tint;
		Style.Hovered.TintColor = Tint;
		Style.Pressed.TintColor = Tint;
	}
	Button->SetStyle(Style);
	if (auto* Label = Cast<UTextBlock>(Button->GetContent()))
	{
		Label->SetColorAndOpacity(FSlateColor(bSelected ? SelectedTextColor : VTGTerminalInfo::Ink));
	}
}

void UVTGTerminalInfoPage::RefreshHighlight()
{
	Paint(MenuQuest, Section == EVTGTerminalInfoSection::Quest, !bInList);
	Paint(MenuCharacter, Section == EVTGTerminalInfoSection::Character, !bInList);
	Paint(MenuTutorial, Section == EVTGTerminalInfoSection::Tutorial, !bInList);
	for (int32 Index = 0; Index < TutorialButtons.Num(); ++Index)
	{
		Paint(TutorialButtons[Index], Index == SelectedTutorial, bInList);
	}
}
