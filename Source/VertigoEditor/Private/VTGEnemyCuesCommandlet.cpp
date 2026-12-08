#include "VTGEnemyCuesCommandlet.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimNotifies/AnimNotify_PlaySound.h"
#include "AnimNotifyState_TimedNiagaraEffect.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Audio/VTGEnemyAudioComponent.h"
#include "Combat/VTGCombatPresentation.h"
#include "Combat/VTGPosture.h"
#include "Combat/VTGStateCue.h"
#include "Engine/Blueprint.h"
#include "Engine/DataTable.h"
#include "HAL/FileManager.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "NiagaraSystem.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundWave.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "VTGInstanceOverrides.h"

/** Reaches the private bits the tests set up by hand (a crust that came off this frame, the idle clock). */
struct FVTGEnemyCuesTest
{
    static void SetArmor(UVTGPostureComponent* P, float Armor, bool bBroken, uint64 BrokeFrame)
    {
        P->Armor = Armor;
        P->bArmorBroken = bBroken;
        P->ArmorBrokeFrame = BrokeFrame;
    }
    static float IdleLeft(const UVTGEnemyAudioComponent* A) { return A->IdleLeft; }
    static void TickIdle(UVTGEnemyAudioComponent* A, float Dt, bool bDead, bool bInCombat) { A->TickIdle(Dt, bDead, bInCombat); }
};

namespace VTGEnemyCues
{
const TCHAR* CueTable = TEXT("/Game/Characters/DT_CombatStateCues");
const TCHAR* HitTable = TEXT("/Game/Characters/DT_HitEffects");
const TCHAR* EnemyTable = TEXT("/Game/Characters/DT_EnemyTypes");
const TCHAR* Marker = TEXT("Scripts/EnemyCues/Written.txt");
const FName OldBreakRow(TEXT("PostureBreak"));
const FName DefaultBreakRow(TEXT("DefaultGlassBreak"));
const FName RockBreakRow(TEXT("ArmorBreak_Rock"));
const FName LeechRow(TEXT("AbyssLeech"));
const FName EggRow(TEXT("Egg"));
const FName BloodCyanMid(TEXT("Blood.Cyan.Mid"));
const FName ImpactRock(TEXT("Impact.Rock"));

const FString Leech = TEXT("/Game/Characters/Monster/AbyssLeech/");
const FString Egg = TEXT("/Game/Characters/Monster/SeaMonsterBoss/");
const FString Insect = TEXT("/Game/SFX/MonsterNCreatures/BST22AlienInsect/PS_DK_BST22_BEASTIARIUM_ALIEN_INSECT_");
const FString Ogre = TEXT("/Game/SFX/MonsterNCreatures/BST13_BEASTIARIUM_WAITOGR/BST13_BEASTIARIUM_WAITOGR_DESIGNED_KIT/PS_DK_BST13_BEASTIARIUM_WAITOGR_");
const FString Slash = TEXT("/Game/VFX/SlashTrail_SoftTofu/Resource/Audio/Water/SW_Leech_Slash");
const TCHAR* Attenuation = TEXT("/Game/SFX/Sound/Attenuation/SA_General");
const TCHAR* LeechTrail = TEXT("/Game/VFX/SlashTrail_SoftTofu/Niagara/NS_LeechAttack_Trail");
const TCHAR* LeechAOE = TEXT("/Game/VFX/SlashTrail_SoftTofu/Niagara/NS_LeechAOE");
const FName SoundTrack(TEXT("VTG Sound"));
const FName EffectTrack(TEXT("VTG Effect"));

FString InsectSound(const TCHAR* Name) { return Insect + Name; }
FString OgreSound(const TCHAR* Name) { return Ogre + Name; }

/** One Play Sound notify: which montage, which sound, when. "Hit" = at the start of that Notify_Damage window. */
struct FSoundSpot
{
    FString Montage;
    FString Sound;
    float At = 0.f;
    int32 Hit = -1;
    const TCHAR* Why = TEXT("");
};

TArray<FSoundSpot> SoundSpots()
{
    return {
        {Leech + TEXT("Montages/AM_AbyssLeech_Detect"), InsectSound(TEXT("pain_02")), 0.f, -1, TEXT("spots Sa")},
        {Leech + TEXT("Montages/AM_AbyssLeech_AttackSwing"), InsectSound(TEXT("attack_03")), 0.f, -1, TEXT("before the swing")},
        {Leech + TEXT("Montages/AM_AbyssLeech_AttackSwing"), Slash, 0.f, 0, TEXT("first lash")},
        {Leech + TEXT("Montages/AM_AbyssLeech_AttackSwing"), Slash, 0.f, 1, TEXT("second lash")},
        {Leech + TEXT("Montages/AM_AbyssLeech_ShrinkShoot"), InsectSound(TEXT("death_02")), 0.f, -1, TEXT("before the AOE")},
        {Leech + TEXT("Montages/AM_AbyssLeech_Death"), InsectSound(TEXT("pain_03")), 0.f, -1, TEXT("dies")},
        {Leech + TEXT("Montages/AM_AbyssLeech_YieldNRecover"), InsectSound(TEXT("pain_02")), 0.f, -1, TEXT("stunned (either break)")},
        {Egg + TEXT("Montages/AM_SeaMonsterEgg_ReleaseGas"), OgreSound(TEXT("idle_angry_01")), 0.f, -1, TEXT("before Gas Burst")},
    };
}

struct FIdle
{
    FString Blueprint;
    FString Sound;
    float Volume;
};
TArray<FIdle> Idles()
{
    return {{Leech + TEXT("BP_Enm_AbyssLeech"), InsectSound(TEXT("idle_calm_03")), .5f}, {Egg + TEXT("BP_SeaMonster_Egg"), OgreSound(TEXT("idle_03")), .5f}};
}

/** The enemy sounds that need a distance falloff: every one above. */
TArray<FString> EnemySounds()
{
    TArray<FString> Out;
    for (const FSoundSpot& Spot : SoundSpots())
        Out.AddUnique(Spot.Sound);
    for (const FIdle& Idle : Idles())
        Out.AddUnique(Idle.Sound);
    return Out;
}

void Say(const FString& Line) { UE_LOG(LogTemp, Display, TEXT("ENEMYCUES %s"), *Line); }

template <class T> T* Load(const FString& Path) { return LoadObject<T>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet); }

