#include "VTGDrugStateCommandlet.h"

#include "Combat/VTGCombatPresentation.h"
#include "Engine/Blueprint.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Components/CapsuleComponent.h"
#include "Misc/ScopeExit.h"
#include "Sound/SoundBase.h"
#include "NiagaraComponent.h"
#include "Containers/Ticker.h"
#include "UObject/UObjectIterator.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Combat/VTGCombatComponent.h"
#include "Combat/VTGCombatStatics.h"
#include "Combat/VTGComboTree.h"
#include "TimerManager.h"
#include "Combat/VTGPosture.h"
#include "Combat/VTGStateCue.h"
#include "Engine/DataTable.h"
#include "Misc/PackageName.h"
#include "NiagaraSystem.h"
#include "Save/VTGPlayerProgressComponent.h"
#include "UObject/SavePackage.h"
#include "UObject/UnrealType.h"
#include "VTGInstanceOverrides.h"

/** The private half of the drug state and the pump, so the regression can drive a frame itself. */
struct FVTGDrugStateRegression
{
	static void Frame(UVTGPlayerPresentationComponent *C, float Dt = 0.f)
	{
		C->UpdateDrugState();
		C->UpdateAuxPump(Dt);
	}
	static float CapturedBase(const UVTGPlayerPresentationComponent *C) { return C->BaseMaxHealth; }
	static void Charge(UVTGPlayerPresentationComponent *C, int32 Instance, bool bHeavy) { C->ChargeForAttack(Instance, bHeavy); }
	static int32 Resolve(UVTGPlayerPresentationComponent *C, const TArray<AActor *> &Targets) { return C->ResolveDischarge(Targets); }
	static void Arc(UVTGPlayerPresentationComponent *C, AActor *Causer, EVTGHitWeight W) { C->TryLeakageArc(Causer, W); }
	static double LastReaction(const UVTGPlayerPresentationComponent *C) { return C->LastHitReactionAt; }
	static void Damaged(UVTGPlayerPresentationComponent *C, float Damage, const UDamageType *Type, AActor *Causer)
	{
		C->HandleOwnerDamaged(C->GetOwner(), Damage, Type, nullptr, Causer);
	}
};

