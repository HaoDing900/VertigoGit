#include "VTGCombatAudioCommandlet.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimNotifies/AnimNotify_PlaySound.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "Combat/VTGCombatPresentation.h"
#include "Combat/VTGCombatStatics.h"
#include "Combat/VTGStateCue.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "Engine/DataTable.h"
#include "Factories/SoundClassFactory.h"
#include "Factories/SoundCueFactoryNew.h"
#include "HAL/FileManager.h"
#include "K2Node_CallFunction.h"
#include "K2Node_Self.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundCue.h"
#include "Sound/SoundNodeWavePlayer.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Sound/SoundWave.h"
#include "UObject/SavePackage.h"

namespace VTGCombatAudio
{
// ---- hit loudness: one Sound Class per weight ------------------------------------------------------
const TCHAR* Folder = TEXT("/Game/SFX/Combat");
const TCHAR* LightClassName = TEXT("SCL_CombatHit_Light");
const TCHAR* HeavyClassName = TEXT("SCL_CombatHit_Heavy");
/** First seeds only (2026-12-03, the user's ask): light hits to 70 %, heavy to 80 % and 90 % pitch. */
constexpr float LightVolume = .7f, HeavyVolume = .8f, HeavyPitch = .9f;

/** Sa's punch landing: one wave, two cues so it can sit in either class. */
const TCHAR* SaHitWave = TEXT("/Game/SFX/FootstepAndFoleySounds/ProSoundCollectionBonusSounds/StereoVersions/Wavs/punch_general_body_impact_01");
const TCHAR* SaLightCueName = TEXT("SC_SaPunchHit_Light");
const TCHAR* SaHeavyCueName = TEXT("SC_SaPunchHit_Heavy");
/** Enemies' hit sounds: the bar fighter and street goons' fists on Sa, and the AI kit's "I got hit". All light. */
const TCHAR* EnemyHitSounds[] = {
    TEXT("/Game/SFX/FootstepAndFoleySounds/ProSoundCollectionBonusSounds/MonoVersions/Wavs/punch_general_body_impact_02"),
    TEXT("/Game/SFX/FootstepAndFoleySounds/ProSoundCollectionBonusSounds/StereoVersions/Cues/punch_general_body_impact_03_Cue"),
};

const TCHAR* PlayerBlueprint = TEXT("/Game/ThirdPerson/Blueprints/BP_Player_Sa");

// ---- kicks: a whoosh on each kick montage, a notify the user can drag --------------------------------
struct FKick
{
    const TCHAR* Montage;
    const TCHAR* Sound;
};
const FKick Kicks[] = {
    {TEXT("/Game/Characters/Sa/Anm/Combat/Kick/KickCombo/Combat_Sa_Kick_Combo02_1_Inplace_Montage"),
     TEXT("/Game/SFX/FootstepAndFoleySounds/Foley/MonoVersions/Wavs/foley_cloth_light_fast_movement_03")},
    {TEXT("/Game/Characters/Sa/Anm/Combat/Kick/KickCombo/Combat_Sa_Kick_Combo02_2_Inplace_Montage"),
     TEXT("/Game/SFX/FootstepAndFoleySounds/Foley/StereoVersions/Wavs/foley_cloth_light_fast_movement_11")},
};
/** The punches' whooshes, read to put the kicks' on the same track. */
const TCHAR* Punches[] = {
    TEXT("/Game/Characters/Sa/Anm/Combat/FistFight/ANM_Sa_FightFist09_Inplace_Montage"),
    TEXT("/Game/Characters/Sa/Anm/Combat/FistFight/ANM_Sa_FistFight0"),
    TEXT("/Game/Characters/Sa/Anm/Combat/FistFight/ANM_Sa_FightFist03_Inplace1_Montage"),
};
const FName SoundTrack(TEXT("7 SFX"));
/** No trail bar to start from: this long before the damage window. */
constexpr float WhooshLead = .15f;

// ---- perfect dodge --------------------------------------------------------------------------------
const TCHAR* CueTablePath = TEXT("/Game/Characters/DT_CombatStateCues");
const FName PerfectDodgeRow(TEXT("PerfectDodgeFlash"));
const TCHAR* PerfectDodgeSound = TEXT("/Game/SFX/Ovani/UI4/Signals/Update/Combat_PerfectDodge");

int32 Failures = 0;
void Say(const FString& Line)
{
    UE_LOG(LogTemp, Display, TEXT("AUDIO %s"), *Line);
}
void Check(bool bOk, const FString& What)
{
    if (!bOk)
        ++Failures;
    Say(FString::Printf(TEXT("%s %s"), bOk ? TEXT("ok  ") : TEXT("FAIL"), *What));
}

template <typename T> T* Load(const FString& Path)
{
    const FString Object = Path.Contains(TEXT(".")) ? Path : Path + TEXT(".") + FPackageName::GetShortName(Path);
    return LoadObject<T>(nullptr, *Object, nullptr, LOAD_NoWarn | LOAD_Quiet);
}
FString InFolder(const TCHAR* Name)
{
    return FString(Folder) / Name;
}

void Backup(UObject* Object)
{
    const FString File = FPackageName::LongPackageNameToFilename(Object->GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension());
    const FString To = FPaths::ProjectDir() / TEXT("Scripts/CombatAudio/Backup") / FPaths::GetCleanFilename(File);
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(To), true);
    if (IFileManager::Get().FileExists(*File) && !IFileManager::Get().FileExists(*To))
        IFileManager::Get().Copy(*To, *File);
}
bool Save(UObject* Object)
{
    UPackage* Package = Object->GetOutermost();
    Package->MarkPackageDirty();
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    Args.SaveFlags = SAVE_NoError;
    const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
    const bool bSaved = UPackage::SavePackage(Package, Object, *File, Args);
    Say(FString::Printf(TEXT("%s %s"), bSaved ? TEXT("saved") : TEXT("COULD NOT SAVE"), *Package->GetName()));
    return bSaved;
}