void Backup(UObject* Object)
{
    const FString File = FPackageName::LongPackageNameToFilename(Object->GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension());
    const FString To = FPaths::ProjectDir() / TEXT("Scripts/EnemyCues/Backup") / FPaths::GetCleanFilename(File);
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
    return UPackage::SavePackage(Package, Package->FindAssetInPackage() ? Package->FindAssetInPackage() : Object,
                                 *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
}

bool Compile(UBlueprint* Blueprint)
{
    FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
    FCompilerResultsLog Log;
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection, &Log);
    return Log.NumErrors == 0 && Blueprint->Status != BS_Error;
}

FDataTableRowHandle Handle(UDataTable* Table, FName Row)
{
    FDataTableRowHandle Out;
    Out.DataTable = Table;
    Out.RowName = Row;
    return Out;
}

bool Empty(const FDataTableRowHandle& H) { return !H.DataTable || H.RowName.IsNone(); }

// ---- montages ------------------------------------------------------------------------------------

/** Start of the Index-th Notify_Damage window (the toolkit's hit window), or -1. */
float HitStart(const UAnimMontage* Montage, int32 Index)
{
    TArray<float> Starts;
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
        if (Event.NotifyStateClass && Event.NotifyStateClass->GetClass()->GetName().StartsWith(TEXT("Notify_Damage")))
            Starts.Add(Event.GetTriggerTime());
    Starts.Sort();
    return Starts.IsValidIndex(Index) ? Starts[Index] : -1.f;
}
float HitEnd(const UAnimMontage* Montage)
{
    float End = -1.f;
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
        if (Event.NotifyStateClass && Event.NotifyStateClass->GetClass()->GetName().StartsWith(TEXT("Notify_Damage")))
            End = FMath::Max(End, Event.GetEndTriggerTime());
    return End;
}

int32 TrackOf(UAnimMontage* Montage, FName Track)
{
    int32 Index = Montage->AnimNotifyTracks.IndexOfByPredicate([Track](const FAnimNotifyTrack& T) { return T.TrackName == Track; });
    if (Index == INDEX_NONE)
        Index = Montage->AnimNotifyTracks.Add(FAnimNotifyTrack(Track, FLinearColor::White));
    return Index;
}

int32 CountSound(const UAnimMontage* Montage, const USoundBase* Sound)
{
    int32 N = 0;
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
        if (const auto* Play = Cast<UAnimNotify_PlaySound>(Event.Notify))
            N += Play->Sound == Sound;
    return N;
}

/** The Play Sound notify for Sound nearest At, or null. */
const FAnimNotifyEvent* SoundNear(const UAnimMontage* Montage, const USoundBase* Sound, float At)
{
    const FAnimNotifyEvent* Best = nullptr;
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
        if (const auto* Play = Cast<UAnimNotify_PlaySound>(Event.Notify))
            if (Play->Sound == Sound && (!Best || FMath::Abs(Event.GetTriggerTime() - At) < FMath::Abs(Best->GetTriggerTime() - At)))
                Best = &Event;
    return Best;
}

void AddSound(UAnimMontage* Montage, USoundBase* Sound, float At)
{
    auto* Play = NewObject<UAnimNotify_PlaySound>(Montage, NAME_None, RF_Transactional);
    Play->Sound = Sound;
    FAnimNotifyEvent Event;
    Event.Notify = Play;
    Event.NotifyName = FName(*Play->GetNotifyName());
    Event.TrackIndex = TrackOf(Montage, SoundTrack);
    Event.Guid = FGuid::NewGuid();
    Event.Link(Montage, At);
    Montage->Notifies.Add(Event);
}