namespace DrugState
{
const TCHAR *PlayerBlueprint = TEXT("/Game/ThirdPerson/Blueprints/BP_Player_Sa");
const TCHAR *GameInstanceBlueprint = TEXT("/Game/ThirdPerson/GameInstance/BP_VTG_GameInstance");

/** Read a numeric Blueprint variable the same way the component does. */
float Number(const UObject *O, const TCHAR *Name)
{
	const auto *P = FindFProperty<FNumericProperty>(O->GetClass(), Name);
	check(P);
	const void *V = P->ContainerPtrToValuePtr<void>(O);
	return P->IsFloatingPoint() ? float(P->GetFloatingPointPropertyValue(V)) : float(P->GetSignedIntPropertyValue(V));
}
void SetNumber(UObject *O, const TCHAR *Name, float Value)
{
	auto *P = FindFProperty<FNumericProperty>(O->GetClass(), Name);
	check(P);
	void *V = P->ContainerPtrToValuePtr<void>(O);
	if (P->IsInteger())
		P->SetIntPropertyValue(V, int64(FMath::RoundToInt(Value)));
	else
		P->SetFloatingPointPropertyValue(V, Value);
}
void SetLeashed(UObject *GI, FName Flag, bool Value)
{
	auto *P = FindFProperty<FBoolProperty>(GI->GetClass(), Flag);
	checkf(P, TEXT("the GameInstance has no '%s' - the drug state reads nothing and she stays medicated"),
	       *Flag.ToString());
	P->SetPropertyValue_InContainer(GI, Value);
}

/** Every SaveGame property on a class, by name - what a save file would carry away from it. */
TArray<FString> SaveGameProperties(const UClass *Class)
{
	TArray<FString> Names;
	for (TFieldIterator<FProperty> It(Class); It; ++It)
		if (It->HasAnyPropertyFlags(CPF_SaveGame))
			Names.Add(It->GetName());
	Names.Sort();
	return Names;
}

int32 Inspect()
{
	auto *BP = LoadObject<UBlueprint>(nullptr, PlayerBlueprint);
	check(BP);
	const auto *Pawn = Cast<AActor>(BP->GeneratedClass->GetDefaultObject());
	check(Pawn);
	// A Blueprint's components live on its construction script, not on the class default object, and
	// what an instance really derives from is its archetype - see VTGInstanceOverrides.
	const UVTGPlayerPresentationComponent *C = nullptr;
	for (UActorComponent *Template : VTGInstanceOverrides::EffectiveTemplates(BP->GeneratedClass))
		if (auto *Found = Cast<UVTGPlayerPresentationComponent>(Template))
			C = Found;
	checkf(C, TEXT("BP_Player_Sa has no VTGPlayerPresentation component"));
	const float Base = Number(Pawn, TEXT("MaxHealth_Normal"));
	const int32 Rusty = FMath::Clamp(C->RawRustyHearts, 0, 7);
	const float Effective = Base * float(8 - Rusty) / 8.f;
	UE_LOG(LogTemp, Display, TEXT("DRUG INSPECT flag='%s' penalty=%d rustyHearts=%d rustTexture=%s"),
	       *C->LeashedFlagName.ToString(), C->bRawHealthPenalty ? 1 : 0, C->RawRustyHearts,
	       *GetNameSafe(C->HeartRusty));
	UE_LOG(LogTemp, Display, TEXT("DRUG INSPECT baseMax=%.1f perHeart=%.2f rawMax=%.1f rawLoses=%.1f (%.0f%%)"), Base,
	       Base / 8.f, Effective, Base - Effective, 100.f * (Base - Effective) / FMath::Max(1.f, Base));
	UE_LOG(LogTemp, Display, TEXT("DRUG INSPECT progressComponentSaves=[%s]"),
	       *FString::Join(SaveGameProperties(UVTGPlayerProgressComponent::StaticClass()), TEXT(", ")));
	const FVTGStateCueRow *Cue =
	    C->LeakageCue.DataTable ? C->LeakageCue.DataTable->FindRow<FVTGStateCueRow>(C->LeakageCue.RowName, TEXT("leak"), false)
	                            : nullptr;
	UE_LOG(LogTemp, Display, TEXT("PUMP INSPECT enabled=%d max=%.0f normal=%.0f heavy=%.0f dodge=%.0f"),
	       C->bAuxPumpEnabled ? 1 : 0, C->MaxCharge, C->NormalHitCharge, C->HeavyHitCharge, C->PerfectDodgeCharge);
	for (const bool bLeashed : {false, true})
	{
		const float Decay = bLeashed ? C->LeashedLeakageDecayPerSecond : C->LeakageDecayPerSecond;
		UE_LOG(LogTemp, Display, TEXT("PUMP INSPECT %s grace=%.1fs decay=%.1f/s soFullLasts=%.1fs"),
		       bLeashed ? TEXT("LEASHED") : TEXT("RAW"), C->LeakageGraceSeconds, Decay,
		       Decay > 0.f ? C->LeakageGraceSeconds + C->MaxCharge / Decay : -1.f);
	}
	UE_LOG(LogTemp, Display, TEXT("PUMP INSPECT leakageCue=%s row=%s present=%d effect=%s sound=%s"),
	       *GetNameSafe(C->LeakageCue.DataTable), *C->LeakageCue.RowName.ToString(), Cue != nullptr,
	       Cue ? *Cue->Effect.ToString() : TEXT("-"), Cue ? *Cue->Sound.ToString() : TEXT("-"));
	// How many hits each route needs. The point is the shape, not the number: if a fight is shorter
	// than this, the reward never arrives and the knobs above are what to move.
	if (C->NormalHitCharge > 0.f)
		UE_LOG(LogTemp, Display, TEXT("PUMP INSPECT fills in %d normal hits, or %d heavy, or %d perfect dodges"),
		       FMath::CeilToInt(C->MaxCharge / C->NormalHitCharge),
		       C->HeavyHitCharge > 0.f ? FMath::CeilToInt(C->MaxCharge / C->HeavyHitCharge) : -1,
		       C->PerfectDodgeCharge > 0.f ? FMath::CeilToInt(C->MaxCharge / C->PerfectDodgeCharge) : -1);
	UE_LOG(LogTemp, Display, TEXT("PUMP INSPECT discharge radius=%.0fcm posture=%.0f damage=%.0f type=%s hitStop=%.2fs punch=%.1f"),
	       C->DischargeRadius, C->DischargePosture, C->DischargeDamage, *GetNameSafe(C->DischargeDamageType.Get()),
	       C->DischargeHitStop, C->DischargeCameraPunch);
	UE_LOG(LogTemp, Display, TEXT("PUMP INSPECT shake discharge=%s x%.2f, finisher=%s x%.2f"),
	       *C->DischargeShake.ToSoftObjectPath().GetAssetName(), C->DischargeShakeScale,
	       *C->HeavyLandedShake.ToSoftObjectPath().GetAssetName(), C->HeavyLandedShakeScale);
	UE_LOG(LogTemp, Display, TEXT("PUMP INSPECT arc on=%d posture=%.0f damage=%.0f hitStop=%.2fs"), C->bLeakageArc ? 1 : 0, C->ArcPosture,
	       C->ArcDamage, C->ArcHitStop);
	for (const FDataTableRowHandle *Handle : {&C->DischargeCue, &C->ShockedCue, &C->ArcCue})
	{
		const FVTGStateCueRow *Row =
		    Handle->DataTable ? Handle->DataTable->FindRow<FVTGStateCueRow>(Handle->RowName, TEXT("pump"), false) : nullptr;
		UE_LOG(LogTemp, Display, TEXT("PUMP INSPECT cue row=%s present=%d effect=%s sound=%s seconds=%.2f flicker=%.2f follow=%d"),
		       *Handle->RowName.ToString(), Row != nullptr, Row ? *Row->Effect.ToString() : TEXT("-"),
		       Row ? *Row->Sound.ToString() : TEXT("-"), Row ? Row->Seconds : 0.f, Row ? Row->FlickerInterval : 0.f,
		       Row ? Row->bFollow : 0);
	}
	// How many bursts break each kind of enemy from full, with nothing else hitting it.
	if (const auto *Types = LoadObject<UDataTable>(nullptr, TEXT("/Game/Characters/DT_EnemyTypes")))
		for (const auto &Pair : Types->GetRowMap())
		{
			const auto *Type = reinterpret_cast<const FVTGEnemyTypeRow *>(Pair.Value);
			if (Type->Break != EVTGPostureBreak::None && Type->MaxPosture > 0.f && C->DischargePosture > 0.f)
				UE_LOG(LogTemp, Display, TEXT("PUMP INSPECT %s: posture %.0f (+armor %.0f) -> %d discharges, or %d arcs"),
				       *Pair.Key.ToString(), Type->MaxPosture, Type->MaxArmor,
				       FMath::CeilToInt((Type->MaxPosture + Type->MaxArmor) / C->DischargePosture),
				       C->ArcPosture > 0.f ? FMath::CeilToInt((Type->MaxPosture + Type->MaxArmor) / C->ArcPosture) : -1);
		}
	return 0;
}

/** Seed the pump's rows in DT_CombatStateCues if they are not there. Never touches one that is. */
int32 ApplyCues()
{
	auto *Cues = LoadObject<UDataTable>(nullptr, TEXT("/Game/Characters/DT_CombatStateCues"));
	check(Cues);
	const TCHAR *Vfx = TEXT("/Game/VFX/SlashTrail_SoftTofu/Niagara/AuxPumpElectrictyLeakage/");
	auto Effect = [&](const TCHAR *Name)
	{
		return TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(FString::Printf(TEXT("%s%s.%s"), Vfx, Name, Name)));
	};
	auto Sound = [&](const TCHAR *Name)
	{
		return TSoftObjectPtr<USoundBase>(FSoftObjectPath(FString::Printf(TEXT("/Game/SFX/Combat/%s.%s"), Name, Name)));
	};
	struct FSeed
	{
		FName Row;
		FVTGStateCueRow Cue;
	};
	TArray<FSeed> Seeds;
	// Follows her, no Seconds: the leakage lasts until something spends or drains it, and
	// PlayStateCueKept hands the component the pieces to stop when that happens.
	FSeed &Leak = Seeds.AddDefaulted_GetRef();
	Leak.Row = TEXT("AuxPumpLeakage");
	Leak.Cue.Effect = Effect(TEXT("NS_Sa_ElectrictyCharged"));
	Leak.Cue.Sound = Sound(TEXT("SFX_AuxPumpLeakageReady_Combat"));  // fades with LeakageFadeOutSeconds
	Leak.Cue.bFollow = true;
	// The burst happens where she stood, once. Not attached, so a dodge carrying her on does not drag
	// the ring along with her.
	FSeed &Burst = Seeds.AddDefaulted_GetRef();
	Burst.Row = TEXT("AuxPumpDischarge");
	Burst.Cue.Effect = Effect(TEXT("NS_Sa_ElectrictyDischarge"));
	Burst.Cue.Sound = Sound(TEXT("LeakageAttack"));
	Burst.Cue.bFollow = false;
	// On each enemy the burst reached: the large hit, on them and moving with them.
	FSeed &Shock = Seeds.AddDefaulted_GetRef();
	Shock.Row = TEXT("AuxPumpShocked");
	Shock.Cue.Effect = Effect(TEXT("NS_ElectricHit_Large"));
	Shock.Cue.bFollow = true;
	Shock.Cue.Seconds = 1.f;  // the system loops: crackle a while, then stop
	// On the attacker an arc stung: the small hit. Where it plays is the component's (ArcSparkPoint),
	// so Socket/Offset/follow on this row are not read.
	FSeed &Arc = Seeds.AddDefaulted_GetRef();
	Arc.Row = TEXT("AuxPumpArc");
	Arc.Cue.Effect = Effect(TEXT("NS_ElectricHit_Small"));
	Arc.Cue.Sound = Sound(TEXT("ElectrictyLeaked_Cue"));
	// The system is one instant flash: replayed so it flickers, and over sooner than the burst's.
	Arc.Cue.Seconds = .6f;
	Arc.Cue.FlickerInterval = .12f;

