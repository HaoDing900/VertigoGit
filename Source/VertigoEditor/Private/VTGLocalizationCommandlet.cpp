#include "VTGLocalizationCommandlet.h"
#include "VTGManualLocalization.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Misc/Parse.h"
#include "Engine/Blueprint.h"
#include "Dialogue.h"
#include "DialogueBlueprintGeneratedClass.h"
#include "DialogueSM.h"
#include "NarrativeEvent.h"
#include "UObject/UObjectHash.h"
#include "Internationalization/TextLocalizationManager.h"
#include "Internationalization/TextLocalizationResource.h"
#include "Internationalization/TextNamespaceUtil.h"
#include "Internationalization/TextKey.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "UObject/SavePackage.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Dom/JsonObject.h"
#include "Internationalization/TextNamespaceUtil.h"
/**
 * -AuditDialogue [-Culture=en-US] [-Root=/Game] [-Verbose]: read-only. For every dialogue text (line, alternative
 * lines, player option, hint) it compares the four places that must agree for a translation to reach the game:
 * the editable DialogueTemplate (what you edit), the compiled copy in the generated class (what the game plays),
 * the translation table entry, and the compiled .locres. Prints one count per way the chain can break.
 */
namespace VTGDialogueLocAudit
{
struct FCatalogEntry { FString Source; bool bApproved = false; FString Lock; FString Text; FString Reviewed; };

FString Show(const FString& S) { return S.Replace(TEXT("\r"), TEXT("\\r")).Replace(TEXT("\n"), TEXT("\\n")).Left(70); }

int32 Run(const FString& Params)
{
    FString Culture = TEXT("en-US"), Root = TEXT("/Game");
    FParse::Value(*Params, TEXT("Culture="), Culture);
    FParse::Value(*Params, TEXT("Root="), Root);
    const bool bVerbose = FParse::Param(*Params, TEXT("Verbose"));

    TMap<FString, FCatalogEntry> Catalog;
    {
        FString Json;
        TSharedPtr<FJsonObject> Top;
        if (!FFileHelper::LoadFileToString(Json, *(FPaths::ProjectDir() / TEXT("Localization/ManualTranslations.json"))) ||
            !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Top) || !Top.IsValid())
        { UE_LOG(LogTemp, Error, TEXT("LOCAUDIT cannot read ManualTranslations.json")); return 1; }
        for (const auto& Value : Top->GetArrayField(TEXT("entries")))
        {
            const auto& O = Value->AsObject();
            FCatalogEntry E;
            E.Source = O->GetStringField(TEXT("source"));
            E.bApproved = O->GetBoolField(TEXT("approvedDisplayText"));
            E.Lock = O->GetStringField(TEXT("lockReason"));
            const TSharedPtr<FJsonObject>* T = nullptr;
            const TSharedPtr<FJsonObject>* Translations = nullptr;
            if (O->TryGetObjectField(TEXT("translations"), Translations) && (*Translations)->TryGetObjectField(Culture, T))
            {
                E.Text = (*T)->GetStringField(TEXT("text"));
                E.Reviewed = (*T)->GetStringField(TEXT("reviewedSource"));
            }
            Catalog.Add(O->GetStringField(TEXT("namespace")) + TEXT("\x1f") + O->GetStringField(TEXT("key")), E);
        }
    }
    FTextLocalizationResource Locres;
    if (!Locres.LoadFromFile(FPaths::ProjectContentDir() / TEXT("Localization/Vertigo") / Culture / TEXT("Vertigo.locres"), 0))
    { UE_LOG(LogTemp, Error, TEXT("LOCAUDIT cannot read %s locres"), *Culture); return 1; }

    TMap<FString, int32> Counts;
    TMap<FString, TArray<FString>> Examples;
    auto Note = [&](const FString& Kind, const FString& Line)
    {
        ++Counts.FindOrAdd(Kind);
        auto& List = Examples.FindOrAdd(Kind);
        if (bVerbose || List.Num() < 4)
            List.Add(Line);
    };