const UAnimNotifyState_TimedNiagaraEffect* FindTrail(const UAnimMontage* Montage, const UNiagaraSystem* System, float* OutStart = nullptr,
                                                     float* OutEnd = nullptr)
{
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
        if (const auto* Trail = Cast<UAnimNotifyState_TimedNiagaraEffect>(Event.NotifyStateClass))
            if (Trail->Template == System)
            {
                if (OutStart)
                    *OutStart = Event.GetTriggerTime();
                if (OutEnd)
                    *OutEnd = Event.GetEndTriggerTime();
                return Trail;
            }
    return nullptr;
}

void AddTrail(UAnimMontage* Montage, UNiagaraSystem* System, FName Socket, float Start, float End)
{
    auto* Trail = NewObject<UAnimNotifyState_TimedNiagaraEffect>(Montage, NAME_None, RF_Transactional);
    Trail->Template = System;
    Trail->SocketName = Socket;
    FAnimNotifyEvent Event;
    Event.NotifyStateClass = Trail;
    Event.NotifyName = FName(*Trail->GetNotifyName());
    Event.TrackIndex = TrackOf(Montage, EffectTrack);
    Event.Guid = FGuid::NewGuid();
    Event.Link(Montage, Start);
    Event.SetDuration(End - Start);
    Event.EndLink.Link(Montage, End);
    Montage->Notifies.Add(Event);
}

UVTGAttackEffectNotify* AttackEffect(const UAnimMontage* Montage)
{
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
        if (auto* Burst = Cast<UVTGAttackEffectNotify>(Event.Notify))
            return Burst;
    return nullptr;
}

bool Finish(UAnimMontage* Montage)
{
    Montage->SortNotifies();
    Montage->RefreshCacheData();
    Montage->PostEditChange();
    return Save(Montage);
}

/** Where the swing's trail runs: a little before the first lash to the end of the last. */
bool TrailSpan(const UAnimMontage* Swing, float& Start, float& End)
{
    Start = HitStart(Swing, 0) - .15f;
    End = HitEnd(Swing);
    return Start >= 0.f && End > Start;
}

// ---- tables --------------------------------------------------------------------------------------

FVTGHitEffectRow HitRow(const TCHAR* Effect, float Seconds)
{
    FVTGHitEffectRow Row;
    if (Effect)
        Row.Effect = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(Effect));
    Row.Seconds = Seconds;
    return Row;
}

/**
 * The starting classes. Blood.Cyan.Mid is what the egg's and leech's Combat Feedback HitEffect played (same system,
 * same 0.3s); the rest are starting points. Empty rows are the user's to fill: an empty .Large means finishers use .Mid.
 */
TArray<TPair<FName, FVTGHitEffectRow>> StartingClasses()
{
    const TCHAR* Hit = TEXT("/Game/Resource/VFX/BloodPack/Hit/Niagara/");
    return {
        {BloodCyanMid, HitRow(*(FString(Hit) + TEXT("NS_BulletHit_Cyan_Med1.NS_BulletHit_Cyan_Med1")), .3f)},
        {TEXT("Blood.Cyan.Large"), HitRow(nullptr, 0.f)},
        {TEXT("Blood.Red.Mid"), HitRow(*(FString(Hit) + TEXT("NS_BulletHit_Med.NS_BulletHit_Med")), .3f)},
        {TEXT("Blood.Red.Large"), HitRow(*(FString(Hit) + TEXT("NS_BulletHit_High.NS_BulletHit_High")), .3f)},
        {ImpactRock, HitRow(TEXT("/Game/Resource/VFX/BloodPack/Burst/Niagara/NS_Impact_RockNSmoke.NS_Impact_RockNSmoke"), 2.f)},
        {TEXT("Impact.Wave"), HitRow(nullptr, 0.f)},
        {TEXT("Other"), HitRow(nullptr, 0.f)},
    };
}

UDataTable* EnsureHitTable(int32& Changed)
{
    UDataTable* Table = Load<UDataTable>(HitTable);
    if (!Table)
    {
        UPackage* Package = CreatePackage(HitTable);
        Table = NewObject<UDataTable>(Package, FName(FPackageName::GetShortName(HitTable)), RF_Public | RF_Standalone | RF_Transactional);
        Table->RowStruct = FVTGHitEffectRow::StaticStruct();
        FAssetRegistryModule::AssetCreated(Table);
        Say(FString::Printf(TEXT("created %s"), HitTable));
    }
    if (Table->RowStruct != FVTGHitEffectRow::StaticStruct())
    {
        UE_LOG(LogTemp, Error, TEXT("ENEMYCUES %s has the wrong row type"), HitTable);
        return nullptr;
    }
    bool bAdded = false;
    for (const TPair<FName, FVTGHitEffectRow>& Class : StartingClasses())
        if (!Table->FindRow<FVTGHitEffectRow>(Class.Key, TEXT("Seed"), false))
        {
            Table->AddRow(Class.Key, Class.Value);
            bAdded = true;
            Say(FString::Printf(TEXT("hit class %s"), *Class.Key.ToString()));
        }
    if (bAdded)
    {
        Save(Table);
        ++Changed;
    }
    return Table;
}