	int32 Added = 0;
	for (FSeed &Seed : Seeds)
	{
		if (auto *Existing = Cues->FindRow<FVTGStateCueRow>(Seed.Row, TEXT("seed"), false))
		{
			// An existing row only gets the cells that are still empty - a value someone typed is theirs.
			int32 Filled = 0;
			auto Fill = [&](auto &Cell, const auto &Value, bool bEmpty, const TCHAR *What)
			{
				if (!bEmpty)
					return;
				Cell = Value;
				++Filled;
				UE_LOG(LogTemp, Display, TEXT("PUMP CUES row %s: %s filled"), *Seed.Row.ToString(), What);
			};
			Fill(Existing->Effect, Seed.Cue.Effect, Existing->Effect.IsNull() && !Seed.Cue.Effect.IsNull(), TEXT("Effect"));
			Fill(Existing->Sound, Seed.Cue.Sound, Existing->Sound.IsNull() && !Seed.Cue.Sound.IsNull(), TEXT("Sound"));
			Fill(Existing->Seconds, Seed.Cue.Seconds, Existing->Seconds == 0.f && Seed.Cue.Seconds > 0.f, TEXT("Seconds"));
			Fill(Existing->FlickerInterval, Seed.Cue.FlickerInterval,
			     Existing->FlickerInterval == 0.f && Seed.Cue.FlickerInterval > 0.f, TEXT("FlickerInterval"));
			if (!Filled)
				UE_LOG(LogTemp, Display, TEXT("PUMP CUES row %s already complete - left alone"), *Seed.Row.ToString());
			Added += Filled;
			continue;
		}
		Cues->AddRow(Seed.Row, Seed.Cue);
		++Added;
		UE_LOG(LogTemp, Display, TEXT("PUMP CUES row %s added"), *Seed.Row.ToString());
	}
	if (!Added)
		return 0;
	Cues->MarkPackageDirty();
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;
	Args.SaveFlags = SAVE_NoError;
	check(UPackage::SavePackage(Cues->GetOutermost(), Cues,
	                            *FPackageName::LongPackageNameToFilename(Cues->GetOutermost()->GetName(),
	                                                                     FPackageName::GetAssetPackageExtension()),
	                            Args));
	return 0;
}

