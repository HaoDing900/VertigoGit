#include "UI/VTGDialogueLanguageFonts.h"
#include "Components/TextBlock.h"
#include "Components/RichTextBlock.h"
#include "Engine/DataTable.h"
#include "UObject/UnrealType.h"

void FVTGDialogueLanguageFonts::Update(UWidget* Widget, bool English)
{
    auto* Rich=Cast<URichTextBlock>(Widget);
    auto* Plain=Cast<UTextBlock>(Widget);
    if(!Rich && !Plain)return;
    FOriginal* State=Originals.Find(Widget);
    if(!State)
    {
        for(auto It=Originals.CreateIterator();It;++It)if(!It.Key().IsValid())It.RemoveCurrent();
        auto& New=Originals.Add(Widget);
        if(Rich)
        {
            Rich->TakeWidget();
            New.Style=Rich->GetCurrentDefaultTextStyle();
            New.Table.Reset(Rich->GetTextStyleSet());
            New.Override=FindFProperty<FBoolProperty>(Rich->GetClass(),TEXT("bOverrideDefaultStyle"))->GetPropertyValue_InContainer(Rich);
        }
        else New.Font=Plain->GetFont();
        State=&New;
    }
    if(State->English==English)return; // Do not overwrite side-dialogue fitting each frame.
    State->English=English;
    if(Plain)
    {
        auto Font=State->Font;
        if(English)Font.Size=FMath::Max(1.f,Font.Size-2.f);
        Plain->SetFont(Font);
    }
    else if(English)
    {
        if(State->Table.IsValid() && State->Table->GetRowStruct()==FRichTextStyleRow::StaticStruct())
        {
            if(!State->EnglishTable.IsValid())
            {
                State->EnglishTable.Reset(DuplicateObject<UDataTable>(State->Table.Get(),GetTransientPackage()));
                for(const auto& Row:State->EnglishTable->GetRowMap())
                {
                    auto& Size=reinterpret_cast<FRichTextStyleRow*>(Row.Value)->TextStyle.Font.Size;
                    Size=FMath::Max(1.f,Size-2.f);
                }
            }
            Rich->SetTextStyleSet(State->EnglishTable.Get());
        }
        auto Style=State->Style;Style.Font.Size=FMath::Max(1.f,Style.Font.Size-2.f);
        Rich->SetDefaultTextStyle(Style);
    }
    else
    {
        Rich->SetTextStyleSet(State->Table.Get());
        if(State->Override)Rich->SetDefaultTextStyle(State->Style);else Rich->ClearAllDefaultStyleOverrides();
    }
    if(Rich)Rich->RefreshTextLayout();
}

void FVTGDialogueLanguageFonts::Restore()
{
    for(auto& Pair:Originals)if(Pair.Key.IsValid())Update(Pair.Key.Get(),false);
    Originals.Empty();
}