// ---- reading ---------------------------------------------------------------------------------------
const UAnimNotify_PlaySound* SoundNotify(const FAnimNotifyEvent& Event)
{
    return Cast<UAnimNotify_PlaySound>(Event.Notify);
}
FName TrackName(const UAnimMontage* Montage, int32 Index)
{
    return Montage->AnimNotifyTracks.IsValidIndex(Index) ? Montage->AnimNotifyTracks[Index].TrackName : NAME_None;
}
const FAnimNotifyEvent* FindByClassName(const UAnimMontage* Montage, const TCHAR* ClassName)
{
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
    {
        const UObject* Object = Event.NotifyStateClass ? static_cast<const UObject*>(Event.NotifyStateClass) : Event.Notify.Get();
        if (Object && Object->GetClass()->GetName() == ClassName)
            return &Event;
    }
    return nullptr;
}
/** Where the kick is thrown: the start of its trail bar, else just before its damage window. */
float SwingTime(const UAnimMontage* Montage)
{
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
        if (TrackName(Montage, Event.TrackIndex) == TEXT("5 Trail"))
            return Event.GetTriggerTime();
    if (const FAnimNotifyEvent* Damage = FindByClassName(Montage, TEXT("Notify_Damage_C")))
        return FMath::Max(0.f, Damage->GetTriggerTime() - WhooshLead);
    return Montage->GetPlayLength() * .25f;
}
void DumpSounds(const UAnimMontage* Montage)
{
    Say(FString::Printf(TEXT("-- %s (%.2fs)"), *Montage->GetName(), Montage->GetPlayLength()));
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
    {
        const UObject* Object = Event.NotifyStateClass ? static_cast<const UObject*>(Event.NotifyStateClass) : Event.Notify.Get();
        FString Extra;
        if (const UAnimNotify_PlaySound* Sound = SoundNotify(Event))
            Extra = FString::Printf(TEXT(" sound=%s vol=%.2f pitch=%.2f"), *GetNameSafe(Sound->Sound), Sound->VolumeMultiplier, Sound->PitchMultiplier);
        Say(FString::Printf(TEXT("   %.3f-%.3f [%s] %s%s"), Event.GetTriggerTime(), Event.GetEndTriggerTime(),
                            *TrackName(Montage, Event.TrackIndex).ToString(), Object ? *Object->GetClass()->GetName() : TEXT("?"), *Extra));
    }
}
FString ClassOf(const USoundBase* Sound)
{
    return Sound ? GetNameSafe(Sound->SoundClassObject) : TEXT("(missing)");
}

