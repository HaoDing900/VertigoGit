#include "VTGPIEStart.h"

#if WITH_EDITOR
#include "Dialogue.h"
#include "DialogueSM.h"
#include "NarrativeCondition.h"
#include "TimerManager.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "NarrativeComponent.h"
#include "VTGGameInstanceBase.h"
#include "VTGLevelManagerBase.h"

namespace VTGDialogueTestRuntime
{
UNarrativeComponent* FindNarrative(const UWorld* World)
{
    APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
    if (!PC) return nullptr;
    for (AActor* Owner : {static_cast<AActor*>(PC), static_cast<AActor*>(PC->GetPawn()), static_cast<AActor*>(PC->PlayerState)})
        if (Owner)
            if (auto* Found = Owner->FindComponentByClass<UNarrativeComponent>()) return Found;
    return nullptr;
}

void Say(bool bGood, const FString& Text)
{
    if (bGood) { UE_LOG(LogTemp, Display, TEXT("VTG DIALOGUE TEST %s"), *Text); }
    else { UE_LOG(LogTemp, Error, TEXT("VTG DIALOGUE TEST %s"), *Text); }
    if (GEngine)
        GEngine->AddOnScreenDebugMessage(-1, bGood ? 4.f : 10.f, bGood ? FColor(255, 196, 40) : FColor::Red, TEXT("试玩对白: ") + Text);
}

/** If the dialogue is about to stop after this run of lines because of conditions, say which ones. */
void ExplainShortChain(UNarrativeComponent* Narrative, UDialogue* Dialogue)
{
    const UDialogueNode* Last = Dialogue->NPCReplyChain.Num() ? Dialogue->NPCReplyChain.Last() : Dialogue->GetPresentationNode();
    if (!Last || Dialogue->AvailableResponses.Num()) return;   // it goes on to the player's options
    TArray<FString> Blocked;
    auto Collect = [&Blocked, Narrative](const UDialogueNode* Reply) {
        if (!Reply) return;
        for (UNarrativeCondition* Condition : Reply->Conditions)
            if (Condition && Condition->CheckCondition(Narrative->GetOwningPawn(), Narrative->GetOwningController(), Narrative) == Condition->bNot)
                Blocked.Add(FString::Printf(TEXT("%s ← %s"), *Reply->GetID().ToString(), *Condition->GetGraphDisplayText()));
    };
    for (const UDialogueNode_NPC* Reply : Last->NPCReplies) Collect(Reply);
    for (const UDialogueNode_Player* Reply : Last->PlayerReplies) Collect(Reply);
    if (Blocked.IsEmpty()) return;   // nothing wired after it: that really is the end
    FString Text = FString::Printf(TEXT("会停在 %s：后面的节点条件没过（前面的流程没走，状态不齐）"), *Last->GetID().ToString());
    for (int32 i = 0; i < Blocked.Num() && i < 5; ++i) Text += TEXT("\n   ") + Blocked[i];
    if (Blocked.Num() > 5) Text += FString::Printf(TEXT("\n   …共 %d 条"), Blocked.Num());
    Say(false, Text);
}

/** The test's dialogue may begin well after the event was called (delays, fades): look for it for a while. */
void WatchForDialogue(UWorld* World, int32 TriesLeft)
{
    if (!World || TriesLeft <= 0) return;
    FTimerHandle Handle;
    World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(World, [World, TriesLeft] {
        UNarrativeComponent* Narrative = FindNarrative(World);
        UDialogue* Dialogue = Narrative ? Narrative->GetCurrentDialogue() : nullptr;
        if (Dialogue && Dialogue->GetClass()->GetPathName() == FVTGDialogueTest::Get().DialogueClassPath) ExplainShortChain(Narrative, Dialogue);
        else WatchForDialogue(World, TriesLeft - 1);
    }), .25f, false);
}