int32 Tests()
{
	TGuardValue<bool> Scripts(GAllowActorScriptExecutionInEditor, true);
	auto *BP = LoadObject<UBlueprint>(nullptr, PlayerBlueprint);
	auto *GIBP = LoadObject<UBlueprint>(nullptr, GameInstanceBlueprint);
	check(BP && GIBP);
	auto Init = UWorld::InitializationValues()
	                .AllowAudioPlayback(false)
	                .CreatePhysicsScene(true)
	                .CreateNavigation(false)
	                .CreateAISystem(false)
	                .ShouldSimulatePhysics(false)
	                .SetTransactional(false);
	auto *World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("DrugStateTest"), nullptr, true,
	                                  ERHIFeatureLevel::Num, &Init);
	auto &Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	// Her own GameInstance class, not a bare one: the flag's name is part of what this checks, so
	// renaming "Leashed?" on the Blueprint has to fail here rather than silently stop the penalty.
	auto *GI = NewObject<UGameInstance>(GEngine, GIBP->GeneratedClass);
	World->SetGameInstance(GI);
	Context.OwningGameInstance = GI;
	check(World->SetGameMode(FURL(nullptr, TEXT("/Engine/Maps/Entry?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute)));
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto *Player = World->SpawnActor<ACharacter>(BP->GeneratedClass, FTransform::Identity, Spawn);
	check(Player);
	auto *C = Player->FindComponentByClass<UVTGPlayerPresentationComponent>();
	check(C);

	int32 Fail = 0;
	auto Expect = [&](bool OK, const TCHAR *What)
	{
		Fail += !OK;
		UE_LOG(LogTemp, Display, TEXT("DRUG TEST %s: %s"), OK ? TEXT("PASS") : TEXT("FAIL"), What);
	};
	auto Near = [](float A, float B) { return FMath::IsNearlyEqual(A, B, .51f); };
	auto Max = [&] { return Number(Player, TEXT("MaxHealth_Normal")); };
	auto Health = [&] { return Number(Player, TEXT("Health")); };
	auto Frame = [&] { FVTGDrugStateRegression::Frame(C); };

	// The authored maximum, read before anything has run. Everything below is derived from it, so
	// retuning her health retunes the test instead of turning it into a false alarm.
	const float Base = Max();
	const int32 Rusty = FMath::Clamp(C->RawRustyHearts, 0, 7);
	const float RawMax = Base * float(8 - Rusty) / 8.f;
	Expect(Base > 0.f, TEXT("BP_Player_Sa has an authored MaxHealth_Normal"));
	Expect(C->bRawHealthPenalty && Rusty > 0, TEXT("the RAW penalty is on by default"));

	// --- medicated ------------------------------------------------------------------------------
	SetLeashed(GI, C->LeashedFlagName, true);
	Frame();
	Expect(C->IsLeashed(), TEXT("LEASHED is read off the GameInstance"));
	Expect(C->GetRustyHeartCount() == 0, TEXT("LEASHED rusts no hearts"));
	Expect(Near(Max(), Base), TEXT("LEASHED leaves MaxHealth_Normal alone"));
	Expect(Near(FVTGDrugStateRegression::CapturedBase(C), Base), TEXT("the authored maximum is captured once"));

	// --- off her medication ---------------------------------------------------------------------
	SetNumber(Player, TEXT("Health"), Base);
	SetLeashed(GI, C->LeashedFlagName, false);
	Frame();
	Expect(C->GetRustyHeartCount() == Rusty, TEXT("RAW rusts RawRustyHearts hearts"));
	Expect(Near(Max(), RawMax), TEXT("RAW lowers MaxHealth_Normal by the rusted hearts' share"));
	Expect(Near(Health(), RawMax), TEXT("health above the new ceiling comes down to it"));
	Expect(Near(C->GetBaseMaxHealth(), Base), TEXT("the hearts are still told the authored maximum"));

	// Staying RAW must not take another quarter off: the base is captured, never re-read.
	Frame();
	Frame();
	Expect(Near(Max(), RawMax), TEXT("staying RAW does not compound the penalty"));
	Expect(Near(C->GetBaseMaxHealth(), Base), TEXT("the captured base survives repeated applies"));

	// The save coordinator's last act when a slot loads is a raw write of Health with no clamp of
	// its own. Nothing orders that against the drug state, so the next frame has to catch it.
	SetNumber(Player, TEXT("Health"), Base);
	Expect(Near(Health(), Base), TEXT("a loaded save can put health above the RAW ceiling"));
	Frame();
	Expect(Near(Health(), RawMax), TEXT("the next frame brings a loaded save's health back under it"));

	// --- back on her medication -------------------------------------------------------------------
	const float Hurt = RawMax * .5f;
	SetNumber(Player, TEXT("Health"), Hurt);
	SetLeashed(GI, C->LeashedFlagName, true);
	Frame();
	Expect(Near(Max(), Base), TEXT("LEASHED gives the rusted hearts back"));
	Expect(Near(Health(), Hurt), TEXT("coming off RAW heals nothing by itself"));

	// --- the penalty can be turned off entirely ---------------------------------------------------
	C->bRawHealthPenalty = false;
	SetLeashed(GI, C->LeashedFlagName, false);
	Frame();
	Expect(C->GetRustyHeartCount() == 0 && Near(Max(), Base), TEXT("bRawHealthPenalty off costs RAW nothing"));
	C->bRawHealthPenalty = true;

	// A world with no Leashed? at all must read as medicated: a missing variable has to cost the
	// player nothing, or it would look like a bug in the health bar rather than a missing hookup.
	World->SetGameInstance(NewObject<UGameInstance>(GEngine));
	Expect(C->IsLeashed(), TEXT("a GameInstance without the flag reads as medicated"));
	World->SetGameInstance(GI);

	// --- the testing override (VTG.DrugOverride, the Vertigo menu's Drug State radio) --------------
	{
		IConsoleVariable *Override = IConsoleManager::Get().FindConsoleVariable(TEXT("VTG.DrugOverride"));
		Expect(Override != nullptr, TEXT("VTG.DrugOverride exists"));
		if (Override)
		{
			const int32 Was = Override->GetInt();
			auto *Flag = FindFProperty<FBoolProperty>(GI->GetClass(), C->LeashedFlagName);
			check(Flag);
			Expect(Was == -1 && UVTGPlayerPresentationComponent::GetDrugOverride() == INDEX_NONE,
			       TEXT("the override is off by default"));
			SetLeashed(GI, C->LeashedFlagName, true);
			Frame(); // settle on the save's LEASHED first, so forcing RAW is a real change
			Override->Set(0, ECVF_SetByConsole);
			Frame();
			Expect(!C->IsLeashed() && C->GetRustyHeartCount() == Rusty && Near(Max(), RawMax),
			       TEXT("forcing RAW rusts her hearts over a LEASHED save"));
			Expect(Flag->GetPropertyValue_InContainer(GI), TEXT("forcing RAW never writes Leashed?, so a save keeps the real choice"));
			SetLeashed(GI, C->LeashedFlagName, false);
			Override->Set(1, ECVF_SetByConsole);
			Frame();
			Expect(C->IsLeashed() && Near(Max(), Base), TEXT("forcing LEASHED gives them back over a RAW save"));
			Expect(!Flag->GetPropertyValue_InContainer(GI), TEXT("forcing LEASHED never writes Leashed? either"));
			Override->Set(7, ECVF_SetByConsole);
			Expect(UVTGPlayerPresentationComponent::GetDrugOverride() == INDEX_NONE, TEXT("a value other than 0 or 1 is no override"));
			Override->Set(-1, ECVF_SetByConsole);
			Frame();
			Expect(!C->IsLeashed() && Near(Max(), RawMax), TEXT("clearing the override follows the save again"));
			Override->Set(Was, ECVF_SetByConsole);
			SetLeashed(GI, C->LeashedFlagName, true);
			Frame();
		}
	}

	// --- what the save file is allowed to keep ----------------------------------------------------
	//
	// UVTGPlayerProgressComponent serialises every SaveGame property it has, by design - its own
	// comment invites new ones. That makes it the one place where adding a field silently puts it in
	// the save, so the set is pinned here. A new stat that really should persist updates this list;
	// a combat resource that must not (the AuxPump charge) fails this test instead of shipping.
	const TArray<FString> Expected{TEXT("Counters"), TEXT("Flags"), TEXT("Health"), TEXT("MaxHealth")};
	const TArray<FString> Actual = SaveGameProperties(UVTGPlayerProgressComponent::StaticClass());
	Expect(Actual == Expected, TEXT("UVTGPlayerProgressComponent saves exactly the four known stats"));
	if (Actual != Expected)
		UE_LOG(LogTemp, Warning, TEXT("DRUG TEST   saved now: [%s]"), *FString::Join(Actual, TEXT(", ")));

	// Combat state lives on the presentation component precisely because nothing serialises it: the
	// save coordinator only ever reads the progress component, the GameInstance's own variables and
	// IVTGSaveable actors. A SaveGame flag here would quietly put per-fight state into a save file.
	const TArray<FString> None = SaveGameProperties(UVTGPlayerPresentationComponent::StaticClass());
	Expect(None.IsEmpty(), TEXT("UVTGPlayerPresentationComponent saves nothing"));
	if (!None.IsEmpty())
		UE_LOG(LogTemp, Warning, TEXT("DRUG TEST   saved now: [%s]"), *FString::Join(None, TEXT(", ")));

	// =============================================================================================
	//  AuxPump
	// =============================================================================================
	SetLeashed(GI, C->LeashedFlagName, true);
	Frame();
	auto Charge = [&] { return C->GetAuxPumpCharge(); };
	// A world built by hand never runs the game tick, so move its clock the way the pump reads it.
	auto Advance = [&](float Seconds)
	{
		++GFrameCounter;
		World->TimeSeconds += Seconds;
		FVTGDrugStateRegression::Frame(C, Seconds);
	};
	// A hit names the montage instance it came from. Driving that directly is the only way to say
	// "the same swing again" without a character actually mid-montage in a world with no game tick.
	auto Land = [&](int32 Instance, bool bHeavy = false) { FVTGDrugStateRegression::Charge(C, Instance, bHeavy); };

	// The rules need a pump that takes more than one hit to fill. A MaxCharge tuned down for a quick
	// playtest (one hit fills it) is a fine setting and not a broken rule, so the test lifts it on its own
	// instance rather than failing - and says so.
	const float Fattest = FMath::Max3(C->NormalHitCharge, C->HeavyHitCharge, C->PerfectDodgeCharge);
	if (C->MaxCharge < 4.f * Fattest)
	{
		UE_LOG(LogTemp, Display, TEXT("DRUG TEST note: MaxCharge is %.0f in the blueprint; testing the rules with %.0f"),
		       C->MaxCharge, 4.f * Fattest);
		C->MaxCharge = 4.f * Fattest;
	}
	C->ResetAuxPump();
	Expect(Charge() == 0.f && !C->IsLeaking(), TEXT("the pump starts empty and quiet"));

	Land(1);
	Expect(FMath::IsNearlyEqual(Charge(), C->NormalHitCharge), TEXT("a landed hit charges the pump"));
	C->ResetAuxPump();
	Land(1, true);
	Expect(FMath::IsNearlyEqual(Charge(), C->HeavyHitCharge), TEXT("a heavy hit charges more"));

	// One attack, two damage windows: a montage may carry two Notify_Damage and each reaches here.
	C->ResetAuxPump();
	Land(7);
	const float Before = Charge();
	Land(7);
	Expect(FMath::IsNearlyEqual(Charge(), Before), TEXT("a second damage window on one attack charges nothing"));
	Land(8);
	Expect(Charge() > Before, TEXT("the next attack charges again"));

	// The wiring the game actually uses: PlayMeleeHitFeedback calls this, and it finds the instance
	// and the weight off her combat component rather than being told.
	C->ResetAuxPump();
	C->NoteAttackLanded();
	Expect(Charge() > 0.f, TEXT("NoteAttackLanded charges without being told the attack"));

	// Filling it starts the leakage, once, and the delegate says which day it is.
	auto *Heard = NewObject<UVTGLeakageListener>();
	Heard->AddToRoot();
	C->OnElectricalLeakageReady.AddDynamic(Heard, &UVTGLeakageListener::HandleReady);
	C->OnElectricalLeakageLost.AddDynamic(Heard, &UVTGLeakageListener::HandleLost);
	C->ResetAuxPump();
	C->AddAuxPumpCharge(C->MaxCharge * 10.f);
	Expect(FMath::IsNearlyEqual(Charge(), C->MaxCharge), TEXT("the charge never passes MaxCharge"));
	Expect(C->IsLeaking() && Heard->Ready == 1, TEXT("filling it starts the leakage once"));
	Expect(Heard->bLastLeashed && Heard->bLastFirst, TEXT("the leakage reports the drug state and the first time"));
	C->AddAuxPumpCharge(C->MaxCharge);
	Expect(Heard->Ready == 1, TEXT("hitting again while it leaks does not announce it twice"));

	// Grace first, then it drains. Topping up while leaking must not push the drain back.
	const float Grace = C->LeakageGraceSeconds, Decay = C->GetLeakageDecayPerSecond();
	Expect(Decay > 0.f && Grace > 0.f, TEXT("the leakage both waits and drains by default"));
	Expect(Decay == C->LeashedLeakageDecayPerSecond, TEXT("LEASHED drains at LeashedLeakageDecayPerSecond"));
	Expect(C->LeashedLeakageDecayPerSecond < C->LeakageDecayPerSecond,
	       TEXT("LEASHED drains slower than RAW - a perfect dodge is harder to come by than a hit"));
	Advance(Grace * .5f);
	Expect(FMath::IsNearlyEqual(Charge(), C->MaxCharge), TEXT("the pump does not drain inside the grace"));
	Advance(Grace);
	Expect(Charge() < C->MaxCharge, TEXT("it drains once the grace has run out"));
	Advance(C->MaxCharge / Decay + Grace);
	Expect(Charge() == 0.f && !C->IsLeaking() && Heard->Lost == 1, TEXT("draining away ends the leakage once"));

	// Charging never drains - only a full pump does.
	C->ResetAuxPump();
	C->AddAuxPumpCharge(C->MaxCharge * .5f);
	const float Half = Charge();
	Advance(Grace * 4.f);
	Expect(FMath::IsNearlyEqual(Charge(), Half), TEXT("a pump that is still filling never drains"));

	// A fight ending, and a death, both empty it.
	auto SetFlag = [&](const TCHAR *Name, bool Value)
	{
		auto *P = FindFProperty<FBoolProperty>(Player->GetClass(), Name);
		check(P);
		P->SetPropertyValue_InContainer(Player, Value);
	};
	SetFlag(TEXT("InCombat"), true);
	Advance(0.f);
	C->AddAuxPumpCharge(C->MaxCharge);
	Expect(C->IsLeaking(), TEXT("she can fill the pump in a fight"));
	SetFlag(TEXT("InCombat"), false);
	Advance(0.f);
	Expect(Charge() == 0.f && !C->IsLeaking(), TEXT("the end of a fight empties the pump"));

	SetFlag(TEXT("InCombat"), true);
	Advance(0.f);
	C->AddAuxPumpCharge(C->MaxCharge);
	SetNumber(Player, TEXT("Health"), 0.f);
	Advance(0.f);
	Expect(Charge() == 0.f && !C->IsLeaking(), TEXT("dying empties the pump"));
	SetNumber(Player, TEXT("Health"), RawMax);
	SetFlag(TEXT("InCombat"), false);
	Advance(0.f);

	// A change of pill is a change of what the charge is for, so it does not carry across one.
	SetFlag(TEXT("InCombat"), true);
	Advance(0.f);
	C->AddAuxPumpCharge(C->MaxCharge * .5f);
	Expect(Charge() > 0.f, TEXT("the pump holds a charge across frames"));
	SetLeashed(GI, C->LeashedFlagName, false);
	Advance(0.f);
	Expect(Charge() == 0.f, TEXT("changing pill empties the pump"));
	Expect(C->GetLeakageDecayPerSecond() == C->LeakageDecayPerSecond, TEXT("RAW drains at LeakageDecayPerSecond"));
	SetLeashed(GI, C->LeashedFlagName, true);
	Advance(0.f);

	// Turning it off has to take any leakage down with it, or its effects hang on her forever.
	C->AddAuxPumpCharge(C->MaxCharge);
	Expect(C->IsLeaking(), TEXT("it leaks again after the reset"));
	C->bAuxPumpEnabled = false;
	Advance(0.f);
	Expect(Charge() == 0.f && !C->IsLeaking(), TEXT("bAuxPumpEnabled off stops and empties it"));
	C->AddAuxPumpCharge(C->MaxCharge);
	Expect(Charge() == 0.f, TEXT("bAuxPumpEnabled off refuses new charge"));
	C->bAuxPumpEnabled = true;

	// =============================================================================================
	//  Discharge and Leakage Arc
	// =============================================================================================
	C->OnElectricalDischarge.AddDynamic(Heard, &UVTGLeakageListener::HandleDischarge);
	auto Fill = [&]
	{
		C->ResetAuxPump();
		C->AddAuxPumpCharge(C->MaxCharge);
	};
	SetFlag(TEXT("InCombat"), true);

	// --- RAW: the next landed hit spends it -----------------------------------------------------------
	SetLeashed(GI, C->LeashedFlagName, false);
	Advance(0.f);
	C->ResetAuxPump();
	C->AddAuxPumpCharge(C->MaxCharge - C->NormalHitCharge);
	Land(200);
	Expect(C->IsLeaking(), TEXT("RAW: the swing that fills the pump starts the leakage"));
	const int32 LostBefore = Heard->Lost;
	Land(200);
	Expect(C->IsLeaking() && Heard->Discharges == 0, TEXT("RAW: that same swing's second damage window does not spend it"));
	Land(201);
	Expect(Heard->Discharges == 1 && !Heard->bLastLeashed, TEXT("RAW: the next landed hit discharges"));
	Expect(!C->IsLeaking() && Charge() == 0.f, TEXT("RAW: the discharge empties the pump"));
	Expect(Heard->Lost == LostBefore, TEXT("a spent leakage is never announced as lost"));
	Expect(Heard->LastTargets == 0, TEXT("a discharge with nobody in reach hits nobody"));
	Land(202);
	Expect(FMath::IsNearlyEqual(Charge(), C->NormalHitCharge), TEXT("after the discharge, hits charge it again from empty"));

	Fill();
	C->SetDodgeInvincible(true);
	C->TryPerfectDodge();
	Expect(C->IsLeaking() && Heard->Discharges == 1, TEXT("RAW: a perfect dodge does not spend it"));
	C->SetDodgeInvincible(false);

	// --- LEASHED: the next perfect dodge spends it ------------------------------------------------------
	SetLeashed(GI, C->LeashedFlagName, true);
	Advance(0.f);
	Fill();
	Land(300);
	Expect(C->IsLeaking() && Heard->Discharges == 1, TEXT("LEASHED: a landed hit does not spend it"));
	C->SetDodgeInvincible(true);
	C->TryPerfectDodge();
	Expect(Heard->Discharges == 2 && Heard->bLastLeashed, TEXT("LEASHED: a perfect dodge discharges"));
	Expect(!C->IsLeaking() && Charge() == 0.f, TEXT("LEASHED: the discharge empties the pump"));
	C->SetDodgeInvincible(false);
	Expect(C->TriggerElectricalDischarge() == 0 && Heard->Discharges == 2, TEXT("nothing discharges without a leakage"));

	// --- who the burst reaches ------------------------------------------------------------------------
	auto *EnemyTypes = LoadObject<UDataTable>(nullptr, TEXT("/Game/Characters/DT_EnemyTypes"));
	check(EnemyTypes);
	auto Dummy = [&](FVector At)
	{
		auto *A = World->SpawnActor<ACharacter>(ACharacter::StaticClass(), FTransform(At), Spawn);
		check(A);
		auto *Bar = NewObject<UVTGPostureComponent>(A);
		Bar->EnemyType.DataTable = EnemyTypes;
		Bar->EnemyType.RowName = TEXT("Human");
		Bar->RegisterComponent();
		// The bar fills on first use; nothing has touched it yet in a world that never began play.
		Bar->ApplyPosture(0.f);
		return Bar;
	};
	struct FPlayed
	{
		AActor *On;
		FName Row;
		FVector At;
	};
	TArray<FPlayed> Played;
	const FDelegateHandle Listening = UVTGStateCues::OnPlayed.AddLambda([&](AActor *On, FName Row, FVector At)
	                                                                    { Played.Add({On, Row, At}); });
	ON_SCOPE_EXIT { UVTGStateCues::OnPlayed.Remove(Listening); };
	auto PlayedOn = [&](AActor *On, FName Row)
	{
		const FPlayed *Found = Played.FindByPredicate([&](const FPlayed &P) { return P.On == On && P.Row == Row; });
		return Found;
	};
	UVTGPostureComponent *A = Dummy(FVector(150.f, 0.f, 0.f)), *B = Dummy(FVector(-150.f, 0.f, 0.f));
	Played.Reset();
	const float Full = A->GetMaxPosture();
	Expect(Full > C->DischargePosture + 3.f * C->ArcPosture, TEXT("a Human's posture outlasts one burst and three arcs"));
	const int32 Reached = FVTGDrugStateRegression::Resolve(C, {A->GetOwner(), A->GetOwner(), B->GetOwner(), Player, nullptr});
	Expect(Reached == 2, TEXT("the burst reaches each enemy once and never her"));
	Expect(FMath::IsNearlyEqual(A->GetPosture(), Full - C->DischargePosture) &&
	           FMath::IsNearlyEqual(B->GetPosture(), Full - C->DischargePosture),
	       TEXT("the burst takes DischargePosture off each enemy it reaches"));
	Expect(PlayedOn(A->GetOwner(), C->ShockedCue.RowName) && PlayedOn(B->GetOwner(), C->ShockedCue.RowName),
	       TEXT("every enemy the burst reaches plays the shocked cue (the large hit)"));
	Expect(!PlayedOn(A->GetOwner(), C->ArcCue.RowName), TEXT("the burst never plays the arc's cue"));
	Expect(C->ShockedCue.RowName == TEXT("AuxPumpShocked") && C->ArcCue.RowName == TEXT("AuxPumpArc") &&
	           UVTGStateCues::HasContent(C->ShockedCue) && UVTGStateCues::HasContent(C->ArcCue),
	       TEXT("both hit cues point at seeded rows with something in them (-ApplyCues)"));
	Expect(!C->DischargeShake.IsNull() && C->DischargeShake.LoadSynchronous() != nullptr, TEXT("the discharge's camera shake exists"));
	Expect(C->DischargeShake != C->HeavyLandedShake || C->DischargeShakeScale > C->HeavyLandedShakeScale,
	       TEXT("the discharge shakes harder than a landed finisher"));
	{
		auto RowFor = [](const FDataTableRowHandle &H)
		{ return H.DataTable ? H.DataTable->FindRow<FVTGStateCueRow>(H.RowName, TEXT("t"), false) : nullptr; };
		const FVTGStateCueRow *Leak = RowFor(C->LeakageCue), *Burst = RowFor(C->DischargeCue), *Shock = RowFor(C->ShockedCue),
		                      *ArcRow = RowFor(C->ArcCue);
		Expect(Leak && Burst && Shock && ArcRow, TEXT("all four pump rows exist"));
		if (Leak && Burst && Shock && ArcRow)
		{
			Expect(!Leak->Sound.IsNull() && !Burst->Sound.IsNull() && !ArcRow->Sound.IsNull(),
			       TEXT("leakage, discharge and arc each have a sound"));
			Expect(Leak->Seconds == 0.f && C->LeakageFadeOutSeconds > 0.f,
			       TEXT("the leakage cue lasts until it is spent or drains, then fades rather than cuts"));
			Expect(Shock->Seconds > 0.f, TEXT("the burst's hit on an enemy stops on its own (the system loops)"));
			Expect(ArcRow->Seconds > 0.f && ArcRow->Seconds < Shock->Seconds,
			       TEXT("the arc's hit stops sooner than the burst's"));
			Expect(ArcRow->FlickerInterval > 0.f && ArcRow->FlickerInterval < ArcRow->Seconds,
			       TEXT("the arc's hit flickers more than once"));
		}
	}

	// --- the arc: a dodged blow stings whoever threw it ---------------------------------------------
	UVTGPostureComponent *D = Dummy(FVector(0.f, 150.f, 0.f));
	AActor *Thrower = D->GetOwner();
	auto Posture = [&] { return D->GetPosture(); };
	const float Start = D->GetMaxPosture();
	SetLeashed(GI, C->LeashedFlagName, false);
	Advance(0.f);
	C->SetDodgeInvincible(true);
	FVTGDrugStateRegression::Arc(C, Thrower, EVTGHitWeight::Normal);
	Expect(FMath::IsNearlyEqual(Posture(), Start), TEXT("no arc without a leakage"));
	Fill();
	FVTGDrugStateRegression::Arc(C, Thrower, EVTGHitWeight::Light);
	Expect(FMath::IsNearlyEqual(Posture(), Start), TEXT("a hazard's light tick never arcs"));
	Played.Reset();
	FVTGDrugStateRegression::Arc(C, Thrower, EVTGHitWeight::Normal);
	Expect(FMath::IsNearlyEqual(Posture(), Start - C->ArcPosture), TEXT("a dodged blow arcs ArcPosture into the attacker"));
	{
		const FPlayed *Spark = PlayedOn(Thrower, C->ArcCue.RowName);
		Expect(Spark && !PlayedOn(Thrower, C->ShockedCue.RowName), TEXT("the arc plays the arc's cue (the small hit), not the burst's"));
		// Her at the origin, the thrower 150 cm along +Y: the spark is on the thrower's near side,
		// one capsule radius toward her, level with her middle.
		float Radius = 0.f, HalfHeight = 0.f;
		Cast<ACharacter>(Thrower)->GetCapsuleComponent()->GetScaledCapsuleSize(Radius, HalfHeight);
		const FVector Her = Player->GetActorLocation(), Them = Thrower->GetActorLocation();
		const FVector SparkWant(Them.X, Them.Y - Radius * FMath::Sign(Them.Y - Her.Y),
		                       FMath::Clamp(Her.Z, Them.Z - HalfHeight, Them.Z + HalfHeight));
		Expect(Spark && Spark->At.Equals(SparkWant, 1.f), TEXT("the arc's spark lands on the attacker's side facing her, at her height"));
		// The flicker: the same small effect again every FlickerInterval until Seconds, all at the spark.
		const FVTGStateCueRow *ArcRow = C->ArcCue.DataTable->FindRow<FVTGStateCueRow>(C->ArcCue.RowName, TEXT("t"), false);
		UNiagaraSystem *Small = ArcRow ? ArcRow->Effect.LoadSynchronous() : nullptr;
		auto Copies = [&]
		{
			int32 N = 0;
			for (TObjectIterator<UNiagaraComponent> It; It; ++It)
				if (It->GetWorld() == World && It->GetAsset() == Small && It->GetComponentLocation().Equals(SparkWant, 1.f))
					++N;
			return N;
		};
		const int32 First = Copies();
		if (Small && First > 0)
		{
			for (float T = 0.f; T < ArcRow->Seconds + .2f; T += .02f)
				FTSTicker::GetCoreTicker().Tick(.02f);
			const int32 Want = FMath::CeilToInt(ArcRow->Seconds / ArcRow->FlickerInterval - KINDA_SMALL_NUMBER);
			Expect(Copies() == First - 1 + Want, *FString::Printf(TEXT("the arc's hit flickers %d times in %.2fs (saw %d)"), Want,
			                                                       ArcRow->Seconds, Copies() - First + 1));
		}
		else
			UE_LOG(LogTemp, Display, TEXT("DRUG TEST skip: no Niagara component in this world, flicker count not checked"));
	}
	FVTGDrugStateRegression::Arc(C, Thrower, EVTGHitWeight::Heavy);
	Expect(FMath::IsNearlyEqual(Posture(), Start - C->ArcPosture), TEXT("one dodge arcs once"));
	Expect(C->IsLeaking(), TEXT("an arc does not spend the leakage"));
	C->SetDodgeInvincible(true);
	FActorSpawnParameters Thrown = Spawn;
	Thrown.Instigator = Cast<APawn>(Thrower);
	AActor *Projectile = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Thrown);
	FVTGDrugStateRegression::Arc(C, Projectile, EVTGHitWeight::Normal);
	Expect(FMath::IsNearlyEqual(Posture(), Start - 2.f * C->ArcPosture), TEXT("a projectile's arc lands on whoever threw it"));

	// --- hit stop: the arc ~ a light blow, the burst a tier above her heaviest ---------------------------
	{
		float Lightest = TNumericLimits<float>::Max(), Heaviest = 0.f;
		if (const auto *Combat = Player->FindComponentByClass<UVTGCombatComponent>())
		{
			TArray<const UVTGComboTree *> Trees{Combat->DefaultTree};
			for (const auto &Pair : Combat->WeaponTrees)
				Trees.Add(Pair.Value);
			for (const UVTGComboTree *Tree : Trees)
				if (Tree)
					for (const FVTGAttackType &Type : Tree->AttackTypes)
						if (Type.HitStop > 0.f)
						{
							Lightest = FMath::Min(Lightest, Type.HitStop);
							Heaviest = FMath::Max(Heaviest, Type.HitStop);
						}
		}
		Expect(Heaviest > 0.f, TEXT("her combo trees carry hit stop"));
		Expect(C->DischargeHitStop > Heaviest, TEXT("the burst freezes longer than her heaviest blow"));
		Expect(C->ArcHitStop > 0.f && C->ArcHitStop <= Lightest, TEXT("the arc freezes about as long as a light blow, not more"));
		// Thaw anything earlier steps froze, then sting fresh.
		FTimerManager &Timers = World->GetTimerManager();
		auto TickTimers = [&](float Seconds)
		{
			++GFrameCounter;
			Timers.Tick(Seconds);
		};
		TickTimers(0.f);
		TickTimers(1.f);
		Thrower->CustomTimeDilation = 1.f;
		Player->CustomTimeDilation = 1.f;
		C->SetDodgeInvincible(true);
		FVTGDrugStateRegression::Arc(C, Thrower, EVTGHitWeight::Normal);
		Expect(Thrower->CustomTimeDilation < 1.f, TEXT("an arc freezes the attacker it stung"));
		Expect(Player->CustomTimeDilation == 1.f, TEXT("an arc never freezes her: she is mid-dodge"));
		TickTimers(0.f);
		TickTimers(C->ArcHitStop + .01f);
		Expect(Thrower->CustomTimeDilation == 1.f, TEXT("the arc's freeze ends after ArcHitStop"));
		// Overlapping freezes: a short one never thaws a long one early (a RAW burst on its punch).
		UVTGCombatStatics::ApplyHitStop(Thrower, .3f);
		UVTGCombatStatics::ApplyHitStop(Thrower, .05f);
		TickTimers(0.f);
		TickTimers(.1f);
		Expect(Thrower->CustomTimeDilation < 1.f, TEXT("a short freeze landing on a long one does not end it early"));
		UVTGCombatStatics::ApplyHitStop(Thrower, .4f);
		TickTimers(0.f);
		TickTimers(.25f);
		Expect(Thrower->CustomTimeDilation < 1.f, TEXT("a longer freeze extends one already running"));
		TickTimers(.2f);
		Expect(Thrower->CustomTimeDilation == 1.f, TEXT("the extended freeze ends when the longer one does"));
	}

	// --- a dodged blow is not a hit she took ------------------------------------------------------------
	auto *Strike = LoadClass<UDamageType>(nullptr, TEXT("/Game/Blueprints/Combat/DamageTypes/BP_DamageType_Strike.BP_DamageType_Strike_C"));
	check(Strike);
	++GFrameCounter;
	World->TimeSeconds += 5.f;
	C->SetDodgeInvincible(true);
	const double ReactedAt = FVTGDrugStateRegression::LastReaction(C);
	FVTGDrugStateRegression::Damaged(C, 10.f, Strike->GetDefaultObject<UDamageType>(), Thrower);
	Expect(FVTGDrugStateRegression::LastReaction(C) == ReactedAt, TEXT("a dodged blow plays no hit reaction"));
	Expect(FMath::IsNearlyEqual(Posture(), Start - 4.f * C->ArcPosture), TEXT("a dodged blow reaching her damage event arcs"));
	C->SetDodgeInvincible(false);
	FVTGDrugStateRegression::Damaged(C, 10.f, Strike->GetDefaultObject<UDamageType>(), Thrower);
	Expect(FVTGDrugStateRegression::LastReaction(C) != ReactedAt, TEXT("a blow she did not dodge still plays its reaction"));
	Expect(FMath::IsNearlyEqual(Posture(), Start - 4.f * C->ArcPosture), TEXT("a blow she did not dodge arcs nothing"));
	C->ResetAuxPump();
	SetFlag(TEXT("InCombat"), false);
	Advance(0.f);

	UE_LOG(LogTemp, Display, TEXT("DRUG TEST base=%.1f rawMax=%.1f perHeart=%.2f failures=%d"), Base, RawMax,
	       Base / 8.f, Fail);
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return Fail;
}
} // namespace DrugState

UVTGDrugStateCommandlet::UVTGDrugStateCommandlet()
{
	IsClient = false;
	IsServer = false;
	IsEditor = true;
	LogToConsole = true;
}

int32 UVTGDrugStateCommandlet::Main(const FString &Params)
{
	if (FParse::Param(*Params, TEXT("ApplyCues")))
		return DrugState::ApplyCues();
	if (FParse::Param(*Params, TEXT("Inspect")))
		return DrugState::Inspect();
	if (FParse::Param(*Params, TEXT("Tests")))
		return DrugState::Tests();
	DrugState::Inspect();
	return DrugState::Tests();
}
