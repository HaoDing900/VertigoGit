// Combo v2 regression suite: the ten cases of Task 03, on the real BP_Player_Sa, in a temporary
// game world. Run with: -run=VTGCombo -Test   (prints "COMBO TEST PASS/FAIL" lines and failures=N)

#include "VTGComboRegression.h"
#include "VTGSewerCombatCommandlet.h" // AVTGAttackRangeTestTarget

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Combat/VTGActionWindowNotify.h"
#include "Combat/VTGChargeHoldNotify.h"
#include "Combat/VTGHitEffectNotify.h"
#include "NiagaraSystem.h"
#include "Combat/VTGComboTree.h"
#include "Combat/VTGCombatComponent.h"
#include "Combat/VTGCombatStatics.h"
#include "Combat/VTGPosture.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Blueprint.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/PackageName.h"
#include "TimerManager.h"
#include "UObject/UnrealType.h"

namespace VTGComboTests
{
using namespace VTGComboAssets;
constexpr float Frame = 1.f / 60.f;

using EAction = EVTGCombatAction;
const EAction L = EAction::AttackLeft;
const EAction R = EAction::AttackRight;

struct FSuite
{
    UWorld* World = nullptr;
    ACharacter* Player = nullptr;
    UAnimInstance* Anim = nullptr;
    UVTGCombatComponent* Combat = nullptr;
    UVTGComboTree* Tree = nullptr;
    int32 Failures = 0;
    float Clock = 0.f;

    /** Every move that started, with when, in order - what the player would have seen. */
    struct FStart
    {
        FName Move;
        EAction Action;
        float Time;
        int32 Instance;
        const UAnimMontage* Montage;
    };
    TArray<FStart> Started;
    int32 LastInstance = INDEX_NONE;

    void Expect(bool bOK, const FString& What)
    {
        Failures += !bOK;
        UE_LOG(LogTemp, Display, TEXT("COMBO TEST %s: %s"), bOK ? TEXT("PASS") : TEXT("FAIL"), *What);
    }

    // ---- driving the world ------------------------------------------------------------------

    void Observe()
    {
        // Montage instance ids are unique, so a restart of the same move is still seen as a start.
        const FAnimMontageInstance* Active = Anim->GetActiveMontageInstance();
        const int32 Instance = Active ? Active->GetInstanceID() : INDEX_NONE;
        if (Combat->GetCurrentAction() != EAction::None && Instance != INDEX_NONE && Instance != LastInstance)
            Started.Add({Combat->GetCurrentMove(), Combat->GetCurrentAction(), Clock, Instance, Combat->GetCurrentMontage()});
        if (Instance != INDEX_NONE)
            LastInstance = Instance;
    }

    void Step(int32 Frames = 1)
    {
        for (int32 Each = 0; Each < Frames; ++Each)
        {
            // The world clock does not move on its own in a hand-built world (CombatLevelNote, tools).
            World->TimeSeconds += Frame;
            World->RealTimeSeconds += Frame;
            Clock += Frame;
            // The timer manager ticks once per engine frame; a hand-built world has to advance the counter itself.
            ++GFrameCounter;
            World->GetTimerManager().Tick(Frame);
            Player->GetMesh()->TickAnimation(Frame, false);
            Player->GetMesh()->ConditionallyDispatchQueuedAnimEvents();
            World->GetLatentActionManager().BeginFrame();
            World->GetLatentActionManager().ProcessLatentActions(Player, Frame);
            FVTGComboRegression::Tick(Combat, Frame);
            Observe();
        }
    }

    EVTGActionResult Press(EAction Action)
    {
        const EVTGActionResult Result = Combat->RequestAction(Action);
        Observe();
        return Result;
    }

    template <class F> bool RunUntil(F&& Done, float Seconds = 4.f)
    {
        for (float Waited = 0.f; Waited < Seconds; Waited += Frame)
        {
            if (Done())
                return true;
            Step();
        }
        return Done();
    }

    bool Open(EVTGActionWindow Window) const { return Combat->IsWindowOpen(Window); }
    bool Idle() const
    {
        return Combat->GetCurrentAction() == EAction::None && Combat->GetBufferedAction() == EAction::None &&
               !Anim->GetActiveMontageInstance();
    }
    bool Attacking() const
    {
        const auto* Flag = FindFProperty<FBoolProperty>(Player->GetClass(), TEXT("IsAttacking"));
        return Flag && Flag->GetPropertyValue_InContainer(Player);
    }
    EMovementMode Movement() const { return Player->GetCharacterMovement()->MovementMode; }
    void SetFlag(const TCHAR* Name, bool bValue)
    {
        if (auto* Flag = FindFProperty<FBoolProperty>(Player->GetClass(), Name))
            Flag->SetPropertyValue_InContainer(Player, bValue);
    }
    void ClearStick()
    {
        // Twice: consuming moves the pending input into "last input", the second pass zeroes that too.
        Player->ConsumeMovementInputVector();
        Player->ConsumeMovementInputVector();
    }
    bool Clean() const { return Idle() && !Attacking() && Movement() != MOVE_None; }

    /** Between cases: nothing playing, nothing buffered, past the dodge commitment, flags clear. */
    void Reset()
    {
        FVTGComboRegression::HoldCharge(Combat, {});
        Combat->Interrupt(true);
        Anim->StopAllMontages(0.f);
        ClearStick();
        Step(40);
        Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        Player->SetActorLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
        Started.Reset();
    }

    FString Names() const
    {
        FString Out;
        for (const FStart& Each : Started)
            Out += (Out.IsEmpty() ? TEXT("") : TEXT(" ")) + Each.Move.ToString();
        return Out;
    }

    /**
     * Play a chain of presses. Immediate: wait for the Attack window, then press. Buffered: press as
     * soon as the Buffer window opens (before Attack where the montage allows) and let the buffer fire it.
     */
    FString Chain(const TArray<EAction>& Presses, bool bBuffered)
    {
        Reset();
        for (int32 Index = 0; Index < Presses.Num(); ++Index)
        {
            const int32 Before = Started.Num();
            if (Index > 0)
            {
                if (bBuffered)
                    RunUntil([&] { return Open(EVTGActionWindow::Buffer); });
                else
                    RunUntil([&] { return Open(EVTGActionWindow::Attack); });
            }
            const EVTGActionResult Result = Press(Presses[Index]);
            if (Result == EVTGActionResult::Buffered)
                RunUntil([&] { return Started.Num() > Before; }, 3.f);
            else if (Result != EVTGActionResult::Started)
                UE_LOG(LogTemp, Display, TEXT("COMBO      press %d refused (%d)"), Index, int32(Result));
        }
        RunUntil([&] { return Idle(); }, 6.f);
        return Names();
    }

    /** Time from a move starting to its Attack window opening, in world seconds. */
    float AttackDelay(FName Move) const
    {
        const FVTGComboMove* Found = Tree->FindMove(Move);
        float Start = 0.f, End = 0.f;
        if (!Found || !UVTGActionWindowNotify::FindWindow(Found->Montage, EVTGActionWindow::Attack, Start, End))
            return 0.f;
        return Start / FMath::Max(.01f, Found->PlayRate * Found->Montage->RateScale);
    }

    // ---- the ten cases ------------------------------------------------------------------------

    void BasicChains()
    {
        { const FString Got = Chain({L, L, L}, false); Expect(Got == TEXT("L01 L02 L03"), TEXT("01 LLL (on the Attack window): ") + Got); }
        { const FString Got = Chain({R, R}, false); Expect(Got == TEXT("R01 R02"), TEXT("01 RR (on the Attack window): ") + Got); }
        { const FString Got = Chain({L, L, L}, true); Expect(Got == TEXT("L01 L02 L03"), TEXT("01 LLL (through the buffer): ") + Got); }
        { const FString Got = Chain({R, R}, true); Expect(Got == TEXT("R01 R02"), TEXT("01 RR (through the buffer): ") + Got); }
        Expect(Clean(), TEXT("01 chains end idle, unlocked, flags clear"));
        float Start = -1.f, End = -1.f;
        const FVTGComboMove* Kick = Tree->FindMove(TEXT("R01"));
        UVTGActionWindowNotify::FindWindow(Kick ? Kick->Montage.Get() : nullptr, EVTGActionWindow::Attack, Start, End);
        Expect(FMath::IsNearlyEqual(Start, .38f, .005f), FString::Printf(TEXT("01 R01 hands over to R02 from %.2fs (asked: 0.38)"), Start));
    }