/** PostureBreak -> DefaultGlassBreak, enemy rows pointing at it emptied (empty plays it); ArmorBreak_Rock. */
bool EnsureCues(UDataTable* Types, int32& Changed)
{
    UDataTable* Cues = Load<UDataTable>(CueTable);
    if (!Cues || !Types)
        return false;
    bool bCues = false, bTypes = false;
    if (const FVTGStateCueRow* Old = Cues->FindRow<FVTGStateCueRow>(OldBreakRow, TEXT("Rename"), false))
    {
        Backup(Cues);
        Backup(Types);
        if (!Cues->FindRow<FVTGStateCueRow>(DefaultBreakRow, TEXT("Rename"), false))
        {
            const FVTGStateCueRow Copy = *Old;
            Cues->AddRow(DefaultBreakRow, Copy);
        }
        Cues->RemoveRow(OldBreakRow);
        bCues = true;
        Say(TEXT("DT_CombatStateCues: PostureBreak is now DefaultGlassBreak"));
    }
    // Any handle still naming the old row (whichever field): the break cue becomes empty = default; others repointed.
    Types->ForeachRow<FVTGEnemyTypeRow>(TEXT("Repoint"), [&](const FName& Name, const FVTGEnemyTypeRow& Row) {
        auto& Edit = const_cast<FVTGEnemyTypeRow&>(Row);
        if (Edit.BreakCue.DataTable == Cues && Edit.BreakCue.RowName == OldBreakRow)
        {
            Edit.BreakCue = FDataTableRowHandle();
            bTypes = true;
            Say(FString::Printf(TEXT("%s BreakCue emptied (= DefaultGlassBreak)"), *Name.ToString()));
        }
        for (FDataTableRowHandle* Other : {&Edit.ArmorBreakCue, &Edit.GuardCue, &Edit.ArmorCue, &Edit.AttackArmorCue, &Edit.PushOffCue, &Edit.PoiseCue})
            if (Other->DataTable == Cues && Other->RowName == OldBreakRow)
            {
                Other->RowName = DefaultBreakRow;
                bTypes = true;
            }
    });
    if (!Cues->FindRow<FVTGStateCueRow>(RockBreakRow, TEXT("Seed"), false))
    {
        Backup(Cues);
        FVTGStateCueRow Rock;
        Rock.Sound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/SFX/Combat/SFX_RockBreak.SFX_RockBreak")));
        Rock.Effect = TSoftObjectPtr<UNiagaraSystem>(
            FSoftObjectPath(TEXT("/Game/Resource/VFX/BloodPack/Burst/Niagara/NS_RockBurst_ArmorBreak.NS_RockBurst_ArmorBreak")));
        if (!Rock.Sound.LoadSynchronous() || !Rock.Effect.LoadSynchronous())
        {
            UE_LOG(LogTemp, Error, TEXT("ENEMYCUES SFX_RockBreak or NS_RockBurst_ArmorBreak is missing"));
            return false;
        }
        Cues->AddRow(RockBreakRow, Rock);
        bCues = true;
        Say(TEXT("DT_CombatStateCues: ArmorBreak_Rock"));
    }
    if (bCues && Save(Cues))
        ++Changed;
    if (bTypes && Save(Types))
        ++Changed;
    return true;
}

/** Once: who uses which class, and the leech's shatter. Only empty cells are filled. */
void SeedTypes(UDataTable* Types, UDataTable* Hits, int32& Changed)
{
    UDataTable* Cues = Load<UDataTable>(CueTable);
    bool bDirty = false;
    auto Fill = [&](FDataTableRowHandle& Cell, UDataTable* Table, FName Row, const FName& Type, const TCHAR* Field) {
        if (!Empty(Cell))
            return;
        Cell = Handle(Table, Row);
        bDirty = true;
        Say(FString::Printf(TEXT("%s.%s = %s"), *Type.ToString(), Field, *Row.ToString()));
    };
    Backup(Types);
    if (FVTGEnemyTypeRow* Row = Types->FindRow<FVTGEnemyTypeRow>(LeechRow, TEXT("Seed"), false))
    {
        Fill(Row->HitEffect, Hits, BloodCyanMid, LeechRow, TEXT("HitEffect"));
        Fill(Row->HitEffectWhileArmored, Hits, ImpactRock, LeechRow, TEXT("HitEffectWhileArmored"));
        Fill(Row->ArmorBreakCue, Cues, RockBreakRow, LeechRow, TEXT("ArmorBreakCue"));
    }
    if (FVTGEnemyTypeRow* Row = Types->FindRow<FVTGEnemyTypeRow>(EggRow, TEXT("Seed"), false))
        Fill(Row->HitEffect, Hits, BloodCyanMid, EggRow, TEXT("HitEffect"));
    if (bDirty && Save(Types))
        ++Changed;
}