/** DealPunchDmg's "Spawn Sound at Location": the node that plays her hit sound. */
UK2Node_CallFunction* HitSoundNode(UBlueprint* Blueprint, bool& bAlreadyAsks)
{
    TArray<UEdGraph*> Graphs;
    Blueprint->GetAllGraphs(Graphs);
    const USoundBase* Wave = Load<USoundBase>(SaHitWave);
    for (UEdGraph* Graph : Graphs)
        for (UEdGraphNode* Node : Graph->Nodes)
        {
            auto* Call = Cast<UK2Node_CallFunction>(Node);
            if (!Call || Call->GetFunctionName() != GET_FUNCTION_NAME_CHECKED(UGameplayStatics, SpawnSoundAtLocation))
                continue;
            UEdGraphPin* Sound = Call->FindPin(TEXT("Sound"));
            if (!Sound)
                continue;
            if (Sound->LinkedTo.Num() == 1)
                if (auto* Source = Cast<UK2Node_CallFunction>(Sound->LinkedTo[0]->GetOwningNode());
                    Source && Source->GetFunctionName() == GET_FUNCTION_NAME_CHECKED(UVTGCombatStatics, GetPunchHitSound))
                {
                    bAlreadyAsks = true;
                    return Call;
                }
            if (Sound->LinkedTo.IsEmpty() && Sound->DefaultObject == Wave)
            {
                bAlreadyAsks = false;
                return Call;
            }
        }
    return nullptr;
}

// ---- inspect ---------------------------------------------------------------------------------------
int32 Inspect()
{
    for (const TCHAR* Path : Punches)
        if (const UAnimMontage* Montage = Load<UAnimMontage>(Path))
            DumpSounds(Montage);
    for (const FKick& Kick : Kicks)
        if (const UAnimMontage* Montage = Load<UAnimMontage>(Kick.Montage))
        {
            DumpSounds(Montage);
            Say(FString::Printf(TEXT("   swing at %.3f"), SwingTime(Montage)));
        }
    for (const TCHAR* Name : {LightClassName, HeavyClassName})
        if (const USoundClass* Class = Load<USoundClass>(InFolder(Name)))
            Say(FString::Printf(TEXT("class %s volume=%.2f pitch=%.2f"), Name, Class->Properties.Volume, Class->Properties.Pitch));
        else
            Say(FString::Printf(TEXT("class %s (missing)"), Name));
    Say(FString::Printf(TEXT("Sa light cue class=%s, heavy cue class=%s"), *ClassOf(Load<USoundBase>(InFolder(SaLightCueName))),
                        *ClassOf(Load<USoundBase>(InFolder(SaHeavyCueName)))));
    for (const TCHAR* Path : EnemyHitSounds)
        Say(FString::Printf(TEXT("enemy %s class=%s"), *FPackageName::GetShortName(Path), *ClassOf(Load<USoundBase>(Path))));
    bool bAsks = false;
    UK2Node_CallFunction* Node = HitSoundNode(Load<UBlueprint>(PlayerBlueprint), bAsks);
    Say(FString::Printf(TEXT("DealPunchDmg hit sound node: %s, asks GetPunchHitSound=%d"), Node ? TEXT("found") : TEXT("NOT FOUND"), bAsks));
    if (const UDataTable* Cues = Load<UDataTable>(CueTablePath))
        if (const FVTGStateCueRow* Row = Cues->FindRow<FVTGStateCueRow>(PerfectDodgeRow, TEXT("audio"), false))
            Say(FString::Printf(TEXT("%s sound=%s vol=%.2f"), *PerfectDodgeRow.ToString(), *Row->Sound.ToString(), Row->Volume));
    return 0;
}

