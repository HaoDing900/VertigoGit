// PIE-only diagnosis: do translated dialogue lines actually display translated in a running game?
// Builds every dialogue the way UNarrativeComponent::MakeDialogueInstance does (NewObject on the player pawn in the
// PIE world + InitializeDialogue) and compares each text against the translation table. Never saves anything.
#include "AssetRegistry/AssetRegistryModule.h"
#include "Dialogue.h"
#include "DialogueBlueprintGeneratedClass.h"
#include "DialogueSM.h"
#include "Dom/JsonObject.h"
#include "Engine/Blueprint.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Internationalization/TextLocalizationManager.h"
#include "Internationalization/TextNamespaceUtil.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UI/VTGLocalizationSubsystem.h"

namespace VTGLocProbe
{
struct FWant { FString Source; FString Text; bool bUsable = false; };

TMap<FString, FWant> LoadTable(const FString& Culture)
{
    TMap<FString, FWant> Table;
    FString Json;
    TSharedPtr<FJsonObject> Top;
    if (!FFileHelper::LoadFileToString(Json, *(FPaths::ProjectDir() / TEXT("Localization/ManualTranslations.json"))) ||
        !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Top) || !Top.IsValid())
        return Table;
    for (const auto& Value : Top->GetArrayField(TEXT("entries")))
    {
        const auto& O = Value->AsObject();
        FWant W;
        W.Source = O->GetStringField(TEXT("source"));
        const TSharedPtr<FJsonObject>* Translations = nullptr;
        const TSharedPtr<FJsonObject>* T = nullptr;
        if (O->TryGetObjectField(TEXT("translations"), Translations) && (*Translations)->TryGetObjectField(Culture, T))
        {
            W.Text = (*T)->GetStringField(TEXT("text"));
            W.bUsable = !W.Text.IsEmpty() && O->GetBoolField(TEXT("approvedDisplayText")) && O->GetStringField(TEXT("lockReason")).IsEmpty() &&
                        (*T)->GetStringField(TEXT("reviewedSource")) == W.Source;
        }
        Table.Add(O->GetStringField(TEXT("namespace")) + TEXT("\x1f") + O->GetStringField(TEXT("key")), W);
    }
    return Table;
}

FString Short(const FString& S) { return S.Replace(TEXT("\r"), TEXT("\\r")).Replace(TEXT("\n"), TEXT("\\n")).Left(60); }