    auto& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
    Registry.SearchAllAssets(true);
    TArray<FAssetData> Assets;
    Registry.GetAssetsByPath(FName(Root), Assets, true);
    int32 Dialogues = 0;
    for (const FAssetData& Asset : Assets)
    {
        if (Asset.AssetClassPath.GetAssetName() != TEXT("DialogueBlueprint"))
            continue;
        auto* BP = Cast<UBlueprint>(Asset.GetAsset());
        auto* Class = BP ? Cast<UDialogueBlueprintGeneratedClass>(BP->GeneratedClass) : nullptr;
        const auto* EditableField = BP ? FindFProperty<FObjectProperty>(BP->GetClass(), TEXT("DialogueTemplate")) : nullptr;
        UDialogue* Editable = EditableField ? Cast<UDialogue>(EditableField->GetObjectPropertyValue_InContainer(BP)) : nullptr;
        UDialogue* Played = Class ? Class->GetDialogueTemplate() : nullptr;
        if (!Editable || !Played)
        {
            Note(TEXT("dialogue has no editable or compiled template"), Asset.PackageName.ToString());
            continue;
        }
        ++Dialogues;
        TMap<FName, UDialogueNode*> PlayedNodes;
        for (UDialogueNode* Node : Played->GetNodes())
            if (Node)
                PlayedNodes.Add(Node->GetFName(), Node);

        auto Check = [&](const FText& E, const FText* P, const FString& Where)
        {
            const FString* Src = FTextInspector::GetSourceString(E);
            if (!Src || Src->IsEmpty())
                return;
            Note(TEXT("0 texts checked"), Where);
            const auto NS = FTextInspector::GetNamespace(E), Key = FTextInspector::GetKey(E);
            if (E.IsCultureInvariant() || !Key.IsSet() || Key->IsEmpty())
                return Note(TEXT("1 no text key (culture invariant) - can never be translated"), Where);
            const FString Namespace = TextNamespaceUtil::StripPackageNamespace(NS.Get(FString()));
            if (!P)
                Note(TEXT("2 node missing from the compiled copy - Blueprint not compiled"), Where);
            else
            {
                const FString* PSrc = FTextInspector::GetSourceString(*P);
                if (FTextInspector::GetKey(*P).Get(FString()) != *Key ||
                    TextNamespaceUtil::StripPackageNamespace(FTextInspector::GetNamespace(*P).Get(FString())) != Namespace)
                    Note(TEXT("3 compiled copy has a different key - game looks up another entry"), Where);
                else if (!PSrc || *PSrc != *Src)
                    Note(TEXT("4 compiled copy has older text - Blueprint not compiled/saved"),
                         Where + TEXT(" edit=[") + Show(*Src) + TEXT("] game=[") + Show(PSrc ? *PSrc : FString()) + TEXT("]"));
            }
            const FCatalogEntry* C = Catalog.Find(Namespace + TEXT("\x1f") + *Key);
            if (!C)
                return Note(TEXT("5 not in the translation table - never gathered"), Where);
            if (C->Text.IsEmpty())
                return Note(TEXT("6 no translation written yet (shows Origin)"), Where);
            if (!C->bApproved)
                return Note(TEXT("7 translated but not approved - compile skips it"), Where);
            if (!C->Lock.IsEmpty())
                return Note(TEXT("8 translated but locked - compile skips it"), Where);
            if (C->Source != *Src)
                Note(TEXT("9 table source differs from the asset - table not regathered since the edit"),
                     Where + TEXT(" asset=[") + Show(*Src) + TEXT("] table=[") + Show(C->Source) + TEXT("]"));
            if (C->Reviewed != C->Source)
            {
                const bool bOnlyLineEnds = C->Reviewed.Replace(TEXT("\r"), TEXT("")) == C->Source.Replace(TEXT("\r"), TEXT(""));
                const bool bOnlySpaces = C->Reviewed.TrimStartAndEnd() == C->Source.TrimStartAndEnd();
                Note(bOnlyLineEnds ? TEXT("A stale: Origin differs only in line endings (\\r\\n vs \\n) - shows Origin")
                     : bOnlySpaces ? TEXT("B stale: Origin differs only in leading/trailing spaces - shows Origin")
                                   : TEXT("C stale: Origin changed after the translation was reviewed - shows Origin"),
                     Where + TEXT(" now=[") + Show(C->Source) + TEXT("] reviewed=[") + Show(C->Reviewed) + TEXT("]"));
                return;
            }
            const auto* L = Locres.Entries.Find(FTextId(FTextKey(Namespace), FTextKey(*Key)));
            const FString* GameSrc = P ? FTextInspector::GetSourceString(*P) : Src;
            if (!L)
                return Note(TEXT("D translated + reviewed but missing from .locres - resources not recompiled"), Where);
            if (!L->LocalizedString.IsValid() || *L->LocalizedString != C->Text)
                return Note(TEXT("E .locres holds an older translation - resources not recompiled"), Where);
            if (L->SourceStringHash != FTextLocalizationResource::HashString(GameSrc ? *GameSrc : *Src))
                return Note(TEXT("F .locres source hash != the text the game plays - UE ignores the translation"), Where);
            Note(TEXT("G OK - reaches the game"), Where);
        };

        for (UDialogueNode* Node : Editable->GetNodes())
        {
            if (!Node)
                continue;
            UDialogueNode* const* PNode = PlayedNodes.Find(Node->GetFName());
            const FString Where = Asset.AssetName.ToString() + TEXT(".") + Node->GetName();
            Check(Node->Line.Text, PNode ? &(*PNode)->Line.Text : nullptr, Where);
            for (int32 I = 0; I < Node->AlternativeLines.Num(); ++I)
                Check(Node->AlternativeLines[I].Text,
                      PNode && (*PNode)->AlternativeLines.IsValidIndex(I) ? &(*PNode)->AlternativeLines[I].Text : nullptr,
                      Where + FString::Printf(TEXT(".Alt%d"), I));
            if (auto* Player = Cast<UDialogueNode_Player>(Node))
            {
                auto* PPlayer = PNode ? Cast<UDialogueNode_Player>(*PNode) : nullptr;
                Check(Player->GetRawOptionText(), PPlayer ? &PPlayer->GetRawOptionText() : nullptr, Where + TEXT(".Option"));
                Check(Player->GetRawHintText(), PPlayer ? &PPlayer->GetRawHintText() : nullptr, Where + TEXT(".Hint"));
            }
        }
    }
    UE_LOG(LogTemp, Display, TEXT("LOCAUDIT %d dialogues under %s, culture %s"), Dialogues, *Root, *Culture);
    Counts.KeySort(TLess<FString>());
    for (const auto& Pair : Counts)
    {
        UE_LOG(LogTemp, Display, TEXT("LOCAUDIT %5d  %s"), Pair.Value, *Pair.Key);
        if (!Pair.Key.StartsWith(TEXT("0")) && !Pair.Key.StartsWith(TEXT("G")) && !Pair.Key.StartsWith(TEXT("6")))
            for (const FString& Line : Examples[Pair.Key])
                UE_LOG(LogTemp, Display, TEXT("LOCAUDIT          e.g. %s"), *Line);
    }
    return 0;
}
} // namespace VTGDialogueLocAudit