/** Installed on the Narrative component once; inert unless a redirect is waiting for its call. */
void RedirectStart(TSubclassOf<UDialogue> Class, FDialoguePlayParams& Params)
{
    FVTGDialogueTest& Test = FVTGDialogueTest::Get();
    if (!Test.bRedirectPending || !Class || Class->GetPathName() != Test.DialogueClassPath) return;
    // The event was called a while ago and never got to its dialogue: let it go, so a later, ordinary
    // run of the same event in this session plays from where it always does.
    if (FPlatformTime::Seconds() > Test.RedirectDeadline) { Test.bRedirectPending = false; return; }
    if (Params.StartFromID != Test.EventStartID) return;   // another call into the same asset: not the one asked for
    Test.bRedirectPending = false;
    UE_LOG(LogTemp, Display, TEXT("VTG DIALOGUE TEST start redirected: %s -> %s"), *Params.StartFromID.ToString(), *Test.StartFromID.ToString());
    Params.StartFromID = Test.StartFromID;
}
}

FVTGDialogueTest& FVTGDialogueTest::Get()
{
    static FVTGDialogueTest Instance;
    return Instance;
}

bool FVTGDialogueTest::AppliesTo(const UWorld* World) const
{
    if (!bArmed || !World || World->WorldType != EWorldType::PIE) return false;
    if (FName(*UGameplayStatics::GetCurrentLevelName(World, true)) != Map) return false;
    const auto* GI = World->GetGameInstance<UVTGGameInstanceBase>();
    return !GI || !GI->HasExplicitStage();
}

void FVTGDialogueTest::AliasEntry(const UDialogue* Dialogue, FName& InOutStartedFrom) const
{
    if (!bArmed || !Dialogue || EntryID == StartFromID || InOutStartedFrom != StartFromID) return;
    if (Dialogue->GetClass()->GetPathName() == DialogueClassPath) InOutStartedFrom = EntryID;
}

void FVTGDialogueTest::RunAtLevelReady(UWorld* World)
{
    FVTGDialogueTest& Test = Get();
    if (Test.bRanThisSession || !Test.AppliesTo(World)) return;
    Test.bRanThisSession = true;
    Run(World);
}

bool FVTGDialogueTest::Run(UWorld* World)
{
    using namespace VTGDialogueTestRuntime;
    FVTGDialogueTest& Test = Get();
    if (!Test.bArmed || !World) return false;
    UClass* Class = LoadClass<UDialogue>(nullptr, *Test.DialogueClassPath);
    if (!Class)
    {
        Say(false, FString::Printf(TEXT("找不到对白 %s"), *Test.DialogueClassPath));
        return false;
    }

    if (Test.Event.IsNone())
    {
        UNarrativeComponent* Narrative = FindNarrative(World);
        FDialoguePlayParams Params;
        Params.StartFromID = Test.StartFromID;
        if (!Narrative || !Narrative->BeginDialogue(Class, Params))
        {
            Say(false, Narrative ? FString::Printf(TEXT("%s 没播出来（起始 ID 不对，或者正在播的对白优先级更高）"), *Test.Label)
                                 : FString(TEXT("玩家身上没有 Narrative 组件")));
            return false;
        }
        Say(true, Test.Label);
        WatchForDialogue(World, 4);
        return true;
    }

    for (TActorIterator<AVTGLevelManagerBase> It(World); It; ++It)
        if (UFunction* Function = It->FindFunction(Test.Event); Function && Function->NumParms == 0)
        {
            Test.bRedirectPending = Test.StartFromID != Test.EventStartID;
            Test.RedirectDeadline = FPlatformTime::Seconds() + 20.;
            UNarrativeComponent::EditorPlayParamsHook = &RedirectStart;
            Say(true, Test.Label);
            It->ProcessEvent(Function, nullptr);
            WatchForDialogue(World, 80);   // 20 seconds
            return true;
        }
    Say(false, FString::Printf(TEXT("这张图的 BPLM 没有不带参数的事件 \"%s\""), *Test.Event.ToString()));
    return false;
}
#endif
