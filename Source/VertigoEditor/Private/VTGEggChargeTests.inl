// Live tests for the Egg's charge, on a real spawned Egg. Included by VTGEggChargeCommandlet.cpp.

namespace VTGEggCharge
{
int32 Tests()
{
	TGuardValue<bool> Scripts(GAllowActorScriptExecutionInEditor, true);
	auto Init = UWorld::InitializationValues()
	                .AllowAudioPlayback(false)
	                .CreatePhysicsScene(true)
	                .CreateNavigation(false)
	                .CreateAISystem(false)
	                .ShouldSimulatePhysics(false)
	                .SetTransactional(false);
	auto* World =
	    UWorld::CreateWorld(EWorldType::Game, false, TEXT("EggChargeTest"), nullptr, true, ERHIFeatureLevel::Num, &Init);
	auto& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	auto* GI = NewObject<UGameInstance>();
	World->SetGameInstance(GI);
	Context.OwningGameInstance = GI;
	const FURL URL(nullptr, TEXT("/Engine/Maps/Entry?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
	check(World->SetGameMode(URL));
	// Begun play, so an actor spawned after this dispatches BeginPlay the way the game does.
	World->InitializeActorsForPlay(URL);
	World->BeginPlay();

	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* PlayerClass = LoadClass<ACharacter>(nullptr, TEXT("/Game/ThirdPerson/Blueprints/BP_Player_Sa.BP_Player_Sa_C"));
	auto* EggClass =
	    LoadClass<ACharacter>(nullptr, TEXT("/Game/Characters/Monster/SeaMonsterBoss/BP_SeaMonster_Egg.BP_SeaMonster_Egg_C"));
	check(PlayerClass && EggClass);
	auto* Hero = World->SpawnActor<ACharacter>(PlayerClass, FTransform::Identity, Spawn);
	auto* Subject = World->SpawnActor<ACharacter>(EggClass, FTransform(FVector(800.f, 0.f, 0.f)), Spawn);
	check(Hero && Subject);
	// GetPlayerPawn is how the component finds its target, so the test has to make that true.
	auto* Controller =
	    World->SpawnActor<APlayerController>(APlayerController::StaticClass(), FTransform::Identity, Spawn);
	check(Controller);
	Controller->Possess(Hero);
	check(UGameplayStatics::GetPlayerPawn(World, 0) == Hero);

	auto* Charge = Subject->FindComponentByClass<UVTGEggChargeComponent>();
	if (!Charge)
	{
		// Before -Apply has run the Blueprint does not carry it yet; the state machine is the same.
		UE_LOG(LogTemp, Display, TEXT("EGG TEST note: the Blueprint has no charge component yet, testing a fresh one"));
		Charge = NewObject<UVTGEggChargeComponent>(Subject);
		Charge->RegisterComponent();
	}
	check(Charge);
	auto* Probe = NewObject<UVTGEggDamageProbe>();
	FScriptDelegate Took;
	Took.BindUFunction(Probe, TEXT("Took"));
	Hero->OnTakeAnyDamage.Add(Took);

	int32 Fail = 0;
	auto Expect = [&](bool OK, const FString& What)
	{
		Fail += !OK;
		UE_LOG(LogTemp, Display, TEXT("EGG TEST %s: %s"), OK ? TEXT("PASS") : TEXT("FAIL"), *What);
	};
	using R = FVTGEggChargeRegression;
	// The clock a hand-made world keeps is the one the component reads for its cooldown.
	auto Wait = [&](float Seconds)
	{
		++GFrameCounter;
		World->TimeSeconds += Seconds;
	};
	auto Reset = [&](float Distance, float HeroX = 0.f)
	{
		Charge->InterruptCharge(0.f);
		R::ClearGas(Charge);
		Hero->SetActorLocation(FVector(HeroX, 0.f, 0.f));
		Subject->SetActorLocation(FVector(Distance, 0.f, 0.f));
		Subject->SetActorRotation(FRotator::ZeroRotator);
		Probe->Total = 0.f;
		Probe->Hits = 0;
		Wait(Charge->Cooldown + 1.f);
	};
	const float MaxHealth = 100.f;
	Charge->bRequireLineOfSight = false; // A world built by hand has no floor and no geometry.
	Charge->GasSystem = nullptr;         // Niagara wants a render thread the commandlet does not have.
	Charge->AcidBurst = nullptr;
	Charge->bShowWarning = false;
	// The director has no viewport to decide "on screen" with, and these cases are about the charge
	// itself. It gets its own block further down, driven directly.
	Charge->bObeyAttackDirector = false;
	const float Whole = Charge->NoticeSeconds + Charge->WindupSeconds + Charge->ChargeSeconds;

	// ---- it only goes off when it should ----------------------------------------------------
	Reset(5000.f);
	Expect(!Charge->TryStartCharge() && Charge->State == EVTGEggChargeState::Idle,
	       TEXT("too far away to notice anyone"));
	Reset(100.f);
	Expect(!Charge->TryStartCharge(), TEXT("and too close for ramming to mean anything"));
	Reset(800.f);
	Hero->SetActorLocation(FVector(0.f, 0.f, 900.f));
	Expect(!Charge->TryStartCharge(), TEXT("a target on another floor is not a target"));

	Reset(800.f);
	Expect(Charge->TryStartCharge() && Charge->State == EVTGEggChargeState::Notice,
	       TEXT("in range it warns first and does not move"));
	const FVector Still = Subject->GetActorLocation();
	R::Run(Charge, Charge->NoticeSeconds * .5f);
	Expect(Subject->GetActorLocation().Equals(Still, 1.f), TEXT("the warning really is a free moment to leave"));

	// ---- the aim locks ----------------------------------------------------------------------
	R::Run(Charge, Charge->NoticeSeconds);
	Expect(Charge->State == EVTGEggChargeState::Windup, TEXT("then it spins up"));
	R::Run(Charge, Charge->WindupSeconds + .05f);
	Expect(Charge->State == EVTGEggChargeState::Charge, TEXT("and commits"));
	const FVector Locked = R::Aim(Charge);
	Hero->SetActorLocation(FVector(0.f, 2000.f, 0.f)); // Step aside, hard.
	R::Run(Charge, .1f);
	Expect(R::Aim(Charge).Equals(Locked, .01f), TEXT("stepping aside after the lock is not out-turned"));
	R::Run(Charge, Charge->ChargeSeconds + .2f);
	Expect(Charge->State == EVTGEggChargeState::Recover, TEXT("a charge into nothing still has to recover"));
	Expect(Probe->Hits == 0, TEXT("and hurts nobody"));

	// ---- hitting the player -----------------------------------------------------------------
	Reset(600.f, 200.f);
	Expect(Charge->TryStartCharge(), TEXT("it starts again once the cooldown is up"));
	R::Run(Charge, Whole + .05f);
	Expect(Probe->Hits >= 1, TEXT("running into the player hurts them"));
	Expect(FMath::IsNearlyEqual(Probe->Total, MaxHealth * Charge->ImpactHealthPercent, 1.f),
	       TEXT("for the configured share of their max health, impact and acid together"));

	// ---- the blast is wider than the Egg, but the Egg still has to arrive -------------------
	Expect(FVector::Dist2D(Subject->GetActorLocation(), Hero->GetActorLocation()) <= Charge->ContactRadius + 5.f,
	       TEXT("it stopped on contact, not at the edge of its own acid"));

	// ---- the cloud it leaves ----------------------------------------------------------------
	Probe->Total = 0.f;
	Probe->Hits = 0;
	R::Run(Charge, Charge->GasSeconds + .2f);
	Expect(Probe->Hits == 1 && FMath::IsNearlyEqual(Probe->Total, MaxHealth * Charge->GasHealthPercent, 1.f),
	       FString::Printf(TEXT("standing in the gas costs its share once, not once a tick, even when its first tick falls in the ram's mercy frames (hits=%d)"),
	                       Probe->Hits));

	// Standing clear of the body but inside the acid still costs you.
	Reset(600.f, 200.f);
	check(Charge->TryStartCharge());
	R::Run(Charge, Charge->NoticeSeconds + Charge->WindupSeconds + .02f);
	// Out of the charge lane, but standing where it runs out of road.
	Hero->SetActorLocation(FVector(600.f - Charge->ChargeDistance, Charge->ContactRadius + 60.f, 0.f));
	R::Run(Charge, Charge->ChargeSeconds + .05f);
	Expect(Probe->Hits >= 1 && FMath::IsNearlyEqual(Probe->Total, MaxHealth * Charge->ImpactHealthPercent, 1.f),
	       TEXT("sidestepping the body but staying in the acid still costs the full impact"));

	// ---- Sa reacts to being hit ------------------------------------------------------------
	// Her reaction is bound to the damage event itself, so the charge above should already have
	// shoved her; these check the shove, the direction it picks and that it cannot stack.
	Reset(600.f, 200.f);
	check(Charge->TryStartCharge());
	auto* Presentation = Hero->FindComponentByClass<UVTGPlayerPresentationComponent>();
	check(Presentation);
	R::Run(Charge, Whole + .05f);
	// The engine applies a launch on the next move, which a world built by hand never runs; what
	// this code decides is the shove it asked for.
	const FVector Shoved = FVTGCombatStage1Regression::LastHitShove(Presentation);
	Expect(Shoved.Size2D() > 1.f, TEXT("being hit shoves Sa"));
	Expect(FVector::DotProduct(Shoved.GetSafeNormal2D(), FVector(-1.f, 0.f, 0.f)) > .7f,
	       TEXT("and shoves her away from whatever hit her, not into it"));
	Expect(FMath::IsNearlyEqual(Shoved.Z, 0.f, .01f), TEXT("along the ground, not up into the air"));

	Presentation->PlayHitReaction(Hero->GetActorLocation() + FVector(200.f, 0.f, 0.f), EVTGHitWeight::Normal);
	Expect(FVTGCombatStage1Regression::LastHitShove(Presentation).Equals(Shoved, .01f),
	       TEXT("a second hit inside the window does not restack the reaction"));

	// Each quadrant picks its own montage, in her frame rather than the world's.
	Presentation->HitReactionCooldown = 0.f;
	Hero->SetActorRotation(FRotator::ZeroRotator);
	auto Reaction = [&](const FVector& Offset)
	{
		auto* Animation = Hero->GetMesh()->GetAnimInstance();
		if (Animation)
			Animation->StopAllMontages(0.f);
		Presentation->PlayHitReaction(Hero->GetActorLocation() + Offset, EVTGHitWeight::Normal);
		return Animation ? Animation->GetCurrentActiveMontage() : nullptr;
	};
	Expect(Reaction(FVector(300.f, 0.f, 0.f)) == Presentation->HitReactFront, TEXT("hit from in front reads as front"));
	Expect(Reaction(FVector(-300.f, 0.f, 0.f)) == Presentation->HitReactBack, TEXT("from behind reads as back"));
	Expect(Reaction(FVector(0.f, 300.f, 0.f)) == Presentation->HitReactRight, TEXT("from her right reads as right"));
	Expect(Reaction(FVector(0.f, -300.f, 0.f)) == Presentation->HitReactLeft, TEXT("from her left reads as left"));
	// The montage is retimed rather than taken as authored, so the stun is the number in seconds.
	const FVTGHitWeightRow AuthoredNormal = Presentation->NormalHit;
	Presentation->NormalHit.Stun = .45f;
	if (UAnimMontage* Playing = Reaction(FVector(300.f, 0.f, 0.f)))
	{
		auto* Animation = Hero->GetMesh()->GetAnimInstance();
		const float Length = Playing->GetPlayLength() /
		                     (Playing->RateScale * Animation->Montage_GetPlayRate(Playing));
		Expect(FMath::IsNearlyEqual(Length, .45f, .02f), TEXT("the flinch lasts exactly the stun asked for"));
	}
	else
	{
		Expect(false, TEXT("the flinch lasts exactly the stun asked for"));
	}
	// The shove is typed in centimetres, so the only thing worth asserting is that the speed it
	// solves for tracks the distance asked for - and that zero really means nothing happens.
	Presentation->NormalHit.Knockback = 0.f;
	Presentation->PlayHitReaction(Hero->GetActorLocation() + FVector(300.f, 0.f, 0.f), EVTGHitWeight::Normal);
	Expect(FVTGCombatStage1Regression::LastHitShove(Presentation).IsNearlyZero(),
	       TEXT("a shove of zero centimetres moves her not at all"));
	Presentation->NormalHit.Knockback = 110.f;
	Presentation->PlayHitReaction(Hero->GetActorLocation() + FVector(300.f, 0.f, 0.f), EVTGHitWeight::Normal);
	const float Near = FVTGCombatStage1Regression::LastHitShove(Presentation).Size2D();
	Presentation->NormalHit.Knockback = 330.f;
	Presentation->PlayHitReaction(Hero->GetActorLocation() + FVector(300.f, 0.f, 0.f), EVTGHitWeight::Normal);
	const float Far = FVTGCombatStage1Regression::LastHitShove(Presentation).Size2D();
	Expect(Near > 1.f && Far > Near, TEXT("and a longer shove asks the engine for more speed"));
	Presentation->NormalHit = AuthoredNormal;
	Presentation->HitReactionCooldown = .35f;
	if (auto* Animation = Hero->GetMesh()->GetAnimInstance())
		Animation->StopAllMontages(0.f);

	// ---- what moves her and what only hurts ------------------------------------------------
	// The ram is an impact and shoves her; the cloud it leaves is a place she is standing in and
	// must not, however much it ticks for.
	Reset(600.f, 200.f);
	check(Charge->TryStartCharge());
	R::Run(Charge, Whole + .05f);
	Expect(!FVTGCombatStage1Regression::LastHitShove(Presentation).IsNearlyZero(),
	       TEXT("the ram itself shoves her"));
	Presentation->HitReactionCooldown = 0.f;
	R::Run(Charge, Charge->GasSeconds + .2f);
	Expect(FVTGCombatStage1Regression::LastHitShove(Presentation).IsNearlyZero(),
	       TEXT("and the acid it leaves hurts without moving her"));
	Presentation->HitReactionCooldown = .35f;

	// ---- a dodge decides it, and the reward is paid once ------------------------------------
	Reset(600.f, 200.f);
	check(Presentation);
	const float AuthoredWindow = Presentation->PerfectDodgeWindow;
	Presentation->PerfectDodgeWindow = 60.f; // The window's own timing is the dodge suite's job.
	Presentation->SetDodgeInvincible(true);
	check(Charge->TryStartCharge());
	R::Run(Charge, Whole + .05f);
	Expect(Probe->Hits == 0, TEXT("an impact inside the i-frames does no damage"));
	Expect(!Presentation->TryPerfectDodge(), TEXT("and the reward it offered was already taken, once"));
	Presentation->SetDodgeInvincible(false);
	Presentation->PerfectDodgeWindow = AuthoredWindow;

	// ---- being stopped ----------------------------------------------------------------------
	Reset(700.f);
	check(Charge->TryStartCharge());
	Charge->InterruptCharge(Charge->WindupInterruptDamage);
	Expect(Charge->State == EVTGEggChargeState::Idle, TEXT("a jab during the warning calls the whole thing off"));
	Expect(R::ReadyAt(Charge) <= World->GetTimeSeconds() + Charge->InterruptCooldown + .01f,
	       TEXT("and it comes back sooner than after a finished attack"));

	Reset(700.f);
	check(Charge->TryStartCharge());
	R::Run(Charge, Charge->NoticeSeconds + Charge->WindupSeconds + .05f);
	check(Charge->State == EVTGEggChargeState::Charge);
	Charge->InterruptCharge(Charge->WindupInterruptDamage);
	Expect(Charge->State == EVTGEggChargeState::Charge, TEXT("the same jab does not stop a committed charge"));
	Charge->InterruptCharge(Charge->ChargeInterruptDamage);
	Expect(Charge->State == EVTGEggChargeState::Idle, TEXT("a real hit does"));

	// ---- whose hits count: the enemy table's Interrupt cell ----------------------------------
	if (auto* Posture = Subject->FindComponentByClass<UVTGPostureComponent>())
	{
		auto* EggRow = const_cast<FVTGEnemyTypeRow*>(Posture->GetEnemyType());
		Expect(EggRow != nullptr, TEXT("the Egg's Posture component picks a DT_EnemyTypes row"));
		if (EggRow)
		{
			const EVTGInterruptBy Authored = EggRow->Interrupt;
			EggRow->Interrupt = EVTGInterruptBy::Anything;
			Reset(700.f);
			check(Charge->TryStartCharge());
			R::Damage(Charge, Charge->WindupInterruptDamage, nullptr);
			const bool bAnyStops = Charge->State == EVTGEggChargeState::Idle;
			EggRow->Interrupt = EVTGInterruptBy::Finisher;
			Reset(700.f);
			check(Charge->TryStartCharge());
			R::Damage(Charge, Charge->ChargeInterruptDamage, nullptr);
			const bool bNonFinisherIgnored = Charge->State != EVTGEggChargeState::Idle;
			EggRow->Interrupt = Authored;
			Expect(bAnyStops, TEXT("row set to 'any hit': a jab through the damage event still calls off the warning"));
			Expect(bNonFinisherIgnored, TEXT("row set to 'finisher only': a hard hit that is not a finisher does not"));
		}
	}
	else
		Expect(false, TEXT("the Egg carries a Posture component (run -run=VTGInterrupt -Apply)"));

	// ---- it leaves the Egg as it found it ---------------------------------------------------
	const FRotator Rest = Subject->GetMesh()->GetRelativeRotation();
	Reset(700.f);
	check(Charge->TryStartCharge());
	R::Run(Charge, Charge->NoticeSeconds + Charge->WindupSeconds + .2f);
	Expect(!Subject->GetMesh()->GetRelativeRotation().Equals(Rest, .5f), TEXT("the Egg visibly spins while it charges"));
	R::Run(Charge, Charge->ChargeSeconds + Charge->RecoverSeconds + .4f);
	Expect(Charge->State == EVTGEggChargeState::Idle, TEXT("and ends back where it started"));
	Expect(Subject->GetMesh()->GetRelativeRotation().Equals(Rest, .5f), TEXT("with the mesh put back, not left askew"));

	// ---- the damage actually lands ----------------------------------------------------------
	// The whole point of the Egg's charge is that it hurts, and for a while it did not: her own
	// Event Point Damage casts the damage type to the Boss AI Toolkit's interface and, when that
	// cast fails, assigns a literal zero. A damage type outside that family therefore hits for
	// nothing, silently. Health, not a damage probe, is the only thing that catches that.
	auto HeroHealth = [&]
	{
		const auto* Property = FindFProperty<FNumericProperty>(Hero->GetClass(), TEXT("Health"));
		if (!Property)
			return -1.f;
		// Her health is an integer, not a float - asking a numeric property for the wrong one asserts.
		const void* Value = Property->ContainerPtrToValuePtr<void>(Hero);
		return Property->IsInteger() ? float(Property->GetSignedIntPropertyValue(Value))
		                             : float(Property->GetFloatingPointPropertyValue(Value));
	};
	// Her damage graph refuses everything in story mode and routes a dodge elsewhere; neither is
	// what this case is about.
	auto SetHeroFlag = [&](const TCHAR* Name, bool Value)
	{
		if (auto* Property = FindFProperty<FBoolProperty>(Hero->GetClass(), Name))
			Property->SetPropertyValue_InContainer(Hero, Value);
	};
	SetHeroFlag(TEXT("StoryMode?"), false);
	SetHeroFlag(TEXT("IsDodging?"), false);
	Reset(600.f, 200.f);
	const float Before = HeroHealth();
	check(Charge->TryStartCharge());
	R::Run(Charge, Whole + .05f);
	Expect(Before > 0.f && HeroHealth() < Before,
	       TEXT("the ram takes real health off her, not just a damage event"));

	// ---- the cloud hurts but does not stagger her -------------------------------------------
	Presentation->HitReactionCooldown = 0.f;
	if (auto* Animation = Hero->GetMesh()->GetAnimInstance())
		Animation->StopAllMontages(0.f);
	const bool bStunnedBefore = Presentation->IsInHitStun();
	Presentation->PlayHitReaction(Hero->GetActorLocation() + FVector(300.f, 0.f, 0.f), EVTGHitWeight::Light);
	Expect(Hero->GetMesh()->GetAnimInstance() == nullptr ||
	           Hero->GetMesh()->GetAnimInstance()->GetCurrentActiveMontage() == nullptr,
	       TEXT("a light hit plays no flinch"));
	Expect(!Presentation->IsInHitStun(),
	       FString::Printf(TEXT("and does not stun her (stunned before=%d, light stun=%.2f, cooldown=%.2f, shove=%.0f)"),
	                       bStunnedBefore, Presentation->GetHitRow(EVTGHitWeight::Light).Stun,
	                       Presentation->HitReactionCooldown,
	                       FVTGCombatStage1Regression::LastHitShove(Presentation).Size2D()));
	Presentation->PlayHitReaction(Hero->GetActorLocation() + FVector(300.f, 0.f, 0.f), EVTGHitWeight::Normal);
	Expect(Hero->GetMesh()->GetAnimInstance() &&
	           Hero->GetMesh()->GetAnimInstance()->GetCurrentActiveMontage() != nullptr,
	       TEXT("and a normal one does"));
	if (auto* Animation = Hero->GetMesh()->GetAnimInstance())
		Animation->StopAllMontages(0.f);
	Presentation->HitReactionCooldown = .35f;

	// ---- one at a time ----------------------------------------------------------------------
	{
		auto* Director = World->GetSubsystem<UVTGAttackDirector>();
		check(Director);
		// The flinch cases just put her in hit stun, and hit stun holds every permission. Let the
		// clock run past it, or the first question here answers PlayerStunned and so does every
		// question after it.
		Wait(5.f);
		auto* Settings = GetMutableDefault<UVTGCombatSettings>();
		const int32 WasMax = Settings->MaxConcurrentAttackers;
		const float WasGap = Settings->MinSecondsBetweenAttacks;
		Settings->MaxConcurrentAttackers = 1;
		Settings->MinSecondsBetweenAttacks = .65f;
		FVTGAttackDirectorRegression::ForceOnScreen(Director, true);
		auto* Second = World->SpawnActor<ACharacter>(EggClass, FTransform(FVector(900.f, 200.f, 0.f)), Spawn);
		check(Second);

		Director->FinishedAttacking(Subject);
		Director->FinishedAttacking(Second);
		FVTGAttackDirectorRegression::Age(Director, 100.f);
		Expect(Director->AskToAttack(Subject) == EVTGAttackRefusal::Allowed, TEXT("the first to ask may attack"));
		Expect(Director->AskToAttack(Second) == EVTGAttackRefusal::SomeoneElseAttacking,
		       TEXT("while someone is swinging, that is what the next one is told"));
		Expect(Director->AskToAttack(Subject) == EVTGAttackRefusal::AlreadyHolding,
		       TEXT("asking again while holding keeps the turn"));
		Director->FinishedAttacking(Subject);
		// Nobody is swinging now, so what is left in the way is the gap - which is the whole point
		// of having it: one enemy finishing must not hand straight off to the next.
		Expect(Director->AskToAttack(Second) == EVTGAttackRefusal::TooSoon,
		       TEXT("a turn does not hand straight off to the next enemy"));
		FVTGAttackDirectorRegression::Age(Director, 1.f);
		Expect(Director->AskToAttack(Second) == EVTGAttackRefusal::Allowed,
		       TEXT("and passes once the gap has run"));
		Director->FinishedAttacking(Second);

		// Off screen: a melee attack the player cannot see starting is not a fair one.
		FVTGAttackDirectorRegression::Age(Director, 100.f);
		FVTGAttackDirectorRegression::ForceOnScreen(Director, false);
		Expect(Director->AskToAttack(Subject) == EVTGAttackRefusal::OffScreen,
		       TEXT("nothing starts a swing from off screen"));
		FVTGAttackDirectorRegression::ForceOnScreen(Director, true);

		// While she is reeling she cannot answer, so nothing new may ask.
		FVTGAttackDirectorRegression::Age(Director, 100.f);
		Presentation->HitReactionCooldown = 0.f;
		Presentation->PlayHitReaction(Hero->GetActorLocation() + FVector(300.f, 0.f, 0.f), EVTGHitWeight::Normal);
		Expect(Presentation->IsInHitStun(), TEXT("she is in hit stun right after a reaction"));
		Expect(Director->AskToAttack(Subject) == EVTGAttackRefusal::PlayerStunned,
		       TEXT("and no new attack is let out while she is"));
		Presentation->HitReactionCooldown = .35f;

		// A holder that dies or simply never reports back must not wedge the fight forever.
		// Out the far side of the stun by the clock, not by shrinking the window under it.
		Wait(2.f);
		FVTGAttackDirectorRegression::Age(Director, 100.f);
		check(Director->AskToAttack(Subject) == EVTGAttackRefusal::Allowed);
		FVTGAttackDirectorRegression::Age(Director, Settings->PermissionTimeout + 1.f);
		Expect(Director->AttackersNow() == 0, TEXT("a turn nobody hands back expires on its own"));

		// A refused Egg has to go somewhere, or one-at-a-time just means the rest stand still.
		auto DesiredRange = [&]
		{
			for (UActorComponent* Each : Subject->GetComponents())
				if (Each && Each->FindFunction(TEXT("IsPlayingAbility")))
					if (auto* Range = FindFProperty<FNumericProperty>(Each->GetClass(), TEXT("DesiredRange")))
						return float(Range->GetFloatingPointPropertyValue(
						    Range->ContainerPtrToValuePtr<void>(Each)));
			return -1.f;
		};
		Charge->bObeyAttackDirector = true;
		Charge->ChargeChance = 1.f;
		Hero->SetActorLocation(FVector::ZeroVector);
		Subject->SetActorLocation(FVector(600.f, 0.f, 0.f));
		FVTGAttackDirectorRegression::Age(Director, 100.f);
		Wait(10.f);
		Charge->InterruptCharge(0.f);
		Director->FinishedAttacking(Subject);
		check(Director->AskToAttack(Second) == EVTGAttackRefusal::Allowed);
		Charge->State = EVTGEggChargeState::Idle;
		R::ReadyNow(Charge);
		R::Tick(Charge, .01f);
		Expect(Charge->LastRefusal == EVTGAttackRefusal::SomeoneElseAttacking,
		       TEXT("a refused Egg knows why it was refused"));
		Expect(FMath::IsNearlyEqual(DesiredRange(), Charge->WaitRange, 1.f),
		       TEXT("and hangs back to the waiting band instead of standing there"));
		Director->FinishedAttacking(Second);
		FVTGAttackDirectorRegression::Age(Director, 100.f);
		R::ReadyNow(Charge);
		R::Tick(Charge, .01f);
		Expect(FMath::IsNearlyEqual(DesiredRange(), Charge->ChargeRange, 1.f),
		       TEXT("and closes to its own reach once the turn is free"));
		Charge->InterruptCharge(0.f);
		Charge->bObeyAttackDirector = false;
		Charge->ChargeChance = .75f;

		Settings->MaxConcurrentAttackers = WasMax;
		Settings->MinSecondsBetweenAttacks = WasGap;
		FVTGAttackDirectorRegression::UseRealScreenTest(Director);
		Second->Destroy();
	}

	// ---- the hit table ---------------------------------------------------------------------
	{
		using W = EVTGHitWeight;
		const FVTGHitWeightRow& Heavy = Presentation->HeavyHit;
		const FVTGHitWeightRow& Normal = Presentation->NormalHit;
		const FVTGHitWeightRow& Light = Presentation->LightHit;
		Expect(Heavy.Knockback > Normal.Knockback && Normal.Knockback > 0.f && Light.Knockback == 0.f,
		       TEXT("table: knockback heavy > normal > light = 0"));
		Expect(Heavy.CameraPunch > Normal.CameraPunch && Normal.CameraPunch > Light.CameraPunch &&
		           Heavy.CameraPull > Normal.CameraPull && Light.CameraPull == 0.f,
		       TEXT("table: the camera moves more the heavier the hit"));
		Expect(Heavy.Stun > Normal.Stun && Normal.Stun > 0.f && Light.Stun == 0.f,
		       TEXT("table: heavy stuns longest, light not at all"));
		Expect(Heavy.Invincible >= Heavy.Stun && Normal.Invincible >= Normal.Stun && Light.Invincible == 0.f,
		       TEXT("table: mercy frames cover the stun; standing in gas keeps hurting"));

		// Filing: the ram is Normal, the cloud and acid Light, an entry covers its children.
		Expect(Presentation->ResolveHitWeight(Charge->ImpactDamageType) == W::Normal, TEXT("the Egg's ram is a normal hit"));
		Expect(Presentation->ResolveHitWeight(Charge->GasDamageType) == W::Light, TEXT("its gas is a light hit"));
		Expect(Presentation->ResolveHitWeight(LoadClass<UDamageType>(nullptr,
		           TEXT("/Game/AI/BossAIToolkit/Blueprints/DamageTypes/BP_DamageType_Poison.BP_DamageType_Poison_C"))) == W::Light,
		       TEXT("acid / poison is a light hit"));
		Expect(Presentation->ResolveHitWeight(UVTGImpactDamageType::StaticClass()) == W::Normal &&
		           Presentation->ResolveHitWeight(UDamageType::StaticClass()) == W::Light,
		       TEXT("unfiled: an impact type is normal, anything else light"));
		Presentation->HitWeights.Add(UDamageType::StaticClass(), W::Heavy);
		Expect(Presentation->ResolveHitWeight(UVTGImpactDamageType::StaticClass()) == W::Heavy,
		       TEXT("an entry covers every damage type deriving from it"));
		Presentation->HitWeights.Remove(UDamageType::StaticClass());

		// Each weight does what its row says.
		Presentation->HitReactionCooldown = 0.f;
		auto Shove = [&](W Weight)
		{
			if (auto* Animation = Hero->GetMesh()->GetAnimInstance())
				Animation->StopAllMontages(0.f);
			Presentation->PlayHitReaction(Hero->GetActorLocation() + FVector(300.f, 0.f, 0.f), Weight);
			return FVTGCombatStage1Regression::LastHitShove(Presentation).Size2D();
		};
		const float HeavyShove = Shove(W::Heavy), NormalShove = Shove(W::Normal), LightShove = Shove(W::Light);
		Expect(HeavyShove > NormalShove && NormalShove > 1.f && LightShove < .01f,
		       FString::Printf(TEXT("each weight shoves by its row (heavy %.0f > normal %.0f > light %.0f)"),
		                       HeavyShove, NormalShove, LightShove));

		// Inside the cooldown a heavier hit still gets through; an equal or lighter one does not.
		Presentation->HitReactionCooldown = .35f;
		Shove(W::Normal);
		const bool bLightIgnored = FMath::IsNearlyEqual(Shove(W::Light), NormalShove, .01f); // not replaced
		Expect(bLightIgnored && Shove(W::Heavy) > NormalShove,
		       TEXT("inside the cooldown a light hit is ignored, but a heavy one still gets through"));
		Wait(.5f);

		// The Egg's ram still lands exactly as hard as before the table: the old reaction scaled by
		// damage / 18 from 190cm, and the ram deals ImpactHealthPercent of her max health.
		const auto* MaxProperty = FindFProperty<FNumericProperty>(Hero->GetClass(), TEXT("MaxHealth_Normal"));
		const void* MaxValue = MaxProperty ? MaxProperty->ContainerPtrToValuePtr<void>(Hero) : nullptr;
		const float Max = !MaxValue ? 100.f : MaxProperty->IsInteger() ? float(MaxProperty->GetSignedIntPropertyValue(MaxValue))
		                                                                : float(MaxProperty->GetFloatingPointPropertyValue(MaxValue));
		const float OldScale = FMath::Clamp(Max * Charge->ImpactHealthPercent / 18.f, .25f, 1.f);
		Expect(FMath::IsNearlyEqual(Normal.Knockback, 190.f * OldScale, 3.f),
		       FString::Printf(TEXT("normal = the ram as it was (max health %.0f -> %.0fcm, table %.0fcm)"),
		                       Max, 190.f * OldScale, Normal.Knockback));
	}

	// ---- an attack from off screen says so --------------------------------------------------
	// The screen maths only, because a commandlet has no viewport to project into; which attackers
	// get asked about is the director's job and is covered above.
	{
		const FVector2D Screen(1920.f, 1080.f);
		const float Margin = 60.f;
		FVTGEdgeWarning Warning;
		// Comfortably inside: nothing to warn about.
		Expect(!FVTGCombatStage1Regression::PinToEdge(FVector2D(960.f, 540.f), true, Screen, Margin, 1.f, 1.f,
		                                                   Warning),
		       TEXT("an attacker the camera is showing needs no marker"));
		// Off the right-hand side.
		Expect(FVTGCombatStage1Regression::PinToEdge(FVector2D(4000.f, 540.f), true, Screen, Margin, 1.f, 1.f,
		                                                  Warning),
		       TEXT("one the camera is not, does"));
		Expect(FMath::IsNearlyEqual(Warning.Centre.X, 1920.f - Margin, 1.f),
		       TEXT("and it is pinned inside the edge it went out of"));
		Expect(FMath::IsNearlyEqual(Warning.Angle, 0.f, .01f), TEXT("with the arrow pointing that way"));
		// Behind the camera projects mirrored; the arrow has to point the way she must turn, not
		// the way the broken projection says.
		FVTGEdgeWarning Behind;
		check(FVTGCombatStage1Regression::PinToEdge(FVector2D(4000.f, 540.f), false, Screen, Margin, 1.f, 1.f,
		                                                 Behind));
		Expect(FMath::IsNearlyEqual(FMath::Abs(Behind.Angle), PI, .01f),
		       TEXT("something behind the camera points the other way, not the way it projected"));
		// DPI scaling moves the marker with everything else it is drawn beside.
		FVTGEdgeWarning Scaled;
		check(FVTGCombatStage1Regression::PinToEdge(FVector2D(4000.f, 540.f), true, Screen, Margin, 2.f, 1.f,
		                                                 Scaled));
		Expect(FMath::IsNearlyEqual(Scaled.Centre.X, Warning.Centre.X * .5f, 1.f),
		       TEXT("and DPI scaling moves it with the rest of the HUD"));
	}

	// ---- the combat camera can be pulled back and given back --------------------------------
	{
		auto* Arm = Hero->FindComponentByClass<USpringArmComponent>();
		check(Arm);
		auto* Camera = IConsoleManager::Get().FindConsoleVariable(TEXT("VTG.CombatCamera"));
		auto* Length = IConsoleManager::Get().FindConsoleVariable(TEXT("VTG.CombatCamera.Arm"));
		check(Camera && Length);
		const int32 WasCamera = Camera->GetInt();
		// Her own combat distance, which is what the first choice means.
		const float Authored = 200.f;
		if (auto* Flag = FindFProperty<FBoolProperty>(Hero->GetClass(), TEXT("InCombat")))
			Flag->SetPropertyValue_InContainer(Hero, true);
		// Let any camera streak an earlier case started finish first: while one is running it owns
		// the arm and restores it to what it captured, which is not what this case is about.
		for (int32 Step = 0; Step < 60; ++Step)
			FVTGCombatStage1Regression::Tick(Presentation, 1.f / 60.f);
		Arm->TargetArmLength = Authored;

		Camera->Set(0, ECVF_SetByConsole);
		FVTGCombatStage1Regression::Tick(Presentation, .2f);
		Expect(FMath::IsNearlyEqual(Arm->TargetArmLength, Authored, .5f),
		       TEXT("camera 1 is her Blueprint's own over-the-shoulder distance"));

		Camera->Set(1, ECVF_SetByConsole);
		for (int32 Step = 0; Step < 120; ++Step)
			FVTGCombatStage1Regression::Tick(Presentation, 1.f / 60.f);
		Expect(FMath::IsNearlyEqual(Arm->TargetArmLength, Length->GetFloat(), 5.f),
		       TEXT("camera 2 holds it at the pulled-back distance"));

		// Switching back has to give it back, or the choice would only work one way.
		Camera->Set(0, ECVF_SetByConsole);
		for (int32 Step = 0; Step < 120; ++Step)
			FVTGCombatStage1Regression::Tick(Presentation, 1.f / 60.f);
		Expect(FMath::IsNearlyEqual(Arm->TargetArmLength, Authored, 5.f),
		       TEXT("and switching back returns it"));
		Expect(Arm->SocketOffset.Equals(FVector(0.f, 50.f, 50.f), 1.f),
		       TEXT("a fight wears the shoulder offset"));

		// Out of the fight it is the StoryMode camera - centred, 300 - whichever combat camera is picked,
		// and it gets there by easing, not by a cut.
		Camera->Set(1, ECVF_SetByConsole);
		for (int32 Step = 0; Step < 120; ++Step)
			FVTGCombatStage1Regression::Tick(Presentation, 1.f / 60.f);
		if (auto* Flag = FindFProperty<FBoolProperty>(Hero->GetClass(), TEXT("InCombat")))
			Flag->SetPropertyValue_InContainer(Hero, false);
		Arm->TargetArmLength = 300.f; // what ToggleCombatMode does in one frame
		FVTGCombatStage1Regression::Tick(Presentation, 1.f / 60.f);
		Expect(Arm->TargetArmLength > 450.f, TEXT("leaving a fight eases out of the pulled-back camera instead of cutting"));
		for (int32 Step = 0; Step < 240; ++Step)
			FVTGCombatStage1Regression::Tick(Presentation, 1.f / 60.f);
		Expect(FMath::IsNearlyEqual(Arm->TargetArmLength, 300.f, 1.f) && Arm->SocketOffset.IsNearlyZero(1.f),
		       TEXT("and lands on StoryMode: 300, centred"));
		Arm->TargetArmLength = 320.f;
		FVTGCombatStage1Regression::Tick(Presentation, 1.f / 60.f);
		Expect(FMath::IsNearlyEqual(Arm->TargetArmLength, 320.f, .1f),
		       TEXT("then lets go - at peace the level owns the distance"));
		if (auto* Flag = FindFProperty<FBoolProperty>(Hero->GetClass(), TEXT("InCombat")))
			Flag->SetPropertyValue_InContainer(Hero, true); // the cases below were written in a fight
		Camera->Set(WasCamera, ECVF_SetByConsole);
	}

	// ---- mercy frames after a hit -----------------------------------------------------------
	// The window has to deny damage outright, not merely suppress the animation, or a crowd can
	// chain-stun her to death while she is helpless.
	{
		Reset(2000.f, 0.f);
		Hero->SetCanBeDamaged(true);
		Presentation->HitReactionCooldown = 0.f;
		FVTGCombatStage1Regression::Tick(Presentation, .01f);
		// Her graph only answers Point and Radial damage, and only pays out for a damage type that
		// implements the toolkit's interface - so a plain ApplyDamage would prove nothing.
		auto Hurt = [&](float Amount)
		{
			const FVector Direction = FVector(1.f, 0.f, 0.f);
			FHitResult Where(Hero, Cast<UPrimitiveComponent>(Hero->GetRootComponent()),
			                 Hero->GetActorLocation(), -Direction);
			UGameplayStatics::ApplyPointDamage(Hero, Amount, Direction, Where, nullptr, Subject,
			                                   Charge->ImpactDamageType);
		};

		Presentation->OpenHitInvincibility(0.f);
		Expect(!Presentation->IsHitInvincible() && Hero->CanBeDamaged(),
		       TEXT("a window of no length is no window"));

		Presentation->OpenHitInvincibility(.6f);
		Expect(Presentation->IsHitInvincible(), TEXT("a blow opens the mercy window"));
		Expect(!Hero->CanBeDamaged(),
		       TEXT("and it is the engine's own damage gate, so every path is covered at once"));

		// The thing that matters: a second hit inside the window costs nothing.
		const float Health = HeroHealth();
		Hurt(25.f);
		Expect(FMath::IsNearlyEqual(HeroHealth(), Health, .01f),
		       TEXT("a hit inside the window takes no health at all"));

		// A shorter window arriving inside a longer one must not cut it short.
		Presentation->OpenHitInvincibility(.05f);
		Wait(.1f);
		FVTGCombatStage1Regression::Tick(Presentation, .1f);
		Expect(Presentation->IsHitInvincible(), TEXT("a gas tick inside it does not cut it short"));

		Wait(.7f);
		FVTGCombatStage1Regression::Tick(Presentation, .7f);
		Expect(!Presentation->IsHitInvincible() && Hero->CanBeDamaged(),
		       TEXT("and when it runs out she is hittable again"));
		Hurt(25.f);
		Expect(HeroHealth() < Health, TEXT("the very next hit lands"));

		// Someone else's gate is not ours to hand back.
		Hero->SetCanBeDamaged(false);
		Presentation->OpenHitInvincibility(.2f);
		Wait(.5f);
		FVTGCombatStage1Regression::Tick(Presentation, .5f);
		Expect(!Hero->CanBeDamaged(),
		       TEXT("a gate held by something else is left exactly as it was found"));
		Hero->SetCanBeDamaged(true);
	}

	// ---- the gap between the ram and whatever the Egg does next ------------------------------
	{
		Reset(600.f, 200.f);
		Charge->PostAttackGap = 1.f;
		Charge->RecoverSeconds = 1.2f;
		check(Charge->TryStartCharge());
		Expect(R::HoldingTurn(Charge), TEXT("the Egg holds the toolkit off while it charges"));
		R::Run(Charge, Whole + .05f);
		Expect(R::State(Charge) == EVTGEggChargeState::Recover, TEXT("the ram lands and it recovers"));
		Expect(R::HoldingTurn(Charge),
		       TEXT("and still holds the toolkit off, so the AOE cannot follow with no seam"));
		R::Run(Charge, .5f);
		Expect(R::HoldingTurn(Charge), TEXT("half a second in, still held"));
		R::Run(Charge, .6f);
		Expect(!R::HoldingTurn(Charge), TEXT("a second after the landing the next move may start"));
		R::Run(Charge, 1.f);
		Expect(R::State(Charge) == EVTGEggChargeState::Idle && !R::HoldingTurn(Charge),
		       TEXT("and going idle never leaves the turn held"));
	}

	// ---- an attack can raise the marker without taking a turn --------------------------------
	{
		auto* Director = World->GetSubsystem<UVTGAttackDirector>();
		check(Director);
		TArray<AActor*> Warned;
		Wait(10.f); // Let anything the cases above declared run out.
		Director->GetWarnings(Warned);
		Expect(Warned.IsEmpty(), TEXT("a warning that has run out is gone without anyone clearing it"));
		UVTGAttackDirectorStatics::WarnIncomingAttack(Subject, 1.f);
		Director->GetWarnings(Warned);
		Expect(Warned.Num() == 1 && Warned[0] == Subject,
		       TEXT("declaring an attack raises the marker without claiming a turn"));
		UVTGAttackDirectorStatics::WarnIncomingAttack(Subject, .1f);
		Director->GetWarnings(Warned);
		Expect(Warned.Num() == 1, TEXT("and a shorter one inside it does not end it early"));
		Wait(2.f);
		Director->GetWarnings(Warned);
		Expect(Warned.IsEmpty(), TEXT("it comes down on its own when it runs out"));

		// What the toolkit's abilities use: the ability actor's own life, so no duration has to be
		// guessed and nothing has to remember to turn the marker off.
		AActor* Ability = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Spawn);
		check(Ability);
		UVTGAttackDirectorStatics::WarnWhileAlive(Subject, Ability);
		Director->GetWarnings(Warned);
		Expect(Warned.Num() == 1 && Warned[0] == Subject,
		       TEXT("an ability raises the marker for whoever owns it"));
		Wait(60.f);
		Director->GetWarnings(Warned);
		Expect(Warned.Num() == 1, TEXT("and no clock takes it down while the ability is still running"));
		Ability->Destroy();
		Director->GetWarnings(Warned);
		Expect(Warned.IsEmpty(), TEXT("the ability ending is what ends it"));
	}

	// ---- where the ram lands ----------------------------------------------------------------
	// Last, because it puts a floor into a world every test above was written without one.
	{
		Subject->SetActorLocationAndRotation(FVector(800.f, 0.f, 0.f), FRotator(0.f, 90.f, 0.f)); // facing +Y
		const FVector Stopped = Subject->GetActorLocation();
		Charge->bImpactOnGround = false;
		Charge->ImpactOffset = FVector::ZeroVector;
		Expect(Charge->ResolveImpactPoint(Stopped).Equals(Stopped, .1f), TEXT("placement: no offset lands where it stopped"));
		Charge->ImpactOffset = FVector(150.f, 0.f, 0.f);
		const FVector Ahead = Charge->ResolveImpactPoint(Stopped);
		Expect(Ahead.Equals(Stopped + FVector(0.f, 150.f, 0.f), .5f),
		       FString::Printf(TEXT("placement: ImpactOffset X is ahead of the Egg, whichever way it faces (%s)"), *Ahead.ToCompactString()));

		auto* Floor = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(),
		                                                  FTransform(FRotator::ZeroRotator, FVector(800.f, 0.f, -300.f), FVector(20.f, 20.f, 1.f)),
		                                                  Spawn);
		// Movable, because a spawned actor's static mesh cannot be swapped at runtime; the profile still says WorldStatic.
		Floor->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
		Floor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Floor->GetStaticMeshComponent()->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		Charge->bImpactOnGround = true;
		const FVector Grounded = Charge->ResolveImpactPoint(Stopped);
		Expect(FMath::IsNearlyEqual(Grounded.Z, -250.f, 1.f) && FMath::IsNearlyEqual(Grounded.Y, 150.f, .5f),
		       FString::Printf(TEXT("placement: bImpactOnGround puts it on the floor under that point (%s)"), *Grounded.ToCompactString()));
		Floor->Destroy();
		Expect(Charge->ResolveImpactPoint(Stopped).Equals(Ahead, .5f), TEXT("placement: no floor below, it stays put"));
		Charge->ImpactOffset = FVector::ZeroVector;
	}

	UE_LOG(LogTemp, Display, TEXT("EGG TEST failures=%d"), Fail);
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return Fail ? 30 : 0;
}
} // namespace VTGEggCharge
