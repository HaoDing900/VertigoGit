#pragma once
#include "Commandlets/Commandlet.h"
#include "VTGStoryGateAuditCommandlet.generated.h"

/**
 * Read the story-gate wiring of a Blueprint - BPLM or dialogue - and repair the one case where a
 * hard initiate re-runs intro setup over a scene the player has already moved past.
 *
 * -Graph=/Game/...        read-only: what a save takes off this Blueprint (VTGSaveable + the
 *                         SaveGame ticks), then every graph of it walked from each entry node.
 * -VarsOnly               with -Graph: stop after the save/variable report.
 *                         For a dialogue Blueprint it also lists each node's ID and its Events
 *                         array, because a Narrative event is not a graph node and the exec walk
 *                         cannot see it - which is exactly where "who calls this BPLM event?" hides.
 * -FixEntranceDrone       write: gate BPLM_BlackMarketEntrance's intro arrangement on
 *                         L4_MeetIPHASeqPlayed, so loading a save taken after the meet sequence
 *                         stops hiding Philip's drone and stops poking the destroyed projection.
 * -FixCameraRelock        write: BPLM - a camera lock taken inside ReleaseCameraLock's 0.2 s tail
 *                         cancels that tail instead of being wiped by it (camera stuck on a shot).
 * -FixFinalConclusion     write: BPLM_BlackMarket - L4_FinalConclusion waits for the current dialogue
 *                         to end instead of cutting into it, and its once-only flag is set to true.
 * -InstallL4Checklist     write: the three L4 main-conversation nodes tick a story checklist item,
 *                         and ExamineIfAllL4MainDlgDone's 10 s timer is disconnected (the VTG Story
 *                         Checklist actor in the level starts the conclusion instead).
 * -UseFreemoveNode=/Game/...   write: in that Blueprint, every Begin Dialogue playing a *Freemove*
 *                         asset becomes Play Freemove Dialogue (resume after interruption, queueing).
 * -FreemoveNoSlowdown=/Game/...  write: in that dialogue Blueprint, "Set NoRunning!SlowDownWalk =
 *                         true" becomes false.
 */
UCLASS()
class UVTGStoryGateAuditCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UVTGStoryGateAuditCommandlet();
    virtual int32 Main(const FString& Params) override;
};