// ---- apply -----------------------------------------------------------------------------------------
USoundClass* EnsureClass(const TCHAR* Name, float Volume, float Pitch, int32& Changed)
{
    if (USoundClass* Existing = Load<USoundClass>(InFolder(Name)))
        return Existing;
    auto* Factory = NewObject<USoundClassFactory>();
    auto* Class = Cast<USoundClass>(FAssetToolsModule::GetModule().Get().CreateAsset(Name, Folder, USoundClass::StaticClass(), Factory));
    check(Class);
    Class->Properties.Volume = Volume;
    Class->Properties.Pitch = Pitch;
    Save(Class);
    ++Changed;
    Say(FString::Printf(TEXT("class %s created: volume %.2f pitch %.2f"), Name, Volume, Pitch));
    return Class;
}
USoundCue* EnsureCue(const TCHAR* Name, USoundWave* Wave, USoundClass* Class, int32& Changed)
{
    USoundCue* Cue = Load<USoundCue>(InFolder(Name));
    if (!Cue)
    {
        auto* Factory = NewObject<USoundCueFactoryNew>();
        Factory->InitialSoundWaves.Add(Wave);
        Cue = Cast<USoundCue>(FAssetToolsModule::GetModule().Get().CreateAsset(Name, Folder, USoundCue::StaticClass(), Factory));
        check(Cue);
        Cue->SoundClassObject = Class;
        Save(Cue);
        ++Changed;
        Say(FString::Printf(TEXT("cue %s created on %s in %s"), Name, *Wave->GetName(), *Class->GetName()));
    }
    else if (!Cue->SoundClassObject)
    {
        Backup(Cue);
        Cue->SoundClassObject = Class;
        Save(Cue);
        ++Changed;
    }
    return Cue;
}

int32 AddKickWhoosh(const FKick& Kick, FName Track)
{
    UAnimMontage* Montage = Load<UAnimMontage>(Kick.Montage);
    USoundBase* Sound = Load<USoundBase>(Kick.Sound);
    check(Montage && Sound);
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
        if (const UAnimNotify_PlaySound* Existing = SoundNotify(Event); Existing && Existing->Sound == Sound)
            return 0;
    Backup(Montage);
    Montage->Modify();
    const float At = FMath::Clamp(SwingTime(Montage), 0.f, Montage->GetPlayLength());
    auto* Notify = NewObject<UAnimNotify_PlaySound>(Montage, NAME_None, RF_Transactional);
    Notify->Sound = Sound;
    Notify->bFollow = true;
    FAnimNotifyEvent Event;
    Event.Notify = Notify;
    Event.NotifyName = FName(*Notify->GetNotifyName());
    int32 TrackIndex = Montage->AnimNotifyTracks.IndexOfByPredicate([&](const FAnimNotifyTrack& T) { return T.TrackName == Track; });
    if (TrackIndex == INDEX_NONE)
        TrackIndex = Montage->AnimNotifyTracks.Add(FAnimNotifyTrack(Track, FLinearColor::White));
    Event.TrackIndex = TrackIndex;
    Event.Guid = FGuid::NewGuid();
    Event.Link(Montage, At);
    Montage->Notifies.Add(Event);
    Montage->SortNotifies();
    Montage->RefreshCacheData();
    Montage->PostEditChange();
    Save(Montage);
    Say(FString::Printf(TEXT("%s: %s at %.3f on [%s]"), *Montage->GetName(), *Sound->GetName(), At, *Track.ToString()));
    return 1;
}