/** Once: the Play Sound notifies, the swing's trail, the AOE's effect. A montage already carrying that sound is skipped. */
bool SeedMontages(int32& Changed)
{
    TMap<FString, UAnimMontage*> Touched;
    for (const FSoundSpot& Spot : SoundSpots())
    {
        UAnimMontage* Montage = Load<UAnimMontage>(Spot.Montage);
        USoundBase* Sound = Load<USoundBase>(Spot.Sound);
        if (!Montage || !Sound)
        {
            UE_LOG(LogTemp, Error, TEXT("ENEMYCUES missing %s or %s"), *Spot.Montage, *Spot.Sound);
            return false;
        }
        const float At = Spot.Hit >= 0 ? HitStart(Montage, Spot.Hit) : Spot.At;
        if (At < 0.f)
        {
            UE_LOG(LogTemp, Error, TEXT("ENEMYCUES %s has no hit window %d"), *Montage->GetName(), Spot.Hit);
            return false;
        }
        // Several notifies of one sound on one montage (the two lashes): add up to as many as are asked for.
        int32 Wanted = 0;
        for (const FSoundSpot& Other : SoundSpots())
            Wanted += Other.Montage == Spot.Montage && Other.Sound == Spot.Sound;
        const FAnimNotifyEvent* Near = SoundNear(Montage, Sound, At);
        if (CountSound(Montage, Sound) >= Wanted || (Near && FMath::Abs(Near->GetTriggerTime() - At) < .01f))
            continue;
        if (!Touched.Contains(Spot.Montage))
        {
            Backup(Montage);
            Montage->Modify();
            Touched.Add(Spot.Montage, Montage);
        }
        AddSound(Montage, Sound, At);
        Say(FString::Printf(TEXT("%s: %s @%.2fs (%s)"), *Montage->GetName(), *Sound->GetName(), At, Spot.Why));
    }

    if (UAnimMontage* Swing = Load<UAnimMontage>(Leech + TEXT("Montages/AM_AbyssLeech_AttackSwing")))
    {
        UNiagaraSystem* Trail = Load<UNiagaraSystem>(LeechTrail);
        float Start, End;
        if (Trail && !FindTrail(Swing, Trail) && TrailSpan(Swing, Start, End))
        {
            if (!Touched.Contains(Swing->GetPathName()))
            {
                Backup(Swing);
                Swing->Modify();
                Touched.Add(Swing->GetPathName(), Swing);
            }
            // On the tip: the swing's hitbox (TipHitbox, the "Tip" tag) rides the same bone, so the trail is where it hurts.
            AddTrail(Swing, Trail, TEXT("Tip"), Start, End);
            Say(FString::Printf(TEXT("%s: trail on Tip %.2f-%.2fs"), *Swing->GetName(), Start, End));
        }
    }
    if (UAnimMontage* Shoot = Load<UAnimMontage>(Leech + TEXT("Montages/AM_AbyssLeech_ShrinkShoot")))
    {
        UNiagaraSystem* AOE = Load<UNiagaraSystem>(LeechAOE);
        UVTGAttackEffectNotify* Burst = AttackEffect(Shoot);
        // The empty burst the user placed on it is where it goes; the notify's time is theirs.
        if (AOE && Burst && !Burst->Effect)
        {
            if (!Touched.Contains(Shoot->GetPathName()))
            {
                Backup(Shoot);
                Shoot->Modify();
                Touched.Add(Shoot->GetPathName(), Shoot);
            }
            Burst->Modify();
            Burst->Effect = AOE;
            Say(FString::Printf(TEXT("%s: AOE effect = NS_LeechAOE"), *Shoot->GetName()));
        }
    }
    for (const TPair<FString, UAnimMontage*>& Each : Touched)
    {
        if (!Finish(Each.Value))
            return false;
        ++Changed;
    }
    return true;
}

/** Waves with no falloff are heard at full volume across the map: give the enemy ones the egg's SA_General. */
bool EnsureAttenuation(int32& Changed)
{
    USoundAttenuation* Falloff = Load<USoundAttenuation>(Attenuation);
    if (!Falloff)
        return false;
    for (const FString& Path : EnemySounds())
        if (USoundBase* Sound = Load<USoundBase>(Path))
            if (!Sound->AttenuationSettings)
            {
                Backup(Sound);
                Sound->Modify();
                Sound->AttenuationSettings = Falloff;
                if (!Save(Sound))
                    return false;
                ++Changed;
                Say(FString::Printf(TEXT("%s attenuation = SA_General"), *Sound->GetName()));
            }
    return true;
}