/**
 * -KeyRepro=<dialogue blueprint path>: nothing is written to the project. Reproduces the "one line never
 * gets its translation" fault and proves both guards against it:
 *   1. a keyless line, compiled and then saved, ends up with one key on the editable node and another on
 *      the compiled copy the game plays (the engine keys each FText instance separately on save);
 *   2. SyncDialogueBlueprint (run before Play) brings the two back together, and is a no-op afterwards;
 *   3. a line made with MakeKeyedText (what the Origin box and script paste now use) never diverges.
 */
namespace VTGDialogueKeyRepro
{
FString KeyOf(const UDialogueNode* Node) { return Node ? FTextInspector::GetKey(Node->Line.Text).Get(FString()) : FString(TEXT("<no node>")); }

int32 Run(const FString& Path)
{
    auto* BP = LoadObject<UBlueprint>(nullptr, *Path);
    auto* Class = BP ? Cast<UDialogueBlueprintGeneratedClass>(BP->GeneratedClass) : nullptr;
    const auto* Field = BP ? FindFProperty<FObjectProperty>(BP->GetClass(), TEXT("DialogueTemplate")) : nullptr;
    UDialogue* Editable = Field ? Cast<UDialogue>(Field->GetObjectPropertyValue_InContainer(BP)) : nullptr;
    UDialogueNode* Node = nullptr;
    if (Editable)
        for (UDialogueNode* Candidate : Editable->GetNodes())
            if (Candidate && Candidate->IsA<UDialogueNode_NPC>()) { Node = Candidate; break; }
    if (!Class || !Node) { UE_LOG(LogTemp, Error, TEXT("KEYREPRO cannot use %s"), *Path); return 1; }
    const FName NodeName = Node->GetFName();
    auto Played = [&]() -> UDialogueNode*
    {
        auto* Now = Cast<UDialogueBlueprintGeneratedClass>(BP->GeneratedClass);
        if (UDialogue* Template = Now ? Now->GetDialogueTemplate() : nullptr)
            for (UDialogueNode* Candidate : Template->GetNodes())
                if (Candidate && Candidate->GetFName() == NodeName) return Candidate;
        return nullptr;
    };
    auto SaveCopy = [&]()
    {
        // Saving to a scratch file runs the same serializer as a real save, so keys are assigned in memory.
        FSavePackageArgs Args; Args.TopLevelFlags = RF_Public | RF_Standalone; Args.SaveFlags = SAVE_NoError;
        const FString File = FPaths::ProjectSavedDir() / TEXT("Automation/KeyRepro") / FGuid::NewGuid().ToString() + TEXT(".uasset");
        const bool bOk = UPackage::SavePackage(BP->GetOutermost(), BP, *File, Args);
        IFileManager::Get().Delete(*File);
        return bOk;
    };
    int32 Failures = 0;
    auto Expect = [&](bool bCondition, const TCHAR* What)
    {
        UE_LOG(LogTemp, Display, TEXT("KEYREPRO %s  %s"), bCondition ? TEXT("PASS") : TEXT("FAIL"), What);
        if (!bCondition) ++Failures;
    };

    int32 Keyed = 0;
    Expect(!VTGManualLocalization::SyncDialogueBlueprint(BP, Keyed), TEXT("a freshly loaded dialogue needs no repair"));

    // 1. The old path: keyless text, compile (as Play does), then save.
    Node->Line.Text = FText::FromString(TEXT("VTG key repro: keyless line"));
    FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::SkipGarbageCollection);
    Expect(SaveCopy(), TEXT("scratch save succeeded"));
    UE_LOG(LogTemp, Display, TEXT("KEYREPRO after compile+save: editable key=%s  game copy key=%s"), *KeyOf(Node), *KeyOf(Played()));
    const bool bReproduced = !KeyOf(Node).IsEmpty() && KeyOf(Node) != KeyOf(Played());
    Expect(bReproduced, TEXT("REPRODUCED: keyless line gets different keys on the two copies"));