    void PunchOpeners()
    {
        { const FString Got = Chain({L, L, R}, true); Expect(Got == TEXT("L01 L02 R01"), TEXT("02 LLR: ") + Got); }
        { const FString Got = Chain({L, R, L}, true); Expect(Got == TEXT("L01 R01 L01"), TEXT("02 LRL: ") + Got); }
        { const FString Got = Chain({L, R, R}, false); Expect(Got == TEXT("L01 R01 R02"), TEXT("02 LRR: ") + Got); }
    }

    void KickOpeners()
    {
        { const FString Got = Chain({R, L, L}, false); Expect(Got == TEXT("R01 L01 L02"), TEXT("03 RLL: ") + Got); }
        { const FString Got = Chain({R, L, R}, true); Expect(Got == TEXT("R01 L01 R01"), TEXT("03 RLR: ") + Got); }
        { const FString Got = Chain({R, R, L}, false); Expect(Got == TEXT("R01 R02 L01"), TEXT("03 RRL: ") + Got); }
    }

    /** Reach a move by its shortest path, then try to dodge out of it before and inside its Dodge window. */
    void AttackToDodge()
    {
        struct FPath
        {
            const TCHAR* Move;
            TArray<EAction> Presses;
        };
        const FPath Paths[] = {{TEXT("L01"), {L}}, {TEXT("L02"), {L, L}}, {TEXT("L03"), {L, L, L}},
                               {TEXT("R01"), {R}}, {TEXT("R02"), {R, R}}, {TEXT("R01"), {L, R}}};
        for (const FPath& Path : Paths)
        {
            Reset();
            for (int32 Index = 0; Index < Path.Presses.Num(); ++Index)
            {
                if (Index > 0)
                    RunUntil([&] { return Open(EVTGActionWindow::Attack); });
                Press(Path.Presses[Index]);
            }
            const bool bReached = Combat->GetCurrentMove() == FName(Path.Move);
            // Too early: the startup and the hit are hers to finish.
            const bool bEarly = !Open(EVTGActionWindow::Dodge);
            Player->AddMovementInput(-Player->GetActorForwardVector(), 1.f, true); // a dodge needs a direction
            const EVTGActionResult Early = Press(EAction::Dodge);
            const bool bHeld = !bEarly || (Early != EVTGActionResult::Started && Combat->GetCurrentMove() == FName(Path.Move));
            // Inside the window it must happen - from the buffer on the first frame, or on a fresh press.
            RunUntil([&] { return Open(EVTGActionWindow::Dodge) || Combat->GetCurrentAction() == EAction::Dodge; });
            if (Combat->GetCurrentAction() != EAction::Dodge)
                Press(EAction::Dodge);
            Step();
            const bool bDodged = Combat->GetCurrentAction() == EAction::Dodge && !Attacking();
            ClearStick();
            Expect(bReached && bHeld && bDodged,
                   FString::Printf(TEXT("04 %s -> Dodge (reached=%d early-held=%d dodged=%d)"), Path.Move,
                                   bReached, bHeld, bDodged));
        }
    }

    void DodgeToAttack()
    {
        Reset();
        Player->AddMovementInput(-Player->GetActorForwardVector(), 1.f, true);
        const bool bDodge = Press(EAction::Dodge) == EVTGActionResult::Started;
        ClearStick();
        const float DodgeAt = Clock;
        Step(2);
        const EVTGActionResult Early = Press(L); // pressed mid-dodge: kept for later, never played early
        const bool bNotEarly = Early != EVTGActionResult::Started && Combat->GetCurrentAction() == EAction::Dodge;
        if (Early != EVTGActionResult::Buffered)
        {
            RunUntil([&] { return Open(EVTGActionWindow::Attack); });
            Press(L);
        }
        const bool bAttacked = RunUntil([&] { return Combat->GetCurrentMove() == TEXT("L01"); }, 2.f);
        const float Took = Clock - DodgeAt;
        // Quick means: no later than the slowest dodge's own Attack window allows, plus a frame or two.
        float Slowest = 0.f;
        for (const TCHAR* Path : DodgeMontages)
        {
            float Start = 0.f, End = 0.f;
            const auto* Montage = LoadObject<UAnimMontage>(nullptr, *(FString(Path) + TEXT(".") + FPackageName::GetShortName(Path)));
            if (Montage && UVTGActionWindowNotify::FindWindow(Montage, EVTGActionWindow::Attack, Start, End))
                Slowest = FMath::Max(Slowest, Start / FMath::Max(.01f, Montage->RateScale));
        }
        Expect(bDodge && bNotEarly && bAttacked && Slowest > 0.f && Took <= Slowest + 2.f * Frame,
               FString::Printf(TEXT("05 Dodge -> Attack: dodge=%d held=%d attack=%d after %.2fs (allowed %.2fs)"), bDodge,
                               bNotEarly, bAttacked, Took, Slowest));
    }

    /** Every dodge starts DodgeStartTime into its montage (the first frames skipped), from any direction. */
    void DodgeStart()
    {
        bool bAll = true;
        FString Seen;
        for (const FVector& Stick : {FVector(-1, 0, 0), FVector(1, 0, 0), FVector(0, 1, 0), FVector(0, -1, 0)})
        {
            Reset();
            Player->AddMovementInput(Player->GetActorTransform().TransformVectorNoScale(Stick), 1.f, true);
            const bool bDodge = Press(EAction::Dodge) == EVTGActionResult::Started;
            ClearStick();
            const FAnimMontageInstance* Playing = Anim->GetActiveMontageInstance();
            const float At = Playing ? Playing->GetPosition() : -1.f;
            bAll &= bDodge && FMath::IsNearlyEqual(At, Combat->DodgeStartTime, .001f);
            Seen += FString::Printf(TEXT(" %s@%.3f"), Playing ? *Playing->Montage->GetName().RightChop(13) : TEXT("none"), At);
        }
        Expect(bAll, FString::Printf(TEXT("19 every dodge starts %.3fs in:%s"), Combat->DodgeStartTime, *Seen));
    }

    /** Re-dodge lock: mashing dodge cannot chain dodges, but attacks still come out inside the lock. */
    void DodgeLock()
    {
        float Shortest = TNumericLimits<float>::Max();
        for (const TCHAR* Path : DodgeMontages)
        {
            float Start = 0.f, End = 0.f;
            const auto* Montage = LoadObject<UAnimMontage>(nullptr, *(FString(Path) + TEXT(".") + FPackageName::GetShortName(Path)));
            if (Montage && UVTGActionWindowNotify::FindWindow(Montage, EVTGActionWindow::Dodge, Start, End))
                Shortest = FMath::Min(Shortest, (Start - Combat->DodgeStartTime) / FMath::Max(.01f, Montage->RateScale));
        }
        // Mash dodge with the stick held (so the move cancel keeps ending each dodge early) for 3 seconds.
        Reset();
        for (int32 Tick = 0; Tick < 180; ++Tick)
        {
            Player->AddMovementInput(-Player->GetActorForwardVector(), 1.f, true);
            if (Tick % 2 == 0)
                Press(EAction::Dodge);
            Step();
        }
        ClearStick();
        TArray<float> Dodges;
        for (const FStart& Each : Started)
            if (Each.Action == EAction::Dodge)
                Dodges.Add(Each.Time);
        bool bSpaced = Dodges.Num() >= 2;
        for (int32 Index = 1; Index < Dodges.Num(); ++Index)
            bSpaced &= Dodges[Index] - Dodges[Index - 1] >= Shortest - 1.5f * Frame;
        Expect(bSpaced, FString::Printf(TEXT("05 dodge mashing: %d dodges in 3s, none sooner than the lock (%.2fs)"),
                                        Dodges.Num(), Shortest));

        // Inside the lock the other buttons still work.
        Reset();
        Player->AddMovementInput(-Player->GetActorForwardVector(), 1.f, true);
        Press(EAction::Dodge);
        ClearStick();
        RunUntil([&] { return Open(EVTGActionWindow::Attack); });
        const bool bLocked = Combat->IsDodgeLocked();
        const bool bAttack = Press(R) == EVTGActionResult::Started;
        const bool bNoDodge = Press(EAction::Dodge) != EVTGActionResult::Started && Combat->GetCurrentMove() == TEXT("R01");
        Expect(bLocked && bAttack && bNoDodge,
               FString::Printf(TEXT("05 inside the lock: locked=%d kick starts=%d dodge still refused=%d"), bLocked, bAttack, bNoDodge));
    }

