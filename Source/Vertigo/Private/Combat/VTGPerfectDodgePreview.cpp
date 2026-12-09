// Editor-build-only visual check of the perfect-dodge look (overlay, head flash, back trail).
// A real perfect dodge is hard to time by hand, so this forces one on the player and screenshots it.
// Never changes a level or a saved game.
#if WITH_EDITOR
#include "Animation/AnimMontage.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerController.h"
#include "Combat/VTGCombatPresentation.h"
#include "Combat/VTGStateCue.h"
#include "Engine/DataTable.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/Character.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

namespace VTGPerfectDodgePreview
{
/** Real seconds after the payout at which a frame is captured. */
const double ShotTimes[] = {.03, .10, .18, .26, .36, .50, .70};

void Run(UWorld* World, const FString& Direction, bool bShots, bool bSide)
{
    ACharacter* Sa = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
    auto* Look = Sa ? Sa->FindComponentByClass<UVTGPlayerPresentationComponent>() : nullptr;
    if (!Look)
    {
        UE_LOG(LogTemp, Warning, TEXT("[VTGPreview] no player with VTGPlayerPresentation"));
        return;
    }
    const FString Dir = Direction.IsEmpty() ? TEXT("L") : Direction.ToUpper();
    // Side view (like a drawing of the move): a fixed camera off her right shoulder, so an F/B dodge crosses the frame.
    TWeakObjectPtr<ACameraActor> SideCam;
    APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0);
    if (bSide && PC)
    {
        const FVector Target = Sa->GetActorLocation() + FVector(0.f, 0.f, 30.f);
        const FVector Eye = Target + Sa->GetActorRightVector() * 520.f + FVector(0.f, 0.f, 20.f);
        ACameraActor* Cam = World->SpawnActor<ACameraActor>(Eye, (Target - Eye).Rotation());
        Cam->GetCameraComponent()->SetConstraintAspectRatio(false);
        Cam->GetCameraComponent()->SetFieldOfView(75.f);
        PC->SetViewTarget(Cam);
        SideCam = Cam;
    }
    FString Tag;
    FParse::Value(FCommandLine::Get(), TEXT("VTGDodgeShotsTag="), Tag);
    const FString Prefix = (Tag.IsEmpty() ? FString() : Tag + TEXT("/")) + (bSide ? TEXT("side_") : TEXT("")) + Dir;
    TWeakObjectPtr<APlayerController> WeakPC(PC);
    TWeakObjectPtr<ACharacter> WeakSa(Sa);
    const FString Montage = FString::Printf(TEXT("/Game/Characters/Sa/Anm/Dodge/ANM_Sa_Dodge_%s_Montage"), Dir == TEXT("F") ? TEXT("F2") : *Dir);
    if (UAnimMontage* Dodge = LoadObject<UAnimMontage>(nullptr, *Montage))
        Sa->PlayAnimMontage(Dodge);
    const double Started = FPlatformTime::Seconds();
    TWeakObjectPtr<UVTGPlayerPresentationComponent> WeakLook(Look);
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
        [WeakLook, WeakPC, WeakSa, SideCam, Prefix, Started, Dir, bShots, PaidAt = 0.0, Shot = 0](float) mutable
        {
            UVTGPlayerPresentationComponent* Look = WeakLook.Get();
            if (!Look)
                return false;
            const double Now = FPlatformTime::Seconds();
            if (PaidAt == 0.0 && Now - Started >= .10)
            {
                // As if a blow landed right as the i-frames opened.
                Look->SetDodgeInvincible(true);
                const bool bPaid = Look->TryPerfectDodge();
                PaidAt = Now;
                UE_LOG(LogTemp, Display, TEXT("[VTGPreview] perfect dodge %s paid=%d"), *Dir, bPaid);
            }
            if (PaidAt > 0.0 && Shot < UE_ARRAY_COUNT(ShotTimes) && Now - PaidAt >= ShotTimes[Shot])
            {
                const FString File = FPaths::ProjectDir() / FString::Printf(TEXT("Scripts/TrailPreview/%s_%d_%03dms.png"), *Prefix, Shot,
                                                                         int32(ShotTimes[Shot] * 1000));
                if (bShots)
                    FScreenshotRequest::RequestScreenshot(File, false, false);
                ++Shot;
            }
            if (Shot >= UE_ARRAY_COUNT(ShotTimes) && SideCam.IsValid())
            {
                if (WeakPC.IsValid() && WeakSa.IsValid())
                    WeakPC->SetViewTarget(WeakSa.Get());
                SideCam->Destroy();
            }
            return Shot < UE_ARRAY_COUNT(ShotTimes);
        }));
}
} // namespace VTGPerfectDodgePreview