void Run(const TArray<FString>& Args, UWorld* World)
{
    if (!World || World->WorldType != EWorldType::PIE)
    {
        UE_LOG(LogTemp, Warning, TEXT("LOCPROBE only runs in PIE"));
        return;
    }
    const FString Tag = Args.Num() ? Args[0] : TEXT("probe");
    auto* Languages = World->GetGameInstance()->GetSubsystem<UVTGLocalizationSubsystem>();
    const FString Culture = Languages->GetLanguage();
    APawn* Outer = UGameplayStatics::GetPlayerPawn(World, 0);
    if (!Outer || Culture.IsEmpty() || Culture == TEXT("origin"))
    {
        UE_LOG(LogTemp, Warning, TEXT("LOCPROBE %s needs a player pawn and a non-origin language (now '%s')"), *Tag, *Culture);
        return;
    }
    const TMap<FString, FWant> Table = LoadTable(Culture);
    auto& Manager = FTextLocalizationManager::Get();
    TMap<FString, int32> Counts;
    TMap<FString, TArray<FString>> Examples;
    auto Note = [&](const FString& Kind, const FString& Line)
    {
        ++Counts.FindOrAdd(Kind);
        auto& List = Examples.FindOrAdd(Kind);
        if (List.Num() < 5)
            List.Add(Line);
    };
    auto Check = [&](const FText& Text, const FString& Where)
    {
        const FString* Source = FTextInspector::GetSourceString(Text);
        if (!Source || Source->IsEmpty())
            return;
        const FString Key = FTextInspector::GetKey(Text).Get(FString());
        const FString Namespace = TextNamespaceUtil::StripPackageNamespace(FTextInspector::GetNamespace(Text).Get(FString()));
        const FWant* Want = Table.Find(Namespace + TEXT("\x1f") + Key);
        if (!Want)
            return Note(TEXT("1 runtime key not in the table (key changed on the way into PIE)"),
                        Where + TEXT(" ns=[") + FTextInspector::GetNamespace(Text).Get(FString()) + TEXT("] key=") + Key);
        if (!Want->bUsable)
            return Note(TEXT("0 no usable translation (expected to show Origin)"), Where);
        const FString Shown = Text.ToString();
        if (Shown == Want->Text)
            return Note(TEXT("3 OK - shows the translation"), Where);
        if (*Source != Want->Source)
            return Note(TEXT("2a wrong text: the played copy's source differs from the table"),
                        Where + TEXT(" played=[") + Short(*Source) + TEXT("] table=[") + Short(Want->Source) + TEXT("]"));
        Note(Shown == *Source ? TEXT("2b wrong text: shows Origin although the translation is valid")
                              : TEXT("2c wrong text: shows some other (older?) translation"),
             Where + TEXT(" shown=[") + Short(Shown) + TEXT("] want=[") + Short(Want->Text) + TEXT("]"));
    };

    auto& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
    TArray<FAssetData> Assets;
    Registry.GetAssetsByPath(TEXT("/Game"), Assets, true);
    int32 Dialogues = 0;
    for (const FAssetData& Asset : Assets)
    {
        if (Asset.AssetClassPath.GetAssetName() != TEXT("DialogueBlueprint"))
            continue;
        auto* BP = Cast<UBlueprint>(Asset.GetAsset());
        auto* Class = BP ? Cast<UDialogueBlueprintGeneratedClass>(BP->GeneratedClass) : nullptr;
        if (!Class)
            continue;
        ++Dialogues;
        auto* Played = NewObject<UDialogue>(Outer, Class); // MakeDialogueInstance's outer: the owning actor
        Class->InitializeDialogue(Played);
        const FString Name = Asset.AssetName.ToString();
        for (UDialogueNode* Node : Played->GetNodes())
        {
            if (!Node)
                continue;
            const FString Where = Name + TEXT(".") + Node->GetName();
            Check(Node->Line.Text, Where);
            for (int32 I = 0; I < Node->AlternativeLines.Num(); ++I)
                Check(Node->AlternativeLines[I].Text, Where + FString::Printf(TEXT(".Alt%d"), I));
            if (auto* Player = Cast<UDialogueNode_Player>(Node))
            {
                Check(Player->GetRawOptionText(), Where + TEXT(".Option"));
                Check(Player->GetRawHintText(), Where + TEXT(".Hint"));
            }
        }
        for (const FSpeakerInfo& Speaker : Played->Speakers)
            Check(Speaker.SpeakerName, Name + TEXT(".Speaker.") + Speaker.SpeakerID.ToString());
        Played->MarkAsGarbage();
    }
    UE_LOG(LogTemp, Display, TEXT("LOCPROBE %s: language %s, preview=%d (%s), %d dialogues"), *Tag, *Culture,
           Manager.IsGameLocalizationPreviewEnabled(), *Manager.GetConfiguredGameLocalizationPreviewLanguage(), Dialogues);
    Counts.KeySort(TLess<FString>());
    for (const auto& Pair : Counts)
    {
        UE_LOG(LogTemp, Display, TEXT("LOCPROBE %s %5d  %s"), *Tag, Pair.Value, *Pair.Key);
        if (!Pair.Key.StartsWith(TEXT("0")) && !Pair.Key.StartsWith(TEXT("3")))
            for (const FString& Line : Examples[Pair.Key])
                UE_LOG(LogTemp, Display, TEXT("LOCPROBE %s          e.g. %s"), *Tag, *Line);
    }
}
} // namespace VTGLocProbe

static FAutoConsoleCommandWithWorldAndArgs GVTGLocProbe(
    TEXT("VTG.LocProbe"),
    TEXT("PIE only: build every dialogue as Narrative plays it and report which translated lines do not display translated. Arg: a tag for the log."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&VTGLocProbe::Run));