int32 Apply()
{
    int32 Changed = 0;
    USoundClass* Light = EnsureClass(LightClassName, LightVolume, 1.f, Changed);
    USoundClass* Heavy = EnsureClass(HeavyClassName, HeavyVolume, HeavyPitch, Changed);

    USoundWave* Wave = Load<USoundWave>(SaHitWave);
    check(Wave);
    EnsureCue(SaLightCueName, Wave, Light, Changed);
    EnsureCue(SaHeavyCueName, Wave, Heavy, Changed);

    // The enemies' hit sounds go into the light class, unless someone already gave them a class.
    for (const TCHAR* Path : EnemyHitSounds)
        if (USoundBase* Sound = Load<USoundBase>(Path); Sound && !Sound->SoundClassObject)
        {
            Backup(Sound);
            Sound->Modify();
            Sound->SoundClassObject = Light;
            Save(Sound);
            ++Changed;
            Say(FString::Printf(TEXT("%s -> %s"), *Sound->GetName(), *Light->GetName()));
        }

    // DealPunchDmg: the hit sound comes from GetPunchHitSound (light or heavy cue) instead of the wave.
    UBlueprint* Blueprint = Load<UBlueprint>(PlayerBlueprint);
    bool bAsks = false;
    UK2Node_CallFunction* Spawn = HitSoundNode(Blueprint, bAsks);
    if (!Spawn)
    {
        Say(TEXT("DealPunchDmg hit sound node NOT FOUND - nothing wired"));
        return 21;
    }
    if (!bAsks)
    {
        Backup(Blueprint);
        UEdGraph* Graph = Spawn->GetGraph();
        auto* Ask = NewObject<UK2Node_CallFunction>(Graph);
        Graph->AddNode(Ask, false, false);
        Ask->CreateNewGuid();
        Ask->SetFromFunction(UVTGCombatStatics::StaticClass()->FindFunctionByName(GET_FUNCTION_NAME_CHECKED(UVTGCombatStatics, GetPunchHitSound)));
        Ask->NodePosX = Spawn->NodePosX - 320;
        Ask->NodePosY = Spawn->NodePosY + 260;
        Ask->AllocateDefaultPins();
        auto* Self = NewObject<UK2Node_Self>(Graph);
        Graph->AddNode(Self, false, false);
        Self->CreateNewGuid();
        Self->NodePosX = Ask->NodePosX - 160;
        Self->NodePosY = Ask->NodePosY;
        Self->AllocateDefaultPins();
        const UEdGraphSchema_K2* Schema = GetDefault<UEdGraphSchema_K2>();
        check(Schema->TryCreateConnection(Self->Pins[0], Ask->FindPinChecked(TEXT("Attacker"))));
        UEdGraphPin* Sound = Spawn->FindPinChecked(TEXT("Sound"));
        Sound->DefaultObject = nullptr;
        check(Schema->TryCreateConnection(Ask->GetReturnValuePin(), Sound));
        FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
        FCompilerResultsLog Results;
        FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
        Say(FString::Printf(TEXT("BP_Player_Sa compile errors=%d warnings=%d"), Results.NumErrors, Results.NumWarnings));
        if (Results.NumErrors || Blueprint->Status == BS_Error)
            return 20;
        Save(Blueprint);
        ++Changed;
    }

    // Kicks: on the punches' sound track if they have one, so all the whooshes line up in one row.
    FName Track = SoundTrack;
    for (const TCHAR* Path : Punches)
        if (const UAnimMontage* Punch = Load<UAnimMontage>(Path))
            for (const FAnimNotifyEvent& Event : Punch->Notifies)
                if (SoundNotify(Event) && !TrackName(Punch, Event.TrackIndex).IsNone())
                    Track = TrackName(Punch, Event.TrackIndex);
    for (const FKick& Kick : Kicks)
        Changed += AddKickWhoosh(Kick, Track);

    // Perfect dodge: the sound rides the flash's row, so it plays the instant the flash does.
    UDataTable* Cues = Load<UDataTable>(CueTablePath);
    FVTGStateCueRow* Row = Cues ? Cues->FindRow<FVTGStateCueRow>(PerfectDodgeRow, TEXT("audio"), false) : nullptr;
    if (Row && Row->Sound.IsNull())
    {
        Backup(Cues);
        Cues->Modify();
        Row->Sound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(FString(PerfectDodgeSound) + TEXT(".") + FPackageName::GetShortName(PerfectDodgeSound)));
        Save(Cues);
        ++Changed;
    }
    Say(FString::Printf(TEXT("changed=%d"), Changed));
    return Inspect();
}