UVTGEnemyAudioComponent* AudioOf(UBlueprint* Blueprint)
{
    for (UActorComponent* Template : VTGInstanceOverrides::EffectiveTemplates(Blueprint ? Blueprint->GeneratedClass : nullptr))
        if (auto* Audio = Cast<UVTGEnemyAudioComponent>(Template))
            return Audio;
    return nullptr;
}

bool EnsureIdle(int32& Changed)
{
    for (const FIdle& Idle : Idles())
    {
        UBlueprint* Blueprint = Load<UBlueprint>(Idle.Blueprint);
        UVTGEnemyAudioComponent* Audio = AudioOf(Blueprint);
        USoundBase* Sound = Load<USoundBase>(Idle.Sound);
        if (!Audio || !Sound)
        {
            UE_LOG(LogTemp, Error, TEXT("ENEMYCUES %s has no Enemy Audio component, or %s is missing"), *Idle.Blueprint, *Idle.Sound);
            return false;
        }
        if (Audio->IdleSound)
            continue; // set by hand - theirs
        Backup(Audio);
        Audio->Modify();
        Audio->IdleSound = Sound;
        Audio->IdleVolume = Idle.Volume;
        if (!Compile(Blueprint) || !Save(Audio))
            return false;
        ++Changed;
        Say(FString::Printf(TEXT("%s idle = %s x%.2f"), *Blueprint->GetName(), *Sound->GetName(), Idle.Volume));
    }
    return true;
}

// ---- read / write / test -------------------------------------------------------------------------

void Inspect()
{
    if (const UDataTable* Hits = Load<UDataTable>(HitTable))
        Hits->ForeachRow<FVTGHitEffectRow>(TEXT("Inspect"), [](const FName& Name, const FVTGHitEffectRow& Row) {
            Say(FString::Printf(TEXT("class %-18s effect=%s sound=%s scale=%.2f %.2fs"), *Name.ToString(), *Row.Effect.GetAssetName(),
                                *Row.Sound.GetAssetName(), Row.EffectScale, Row.Seconds));
        });
    if (const UDataTable* Types = Load<UDataTable>(EnemyTable))
        Types->ForeachRow<FVTGEnemyTypeRow>(TEXT("Inspect"), [](const FName& Name, const FVTGEnemyTypeRow& Row) {
            Say(FString::Printf(TEXT("type %-10s hit=%s armored=%s break=%s armorbreak=%s"), *Name.ToString(), *Row.HitEffect.RowName.ToString(),
                                *Row.HitEffectWhileArmored.RowName.ToString(), *UVTGStateCues::BreakCueOr(Row.BreakCue).RowName.ToString(),
                                *Row.ArmorBreakCue.RowName.ToString()));
        });
    TSet<FString> Montages;
    for (const FSoundSpot& Spot : SoundSpots())
        Montages.Add(Spot.Montage);
    for (const FString& Path : Montages)
        if (const UAnimMontage* Montage = Load<UAnimMontage>(Path))
            for (const FAnimNotifyEvent& Event : Montage->Notifies)
            {
                FString What;
                if (const auto* Play = Cast<UAnimNotify_PlaySound>(Event.Notify))
                    What = FString::Printf(TEXT("sound %s x%.2f"), *GetNameSafe(Play->Sound), Play->VolumeMultiplier);
                else if (const auto* Trail = Cast<UAnimNotifyState_TimedNiagaraEffect>(Event.NotifyStateClass))
                    What = FString::Printf(TEXT("trail %s on %s until %.2f"), *GetNameSafe(Trail->Template), *Trail->SocketName.ToString(),
                                           Event.GetEndTriggerTime());
                else if (const auto* Burst = Cast<UVTGAttackEffectNotify>(Event.Notify))
                    What = FString::Printf(TEXT("burst %s"), *GetNameSafe(Burst->Effect));
                if (!What.IsEmpty())
                    Say(FString::Printf(TEXT("%s @%.2f %s"), *Montage->GetName(), Event.GetTriggerTime(), *What));
            }
}

int32 Apply()
{
    int32 Changed = 0;
    UDataTable* Types = Load<UDataTable>(EnemyTable);
    UDataTable* Hits = EnsureHitTable(Changed);
    if (!Types || !Hits || !EnsureCues(Types, Changed) || !EnsureAttenuation(Changed) || !EnsureIdle(Changed))
        return 1;
    const FString File = FPaths::ProjectDir() / Marker;
    if (!IFileManager::Get().FileExists(*File))
    {
        SeedTypes(Types, Hits, Changed);
        if (!SeedMontages(Changed))
            return 1;
        FFileHelper::SaveStringToFile(
            TEXT("Enemy hit classes, the leech's shatter cue and the montage sound / effect notifies were written once.\n"
                 "From here they are the user's: -run=VTGEnemyCues -Apply no longer touches them while this file exists.\n"),
            *File);
    }
    Say(FString::Printf(TEXT("applied, %d asset(s) changed"), Changed));
    return 0;
}