    void AttackToMove()
    {
        Reset();
        Press(L);
        // A stick held through the startup does nothing until the Move window.
        Player->AddMovementInput(FVector::ForwardVector, 1.f, true);
        Step(3);
        const bool bHeld = Combat->GetCurrentMove() == TEXT("L01") && Movement() == MOVE_None;
        ClearStick();
        const bool bWindow = RunUntil([&] { return Open(EVTGActionWindow::Move); });
        Step(2);
        const bool bStillPlaying = Combat->GetCurrentMove() == TEXT("L01"); // no stick, no cancel
        Player->AddMovementInput(FVector::ForwardVector, 1.f, true);
        Step();
        const bool bReleased = Combat->GetCurrentAction() == EAction::None && Movement() == MOVE_Walking && !Attacking();
        ClearStick();
        Expect(bHeld && bWindow && bStillPlaying && bReleased,
               FString::Printf(TEXT("06 Attack -> Move: startup-held=%d window=%d no-stick-no-cancel=%d released=%d"), bHeld,
                               bWindow, bStillPlaying, bReleased));
        // And without touching anything, the move plays out and hands movement back by itself.
        Reset();
        Press(R);
        RunUntil([&] { return Idle(); }, 5.f);
        Expect(Clean(), TEXT("06 a move left alone ends unlocked with flags clear"));
    }

    void RapidInput()
    {
        Reset();
        // Mash: a press every second frame for five seconds.
        for (int32 Tick = 0; Tick < 300; ++Tick)
        {
            if (Tick % 2 == 0)
                Press(L);
            Step();
        }
        bool bOrder = Started.Num() >= 4, bNoSkip = true;
        for (int32 Index = 1; Index < Started.Num(); ++Index)
        {
            const FStart& Previous = Started[Index - 1];
            const FStart& Next = Started[Index];
            const FVTGComboMove* Expected = Tree->Follow(Previous.Move, EVTGAttackInput::Left);
            if (!Expected)
                Expected = Tree->Opener(EVTGAttackInput::Left);
            bOrder &= Expected && Expected->Id == Next.Move;
            // Each move must have reached its own Attack window before the next one replaced it.
            bNoSkip &= Next.Time - Previous.Time >= AttackDelay(Previous.Move) - 1.5f * Frame;
        }
        Expect(bOrder && bNoSkip, FString::Printf(TEXT("07 rapid input: %d moves in order=%d none cut short=%d (%s)"),
                                                 Started.Num(), bOrder, bNoSkip, *Names()));
        RunUntil([&] { return Idle(); }, 6.f);
        Expect(Clean(), TEXT("07 and it settles once the mashing stops"));
    }

    void StopInput()
    {
        // One press kept in the buffer, then hands off: exactly one more move, then nothing.
        Reset();
        Press(L);
        RunUntil([&] { return Open(EVTGActionWindow::Buffer); });
        Press(L);
        RunUntil([&] { return Idle(); }, 6.f);
        Expect(Names() == TEXT("L01 L02") && Clean(), TEXT("08 stop after a buffered press: ") + Names());
        // A press too early for the buffer is not remembered at all.
        Reset();
        Press(L);
        const bool bTooEarly = !Open(EVTGActionWindow::Buffer);
        const EVTGActionResult Early = Press(L);
        RunUntil([&] { return Idle(); }, 6.f);
        Expect(!bTooEarly || (Early == EVTGActionResult::Dropped && Names() == TEXT("L01") && Clean()),
               TEXT("08 a press before the Buffer window is dropped, not replayed later: ") + Names());
    }

    void ForcedInterrupt()
    {
        auto* HitReaction = LoadObject<UAnimMontage>(nullptr, *(FString(HitReact) + TEXT(".") + FPackageName::GetShortName(HitReact)));
        // A hit reaction replaces the move: buffer, permissions and the movement lock all go with it.
        Reset();
        Press(L);
        RunUntil([&] { return Open(EVTGActionWindow::Buffer); });
        const bool bBuffered = Press(L) == EVTGActionResult::Buffered || Combat->GetCurrentMove() == TEXT("L02");
        if (HitReaction)
            Anim->Montage_Play(HitReaction);
        Step(2);
        const bool bCleared = Combat->GetCurrentAction() == EAction::None && Combat->GetBufferedAction() == EAction::None &&
                              !Open(EVTGActionWindow::Buffer) && !Open(EVTGActionWindow::Attack) &&
                              !Open(EVTGActionWindow::Dodge) && !Open(EVTGActionWindow::Move) && !Attacking() &&
                              Movement() == MOVE_Walking;
        const int32 Before = Started.Num();
        RunUntil([&] { return Idle(); }, 4.f);
        Expect(HitReaction && bBuffered && bCleared && Started.Num() == Before,
               FString::Printf(TEXT("09 hit reaction: buffered=%d cleared=%d nothing replayed=%d"), bBuffered, bCleared,
                               Started.Num() == Before));

        // The same through Interrupt(), which death, cutscenes and the story lock use.
        Reset();
        Press(L); // L01: its Buffer bar opens before its Attack bar, so the second press is held, not played
        RunUntil([&] { return Open(EVTGActionWindow::Buffer); });
        Press(L);
        Combat->Interrupt(true);
        Step(2);
        Expect(Combat->GetCurrentAction() == EAction::None && Combat->GetBufferedAction() == EAction::None && !Attacking() &&
                   Movement() == MOVE_Walking && Started.Num() == 1,
               TEXT("09 Interrupt() clears the buffer and the move"));

        // Death: cleared too, but movement is never handed back to a corpse, and nothing new starts.
        Reset();
        Press(L);
        SetFlag(TEXT("IsDead?"), true);
        Combat->Interrupt(true);
        Step(2);
        const bool bCorpse = Movement() == MOVE_None && Combat->RequestAction(L) == EVTGActionResult::Rejected;
        SetFlag(TEXT("IsDead?"), false);
        Expect(bCorpse, TEXT("09 death: no movement handed back, no new requests"));
    }

    void WhiffAndHit()
    {
        FActorSpawnParameters Spawn;
        Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* Target = World->SpawnActor<AVTGAttackRangeTestTarget>(AVTGAttackRangeTestTarget::StaticClass(),
                                                                    FTransform(FVector(120.f, 0.f, 0.f)), Spawn);
        // Every impact effect played, by system name: only hits may play one (CombatLevelNote: hit VFX).
        TArray<FString> Played;
        const FDelegateHandle Listen = UVTGHitEffectNotify::OnPlayed.AddLambda(
            [&](const UVTGHitEffectNotify* Bar, AActor*, FVector) { Played.Add(Bar->System ? Bar->System->GetName() : TEXT("?")); });
        // Hit: the damage window reaches DealPunchDmg and the target takes it; nothing stays frozen or locked.
        const FString Hits = Chain({L, L, L}, true);
        const FString HitEffects = FString::Join(Played, TEXT(" "));
        const float Damage = Target ? Target->TotalDamage : 0.f;
        Step(30); // past any hit stop
        Expect(Target && Damage > 0.f && Hits == TEXT("L01 L02 L03") && Clean() &&
                   FMath::IsNearlyEqual(Player->CustomTimeDilation, 1.f) &&
                   FMath::IsNearlyEqual(Target->CustomTimeDilation, 1.f),
               FString::Printf(TEXT("10 hit: %s damage=%.1f idle=%d attacking=%d movement=%d dilation=%.2f/%.2f"), *Hits,
                               Damage, Idle(), Attacking(), int32(Movement()), Player->CustomTimeDilation,
                               Target ? Target->CustomTimeDilation : -1.f));
        // Whiff: same chain into empty air.
        if (Target)
            Target->SetActorLocation(FVector(5000.f, 0.f, 0.f));
        const float Before = Target ? Target->TotalDamage : 0.f;
        Played.Reset();
        const FString Misses = Chain({R, L, R}, true);
        Expect(Misses == TEXT("R01 L01 R01") && Clean() && (!Target || Target->TotalDamage == Before),
               TEXT("10 whiff: ") + Misses + TEXT(", idle afterwards, nothing hit"));
        UVTGHitEffectNotify::OnPlayed.Remove(Listen);
        Expect(HitEffects == TEXT("Sa_Hit1 Sa_Hit1 Sa_Hit2") && Played.IsEmpty(),
               FString::Printf(TEXT("11 hit VFX only on hits: LLL played [%s], a whiffed RLR played %d"), *HitEffects, Played.Num()));
    }

    // ---- v3: rules, finishers, overrides, attack types, repetition -------------------------------

    void LongChains()
    {
        struct FCase
        {
            TArray<EAction> Presses;
            const TCHAR* Want;
            const TCHAR* Label;
        };
        const FCase Cases[] = {{{L, L, L, R, R}, TEXT("L01 L02 L03 R01 R02"), TEXT("LLLRR")},
                               {{R, R, L, L, L}, TEXT("R01 R02 L01 L02 L03"), TEXT("RRLLL")},
                               {{L, L, L, R, R, L, L, L}, TEXT("L01 L02 L03 R01 R02 L01 L02 L03"), TEXT("LLLRRLLL")}};
        for (const FCase& Case : Cases)
            for (const bool bBuffered : {false, true})
            {
                const FString Got = Chain(Case.Presses, bBuffered);
                Expect(Got == Case.Want, FString::Printf(TEXT("12 %s (%s): %s"), Case.Label,
                                                         bBuffered ? TEXT("buffer") : TEXT("Attack window"), *Got));
            }
    }

