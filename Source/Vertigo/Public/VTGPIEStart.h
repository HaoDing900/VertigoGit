#pragma once
#include "CoreMinimal.h"

#if WITH_EDITOR
class UWorld;

/**
 * What the editor toolbar asked the next Play to start at. Filled by the editor module right before
 * PIE begins; read by AVTGLevelManagerBase. Applies only to a PIE world of the same map that nobody
 * travelled into with an explicit stage - so after the first Open Level it is inert, exactly like the
 * BPLM's own TestStage. Compiled out of packaged builds.
 */
struct VERTIGO_API FVTGPIEStart
{
    bool bActive = false;
    FName Map;          // short map name, as GetCurrentLevelName(World, true) reports it
    FName Stage;        // None = whatever the level would use anyway
    FName SubStage;     // None = the stage's default flow
    bool bFromViewport = false;
    FTransform Viewport;

    static FVTGPIEStart& Get();
    /** True when this request is meant for World. */
    bool AppliesTo(const UWorld* World) const;
};

/**
 * "试玩对白": the dialogue the editor asked to be played as soon as the level is set up. Lives in memory
 * only - a new map or an editor restart forgets it, and the Play toolbar shows it while it is set.
 *
 * Two ways to run it:
 *  - Event is None: BeginDialogue(Dialogue, StartFromID) straight on the player's Narrative component.
 *    Node events fire; whatever the BPLM does after the dialogue does not.
 *  - Event is set: that parameterless BPLM event is called, so the level's real flow runs. If StartFromID
 *    differs from EventStartID (the ID the BPLM's own call passes), that one call is redirected to it.
 */
struct VERTIGO_API FVTGDialogueTest
{
    bool bArmed = false;
    FName Map;                  // short map name the request was made on
    FString DialogueClassPath;  // path, not a pointer: recompiling the dialogue replaces the class object
    FName StartFromID;          // None = from the root
    FName Event;                // BPLM event to call instead of beginning the dialogue directly
    FName EventStartID;         // what that event's Begin Dialogue passes as StartFromID
    /** The entry the game would have come in by. "Dialogue Started From ID" conditions are answered with
     *  this instead of StartFromID - otherwise starting mid-way fails them all and one line plays. */
    FName EntryID;
    FString Label;              // for the toolbar and the log

    /** Seconds after the level is ready before the test starts, so the level's own opening goes first. */
    static constexpr float StartDelay = 2.f;

    bool bRanThisSession = false;   // once per PIE session, so travelling back does not replay it
    bool bRedirectPending = false;  // the event has been called and its dialogue call has not come yet
    double RedirectDeadline = 0.;   // real seconds; past it the redirect is dropped

    static FVTGDialogueTest& Get();
    bool AppliesTo(const UWorld* World) const;
    /** For UVTGDialogueStartCondition: swaps the test's start node for the entry it stands in for. */
    void AliasEntry(const class UDialogue* Dialogue, FName& InOutStartedFrom) const;
    /** Called by the level manager StartDelay after the Hard Initiate. Does nothing unless armed for World. */
    static void RunAtLevelReady(UWorld* World);
    /** Runs the armed test in World right now (the editor uses this when the game is already playing). */
    static bool Run(UWorld* World);
};
#endif
