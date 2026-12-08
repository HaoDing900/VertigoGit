#pragma once

#include "CoreMinimal.h"
#include "VTGCombatTypes.generated.h"

/**
 * The four permissions a move hands out, each authored as its own bar on the montage's timeline
 * (UVTGActionWindowNotify). The montage is the single source of truth: whether a window is open is
 * read off the timeline at the current play position, never accumulated from notify callbacks.
 *
 * Buffer is not like the other three. The cancels answer "may the next action START now"; Buffer
 * answers "may a press be REMEMBERED now". A remembered press does nothing by itself - it waits for
 * the cancel window it needs (Attack or Dodge) and fires on the first frame that window is open.
 *
 * Usual order on one move: Buffer opens first, Attack and Dodge once the hit has been paid for,
 * Move last, in the recovery tail.
 */
UENUM(BlueprintType)
enum class EVTGActionWindow : uint8
{
    /** A press inside this bar is kept (one slot, newest wins) until the window it needs opens. */
    Buffer UMETA(DisplayName = "Buffer (预输入)"),
    /** The next attack - the next node of the combo tree - may take over. */
    Attack UMETA(DisplayName = "Attack Cancel (攻击接管)"),
    /** A dodge may take over. */
    Dodge UMETA(DisplayName = "Dodge Cancel (闪避接管)"),
    /** Movement input ends the move and hands the character back to locomotion. */
    Move UMETA(DisplayName = "Move Cancel (恢复移动)"),
    Count UMETA(Hidden)
};

/**
 * Which button an attack belongs to. The combo tree is keyed on this, so a new button is a new value.
 * Written as one letter in a chain string ("LRC"): L, R, C.
 */
UENUM(BlueprintType)
enum class EVTGAttackInput : uint8
{
    Left UMETA(DisplayName = "Left (LMB)"),
    Right UMETA(DisplayName = "Right (RMB)"),
    /**
     * Letting go of a held LMB once it is fully charged (the tree's Charge settings). The press itself
     * was already a Left attack; this is the second, separate thing a held button asks for.
     */
    Charge UMETA(DisplayName = "Charge (release a full LMB hold)"),
};

/** Every action the combat component can be asked for. Also what the one-slot input buffer holds. */
UENUM(BlueprintType)
enum class EVTGCombatAction : uint8
{
    None,
    AttackLeft,
    AttackRight,
    Dodge,
    /** A full charge let go: the tree's Charge move for where the chain is. Asked for by the component itself. */
    AttackCharge,
};

/**
 * Where a held LMB is. Timing is counted hold time (see the tree's Charge settings); the attack it
 * leads to is a separate request, made when a Ready hold is let go.
 */
UENUM(BlueprintType)
enum class EVTGChargePhase : uint8
{
    /** Not held, or held where it cannot count (dodging, hit, a right attack on a weapon that forbids it). */
    None,
    /** Held, under HoldThreshold: still just a press. */
    Holding,
    /** A charge: building towards FullChargeTime. Letting go now does nothing more. */
    Charging,
    /** Fully charged. Letting go asks for the Charge move. */
    Ready,
};

/** What happened to one request. Useful in Blueprint for feedback (a "no" sound on Rejected, say). */
UENUM(BlueprintType)
enum class EVTGActionResult : uint8
{
    /** Not allowed at all right now: dead, locked by a cutscene, out of combat, nothing to play. */
    Rejected,
    /** It is playing. */
    Started,
    /** Kept in the buffer; it will start when its cancel window opens. */
    Buffered,
    /** Too early: no window that could take it was open, so the press was ignored. */
    Dropped,
};

/** Why an action stopped owning the character. */
UENUM(BlueprintType)
enum class EVTGActionEnd : uint8
{
    /** Played out. */
    Finished,
    /** Handed over on purpose: chained into the next move, cancelled into a dodge or into movement. */
    Cancelled,
    /** Taken away from outside: a hit reaction, death, a cutscene, Interrupt(). Clears the buffer. */
    Interrupted,
};

namespace VTGCombat
{
inline bool IsAttack(EVTGCombatAction Action)
{
    return Action == EVTGCombatAction::AttackLeft || Action == EVTGCombatAction::AttackRight ||
           Action == EVTGCombatAction::AttackCharge;
}
inline EVTGAttackInput InputOf(EVTGCombatAction Action)
{
    return Action == EVTGCombatAction::AttackRight    ? EVTGAttackInput::Right
           : Action == EVTGCombatAction::AttackCharge ? EVTGAttackInput::Charge
                                                      : EVTGAttackInput::Left;
}
inline EVTGCombatAction ActionOf(EVTGAttackInput Input)
{
    return Input == EVTGAttackInput::Right    ? EVTGCombatAction::AttackRight
           : Input == EVTGAttackInput::Charge ? EVTGCombatAction::AttackCharge
                                              : EVTGCombatAction::AttackLeft;
}
/** The letter a press is written as in a chain string: "LRC". */
inline TCHAR LetterOf(EVTGAttackInput Input)
{
    return Input == EVTGAttackInput::Right ? TEXT('R') : Input == EVTGAttackInput::Charge ? TEXT('C') : TEXT('L');
}
/** The other way round; false for anything that is not L, R or C (either case). */
inline bool InputOfLetter(TCHAR Letter, EVTGAttackInput& Out)
{
    switch (FChar::ToUpper(Letter))
    {
    case TEXT('L'):
        Out = EVTGAttackInput::Left;
        return true;
    case TEXT('R'):
        Out = EVTGAttackInput::Right;
        return true;
    case TEXT('C'):
        Out = EVTGAttackInput::Charge;
        return true;
    default:
        return false;
    }
}
/** The cancel window an action needs in order to take over a move that is still playing. */
inline EVTGActionWindow WindowFor(EVTGCombatAction Action)
{
    return Action == EVTGCombatAction::Dodge ? EVTGActionWindow::Dodge : EVTGActionWindow::Attack;
}
} // namespace VTGCombat