    /** A finisher's own button does nothing and cannot push out the other button already waiting. */
    void Finishers()
    {
        for (const bool bLeft : {true, false})
        {
            const EAction Own = bLeft ? L : R, Other = bLeft ? R : L;
            const TArray<EAction> Reach = bLeft ? TArray<EAction>{L, L, L} : TArray<EAction>{R, R};
            Reset();
            for (int32 Index = 0; Index < Reach.Num(); ++Index)
            {
                if (Index > 0)
                    RunUntil([&] { return Open(EVTGActionWindow::Attack); });
                Press(Reach[Index]);
            }
            const FName Finisher = Combat->GetCurrentMove();
            RunUntil([&] { return Open(EVTGActionWindow::Buffer); });
            const EVTGActionResult OwnFirst = Press(Own); // nothing for the finisher's own button
            const EVTGActionResult First = Press(Other);
            // Only while the other press is waiting does the slip of the finger matter: it must not replace it.
            const bool bWaiting = First == EVTGActionResult::Buffered;
            const EVTGActionResult Mashed = bWaiting ? Press(Own) : EVTGActionResult::Dropped;
            const bool bKept = !bWaiting || Combat->GetBufferedAction() == Other;
            RunUntil([&] { return Combat->GetCurrentMove() != Finisher; }, 3.f);
            const FName After = Combat->GetCurrentMove();
            const bool bCancelled = After == (bLeft ? TEXT("R01") : TEXT("L01"));
            RunUntil([&] { return Idle(); }, 6.f);
            Expect(OwnFirst == EVTGActionResult::Dropped && Mashed == EVTGActionResult::Dropped && bKept && bCancelled,
                   FString::Printf(TEXT("13 %s: own button dropped=%d, other kept=%d (waiting=%d), cancels into %s"),
                                   *Finisher.ToString(), OwnFirst == EVTGActionResult::Dropped, bKept, bWaiting, *After.ToString()));
            // Own button alone: the finisher plays out, nothing restarts behind it.
            Reset();
            for (int32 Index = 0; Index < Reach.Num(); ++Index)
            {
                if (Index > 0)
                    RunUntil([&] { return Open(EVTGActionWindow::Attack); });
                Press(Reach[Index]);
            }
            RunUntil([&] { return Open(EVTGActionWindow::Attack); });
            const EVTGActionResult Late = Press(Own);
            RunUntil([&] { return Idle(); }, 6.f);
            Expect(Late == EVTGActionResult::Dropped && Started.Num() == Reach.Num() && Clean(),
                   FString::Printf(TEXT("13 %s + its own button: dropped, plays out (%s)"), *Finisher.ToString(), *Names()));
        }
    }

    /** What Sa tells an enemy when it asks how hard it was hit (BI_Ability's GetStaggerInfo): the HitType's index. */
    int32 AskHitType()
    {
        UFunction* Ask = Player->FindFunction(TEXT("GetStaggerInfo"));
        const FProperty* Out = Ask ? FindFProperty<FProperty>(Ask, TEXT("HitType")) : nullptr;
        if (!Out)
            return INDEX_NONE;
        TArray<uint8> Params;
        Params.SetNumZeroed(Ask->ParmsSize);
        Ask->InitializeStruct(Params.GetData());
        Player->ProcessEvent(Ask, Params.GetData());
        int32 Value = INDEX_NONE;
        if (const auto* Byte = CastField<FByteProperty>(Out))
            Value = Byte->GetPropertyValue_InContainer(Params.GetData());
        else if (const auto* Enum = CastField<FEnumProperty>(Out))
            Value = int32(Enum->GetUnderlyingProperty()->GetSignedIntPropertyValue(Enum->ContainerPtrToValuePtr<void>(Params.GetData())));
        Ask->DestroyStruct(Params.GetData());
        return Value;
    }

    /** Finishers land Heavy (E_HitType 1), everything else Light (0), and nothing is Heavy when idle. */
    void ImpactLevel()
    {
        for (const TArray<EAction>& Presses : {TArray<EAction>{L, L, L}, TArray<EAction>{R, R}})
        {
            Reset();
            FString Seen;
            bool bOK = AskHitType() == 0;
            for (int32 Index = 0; Index < Presses.Num(); ++Index)
            {
                if (Index > 0)
                    RunUntil([&] { return Open(EVTGActionWindow::Attack); });
                Press(Presses[Index]);
                const FName Move = Combat->GetCurrentMove();
                const bool bFinisher = Tree->IsFinisher(Move);
                const int32 Told = AskHitType();
                bOK &= Combat->IsHeavyHit() == bFinisher && Told == (bFinisher ? 1 : 0);
                Seen += FString::Printf(TEXT(" %s=%s"), *Move.ToString(), Told == 1 ? TEXT("Heavy") : Told == 0 ? TEXT("Light") : TEXT("?"));
            }
            RunUntil([&] { return Idle(); }, 6.f);
            bOK &= AskHitType() == 0;
            Expect(bOK, FString::Printf(TEXT("21 impact level (finisher = Heavy, idle = Light):%s"), *Seen));
        }
    }

    void Overrides()
    {
        const TArray<FVTGComboOverride> Saved = Tree->Overrides;
        const FVTGComboMove* L02 = Tree->FindMove(TEXT("L02"));
        // Replace only the animation of LRL's third press.
        FVTGComboOverride Swap;
        Swap.Inputs = TEXT("LRL");
        Swap.Montage = L02 ? L02->Montage.Get() : nullptr;
        Tree->Overrides = {Swap};
        const FString Lrl = Chain({L, R, L}, true);
        const bool bPlayed = Started.Num() == 3 && L02 && Started[2].Montage == L02->Montage;
        const FString Lll = Chain({L, L, L}, true);
        const bool bOthers = Started.Num() == 3 && Started[0].Montage == Tree->FindMove(TEXT("L01"))->Montage;
        const FString Lrll = Chain({L, R, L, L}, false);
        Expect(Lrl == TEXT("L01 R01 L01") && bPlayed && Lll == TEXT("L01 L02 L03") && bOthers && Lrll == TEXT("L01 R01 L01 L02"),
               FString::Printf(TEXT("14 override: LRL counts as %s and plays L02's animation=%d; LLL untouched=%s; "
                                    "the chain after it follows the logical move (LRLL %s)"),
                               *Lrl, bPlayed, *Lll, *Lrll));
        // Remove a transition.
        FVTGComboOverride Block;
        Block.Inputs = TEXT("LRL");
        Block.bBlock = true;
        Tree->Overrides = {Block};
        const FString Blocked = Chain({L, R, L}, false);
        Expect(Blocked == TEXT("L01 R01"), TEXT("14 override: a blocked LRL stops after R01: ") + Blocked);
        // Two live answers for one sequence are refused; a light step in a finisher's clothes is flagged.
        FVTGComboOverride Heavy = Swap;
        Heavy.Montage = Tree->FindMove(TEXT("L03"))->Montage;
        Tree->Overrides = {Swap, Heavy};
        const bool bConflict = Tree->Validate().ContainsByPredicate([](const FString& Line) { return Line.Contains(TEXT("conflicts")); });
        Tree->Overrides = {Heavy};
        const bool bWarned = !Tree->Warnings().IsEmpty();
        Expect(bConflict && bWarned, FString::Printf(TEXT("14 override: conflict refused=%d, borrowed finisher flagged=%d"), bConflict, bWarned));
        Tree->Overrides = Saved;
    }

