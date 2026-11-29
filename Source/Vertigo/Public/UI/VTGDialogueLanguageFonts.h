#pragma once
#include "CoreMinimal.h"
#include "Styling/SlateTypes.h"
#include "UObject/StrongObjectPtr.h"

class UWidget;
class UDataTable;

/** Language typography belongs to widget instances; never edits shared rich-text assets. */
class VERTIGO_API FVTGDialogueLanguageFonts
{
public:
    void Update(UWidget* Widget, bool English);
    void Restore();
private:
    struct FOriginal
    {
        FSlateFontInfo Font;
        FTextBlockStyle Style;
        TStrongObjectPtr<UDataTable> Table;
        TStrongObjectPtr<UDataTable> EnglishTable;
        bool Override=false;
        bool English=false;
    };
    TMap<TWeakObjectPtr<UWidget>, FOriginal> Originals;
};
