#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/ComboBoxString.h"
#include "VTGMenuSubPage.generated.h"
class UWidgetTree;
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FVTGMenuPageAction);
/** Designer-authored modal document/confirmation/language page. Does not own pause or travel. */
UCLASS()
class VERTIGO_API UVTGMenuSubPage : public UUserWidget
{
 GENERATED_BODY()
public:
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Page") bool bLanguageSelection=false;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Page") bool bShowCancel=true;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Page") bool bUserAgreement=false;
 // Serialized only for upgrading existing pages. All displayed wording now lives in Designer.
 UPROPERTY() FText TitleEnglish;
 UPROPERTY() FText TitleChinese;
 UPROPERTY() FText BodyEnglish;
 UPROPERTY() FText BodyChinese;
 UPROPERTY() FText AcceptEnglish;
 UPROPERTY() FText AcceptChinese;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Page|Language Names") TMap<FString,FText> LanguageNames;
 UPROPERTY(BlueprintAssignable, Category="Page") FVTGMenuPageAction OnAccepted;
 UPROPERTY(BlueprintAssignable, Category="Page") FVTGMenuPageAction OnCancelled;
 void FocusPage();
 static void BuildDefaultLayout(UWidgetTree* Tree);
 static void RemoveBackdrop(UWidgetTree* Tree);
protected:
 virtual void NativePreConstruct() override;
 virtual void NativeConstruct() override;
 virtual void NativeDestruct() override;
 virtual FReply NativeOnKeyDown(const FGeometry&,const FKeyEvent&) override;
private:
 UFUNCTION() UWidget* GenerateLanguageOption(FString Option);
 UFUNCTION() void Accept();
 UFUNCTION() void Cancel();
 UFUNCTION() void SelectLanguage(FString Item,ESelectInfo::Type Type);
 UFUNCTION() void Refresh(const FString& Language);
};