    /** Damage follows the animation's attack type; repeating one pattern past three laps earns less. */
    void AttackTypes()
    {
        auto TypeOf = [&](FName Id) { return Tree->FindType(Tree->FindMove(Id)->AttackType); };
        Reset();
        Press(L);
        const float Light = Combat->GetAttackDamage();
        const float LightPosture = Combat->GetAttackPosture();
        RunUntil([&] { return Open(EVTGActionWindow::Attack); });
        Press(L);
        RunUntil([&] { return Open(EVTGActionWindow::Attack); });
        Press(L);
        const float Heavy = Combat->GetAttackDamage();
        const float HeavyStop = Combat->GetAttackHitStop();
        const float HeavyPosture = Combat->GetAttackPosture();
        const float Delivered = UVTGPostureComponent::PostureFromHit(Player, nullptr, false);
        Expect(TypeOf(TEXT("L01")) && TypeOf(TEXT("L03")) && FMath::IsNearlyEqual(Light, TypeOf(TEXT("L01"))->Damage) &&
                   FMath::IsNearlyEqual(Heavy, TypeOf(TEXT("L03"))->Damage) && FMath::IsNearlyEqual(HeavyStop, TypeOf(TEXT("L03"))->HitStop),
               FString::Printf(TEXT("15 attack types: L01 hits %.1f, L03 hits %.1f / %.2fs, straight from the type table"), Light, Heavy, HeavyStop));
        Expect(FMath::IsNearlyEqual(LightPosture, TypeOf(TEXT("L01"))->Posture) && FMath::IsNearlyEqual(HeavyPosture, TypeOf(TEXT("L03"))->Posture) &&
                   FMath::IsNearlyEqual(Delivered, HeavyPosture),
               FString::Printf(TEXT("15 attack types: posture L01 %.0f, L03 %.0f, and an enemy hit by L03 takes %.0f"), LightPosture,
                               HeavyPosture, Delivered));

        // An override borrowing L03's animation hits like L03, whatever it counts as.
        const TArray<FVTGComboOverride> Saved = Tree->Overrides;
        FVTGComboOverride Borrow;
        Borrow.Inputs = TEXT("RRL");
        Borrow.Montage = Tree->FindMove(TEXT("L03"))->Montage;
        Borrow.Move = TEXT("L03");
        Tree->Overrides = {Borrow};
        Reset();
        for (const EAction Each : {R, R, L})
        {
            if (Started.Num())
                RunUntil([&] { return Open(EVTGActionWindow::Attack); });
            Press(Each);
        }
        const float Borrowed = Combat->GetAttackDamage();
        Tree->Overrides = Saved;
        Expect(FMath::IsNearlyEqual(Borrowed, TypeOf(TEXT("L03"))->Damage),
               FString::Printf(TEXT("15 attack types: RRL wearing L03's animation hits %.1f (LeftHeavy)"), Borrowed));

        // LR x3 is free, the fourth lap earns 0.75.
        Reset();
        TArray<float> Scales;
        for (int32 Index = 0; Index < 8; ++Index)
        {
            if (Index > 0)
                RunUntil([&] { return Open(EVTGActionWindow::Attack); });
            Press(Index % 2 ? R : L);
            Scales.Add(Combat->GetRepetitionScale());
        }
        const FVTGAttackType* LeftLight = TypeOf(TEXT("L01"));
        const bool bFree = Scales.Num() == 8 && Scales[5] == 1.f;
        const bool bDecay = Scales.Num() == 8 && FMath::IsNearlyEqual(Scales[6], .75f) && Combat->GetCurrentLap() == 4 &&
                            FMath::IsNearlyEqual(Scales[7], .75f);
        Expect(bFree && bDecay && Names() == TEXT("L01 R01 L01 R01 L01 R01 L01 R01"),
               FString::Printf(TEXT("16 repetition: LRLRLR full, the 7th and 8th press x%.2f / x%.2f (%s)"),
                               Scales.Num() > 6 ? Scales[6] : -1.f, Scales.Num() > 7 ? Scales[7] : -1.f, *Names()));
        Expect(UVTGComboTree::Lap(TEXT("LLLRRLLL")) == 1 && UVTGComboTree::Lap(TEXT("LLL")) == 1 &&
                   UVTGComboTree::Lap(TEXT("LLLRRLLLRRLLLRRL")) == 4 && UVTGComboTree::Lap(TEXT("LRLRLRL")) == 4,
               FString::Printf(TEXT("16 repetition: LLLRRLLL lap %d and LLL lap %d (full); LLLRR x3 + L lap %d; LRLRLRL lap %d"),
                               UVTGComboTree::Lap(TEXT("LLLRRLLL")), UVTGComboTree::Lap(TEXT("LLL")),
                               UVTGComboTree::Lap(TEXT("LLLRRLLLRRLLLRRL")), UVTGComboTree::Lap(TEXT("LRLRLRL"))));
        (void)LeftLight;
    }

    /** A dodge ends the chain: the next attack starts a fresh one. */
    void DodgeResets()
    {
        Reset();
        Press(L);
        RunUntil([&] { return Open(EVTGActionWindow::Attack); });
        Press(L);
        Player->AddMovementInput(-Player->GetActorForwardVector(), 1.f, true);
        RunUntil([&] { return Open(EVTGActionWindow::Dodge); });
        Press(EAction::Dodge);
        ClearStick();
        RunUntil([&] { return Open(EVTGActionWindow::Attack); });
        Press(L);
        Expect(Combat->GetCurrentMove() == TEXT("L01") && Combat->GetChainInputs() == TEXT("L"),
               FString::Printf(TEXT("17 dodge resets the chain: after L L dodge, L plays %s, chain '%s'"),
                               *Combat->GetCurrentMove().ToString(), *Combat->GetChainInputs()));
        Reset();
        Expect(Combat->GetChainInputs().IsEmpty(), TEXT("17 and an interrupt clears it"));
    }

    /** BufferSeconds: off by default; when set, a press older than it is forgotten. */
    void BufferExpiry()
    {
        Expect(Tree->BufferSeconds == 0.f, TEXT("18 buffer expiry is off by default"));
        Tree->BufferSeconds = .02f;
        Reset();
        Press(L);
        RunUntil([&] { return Open(EVTGActionWindow::Buffer); });
        const bool bEarly = !Open(EVTGActionWindow::Attack);
        const EVTGActionResult Held = Press(L);
        Step(2); // past the expiry, before L01's Attack bar
        const bool bForgotten = Combat->GetBufferedAction() == EAction::None;
        RunUntil([&] { return Idle(); }, 6.f);
        Tree->BufferSeconds = 0.f;
        Expect(!bEarly || (Held == EVTGActionResult::Buffered && bForgotten && Names() == TEXT("L01")),
               FString::Printf(TEXT("18 with 0.02s, a held press expires (%s)"), *Names()));
    }

    /** Every unarmed move carries a trail on a hand or foot and an impact bar over its hit. */
    void EffectsAuthored()
    {
        const auto* Trail = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/VFX/SlashTrail_SoftTofu/Niagara/NS_Trail_SaHit1.NS_Trail_SaHit1"));
        const TSet<FString> Joints = {TEXT("hand_l"), TEXT("hand_r"), TEXT("ball_l"), TEXT("ball_r"), TEXT("foot_l"), TEXT("foot_r")};
        FString Report;
        bool bAll = Trail != nullptr;
        for (const FVTGComboMove& Move : Tree->Moves)
        {
            const UAnimMontage* Montage = Move.Montage;
            FString TrailJoint = TEXT("-"), Impact = TEXT("-");
            float DamageAt = -1.f;
            bool bCovers = false;
            for (const FAnimNotifyEvent& Event : Montage ? Montage->Notifies : TArray<FAnimNotifyEvent>())
            {
                const UAnimNotifyState* State = Event.NotifyStateClass;
                if (!State)
                    continue;
                if (State->GetClass()->GetName() == TEXT("Notify_Damage_C"))
                    DamageAt = Event.GetTriggerTime();
                if (const FProperty* Template = State->GetClass()->FindPropertyByName(TEXT("Template")))
                    if (*Template->ContainerPtrToValuePtr<UNiagaraSystem*>(const_cast<UAnimNotifyState*>(State)) == Trail)
                        if (const FProperty* Socket = State->GetClass()->FindPropertyByName(TEXT("SocketName")))
                            TrailJoint = Socket->ContainerPtrToValuePtr<FName>(const_cast<UAnimNotifyState*>(State))->ToString();
            }
            for (const FAnimNotifyEvent& Event : Montage ? Montage->Notifies : TArray<FAnimNotifyEvent>())
                if (const auto* Bar = Cast<UVTGHitEffectNotify>(Event.NotifyStateClass))
                {
                    Impact = Bar->System ? Bar->System->GetName() : TEXT("none");
                    bCovers = DamageAt >= Event.GetTriggerTime() && DamageAt <= Event.GetEndTriggerTime();
                }
            // A charged strike has a hit effect of its own; every other finisher the big spark, the rest the small one.
            const FString Want = Move.Input == EVTGAttackInput::Charge ? TEXT("NS_Hit_ChargedAttack")
                                 : Tree->IsFinisher(Move.Id)          ? TEXT("Sa_Hit2")
                                                                      : TEXT("Sa_Hit1");
            bAll &= Joints.Contains(TrailJoint.ToLower()) && Impact == Want && bCovers;
            Report += FString::Printf(TEXT(" %s[%s %s%s]"), *Move.Id.ToString(), *TrailJoint, *Impact, bCovers ? TEXT("") : TEXT(" MISSES HIT"));
        }
        Expect(bAll, TEXT("11 effects authored: trail on a hand/foot, impact over the hit:") + Report);
    }