int32 Test()
{
    int32 Failures = 0;
    auto Expect = [&](bool bOk, const FString& What) {
        UE_LOG(LogTemp, Display, TEXT("ENEMYCUES TEST %s %s"), bOk ? TEXT("ok  ") : TEXT("FAIL"), *What);
        Failures += !bOk;
    };
    const UDataTable* Cues = Load<UDataTable>(CueTable);
    const UDataTable* Hits = Load<UDataTable>(HitTable);
    const UDataTable* Types = Load<UDataTable>(EnemyTable);
    Expect(Cues && Hits && Types, TEXT("the three tables load"));
    if (!Cues || !Hits || !Types)
        return 1;

    // Break cues: one default, nothing points at the old name.
    Expect(!Cues->FindRow<FVTGStateCueRow>(OldBreakRow, TEXT("Test"), false), TEXT("PostureBreak is gone"));
    Expect(UVTGStateCues::HasContent(UVTGStateCues::DefaultBreakCue()), TEXT("DefaultGlassBreak exists and plays something"));
    Expect(UVTGStateCues::BreakCueOr(FDataTableRowHandle()).RowName == DefaultBreakRow, TEXT("an empty break cue plays DefaultGlassBreak"));
    bool bDangling = false;
    Types->ForeachRow<FVTGEnemyTypeRow>(TEXT("Test"), [&](const FName& Name, const FVTGEnemyTypeRow& Row) {
        for (const FDataTableRowHandle* Cue : {&Row.BreakCue, &Row.ArmorBreakCue, &Row.GuardCue, &Row.ArmorCue, &Row.AttackArmorCue, &Row.PushOffCue,
                                               &Row.PoiseCue, &Row.HitEffect, &Row.HitEffectWhileArmored})
            if (!Empty(*Cue) && !Cue->DataTable->FindRowUnchecked(Cue->RowName))
            {
                bDangling = true;
                UE_LOG(LogTemp, Display, TEXT("ENEMYCUES %s names missing row %s"), *Name.ToString(), *Cue->RowName.ToString());
            }
    });
    Expect(!bDangling, TEXT("no enemy type names a row that does not exist"));
    const FVTGEnemyTypeRow* LeechType = Types->FindRow<FVTGEnemyTypeRow>(LeechRow, TEXT("Test"), false);
    const FVTGEnemyTypeRow* EggType = Types->FindRow<FVTGEnemyTypeRow>(EggRow, TEXT("Test"), false);
    Expect(LeechType && LeechType->ArmorBreakCue.RowName == RockBreakRow && UVTGStateCues::HasContent(LeechType->ArmorBreakCue),
           TEXT("the leech's shell shatters with ArmorBreak_Rock"));
    Expect(LeechType && EggType && LeechType->HitEffect.RowName == BloodCyanMid && EggType->HitEffect.RowName == BloodCyanMid &&
               LeechType->HitEffectWhileArmored.RowName == ImpactRock,
           TEXT("egg and bare leech bleed Blood.Cyan.Mid; the crust is Impact.Rock"));
    Expect(UVTGStateCues::HasContent(Handle(const_cast<UDataTable*>(Hits), BloodCyanMid)) &&
               UVTGStateCues::HasContent(Handle(const_cast<UDataTable*>(Hits), ImpactRock)),
           TEXT("both classes in use have an effect"));

    // Which class a blow shows, on a leech: crust, the shattering blow, bare, a finisher with and without a .Large.
    if (LeechType)
    {
        auto* Posture = NewObject<UVTGPostureComponent>(GetTransientPackage());
        Posture->EnemyType = Handle(const_cast<UDataTable*>(Types), LeechRow);
        FVTGEnemyCuesTest::SetArmor(Posture, 100.f, false, 0);
        Expect(Posture->HitEffectFor(false).RowName == ImpactRock, TEXT("crust on: rock"));
        FVTGEnemyCuesTest::SetArmor(Posture, 0.f, true, GFrameCounter);
        Expect(Posture->HitEffectFor(false).RowName == ImpactRock, TEXT("the blow that shatters it still hits rock"));
        FVTGEnemyCuesTest::SetArmor(Posture, 0.f, true, GFrameCounter - 1);
        Expect(Posture->HitEffectFor(false).RowName == BloodCyanMid, TEXT("bare: cyan blood"));
        const FName Large(TEXT("Blood.Cyan.Large"));
        FVTGHitEffectRow* LargeRow = const_cast<UDataTable*>(Hits)->FindRow<FVTGHitEffectRow>(Large, TEXT("Test"), false);
        const bool bLargeFilled = UVTGStateCues::HasContent(Handle(const_cast<UDataTable*>(Hits), Large));
        Expect(Posture->HitEffectFor(true).RowName == (bLargeFilled ? Large : BloodCyanMid),
               TEXT("a finisher uses .Large only when that row has something in it"));
        if (LargeRow && !bLargeFilled)
        {
            const TSoftObjectPtr<UNiagaraSystem> Was = LargeRow->Effect;
            LargeRow->Effect = Handle(const_cast<UDataTable*>(Hits), BloodCyanMid).GetRow<FVTGHitEffectRow>(TEXT("Test"))->Effect;
            Expect(Posture->HitEffectFor(true).RowName == Large, TEXT("filled in, a finisher plays .Large"));
            Expect(Posture->HitEffectFor(false).RowName == BloodCyanMid, TEXT("an ordinary blow still plays .Mid"));
            LargeRow->Effect = Was; // in memory only, never saved
        }
    }

    // The montages: every sound in place, the trail on the tip over the lashes, the AOE effect set.
    for (const FSoundSpot& Spot : SoundSpots())
    {
        const UAnimMontage* Montage = Load<UAnimMontage>(Spot.Montage);
        const USoundBase* Sound = Load<USoundBase>(Spot.Sound);
        Expect(Montage && Sound && CountSound(Montage, Sound) > 0,
               FString::Printf(TEXT("%s plays %s (%s)"), *FPackageName::GetShortName(Spot.Montage), *FPackageName::GetShortName(Spot.Sound), Spot.Why));
    }
    if (const UAnimMontage* Swing = Load<UAnimMontage>(Leech + TEXT("Montages/AM_AbyssLeech_AttackSwing")))
    {
        float Start = 0.f, End = 0.f;
        const auto* Trail = FindTrail(Swing, Load<UNiagaraSystem>(LeechTrail), &Start, &End);
        Expect(Trail && Trail->SocketName == TEXT("Tip"), TEXT("the swing's trail rides the Tip bone"));
        Expect(Trail && Start <= HitStart(Swing, 0) && End >= HitStart(Swing, 1), TEXT("the trail covers both lashes"));
    }
    if (const UAnimMontage* Shoot = Load<UAnimMontage>(Leech + TEXT("Montages/AM_AbyssLeech_ShrinkShoot")))
    {
        const UVTGAttackEffectNotify* Burst = AttackEffect(Shoot);
        Expect(Burst && Burst->Effect == Load<UNiagaraSystem>(LeechAOE), TEXT("the AOE plays NS_LeechAOE"));
    }
    for (const FString& Path : EnemySounds())
    {
        const USoundBase* Sound = Load<USoundBase>(Path);
        Expect(Sound && Sound->AttenuationSettings, FString::Printf(TEXT("%s fades with distance"), *FPackageName::GetShortName(Path)));
    }

    // Idle: the templates, and the clock (quiet in a fight, starts a gap after it).
    for (const FIdle& Idle : Idles())
    {
        const UVTGEnemyAudioComponent* Audio = AudioOf(Load<UBlueprint>(Idle.Blueprint));
        // The sound and volume are the user's once set; only that there is one is checked.
        Expect(Audio && Audio->IdleSound, FString::Printf(TEXT("%s has an idle sound"), *FPackageName::GetShortName(Idle.Blueprint)));
    }
    {
        auto* Audio = NewObject<UVTGEnemyAudioComponent>(GetTransientPackage());
        Audio->IdleSound = Load<USoundBase>(Idles()[0].Sound);
        FVTGEnemyCuesTest::TickIdle(Audio, .1f, false, true);
        Expect(FVTGEnemyCuesTest::IdleLeft(Audio) < 0.f, TEXT("in combat: no idle clock"));
        FVTGEnemyCuesTest::TickIdle(Audio, .1f, false, false);
        const float First = FVTGEnemyCuesTest::IdleLeft(Audio);
        Expect(First >= 0.f && First <= Audio->IdleGapMax, TEXT("out of combat: the first murmur comes within one gap"));
        FVTGEnemyCuesTest::TickIdle(Audio, .1f, true, false);
        Expect(FVTGEnemyCuesTest::IdleLeft(Audio) < 0.f, TEXT("dead: quiet"));
    }

    Say(FString::Printf(TEXT("%d failure(s)"), Failures));
    return Failures ? 1 : 0;
}
} // namespace VTGEnemyCues

UVTGEnemyCuesCommandlet::UVTGEnemyCuesCommandlet()
{
    IsClient = false;
    IsEditor = true;
    IsServer = false;
    LogToConsole = true;
}

int32 UVTGEnemyCuesCommandlet::Main(const FString& Params)
{
    using namespace VTGEnemyCues;
    if (FParse::Param(*Params, TEXT("Apply")))
    {
        if (const int32 Bad = Apply())
            return Bad;
        Inspect();
        return Test();
    }
    if (FParse::Param(*Params, TEXT("Test")))
        return Test();
    Inspect();
    return 0;
}