static FAutoConsoleCommandWithWorldAndArgs GVTGPreviewPerfectDodge(
    TEXT("VTG.PreviewPerfectDodge"),
    TEXT("Force a perfect dodge on the player (dodge montage + payout). Arg: L/R/B/F. Add 'side' for a fixed side camera, 'shots' to screenshot it into Scripts/TrailPreview."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda(
        [](const TArray<FString>& Args, UWorld* World)
        {
            VTGPerfectDodgePreview::Run(World, Args.Num() > 0 ? Args[0] : FString(), Args.Contains(TEXT("shots")), Args.Contains(TEXT("side")));
        }));

/** Flash the hit overlay as a real hit would: knock 10 off the player's Health (the HUD flashes on any drop). */
static FAutoConsoleCommandWithWorldAndArgs GVTGPreviewHitFlash(
    TEXT("VTG.PreviewHitFlash"), TEXT("Lower the player's Health by 10 so the hit overlay flashes. Add 'shots' to screenshot it into Scripts/TrailPreview/hit."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda(
        [](const TArray<FString>& Args, UWorld* World)
        {
            APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0);
            auto* Health = Pawn ? FindFProperty<FNumericProperty>(Pawn->GetClass(), TEXT("Health")) : nullptr;
            if (!Health)
            {
                UE_LOG(LogTemp, Warning, TEXT("[VTGPreview] no numeric Health on the player"));
                return;
            }
            void* Value = Health->ContainerPtrToValuePtr<void>(Pawn);
            if (Health->IsInteger())
                Health->SetIntPropertyValue(Value, Health->GetSignedIntPropertyValue(Value) - 10);
            else
                Health->SetFloatingPointPropertyValue(Value, Health->GetFloatingPointPropertyValue(Value) - 10.0);
            UE_LOG(LogTemp, Display, TEXT("[VTGPreview] hit flash: Health -10"));
            if (!Args.Contains(TEXT("shots")))
                return;
            const double Started = FPlatformTime::Seconds();
            FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Started, Shot = 0](float) mutable
            {
                static const double Times[] = {.03, .12, .25};
                if (FPlatformTime::Seconds() - Started >= Times[Shot])
                {
                    FScreenshotRequest::RequestScreenshot(FPaths::ProjectDir() / FString::Printf(TEXT("Scripts/TrailPreview/hit/hit_%d.png"), Shot), true, false);
                    ++Shot;
                }
                return Shot < UE_ARRAY_COUNT(Times);
            }));
        }));