    /** Not one of the ten, but the old facing pass's promise: every strike turns to the nearest enemy first. */
    void Facing()
    {
        UClass* Enemy = LoadClass<ACharacter>(nullptr, TEXT("/Game/Characters/NPC/GenericOnes/DrunkBarFightGuy/BP_Enm_BarFighter.BP_Enm_BarFighter_C"));
        if (!Enemy)
            return;
        Reset();
        FActorSpawnParameters Spawn;
        Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        AActor* Near = World->SpawnActor<ACharacter>(Enemy, FTransform(FVector(0.f, 240.f, 0.f)), Spawn);
        Press(L);
        const float Yaw = Player->GetActorRotation().Yaw;
        Expect(Near && FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, 90.f)) < 1.f,
               FString::Printf(TEXT("extra: the strike turns to the nearest enemy before it plays (yaw %.1f)"), Yaw));
        Reset();
        if (Near)
            Near->Destroy();
    }

    /**
     * 22 the switch button. Four things, in the order they go wrong if they are not watched:
     *
     *   - with nothing picked up it is not a button at all (it must not clear a chain she is in);
     *   - what she owns and what she holds are separate, and holding a thing owns it;
     *   - "L, E, L" switches and then opens the OTHER tree's chain, so the switch cannot eat the
     *     press queued behind it and the press cannot be answered by the weapon she just put away;
     *   - an interrupt forgets a switch that was still waiting for its window.
     */
    void WeaponSwitch()
    {
        const auto* Hammered = LoadObject<UVTGComboTree>(nullptr, *(FString(HammerTree) + TEXT(".") + FPackageName::GetShortName(HammerTree)));
        if (!Hammered || !Combat->WeaponTrees.Contains(HammerKey))
        {
            UE_LOG(LogTemp, Display, TEXT("COMBO      no hammer tree wired - skipping 22"));
            return;
        }
        Reset();
        Combat->ResetLoadout();
        Expect(Combat->GetOwnedWeapons().Num() == 1 && Combat->GetEquippedWeapon() == 0,
               TEXT("22 switch: a fresh level leaves her with her fists and nothing owned"));

        Press(L);
        RunUntil([&] { return Open(EVTGActionWindow::Attack); });
        const FString Chain = Combat->GetChainInputs();
        const FName Playing = Combat->GetCurrentMove();
        const EVTGActionResult Refused = Combat->RequestWeaponCycle();
        Expect(Refused == EVTGActionResult::Rejected && Combat->GetChainInputs() == Chain && Combat->GetCurrentMove() == Playing &&
                   Combat->GetEquippedWeapon() == 0,
               FString::Printf(TEXT("22 switch: with nothing owned the button does nothing - %s is still playing, chain '%s'"),
                               *Playing.ToString(), *Chain));

        Reset();
        Combat->GrantWeapon(1);
        Expect(Combat->GetOwnedWeapons().Num() == 2 && Combat->IsWeaponOwned(1) && Combat->GetEquippedWeapon() == 0,
               TEXT("22 switch: picking one up is owning it, not holding it"));
        const EVTGActionResult Took = Combat->RequestWeaponCycle();
        Expect(Took == EVTGActionResult::Started && Combat->GetEquippedWeapon() == 1 && Combat->GetActiveTree() == Hammered,
               TEXT("22 switch: from idle it takes the weapon out and the hammer's tree answers the buttons"));
        Reset();
        Press(L);
        Expect(Combat->GetCurrentMove() == TEXT("H01"),
               FString::Printf(TEXT("22 switch: the left button swings the hammer (%s)"), *Combat->GetCurrentMove().ToString()));
        RunUntil([&] { return Open(EVTGActionWindow::Attack); });
        Press(R);
        Expect(Combat->GetCurrentMove() == TEXT("R01"),
               FString::Printf(TEXT("22 switch: a swing can be taken over by the same kick she throws bare-handed (%s)"),
                               *Combat->GetCurrentMove().ToString()));

        // L, E, L from fists: the switch waits for L01's Attack bar, then the press behind it opens
        // the hammer's chain at H01 - not L02, which is where that press would have gone.
        Reset();
        Combat->ResetLoadout();
        Combat->GrantWeapon(1);
        Press(L);
        const EVTGActionResult Waiting = Combat->RequestWeaponCycle();
        Expect(Waiting == EVTGActionResult::Buffered && Combat->GetBufferedAction() == EAction::None,
               TEXT("22 switch: pressed mid-swing it waits for the window and leaves the buffer slot free"));
        RunUntil([&] { return Open(EVTGActionWindow::Buffer); });
        const EVTGActionResult Queued = Press(L);
        RunUntil([&] { return Combat->GetCurrentMove() == TEXT("H01"); }, 3.f);
        Expect(Queued == EVTGActionResult::Buffered && Combat->GetEquippedWeapon() == 1 &&
                   Combat->GetCurrentMove() == TEXT("H01"),
               FString::Printf(TEXT("22 switch: L E L switches and plays H01, not the fist's next move (%s, chain '%s')"),
                               *Combat->GetCurrentMove().ToString(), *Combat->GetChainInputs()));

        Reset();
        Combat->ResetLoadout();
        Combat->GrantWeapon(1);
        Press(L);
        Combat->RequestWeaponCycle();
        Combat->Interrupt(true);
        Step(4);
        Expect(Combat->GetEquippedWeapon() == 0,
               TEXT("22 switch: an interrupt forgets a switch that was still waiting"));
        Combat->ResetLoadout();
        Reset();
    }

    // ---- 23 holding LMB ------------------------------------------------------------------------

    void Hold(bool bHeld) { FVTGComboRegression::HoldCharge(Combat, bHeld); }
    EVTGChargePhase Phase() const { return Combat->GetChargePhase(); }
    bool StartedMove(const TCHAR* Id) const
    {
        return Started.ContainsByPredicate([Id](const FStart& Each) { return Each.Move == FName(Id); });
    }

    /** The charge move's montage instance while it is the current action, or null. */
    FAnimMontageInstance* ChargeInstance() const
    {
        const UAnimMontage* Montage = Combat->IsChargeAttack() ? Combat->GetCurrentMontage() : nullptr;
        return Montage ? Anim->GetActiveInstanceForMontage(Montage) : nullptr;
    }
    /** Frozen on the charge move's VTG Charge Hold right now? */
    bool HeldOnMarker() const
    {
        const FAnimMontageInstance* Instance = ChargeInstance();
        float At = -1.f;
        return Instance && !Instance->IsPlaying() && UVTGChargeHoldNotify::FindHold(Instance->Montage, At) &&
               FMath::IsNearlyEqual(Instance->GetPosition(), At, .002f);
    }

    /**
     * The charge, on both weapons. What each case guards against:
     *   - a tap, or a hold let go before the wind-up starts, is exactly one normal attack;
     *   - holding on: once the punch may be taken over, the charge move starts as the wind-up and freezes
     *     on its VTG Charge Hold; full and let go, it strikes from that frame with the derived numbers
     *     (Left Heavy damage, twice its posture) - the same montage instance, never a second start;
     *   - let go before full, the wind-up is dropped;
     *   - a kick takes the wind-up over: fists keep counting, the hammer starts again from zero;
     *   - a dodge, an interrupt and a weapon switch all leave nothing behind.
     */
    void Charge()
    {
        const FVTGChargeSettings& Settings = Tree->Charge;
        if (!Settings.bEnabled || !Tree->Opener(EVTGAttackInput::Charge))
        {
            Expect(false, TEXT("23 charge: the unarmed tree has no charge (run -Apply)"));
            return;
        }
        const float Full = Settings.HoldThreshold + Settings.FullChargeTime;
        const FVTGComboMove* ChargeMove = Tree->Opener(EVTGAttackInput::Charge);
        float HoldAt = -1.f;
        const bool bHasHold = ChargeMove && UVTGChargeHoldNotify::FindHold(ChargeMove->Montage, HoldAt);
        Expect(bHasHold,
               FString::Printf(TEXT("23 charge: C01 (%s) has a VTG Charge Hold (at %.2fs)"), ChargeMove ? *GetNameSafe(ChargeMove->Montage) : TEXT("-"),
                               HoldAt));

        // Tap: under the threshold, then let go.
        Reset();
        Hold(true);
        Press(L);
        Step(FMath::Max(1, FMath::FloorToInt(Settings.HoldThreshold * .5f / Frame)));
        const bool bTapHolding = Phase() == EVTGChargePhase::Holding;
        Hold(false);
        RunUntil([&] { return Idle(); }, 6.f);
        Expect(bTapHolding && Names() == TEXT("L01") && Phase() == EVTGChargePhase::None,
               TEXT("23 charge: a tap is one normal attack (") + Names() + TEXT(")"));

        // Charging, but the punch still owns her: let go and it was only the punch.
        Reset();
        Hold(true);
        Press(L);
        RunUntil([&] { return Phase() == EVTGChargePhase::Charging; }, 2.f);
        const bool bChargingInPunch = Phase() == EVTGChargePhase::Charging && Combat->GetCurrentMove() == TEXT("L01") && !Combat->IsChargePosing();
        Hold(false);
        RunUntil([&] { return Idle(); }, 6.f);
        Expect(bChargingInPunch && Names() == TEXT("L01"),
               TEXT("23 charge: let go while the punch still plays = nothing more (") + Names() + TEXT(")"));

        // Full hold from a punch: the wind-up starts at the punch's Attack window, freezes on the marker,
        // and letting go strikes from there with the derived numbers.
        Reset();
        Hold(true);
        Press(L);
        bool bPunchWindowFirst = true;
        RunUntil([&] { bPunchWindowFirst &= Combat->IsChargePosing() || Combat->GetCurrentMove() != TEXT("C01");
                       return Combat->IsChargePosing(); }, 2.f);
        const bool bPosing = Combat->IsChargePosing() && Names() == TEXT("L01 C01");
        RunUntil([&] { return Phase() == EVTGChargePhase::Ready; }, Full + 1.f);
        const float ReadyAt = Combat->GetChargeSeconds();
        const int32 StartsBefore = Started.Num();
        Step(30); // held on past Ready: frozen, nothing new starts
        const bool bFrozen = HeldOnMarker() && Started.Num() == StartsBefore;
        const int32 PoseInstance = Started.Num() ? Started.Last().Instance : INDEX_NONE;
        Hold(false);
        Step(2);
        const FAnimMontageInstance* Struck = ChargeInstance();
        const bool bStrikes = Struck && Struck->IsPlaying() && Struck->GetInstanceID() == PoseInstance && !Combat->IsChargePosing() &&
                              Struck->GetPosition() > HoldAt;
        const FVTGAttackType* Heavy = Tree->FindType(TEXT("LeftHeavy"));
        const float Damage = Combat->GetAttackDamage(), Posture = Combat->GetAttackPosture();
        const bool bHeavy = Combat->IsHeavyHit();
        RunUntil([&] { return Idle(); }, 6.f);
        Expect(bPunchWindowFirst && bPosing && bFrozen && bStrikes,
               FString::Printf(TEXT("23 charge: wind-up after the punch=%d, frozen on the marker while held=%d, let go strikes on from it=%d (%s)"),
                               bPosing, bFrozen, bStrikes, *Names()));
        Expect(FMath::IsNearlyEqual(ReadyAt, Full, 2.f * Frame) && Names() == TEXT("L01 C01"),
               FString::Printf(TEXT("23 charge: full after %.2fs of holding (asked %.2f), one C01 in all: %s"), ReadyAt, Full, *Names()));
        // The multipliers are the user's to tune: read them off the row, never pin them here.
        const FVTGAttackType* LeftCharged = Tree->FindType(TEXT("LeftCharged"));
        Expect(Heavy && LeftCharged && FMath::IsNearlyEqual(Damage, Heavy->Damage * LeftCharged->DamageScale) &&
                   FMath::IsNearlyEqual(Posture, Heavy->Posture * LeftCharged->PostureScale) && bHeavy,
               FString::Printf(TEXT("23 charge: C01 hits %.1f damage / %.1f posture (LeftHeavy %.1f x%.2f / %.1f x%.2f), heavy=%d"), Damage, Posture,
                               Heavy ? Heavy->Damage : -1.f, LeftCharged ? LeftCharged->DamageScale : -1.f, Heavy ? Heavy->Posture : -1.f,
                               LeftCharged ? LeftCharged->PostureScale : -1.f, bHeavy));

        // Let go in the wind-up before full: the wind-up is dropped, nothing strikes.
        Reset();
        Hold(true);
        Press(L);
        RunUntil([&] { return Combat->IsChargePosing(); }, 2.f);
        const bool bEarly = Combat->IsChargePosing() && Phase() == EVTGChargePhase::Charging;
        Hold(false);
        Step(2);
        const bool bDropped = !Combat->IsChargeAttack() && !Combat->IsChargePosing() && Phase() == EVTGChargePhase::None;
        RunUntil([&] { return Idle(); }, 6.f);
        Expect(bEarly && bDropped && Names() == TEXT("L01 C01"),
               FString::Printf(TEXT("23 charge: let go in the wind-up before full drops it=%d (%s)"), bDropped, *Names()));

        // Fists: a kick takes the wind-up over and the count goes on; the wind-up comes back after it.
        Reset();
        Hold(true);
        Press(L);
        RunUntil([&] { return Combat->IsChargePosing(); }, 2.f);
        const float CountedBeforeKick = Combat->GetChargeSeconds();
        const EVTGActionResult Kick = Press(R);
        Step(2);
        const bool bKickTook = Kick == EVTGActionResult::Started && Combat->GetCurrentMove() == TEXT("R01") &&
                               Combat->GetChargeSeconds() > CountedBeforeKick && !Combat->IsChargePosing();
        RunUntil([&] { return Combat->IsChargePosing(); }, 3.f);
        RunUntil([&] { return Phase() == EVTGChargePhase::Ready; }, 3.f);
        Step(10);
        Hold(false);
        RunUntil([&] { return Idle(); }, 6.f);
        Expect(bKickTook && Names() == TEXT("L01 C01 R01 C01"),
               FString::Printf(TEXT("23 charge: fists - a kick takes the wind-up and keeps the count=%d, then back to it: %s"), bKickTook, *Names()));

        // A dodge, an interrupt and a weapon switch leave nothing behind.
        Reset();
        Hold(true);
        Press(L);
        RunUntil([&] { return Combat->IsChargePosing(); }, 2.f);
        Player->AddMovementInput(-Player->GetActorForwardVector(), 1.f, true); // a dodge needs a direction
        const EVTGActionResult Dodged = Press(EAction::Dodge);
        ClearStick();
        Step(2);
        const bool bDodgeCleared = Dodged == EVTGActionResult::Started && !Combat->IsChargePosing() && Phase() == EVTGChargePhase::None &&
                                   Combat->GetChargeSeconds() == 0.f;
        const FString DodgeReport = FString::Printf(TEXT("dodge=%d action=%d posing=%d phase=%d seconds=%.2f locked=%d"), int32(Dodged),
                                                    int32(Combat->GetCurrentAction()), Combat->IsChargePosing(), int32(Phase()),
                                                    Combat->GetChargeSeconds(), Combat->IsDodgeLocked());
        Reset();
        Hold(true);
        Press(L);
        RunUntil([&] { return Phase() == EVTGChargePhase::Ready; }, Full + 1.f);
        Combat->Interrupt(true);
        const bool bInterruptCleared = Phase() == EVTGChargePhase::None && !Combat->IsChargePosing() && !Combat->IsChargeAttack();
        const int32 StartsAtInterrupt = Started.Num();
        Hold(false);
        Step(30);
        const bool bNothingAfter = Started.Num() == StartsAtInterrupt;
        Expect(bDodgeCleared && bInterruptCleared && bNothingAfter,
               FString::Printf(TEXT("23 charge: a dodge takes the wind-up and clears=%d (%s), interrupt clears=%d and letting go afterwards does nothing=%d"),
                               bDodgeCleared, *DodgeReport, bInterruptCleared, bNothingAfter));

        // Derived numbers follow their base: retune LeftHeavy and LeftCharged follows.
        FVTGAttackType* Base = Tree->AttackTypes.FindByPredicate([](const FVTGAttackType& T) { return T.Name == TEXT("LeftHeavy"); });
        const FVTGAttackType* Charged = Tree->FindType(TEXT("LeftCharged"));
        if (Base && Charged)
        {
            const float Was = Base->Posture;
            Base->Posture = Was + 7.f;
            Tree->RefreshDerivedTypes();
            const float Followed = Charged->Posture;
            Base->Posture = Was;
            Tree->RefreshDerivedTypes();
            Expect(FMath::IsNearlyEqual(Followed, (Was + 7.f) * Charged->PostureScale) && FMath::IsNearlyEqual(Charged->Posture, Was * Charged->PostureScale) &&
                       Charged->bDerived && !Base->bDerived,
                   FString::Printf(TEXT("23 charge: LeftCharged follows LeftHeavy (%.1f posture -> %.1f)"), Was + 7.f, Followed));
        }
        else
            Expect(false, TEXT("23 charge: LeftHeavy / LeftCharged missing"));

        // The hammer: the swing owns her until its Attack bar, and a kick throws the charge away.
        const auto* Hammered = LoadObject<UVTGComboTree>(nullptr, *(FString(HammerTree) + TEXT(".") + FPackageName::GetShortName(HammerTree)));
        if (!Hammered || !Combat->WeaponTrees.Contains(HammerKey) || !Hammered->Charge.bEnabled)
        {
            Expect(false, TEXT("23 charge: the hammer tree has no charge (run -Apply)"));
            return;
        }
        Reset();
        Combat->ResetLoadout();
        Combat->GrantWeapon(1);
        Combat->RequestWeaponCycle();
        Reset();
        Hold(true);
        Press(L);
        bool bWaitedForBar = true;
        RunUntil([&] { bWaitedForBar &= Combat->GetChargeSeconds() == 0.f || Open(EVTGActionWindow::Attack);
                       return Open(EVTGActionWindow::Attack); });
        Step(6);
        const bool bCountsAfterBar = Combat->GetChargeSeconds() > 0.f;
        Press(R);
        Step(2);
        const bool bKickReset = Combat->GetCurrentMove() == TEXT("R01") && Combat->GetChargeSeconds() == 0.f &&
                                Phase() == EVTGChargePhase::None;
        RunUntil([&] { return Combat->IsChargePosing(); }, 6.f);
        const bool bPosedAfterKick = Combat->IsChargePosing();
        // A kick in the wind-up: the hammer loses the whole charge.
        Press(R);
        Step(2);
        const bool bWindUpKickReset = Combat->GetCurrentMove() == TEXT("R01") && Combat->GetChargeSeconds() == 0.f && !Combat->IsChargePosing();
        RunUntil([&] { return Phase() == EVTGChargePhase::Ready; }, 6.f);
        const bool bRestartedFromZero = Combat->GetCurrentAction() != EAction::AttackRight || Open(EVTGActionWindow::Attack);
        Hold(false);
        Step(2);
        const FVTGAttackType* HammerHeavy = Hammered->FindType(TEXT("HammerHeavy"));
        const float HammerPosture = Combat->GetAttackPosture();
        const FName HammerMove = Combat->GetCurrentMove();
        const bool bHammerStrikes = ChargeInstance() && ChargeInstance()->IsPlaying();
        RunUntil([&] { return Idle(); }, 8.f);
        Expect(bWaitedForBar && bCountsAfterBar && bKickReset && bPosedAfterKick && bWindUpKickReset && bRestartedFromZero,
               FString::Printf(TEXT("23 charge: hammer waits for H01's Attack bar=%d, then counts=%d, a kick resets it=%d, wind-up=%d, a kick in the wind-up resets it=%d, full again only after=%d"),
                               bWaitedForBar, bCountsAfterBar, bKickReset, bPosedAfterKick, bWindUpKickReset, bRestartedFromZero));
        const FVTGAttackType* HammerCharged = Hammered->FindType(TEXT("HammerCharged"));
        Expect(HammerMove == TEXT("C01") && bHammerStrikes && HammerHeavy && HammerCharged &&
                   FMath::IsNearlyEqual(HammerPosture, HammerHeavy->Posture * HammerCharged->PostureScale) &&
                   Names() == TEXT("H01 R01 C01 R01 C01"),
               FString::Printf(TEXT("23 charge: hammer let go = %s, posture %.1f (HammerHeavy %.1f x%.2f)"), *Names(), HammerPosture,
                               HammerHeavy ? HammerHeavy->Posture : -1.f, HammerCharged ? HammerCharged->PostureScale : -1.f));

        // Switching weapons mid-charge: the charge belonged to the hammer.
        Reset();
        Hold(true);
        Press(L);
        RunUntil([&] { return Combat->IsChargePosing(); }, 4.f);
        const bool bWasCharging = Combat->IsChargePosing();
        Combat->ResetLoadout(); // fists back in her hands mid-charge, as a switch would
        Step(1);
        Expect(bWasCharging && Combat->GetChargeSeconds() < 2.f * Frame && !Combat->IsChargeAttack(),
               FString::Printf(TEXT("23 charge: a weapon change drops the wind-up and starts the count again (%.3fs)"), Combat->GetChargeSeconds()));
        Combat->ResetLoadout();
        Reset();
    }
};

