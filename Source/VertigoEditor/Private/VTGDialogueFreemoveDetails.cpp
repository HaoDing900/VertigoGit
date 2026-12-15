#include "VTGDialogueFreemoveDetails.h"
#include "Dialogue.h"
#include "DetailCategoryBuilder.h"
#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "IDetailCustomization.h"
#include "PropertyEditorModule.h"
#include "PropertyHandle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"

namespace VTGDialogueFreemoveDetails
{
class FDetails : public IDetailCustomization
{
public:
	static TSharedRef<IDetailCustomization> Make() { return MakeShared<FDetails>(); }

	virtual void CustomizeDetails(IDetailLayoutBuilder& Layout) override
	{
		TSharedRef<IPropertyHandle> Property = Layout.GetProperty(TEXT("bFreeMovement"), UDialogue::StaticClass());
		if (!Property->IsValidHandle()) return;
		Layout.HideProperty(Property);
		auto IsOn = [Property] { bool bOn = false; Property->GetValue(bOn); return bOn; };

		IDetailCategoryBuilder& Category = Layout.EditCategory(TEXT("Freemove"), INVTEXT("Freemove / Still"), ECategoryPriority::Important);
		Category.AddCustomRow(INVTEXT("Free Movement Freemove Style Action Story")).WholeRowContent()
		[
			SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).Padding(FMargin(10, 8))
			.BorderBackgroundColor_Lambda([IsOn] { return IsOn() ? FLinearColor(0.02f, 0.28f, 0.34f, 1.f) : FLinearColor(0.10f, 0.10f, 0.10f, 1.f); })
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[Property->CreatePropertyValueWidget()]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 16))
						.Text_Lambda([IsOn] { return IsOn() ? INVTEXT("FREE MOVEMENT  边走边听") : INVTEXT("Free Movement  关：站定对白"); })
						.ColorAndOpacity_Lambda([IsOn] { return FSlateColor(IsOn() ? FLinearColor(0.45f, 1.f, 0.95f) : FLinearColor(0.75f, 0.75f, 0.75f)); })
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 3, 0, 0)
					[
						SNew(STextBlock).AutoWrapText(true).Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
						.Text_Lambda([IsOn] { return IsOn()
							? INVTEXT("玩家可以走动，不锁输入。开播时自动用 Action 样式，不用再连 Set Dialogue Style。")
							: INVTEXT("站定对白。开播时自动用 Story 样式；要 Cine 就在节点里手动设。"); })
					]
				]
			]
		];
	}
};

void Startup()
{
	FModuleManager::LoadModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"))
		.RegisterCustomClassLayout(TEXT("Dialogue"), FOnGetDetailCustomizationInstance::CreateStatic(&FDetails::Make));
}

void Shutdown()
{
	if (FModuleManager::Get().IsModuleLoaded(TEXT("PropertyEditor")))
		FModuleManager::GetModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor")).UnregisterCustomClassLayout(TEXT("Dialogue"));
}
}