/** A heavy hit (重击) from straight ahead: the whole reaction - shove, stun, big flinch, dazed screen - without damage. */
static FAutoConsoleCommandWithWorldAndArgs GVTGPreviewHeavyHit(
    TEXT("VTG.PreviewHeavyHit"),
    TEXT("Play a heavy hit reaction on the player from 150 cm in front, no damage. Add 'shots' to screenshot it into Scripts/TrailPreview/daze, "
         "'delay=N' to wait N seconds first (for -ExecCmds, which runs before the level has finished loading)."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda(
        [](const TArray<FString>& Args, UWorld* World)
        {
            for (const FString& Arg : Args)
                if (Arg.StartsWith(TEXT("delay=")))
                {
                    const double Delay = FCString::Atod(*Arg.RightChop(6));
                    const double Due = FPlatformTime::Seconds() + Delay;
                    TArray<FString> Rest = Args.FilterByPredicate([](const FString& A) { return !A.StartsWith(TEXT("delay=")); });
                    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Due, Rest](float)
                    {
                        if (FPlatformTime::Seconds() < Due)
                            return true;
                        if (GEngine && GEngine->GameViewport && GEngine->GameViewport->GetWorld())
                            IConsoleManager::Get().ProcessUserConsoleInput(*(TEXT("VTG.PreviewHeavyHit ") + FString::Join(Rest, TEXT(" "))), *GLog,
                                                                           GEngine->GameViewport->GetWorld());
                        return false;
                    }));
                    return;
                }
            APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0);
            auto* Presentation = Pawn ? Pawn->FindComponentByClass<UVTGPlayerPresentationComponent>() : nullptr;
            if (!Presentation)
            {
                UE_LOG(LogTemp, Warning, TEXT("[VTGPreview] the player has no VTGPlayerPresentation component"));
                return;
            }
            Presentation->PlayHitReaction(Pawn->GetActorLocation() + Pawn->GetActorForwardVector() * 150.f, EVTGHitWeight::Heavy, 0.f);
            UE_LOG(LogTemp, Display, TEXT("[VTGPreview] heavy hit, daze %.2fs"), Presentation->HeavyHit.Daze);
            if (!Args.Contains(TEXT("shots")))
                return;
            const double Started = FPlatformTime::Seconds();
            FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Started, Shot = 0](float) mutable
            {
                static const double Times[] = {.05, .4, .8, 1.2};
                if (FPlatformTime::Seconds() - Started >= Times[Shot])
                {
                    FScreenshotRequest::RequestScreenshot(FPaths::ProjectDir() / FString::Printf(TEXT("Scripts/TrailPreview/daze/daze_%d.png"), Shot), true, false);
                    ++Shot;
                }
                return Shot < UE_ARRAY_COUNT(Times);
            }));
        }));

/** Play a DT_CombatStateCues row in front of the camera, so an effect's size can be compared before/after a change. */
static FAutoConsoleCommandWithWorldAndArgs GVTGPreviewStateCue(
    TEXT("VTG.PreviewStateCue"),
    TEXT("Play a DT_CombatStateCues row 250 cm in front of the player at chest height. Args: Row [shots] [tag=name] - shots go to Scripts/TrailPreview/cue."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda(
        [](const TArray<FString>& Args, UWorld* World)
        {
            APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0);
            UDataTable* Table = LoadObject<UDataTable>(nullptr, TEXT("/Game/Characters/DT_CombatStateCues.DT_CombatStateCues"));
            if (!Pawn || !Table || Args.Num() == 0)
            {
                UE_LOG(LogTemp, Warning, TEXT("[VTGPreview] usage: VTG.PreviewStateCue Row [shots] [tag=name]"));
                return;
            }
            FDataTableRowHandle Cue;
            Cue.DataTable = Table;
            Cue.RowName = FName(*Args[0]);
            APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0);
            FVector Eye;
            FRotator View;
            PC->GetPlayerViewPoint(Eye, View);
            const FVector Ahead = View.Vector().GetSafeNormal2D();
            const FVector At = Pawn->GetActorLocation() + Ahead * 250.f + FVector(0.f, 0.f, 20.f);
            const bool bPlayed = UVTGStateCues::PlayStateCueAt(Pawn, Cue, At, (-Ahead).Rotation());
            UE_LOG(LogTemp, Display, TEXT("[VTGPreview] cue %s played=%d at %s"), *Args[0], bPlayed, *At.ToString());
            if (!Args.Contains(TEXT("shots")))
                return;
            FString Tag = Args[0];
            for (const FString& Arg : Args)
                if (Arg.StartsWith(TEXT("tag=")))
                    Tag = Arg.Mid(4);
            const double Started = FPlatformTime::Seconds();
            FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Started, Tag, Shot = 0](float) mutable
            {
                static const double Times[] = {.04, .10, .18, .30, .45};
                if (FPlatformTime::Seconds() - Started >= Times[Shot])
                {
                    FScreenshotRequest::RequestScreenshot(
                        FPaths::ProjectDir() / FString::Printf(TEXT("Scripts/TrailPreview/cue/%s_%d_%03dms.png"), *Tag, Shot, int32(Times[Shot] * 1000)), false, false);
                    ++Shot;
                }
                return Shot < UE_ARRAY_COUNT(Times);
            }));
        }));