    // 2. The pre-Play guard.
    Expect(VTGManualLocalization::SyncDialogueBlueprint(BP, Keyed), TEXT("guard notices the mismatch and recompiles"));
    Expect(!KeyOf(Node).IsEmpty() && KeyOf(Node) == KeyOf(Played()), TEXT("after the guard both copies share one key"));
    Expect(!VTGManualLocalization::SyncDialogueBlueprint(BP, Keyed), TEXT("guard is a no-op once they agree"));

    // 2b. Guard also keys a line that is still keyless (typed, compiled, not saved yet).
    Node->Line.Text = FText::FromString(TEXT("VTG key repro: still keyless"));
    FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::SkipGarbageCollection);
    Expect(VTGManualLocalization::SyncDialogueBlueprint(BP, Keyed) && Keyed == 1, TEXT("guard keys a keyless line before it can diverge"));
    Expect(SaveCopy() && !KeyOf(Node).IsEmpty() && KeyOf(Node) == KeyOf(Played()), TEXT("and a save afterwards keeps one key"));

    // 3. The new input path.
    Node->Line.Text = VTGManualLocalization::MakeKeyedText(Node, TEXT("VTG key repro: keyed at input"));
    const FString KeyAtInput = KeyOf(Node);
    FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::SkipGarbageCollection);
    Expect(SaveCopy(), TEXT("scratch save succeeded"));
    Expect(!KeyAtInput.IsEmpty() && KeyOf(Node) == KeyAtInput && KeyOf(Played()) == KeyAtInput, TEXT("line keyed at input keeps that one key through compile+save"));
    Expect(!VTGManualLocalization::SyncDialogueBlueprint(BP, Keyed), TEXT("nothing left for the guard to do"));

    UE_LOG(LogTemp, Display, TEXT("KEYREPRO done failures=%d (asset on disk untouched)"), Failures);
    return Failures == 0 ? 0 : 1;
}
} // namespace VTGDialogueKeyRepro

