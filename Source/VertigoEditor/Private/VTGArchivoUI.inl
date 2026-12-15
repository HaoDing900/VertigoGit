#include "Engine/Font.h"
#include "Engine/FontFace.h"
#include "Engine/DataTable.h"
#include "Components/RichTextBlock.h"
#include "Components/OverlaySlot.h"
#include "Components/CanvasPanelSlot.h"
#include "CommonTextBlock.h"

/**
 * -run=VTGAlleyRepair -ArchivoUI [-List | -VerifyOnly | -FontFolder=<ttf folder>]
 * The terminal, the info / tutorial cards and the action HUD draw Latin in Archivo; Noto Sans SC stays underneath
 * for Chinese. The same weight and size replaces each Noto font. Everything else in the game keeps Noto.
 * Any other rich-text table or CommonUI style is only listed, never edited: dialogue uses some of them.
 * -FontFolder imports the faces the first time; after that the assets in /Game/Fonts/Archivo are the source.
 */
namespace ArchivoUI
{
const TCHAR* Roots[] = {
	TEXT("/Game/Inventory/InventoryXBased/UMG/TabSwitcher/WB_TabSwitcher"),
	TEXT("/Game/Widget/InfoPage/WBP_InfoInGame"),
	TEXT("/Game/Blueprints/Widget/WBP_Action"),
	// Spawned by the quest journal from its graph, so the tree does not lead here.
	TEXT("/Game/Narrative/NarrativeUI/Widgets/BP_QuestJournalQuest"),
	TEXT("/Game/Narrative/NarrativeUI/Widgets/BP_QuestBranch"),
	TEXT("/Game/Narrative/NarrativeUI/Widgets/BP_QuestTask")};
/** Used by the quest journal and nothing else that ships. */
const TCHAR* JournalTables[] = {TEXT("/Game/Narrative/NarrativeUI/Assets/DT_RichText_QuestJournal"), TEXT("/Game/Narrative/NarrativeUI/Assets/DT_RichText_QuestTask")};
const TCHAR* JournalStyle = TEXT("/Game/Inventory/InventoryXBased/UMG/Styles/ST_Terminal_TextStyle_NarrativeMenuHeader_C");
const TCHAR* Weights[] = {TEXT("Thin"), TEXT("Light"), TEXT("Regular"), TEXT("Medium"), TEXT("SemiBold"), TEXT("Bold"), TEXT("ExtraBold")};

template <class T>
T* Make(const FString& Path)
{
	if (auto* Found = LoadObject<T>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		return Found;
	}
	auto* Asset = NewObject<T>(CreatePackage(*Path), *FPackageName::GetShortName(Path), RF_Public | RF_Standalone);
	FAssetRegistryModule::AssetCreated(Asset);
	return Asset;
}

void Save(UObject* Asset)
{
	const FString File = FPackageName::LongPackageNameToFilename(Asset->GetOutermost()->GetName(), TEXT(".uasset"));
	Asset->MarkPackageDirty();
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;
	check(UPackage::SavePackage(Asset->GetOutermost(), Asset, *File, Args));
}

void Import(const FString& Folder)
{
	for (const TCHAR* Weight : Weights)
	{
		const FString File = Folder / FString::Printf(TEXT("Archivo-%s.ttf"), Weight);
		TArray<uint8> Data;
		checkf(FFileHelper::LoadFileToArray(Data, *File), TEXT("cannot read %s"), *File);
		const FString Path = FString(TEXT("/Game/Fonts/Archivo/Archivo-")) + Weight;
		auto* Face = Make<UFontFace>(Path);
		Face->InitializeFromBulkData(File, EFontHinting::Default, Data.GetData(), Data.Num());
		// Keep the .ttf's name only: the folder on this machine is nobody else's business.
		Face->SourceFilename = FPaths::GetCleanFilename(File);
		Face->LoadingPolicy = EFontLoadingPolicy::Inline;
		// Archivo's own line is a quarter shorter than Noto's, which squeezed buttons and body text. Units are
		// 64/1000 em: 1.02 up and .32 down, a 1.34 line with capitals in the middle of it.
		Face->bIsAscendOverridden = true;
		Face->AscendOverriddenValue = 16;
		Face->bIsDescendOverridden = true;
		Face->DescendOverriddenValue = -5;
		Save(Face);

		auto* Noto = LoadObject<UFont>(nullptr, *(FString(TEXT("/Game/Fonts/Noto_Sans_SC/static/NotoSansSC-")) + Weight + TEXT("_Font")));
		check(Noto);
		auto* Font = Make<UFont>(Path + TEXT("_Font"));
		Font->FontCacheType = EFontCacheType::Runtime;
		Font->LegacyFontSize = Noto->LegacyFontSize;
		Font->CompositeFont = FCompositeFont();
		FTypefaceEntry Entry;
		Entry.Name = TEXT("Default");
		Entry.Font = FFontData(Face);
		Font->CompositeFont.DefaultTypeface.Fonts = {Entry};
		Font->CompositeFont.FallbackTypeface.Typeface = Noto->CompositeFont.DefaultTypeface;
		Save(Font);
	}
}

/** Archivo in the weight a Noto font has; null for any other font. */
UFont* Counterpart(const FSlateFontInfo& Font)
{
	FString Name = GetNameSafe(Font.FontObject);
	if (!Name.RemoveFromStart(TEXT("NotoSansSC-")))
	{
		return nullptr;
	}
	return LoadObject<UFont>(nullptr, *(TEXT("/Game/Fonts/Archivo/Archivo-") + Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
}

int32 Swap(FProperty* Property, void* Address, const FString& Owner, bool bWrite)
{
	int32 Count = 0;
	if (auto* Struct = CastField<FStructProperty>(Property))
	{
		if (Struct->Struct == FSlateFontInfo::StaticStruct())
		{
			auto* Font = static_cast<FSlateFontInfo*>(Address);
			if (GetNameSafe(Font->FontObject).StartsWith(TEXT("NotoSansSC")))
			{
				UE_LOG(LogTemp, Display, TEXT("ARCHIVO_UI %s.%s %s %g"), *Owner, *Property->GetName(), *GetNameSafe(Font->FontObject), Font->Size);
				if (bWrite)
				{
					auto* Replacement = Counterpart(*Font);
					checkf(Replacement, TEXT("no Archivo for %s"), *GetNameSafe(Font->FontObject));
					Font->FontObject = Replacement;
				}
				return 1;
			}
			return 0;
		}
		for (TFieldIterator<FProperty> Field(Struct->Struct); Field; ++Field)
		{
			Count += Swap(*Field, Field->ContainerPtrToValuePtr<void>(Address), Owner, bWrite);
		}
	}
	else if (auto* Array = CastField<FArrayProperty>(Property))
	{
		FScriptArrayHelper Items(Array, Address);
		for (int32 I = 0; I < Items.Num(); ++I)
		{
			Count += Swap(Array->Inner, Items.GetRawPtr(I), Owner, bWrite);
		}
	}
	return Count;
}

int32 SwapOn(UObject* Object, const FString& Owner, bool bWrite)
{
	int32 Count = 0;
	for (TFieldIterator<FProperty> Property(Object->GetClass()); Property; ++Property)
	{
		if (!Property->HasAnyPropertyFlags(CPF_Transient))
		{
			Count += Swap(*Property, Property->ContainerPtrToValuePtr<void>(Object), Owner + TEXT(".") + Object->GetName(), bWrite);
		}
	}
	return Count;
}

/** The title rests on the divider, however many lines it takes; it used to hang from the top of its box. */
void SeatTitle(UWidgetBlueprint* Page, bool bWrite)
{
	auto* Title = CastChecked<UTextBlock>(Page->WidgetTree->FindWidget(TEXT("TutorialName")));
	auto* Divider = CastChecked<UCanvasPanelSlot>(Page->WidgetTree->FindWidget(TEXT("InfoDivider"))->Slot);
	if (bWrite && !Page->WidgetTree->FindWidget(TEXT("InfoTitleBox")))
	{
		auto* Old = CastChecked<UCanvasPanelSlot>(Title->Slot);
		const FAnchorData Layout = Old->GetLayout();
		const int32 ZOrder = Old->GetZOrder();
		auto* Panel = CastChecked<UCanvasPanel>(Title->GetParent());
		auto* Box = Page->WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("InfoTitleBox"));
		Box->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		Title->RemoveFromParent();
		auto* BoxSlot = Panel->AddChildToCanvas(Box);
		BoxSlot->SetLayout(Layout);
		BoxSlot->SetZOrder(ZOrder);
		BoxSlot->SetSize(FVector2D(Layout.Offsets.Right, Divider->GetPosition().Y - Layout.Offsets.Top));
		auto* TitleSlot = Box->AddChildToOverlay(Title);
		TitleSlot->SetHorizontalAlignment(HAlign_Fill);
		TitleSlot->SetVerticalAlignment(VAlign_Bottom);
		// Part of the space a line keeps below its letters, so the letters themselves come down to the rule.
		TitleSlot->SetPadding(FMargin(0, 0, 0, -4));
	}
	auto* Box = Page->WidgetTree->FindWidget(TEXT("InfoTitleBox"));
	check(Box && Title->GetParent() == Box);
	auto* BoxSlot = CastChecked<UCanvasPanelSlot>(Box->Slot);
	check(FMath::IsNearlyEqual(BoxSlot->GetPosition().Y + BoxSlot->GetSize().Y, Divider->GetPosition().Y));
}

int32 Run(const FString& Params)
{
	const bool bList = FParse::Param(*Params, TEXT("List"));
	const bool bVerify = FParse::Param(*Params, TEXT("VerifyOnly"));
	const bool bWrite = !bList && !bVerify;
	FString Folder;
	if (bWrite && FParse::Value(*Params, TEXT("FontFolder="), Folder))
	{
		Import(Folder);
	}
	TArray<UWidgetBlueprint*> Queue;
	auto Add = [&](UObject* Object)
	{
		auto* BP = Cast<UWidgetBlueprint>(Object);
		if (BP && BP->GetOutermost()->GetName().StartsWith(TEXT("/Game/")))
		{
			Queue.AddUnique(BP);
		}
	};
	for (const TCHAR* Root : Roots)
	{
		auto* BP = LoadObject<UWidgetBlueprint>(nullptr, Root);
		check(BP);
		Add(BP);
	}
	auto& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	int32 Total = 0;
	for (int32 I = 0; I < Queue.Num(); ++I)
	{
		auto* BP = Queue[I];
		int32 Here = SwapOn(BP->GeneratedClass->GetDefaultObject(), BP->GetName(), bWrite);
		BP->WidgetTree->ForEachWidget([&](UWidget* Widget)
		{
			Here += SwapOn(Widget, BP->GetName(), bWrite);
			if (Cast<UUserWidget>(Widget))
			{
				Add(Widget->GetClass()->ClassGeneratedBy);
			}
			if (auto* Rich = Cast<URichTextBlock>(Widget))
			{
				UE_LOG(LogTemp, Display, TEXT("ARCHIVO_UI shared table %s on %s.%s"), *GetPathNameSafe(Rich->GetTextStyleSet()), *BP->GetName(), *Widget->GetName());
			}
			if (Widget->IsA<UCommonTextBlock>())
			{
				auto* Style = FindFProperty<FClassProperty>(Widget->GetClass(), TEXT("Style"));
				UE_LOG(LogTemp, Display, TEXT("ARCHIVO_UI shared style %s on %s.%s"), Style ? *GetPathNameSafe(Style->GetObjectPropertyValue_InContainer(Widget)) : TEXT("?"), *BP->GetName(), *Widget->GetName());
			}
		});
		// Row widgets are spawned from class properties, not placed in the tree.
		auto* CDO = BP->GeneratedClass->GetDefaultObject();
		for (TFieldIterator<FClassProperty> Property(BP->GeneratedClass); Property; ++Property)
		{
			if (auto* Class = Cast<UClass>(Property->GetObjectPropertyValue_InContainer(CDO)); Class && Class->IsChildOf(UUserWidget::StaticClass()))
			{
				Add(Class->ClassGeneratedBy);
			}
		}
		if (BP->GetName() == TEXT("WBP_InfoInGame") && !bList)
		{
			const bool bSeated = BP->WidgetTree->FindWidget(TEXT("InfoTitleBox")) != nullptr;
			SeatTitle(BP, bWrite);
			Here += bWrite && !bSeated;
		}
		if (bList)
		{
			TArray<FName> Users;
			Registry.GetReferencers(BP->GetOutermost()->GetFName(), Users);
			UE_LOG(LogTemp, Display, TEXT("ARCHIVO_UI widget %s: %d fonts, used by %s"), *BP->GetOutermost()->GetName(), Here,
				*FString::JoinBy(Users, TEXT(", "), [](FName N) { return N.ToString(); }));
		}
		if (bWrite && Here)
		{
			check(AlleyFix::Save(BP));
		}
		Total += Here;
	}
	int32 Styles = 0;
	for (const TCHAR* Path : JournalTables)
	{
		Styles = 0;
		auto* Table = LoadObject<UDataTable>(nullptr, Path);
		check(Table);
		for (const auto& Row : Table->GetRowMap())
		{
			for (TFieldIterator<FProperty> Property(Table->GetRowStruct()); Property; ++Property)
			{
				Styles += Swap(*Property, Property->ContainerPtrToValuePtr<void>(Row.Value), Row.Key.ToString(), bWrite);
			}
		}
		if (bWrite && Styles)
		{
			Save(Table);
		}
		Total += Styles;
	}
	auto* Header = LoadObject<UBlueprint>(nullptr, JournalStyle);
	check(Header);
	Styles = SwapOn(Header->GeneratedClass->GetDefaultObject(), Header->GetName(), bWrite);
	if (bWrite && Styles)
	{
		check(AlleyFix::Save(Header));
	}
	Total += Styles;
	if (bVerify)
	{
		checkf(Total == 0, TEXT("%d fonts are still Noto"), Total);
		for (const TCHAR* Weight : Weights)
		{
			auto* Font = LoadObject<UFont>(nullptr, *FString::Printf(TEXT("/Game/Fonts/Archivo/Archivo-%s_Font"), Weight));
			check(Font && Font->CompositeFont.DefaultTypeface.Fonts.Num() == 1 && Font->CompositeFont.FallbackTypeface.Typeface.Fonts.Num() >= 1);
			auto* Face = Cast<UFontFace>(Font->CompositeFont.DefaultTypeface.Fonts[0].Font.GetFontFaceAsset());
			check(Face && Face->FontFaceData->HasData());
		}
	}
	UE_LOG(LogTemp, Display, TEXT("ARCHIVO_UI_PASS: %d widgets, %d fonts %s"), Queue.Num(), Total, bWrite ? TEXT("changed") : TEXT("found"));
	return 0;
}
}