// ---- tests -----------------------------------------------------------------------------------------
int32 Tests()
{
    Failures = 0;
    const USoundClass* Light = Load<USoundClass>(InFolder(LightClassName));
    const USoundClass* Heavy = Load<USoundClass>(InFolder(HeavyClassName));
    Check(Light && Heavy, TEXT("both hit classes exist"));
    const USoundCue* LightCue = Load<USoundCue>(InFolder(SaLightCueName));
    const USoundCue* HeavyCue = Load<USoundCue>(InFolder(SaHeavyCueName));
    Check(LightCue && LightCue->SoundClassObject == Light, TEXT("Sa's light hit cue is in the light class"));
    Check(HeavyCue && HeavyCue->SoundClassObject == Heavy, TEXT("Sa's heavy hit cue is in the heavy class"));
    for (const USoundCue* Cue : {LightCue, HeavyCue})
    {
        TArray<USoundWave*> Waves;
        if (Cue)
            for (const USoundNode* Node : Cue->AllNodes)
                if (const auto* Player = Cast<USoundNodeWavePlayer>(Node))
                    Waves.Add(Player->GetSoundWave());
        Check(Waves.Num() == 1 && Waves[0] == Load<USoundWave>(SaHitWave), FString::Printf(TEXT("%s plays her punch wave"), *GetNameSafe(Cue)));
    }
    for (const TCHAR* Path : EnemyHitSounds)
    {
        const USoundBase* Sound = Load<USoundBase>(Path);
        Check(Sound && Sound->SoundClassObject, FString::Printf(TEXT("%s has a hit class (%s)"), *FPackageName::GetShortName(Path), *ClassOf(Sound)));
    }

    UBlueprint* Blueprint = Load<UBlueprint>(PlayerBlueprint);
    bool bAsks = false;
    Check(HitSoundNode(Blueprint, bAsks) && bAsks, TEXT("DealPunchDmg plays GetPunchHitSound"));
    Check(UVTGCombatStatics::GetPunchHitSound(nullptr) == nullptr, TEXT("no attacker: no sound"));
    // Her component lives in the Blueprint's construction script, not on the class default.
    const UVTGPlayerPresentationComponent* Presentation = nullptr;
    if (Blueprint && Blueprint->SimpleConstructionScript)
        for (USCS_Node* Node : Blueprint->SimpleConstructionScript->GetAllNodes())
            Presentation = Presentation ? Presentation : Cast<UVTGPlayerPresentationComponent>(Node->ComponentTemplate);
    Check(Presentation && Presentation->PunchHitSound.LoadSynchronous() == LightCue, TEXT("her light hit slot points at the light cue"));
    Check(Presentation && Presentation->PunchHitSoundHeavy.LoadSynchronous() == HeavyCue, TEXT("her heavy hit slot points at the heavy cue"));
    Check(Presentation && Presentation->HeavyLandedShake.LoadSynchronous() != nullptr && Presentation->HeavyLandedShakeScale > 0.f,
          TEXT("a landed finisher shakes her camera"));

    for (const FKick& Kick : Kicks)
    {
        const UAnimMontage* Montage = Load<UAnimMontage>(Kick.Montage);
        const USoundBase* Sound = Load<USoundBase>(Kick.Sound);
        const bool bHas = Montage && Montage->Notifies.ContainsByPredicate([&](const FAnimNotifyEvent& E)
                                                                          { return SoundNotify(E) && SoundNotify(E)->Sound == Sound; });
        Check(bHas, FString::Printf(TEXT("%s whooshes with %s"), *FPackageName::GetShortName(Kick.Montage), *FPackageName::GetShortName(Kick.Sound)));
    }
    const UDataTable* Cues = Load<UDataTable>(CueTablePath);
    const FVTGStateCueRow* Row = Cues ? Cues->FindRow<FVTGStateCueRow>(PerfectDodgeRow, TEXT("audio"), false) : nullptr;
    Check(Row && Row->Sound.LoadSynchronous() != nullptr, TEXT("the perfect dodge's flash row has a sound"));
    Say(FString::Printf(TEXT("TEST failures=%d"), Failures));
    return Failures ? 1 : 0;
}
} // namespace VTGCombatAudio

UVTGCombatAudioCommandlet::UVTGCombatAudioCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UVTGCombatAudioCommandlet::Main(const FString& Params)
{
    using namespace VTGCombatAudio;
    if (FParse::Param(*Params, TEXT("Inspect")))
        return Inspect();
    if (FParse::Param(*Params, TEXT("Apply")))
        if (const int32 Bad = Apply())
            return Bad;
    return Tests();
}