UVTGLocalizationCommandlet::UVTGLocalizationCommandlet(){IsEditor=true;IsClient=false;IsServer=false;LogToConsole=true;}
int32 UVTGLocalizationCommandlet::Main(const FString& Params)
{
    FString Error,Root;
    if(FParse::Param(*Params,TEXT("AuditDialogue")))return VTGDialogueLocAudit::Run(Params);
    if(FParse::Value(*Params,TEXT("KeyRepro="),Root,false))return VTGDialogueKeyRepro::Run(Root);
    if(FParse::Value(*Params,TEXT("InspectDialogue="),Root,false))
    {
        auto* BP=LoadObject<UBlueprint>(nullptr,*Root);check(BP && BP->GeneratedClass);
        auto* Runtime=NewObject<UDialogue>(GetTransientPackage(),BP->GeneratedClass);CastChecked<UDialogueBlueprintGeneratedClass>(BP->GeneratedClass)->InitializeDialogue(Runtime);
        TArray<UObject*> Objects;GetObjectsWithPackage(BP->GetOutermost(),Objects,true);TArray<UObject*> RuntimeObjects;GetObjectsWithOuter(Runtime,RuntimeObjects,true);Objects.Append(RuntimeObjects);
        auto Dump=[&](const TCHAR* Stage){for(auto* Object:Objects)if(auto* Node=Cast<UDialogueNode>(Object)){const auto& Text=Node->Line.Text;UE_LOG(LogTemp,Display,TEXT("DIALOGUE_LOC %s path=%s ns=[%s] key=%s source=[%s] display=[%s]"),Stage,*Node->GetPathName(),*FTextInspector::GetNamespace(Text).Get(FString()),*FTextInspector::GetKey(Text).Get(FString()),FTextInspector::GetSourceString(Text)?**FTextInspector::GetSourceString(Text):TEXT(""),*Text.ToString());
            if(auto* Player=Cast<UDialogueNode_Player>(Node)){
                const auto& Option=Player->GetRawOptionText();
                UE_LOG(LogTemp,Display,TEXT("OPTION_LOC %s path=%s.OptionText ns=[%s] key=%s source=[%s] display=[%s]"),Stage,*Node->GetPathName(),*FTextInspector::GetNamespace(Option).Get(FString()),*FTextInspector::GetKey(Option).Get(FString()),FTextInspector::GetSourceString(Option)?**FTextInspector::GetSourceString(Option):TEXT(""),*Option.ToString());
                const auto& Hint=Player->GetRawHintText();
                UE_LOG(LogTemp,Display,TEXT("HINT_EFFECTIVE %s path=%s result=[%s] events=%d"),Stage,*Node->GetPathName(),*Player->GetHintText(Runtime).ToString(),Player->Events.Num());
                for(auto* Event:Player->Events)if(Event)UE_LOG(LogTemp,Display,TEXT("HINT_EVENT %s owner=%s class=%s hint=[%s]"),Stage,*Node->GetName(),*Event->GetClass()->GetPathName(),*Event->GetHintText().ToString());
                UE_LOG(LogTemp,Display,TEXT("HINT_LOC %s path=%s ns=[%s] key=%s source=[%s] display=[%s] empty=%d"),Stage,*Node->GetPathName(),*FTextInspector::GetNamespace(Hint).Get(FString()),*FTextInspector::GetKey(Hint).Get(FString()),FTextInspector::GetSourceString(Hint)?**FTextInspector::GetSourceString(Hint):TEXT(""),*Hint.ToString(),Hint.IsEmptyOrWhitespace());
            }
            for(int I=0;I<Node->AlternativeLines.Num();++I){const auto& Alt=Node->AlternativeLines[I].Text;UE_LOG(LogTemp,Display,TEXT("ALT_LOC %s path=%s.Alternative_%d ns=[%s] key=%s source=[%s] display=[%s]"),Stage,*Node->GetPathName(),I,*FTextInspector::GetNamespace(Alt).Get(FString()),*FTextInspector::GetKey(Alt).Get(FString()),FTextInspector::GetSourceString(Alt)?**FTextInspector::GetSourceString(Alt):TEXT(""),*Alt.ToString());}
        }};
        Dump(TEXT("before"));auto& Manager=FTextLocalizationManager::Get();Manager.EnableGameLocalizationPreview(TEXT("en-US"));Manager.WaitForAsyncTasks();Dump(TEXT("preview-en"));Manager.RefreshResources();Manager.WaitForAsyncTasks();Dump(TEXT("after-refresh"));
        FTextLocalizationResource Resource;check(Resource.LoadFromFile(FPaths::ProjectContentDir()/TEXT("Localization/Vertigo/en-US/Vertigo.locres"),0));Manager.UpdateFromLocalizationResource(Resource);Dump(TEXT("direct-en"));
        return 0;
    }
    if(FParse::Value(*Params,TEXT("GatherPath="),Root,false))
    {
        auto& Registry=FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
        Registry.SearchAllAssets(true);TArray<FAssetData> Assets;
        TArray<FString> Roots;Root.ParseIntoArray(Roots,TEXT(","),true);
        for(const auto& Path:Roots){TArray<FAssetData> Found;Registry.GetAssetsByPath(FName(Path),Found,true);Assets.Append(Found);}
        int32 Gathered=0;
        for(const auto& Asset:Assets)
        {
            const FString Class=Asset.AssetClassPath.GetAssetName().ToString();
            if(Class!=TEXT("Blueprint") && Class!=TEXT("WidgetBlueprint") && Class!=TEXT("DialogueBlueprint") && Class!=TEXT("QuestBlueprint") && Class!=TEXT("LevelSequence") && Class!=TEXT("DataTable") && Class!=TEXT("StringTable") && !Class.Contains(TEXT("DataAsset")) && !Class.StartsWith(TEXT("PDA_")))continue;
            if(!VTGManualLocalization::GatherAsset(Asset.GetAsset(),Error)){UE_LOG(LogTemp,Error,TEXT("%s"),*Error);return 1;}++Gathered;
        }
        UE_LOG(LogTemp,Display,TEXT("Localization: read-only gather of %d text-bearing assets under %s"),Gathered,*Root);
    }
    if(FParse::Param(*Params,TEXT("RecoverReviewedDialogue")) && !VTGManualLocalization::RecoverReviewedDialogueTranslations(Error)){UE_LOG(LogTemp,Error,TEXT("%s"),*Error);return 1;}
    if(!VTGManualLocalization::Compile(Error)){UE_LOG(LogTemp,Error,TEXT("%s"),*Error);return 1;}
    FString Import;
    if(FParse::Value(*Params,TEXT("ReviewedImport="),Import,false))
    {
        if(FPaths::IsRelative(Import))Import=FPaths::ProjectDir()/Import;
        FString Json;TArray<TSharedPtr<FJsonValue>> Rows;
        if(!FFileHelper::LoadFileToString(Json,*Import) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),Rows))
        {UE_LOG(LogTemp,Error,TEXT("Could not read reviewed translation array: %s"),*Import);return 2;}
        for(const auto& Value:Rows)
        {
            auto Row=Value->AsObject();
            if(!VTGManualLocalization::SetReviewedTranslation(Row->GetStringField(TEXT("namespace")),Row->GetStringField(TEXT("key")),Row->GetStringField(TEXT("source")),Row->GetStringField(TEXT("culture")),Row->GetStringField(TEXT("text")),Error))
            {UE_LOG(LogTemp,Error,TEXT("%s"),*Error);return 3;}
        }
        if(!VTGManualLocalization::Compile(Error)){UE_LOG(LogTemp,Error,TEXT("%s"),*Error);return 4;}
        UE_LOG(LogTemp,Display,TEXT("REVIEWED TRANSLATIONS IMPORT PASS: %d source-checked rows"),Rows.Num());
    }
    UE_LOG(LogTemp,Display,TEXT("MANUAL LOCALIZATION COMPILE PASS (no translations generated)"));return 0;
}