/** -VTGDodgeShots on the command line: after start-up settles, dodge F and B seen from the side, then L and R from behind, with shots, then quit. -VTGDodgeShotsTag=name puts them in a subfolder. */
static struct FVTGDodgeShotsDriver
{
    FVTGDodgeShotsDriver()
    {
        FCoreDelegates::OnPostEngineInit.AddLambda([]
        {
            FString CueRow;
            FParse::Value(FCommandLine::Get(), TEXT("VTGCueShots="), CueRow);
            if (!FParse::Param(FCommandLine::Get(), TEXT("VTGDodgeShots")) && !FParse::Param(FCommandLine::Get(), TEXT("VTGHitShots")) && CueRow.IsEmpty())
                return;
            const double Started = FPlatformTime::Seconds();
            FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Started, CueRow, Next = 0](float) mutable
            {
                if (!CueRow.IsEmpty())
                {
                    UWorld* CueWorld = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
                    const double CueAge = FPlatformTime::Seconds() - Started;
                    FString Tag;
                    FParse::Value(FCommandLine::Get(), TEXT("VTGCueShotsTag="), Tag);
                    // Three plays, a few seconds apart: sprites are random, one sample can mislead.
                    if (Next < 3 && CueAge >= 20.0 + Next * 3.0 && CueWorld)
                    {
                        IConsoleManager::Get().ProcessUserConsoleInput(
                            *FString::Printf(TEXT("VTG.PreviewStateCue %s shots tag=%s%d"), *CueRow, Tag.IsEmpty() ? *CueRow : *Tag, Next), *GLog, CueWorld);
                        ++Next;
                    }
                    if (CueAge >= 30.0)
                    {
                        FPlatformMisc::RequestExit(false);
                        return false;
                    }
                    return true;
                }
                static const TCHAR* Dirs[] = {TEXT("F side"), TEXT("B side"), TEXT("L"), TEXT("R")};
                const double Age = FPlatformTime::Seconds() - Started;
                UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
                if (FParse::Param(FCommandLine::Get(), TEXT("VTGHitShots")))
                {
                    if (Next == 0 && Age >= 20.0 && World)
                    {
                        IConsoleManager::Get().ProcessUserConsoleInput(TEXT("VTG.PreviewHitFlash shots"), *GLog, World);
                        ++Next;
                    }
                    if (Age >= 23.0)
                    {
                        FPlatformMisc::RequestExit(false);
                        return false;
                    }
                    return true;
                }
                if (Next < UE_ARRAY_COUNT(Dirs) && Age >= 20.0 + Next * 4.0 && World)
                {
                    IConsoleManager::Get().ProcessUserConsoleInput(*FString::Printf(TEXT("VTG.PreviewPerfectDodge %s shots"), Dirs[Next]), *GLog, World);
                    ++Next;
                }
                if (Age >= 20.0 + UE_ARRAY_COUNT(Dirs) * 4.0 + 2.0)
                {
                    FPlatformMisc::RequestExit(false);
                    return false;
                }
                return true;
            }));
        });
    }
} GVTGDodgeShotsDriver;
#endif