int32 Run()
{
    TGuardValue<bool> Scripts(GAllowActorScriptExecutionInEditor, true);
    auto* Blueprint = LoadObject<UBlueprint>(nullptr, TEXT("/Game/ThirdPerson/Blueprints/BP_Player_Sa.BP_Player_Sa"));
    auto* Unarmed = LoadObject<UVTGComboTree>(nullptr, *(FString(UnarmedTree) + TEXT(".") + FPackageName::GetShortName(UnarmedTree)));
    if (!Blueprint || !Unarmed)
    {
        UE_LOG(LogTemp, Error, TEXT("COMBO TEST cannot run: %s missing (run -Apply first)"), Blueprint ? UnarmedTree : PlayerBlueprint);
        return 40;
    }
    auto Init = UWorld::InitializationValues()
                    .AllowAudioPlayback(false)
                    .RequiresHitProxies(false)
                    .CreatePhysicsScene(true)
                    .CreateNavigation(false)
                    .CreateAISystem(false)
                    .ShouldSimulatePhysics(false)
                    .SetTransactional(false);
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("ComboTest"), nullptr, true, ERHIFeatureLevel::Num, &Init);
    FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
    Context.SetCurrentWorld(World);
    auto* GameInstance = NewObject<UGameInstance>();
    World->SetGameInstance(GameInstance);
    Context.OwningGameInstance = GameInstance;
    // APawn::ShouldTakeDamage refuses damage without an authority game mode, even in a game world.
    World->SetGameMode(FURL(nullptr, TEXT("/Engine/Maps/Entry?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute));

    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    FSuite Suite;
    Suite.World = World;
    Suite.Player = World->SpawnActor<ACharacter>(Blueprint->GeneratedClass, FTransform::Identity, Spawn);
    check(Suite.Player);
    // Montages only: the locomotion AnimBP is not what is under test, and it needs a renderer.
    Suite.Player->GetMesh()->SetAnimInstanceClass(UAnimInstance::StaticClass());
    Suite.Player->GetMesh()->InitAnim(true);
    Suite.Anim = Suite.Player->GetMesh()->GetAnimInstance();
    Suite.Combat = Suite.Player->FindComponentByClass<UVTGCombatComponent>();
    if (!Suite.Combat)
    {
        // Before -Apply has wired the Blueprint, the logic is still testable on a component added here.
        UE_LOG(LogTemp, Warning, TEXT("COMBO TEST BP_Player_Sa has no Combat component yet - testing an added one"));
        Suite.Combat = NewObject<UVTGCombatComponent>(Suite.Player, TEXT("Combat"));
        Suite.Combat->DefaultTree = Unarmed;
        Suite.Player->AddInstanceComponent(Suite.Combat);
        Suite.Combat->RegisterComponent();
    }
    Suite.Tree = Suite.Combat->GetActiveTree();
    for (const TCHAR* Name : {TEXT("InCombat"), TEXT("CanAttack?"), TEXT("CanPunch?")})
        Suite.SetFlag(Name, true);
    for (const TCHAR* Name : {TEXT("StoryMode?"), TEXT("HasWeaponInHand"), TEXT("IsDead?")})
        Suite.SetFlag(Name, false);

    const TArray<FString> Problems = Suite.Tree ? Suite.Tree->Validate() : TArray<FString>{TEXT("no tree")};
    for (const FString& Problem : Problems)
        UE_LOG(LogTemp, Display, TEXT("COMBO      tree: %s"), *Problem);
    Suite.Expect(Problems.IsEmpty(), TEXT("00 the unarmed tree is valid"));

    Suite.BasicChains();
    Suite.PunchOpeners();
    Suite.KickOpeners();
    Suite.AttackToDodge();
    Suite.DodgeToAttack();
    Suite.DodgeStart();
    Suite.DodgeLock();
    Suite.AttackToMove();
    Suite.RapidInput();
    Suite.StopInput();
    Suite.ForcedInterrupt();
    Suite.LongChains();
    Suite.Finishers();
    Suite.ImpactLevel();
    Suite.Overrides();
    Suite.AttackTypes();
    Suite.DodgeResets();
    Suite.BufferExpiry();
    Suite.EffectsAuthored();
    Suite.WhiffAndHit();
    Suite.Facing();
    Suite.WeaponSwitch();
    Suite.Charge();

    UE_LOG(LogTemp, Display, TEXT("COMBO TEST failures=%d"), Suite.Failures);
    GEngine->DestroyWorldContext(World);
    World->DestroyWorld(false);
    return Suite.Failures ? 30 : 0;
}
} // namespace VTGComboTests

int32 VTGRunComboRegression()
{
    return VTGComboTests::Run();
}
