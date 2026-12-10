// Editor-build-only visual check of the perfect-dodge look (overlay, head flash, back trail).
// A real perfect dodge is hard to time by hand, so this forces one on the player and screenshots it.
// Never changes a level or a saved game.
#if WITH_EDITOR
#include "Animation/AnimMontage.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerController.h"
#include "Combat/VTGCombatPresentation.h"
#include "Combat/VTGCombatStatics.h"
#include "Combat/VTGEncounter.h"
#include "Combat/VTGStateCue.h"
#include "Engine/DataTable.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Components/CapsuleComponent.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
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

/** Run any console command N seconds from now. -ExecCmds runs before the level has loaded; this waits it out. */
static FAutoConsoleCommand GVTGAfter(
    TEXT("VTG.After"), TEXT("VTG.After <seconds> <command...>: run the command that many seconds from now (real time)."),
    FConsoleCommandWithArgsDelegate::CreateLambda(
        [](const TArray<FString>& Args)
        {
            if (Args.Num() < 2)
                return;
            const double Due = FPlatformTime::Seconds() + FCString::Atod(*Args[0]);
            const FString Command = FString::Join(TArrayView<const FString>(Args).RightChop(1), TEXT(" "));
            FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Due, Command](float)
            {
                if (FPlatformTime::Seconds() < Due)
                    return true;
                if (GEngine && GEngine->GameViewport && GEngine->GameViewport->GetWorld())
                    GEngine->Exec(GEngine->GameViewport->GetWorld(), *Command);
                return false;
            }));
        }));

/** Make an enemy play a montage now (its notifies fire; the toolkit ability behind it does not run). */
static FAutoConsoleCommandWithWorldAndArgs GVTGPlayMontage(
    TEXT("VTG.PlayMontage"), TEXT("VTG.PlayMontage <class name part> <montage path>: the first such actor plays it"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda(
        [](const TArray<FString>& Args, UWorld* World)
        {
            if (Args.Num() < 2)
                return;
            FString Path = Args[1];
            if (!Path.Contains(TEXT(".")))
                Path += TEXT(".") + FPaths::GetBaseFilename(Path);
            auto* Montage = LoadObject<UAnimMontage>(nullptr, *Path);
            for (TActorIterator<ACharacter> It(World); It && Montage; ++It)
                if (It->GetClass()->GetName().Contains(Args[0]))
                {
                    UE_LOG(LogTemp, Display, TEXT("[VTGPlayMontage] %s plays %s: %.2fs"), *It->GetName(), *Montage->GetName(), It->PlayAnimMontage(Montage));
                    return;
                }
            UE_LOG(LogTemp, Warning, TEXT("[VTGPlayMontage] no montage %s or no actor '%s'"), *Path, *Args[0]);
        }));

/** Screenshot into Scripts/TrailPreview/shots/<name>.png (the engine's own 'shot' writes nothing in -game runs here). */
static FAutoConsoleCommand GVTGShot(
    TEXT("VTG.Shot"), TEXT("VTG.Shot <name>: screenshot into Scripts/TrailPreview/shots/<name>.png"),
    FConsoleCommandWithArgsDelegate::CreateLambda(
        [](const TArray<FString>& Args)
        {
            FScreenshotRequest::RequestScreenshot(
                FPaths::ProjectDir() / FString::Printf(TEXT("Scripts/TrailPreview/shots/%s.png"), Args.IsEmpty() ? TEXT("shot") : *Args[0]), false, false);
        }));

/**
 * Spawn an enemy on the floor in front of where the camera looks - spawned during play, so it comes out of the
 * ground (UVTGSpawnEmergeComponent) the way summoned ones do. 'shots' screenshots it into Scripts/TrailPreview/emerge.
 */
static FAutoConsoleCommandWithWorldAndArgs GVTGSummon(
    TEXT("VTG.Summon"),
    TEXT("VTG.Summon <Blueprint path, e.g. /Game/Characters/Monster/SeaMonsterBoss/BP_SeaMonster_Egg> [distance cm = 450] [angle=deg right of view] [shots]"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda(
        [](const TArray<FString>& Args, UWorld* World)
        {
            APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0);
            if (!Pawn || Args.IsEmpty())
                return;
            FString Path = Args[0];
            if (!Path.Contains(TEXT(".")))
                Path += TEXT(".") + FPaths::GetBaseFilename(Path) + TEXT("_C");
            UClass* Class = LoadClass<AActor>(nullptr, *Path);
            if (!Class)
            {
                UE_LOG(LogTemp, Warning, TEXT("[VTGSummon] no class %s"), *Path);
                return;
            }
            const float Distance = Args.Num() > 1 && FCString::IsNumeric(*Args[1]) ? FCString::Atof(*Args[1]) : 450.f;
            float Angle = 0.f; // degrees to the right of the view, so the player is not standing in front of it
            for (const FString& Arg : Args)
                if (Arg.StartsWith(TEXT("angle=")))
                    Angle = FCString::Atof(*Arg.RightChop(6));
            const FRotator View = Pawn->GetController() ? Pawn->GetController()->GetControlRotation() : Pawn->GetActorRotation();
            const FVector Ahead = Pawn->GetActorLocation() + FRotator(0, View.Yaw + Angle, 0).Vector() * Distance;
            FHitResult Ground;
            FCollisionQueryParams Query(SCENE_QUERY_STAT(VTGSummon), false, Pawn);
            if (!World->LineTraceSingleByChannel(Ground, Ahead + FVector(0, 0, 200), Ahead - FVector(0, 0, 800), ECC_Visibility, Query))
            {
                UE_LOG(LogTemp, Warning, TEXT("[VTGSummon] no floor in front"));
                return;
            }
            float Half = 100.f;
            if (const auto* Character = Cast<ACharacter>(Class->GetDefaultObject()))
                Half = Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 3.f;
            FActorSpawnParameters Spawn;
            Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
            AActor* Spawned = World->SpawnActor<AActor>(Class, Ground.ImpactPoint + FVector(0, 0, Half), FRotator(0, View.Yaw + 180.f, 0), Spawn);
            UE_LOG(LogTemp, Display, TEXT("[VTGSummon] %s at %s"), *GetNameSafe(Spawned), *Ground.ImpactPoint.ToCompactString());
            if (!Spawned || !Args.Contains(TEXT("shots")))
                return;
            const FString Name = FPaths::GetBaseFilename(Path).Replace(TEXT("_C"), TEXT(""));
            const double Started = FPlatformTime::Seconds();
            FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Started, Name, Shot = 0](float) mutable
            {
                static const double Times[] = {.05, .3, .6, .9, 1.2, 1.6, 2.2};
                if (FPlatformTime::Seconds() - Started >= Times[Shot])
                {
                    FScreenshotRequest::RequestScreenshot(FPaths::ProjectDir() / FString::Printf(TEXT("Scripts/TrailPreview/emerge/%s_%d.png"), *Name, Shot), false, false);
                    ++Shot;
                }
                return Shot < UE_ARRAY_COUNT(Times);
            }));
        }));

/**
 * Put the player in front of the first actor whose class name contains the text, facing it, then log the actor's
 * InCombat (any component that has one) 3 s later. For checking that an enemy starts its fight when it sees you.
 */
static FAutoConsoleCommandWithWorldAndArgs GVTGGoTo(
    TEXT("VTG.GoTo"), TEXT("VTG.GoTo <class name part> [distance cm = 700]: stand in front of that actor, facing it; logs its InCombat 3 s later."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda(
        [](const TArray<FString>& Args, UWorld* World)
        {
            APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0);
            if (!Pawn || Args.IsEmpty())
                return;
            AActor* Target = nullptr;
            for (TActorIterator<AActor> It(World); It && !Target; ++It)
                if (*It != Pawn && It->GetClass()->GetName().Contains(Args[0]))
                    Target = *It;
            if (!Target)
            {
                UE_LOG(LogTemp, Warning, TEXT("[VTGGoTo] no actor of a class containing '%s'"), *Args[0]);
                return;
            }
            const float Distance = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 700.f;
            FVector At = Target->GetActorLocation() + Target->GetActorForwardVector().GetSafeNormal2D() * Distance;
            At.Z += 100.f;
            const FRotator Facing = (Target->GetActorLocation() - At).GetSafeNormal2D().Rotation();
            Pawn->TeleportTo(At, Facing);
            if (AController* C = Pawn->GetController())
                C->SetControlRotation(Facing);
            UE_LOG(LogTemp, Display, TEXT("[VTGGoTo] player at %s in front of %s (at %s)"), *At.ToCompactString(), *Target->GetName(), *Target->GetActorLocation().ToCompactString());
            TWeakObjectPtr<AActor> Weak(Target);
            const double Due = FPlatformTime::Seconds() + 3.0;
            FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak, Due](float)
            {
                if (FPlatformTime::Seconds() < Due)
                    return true;
                if (AActor* A = Weak.Get())
                    for (UActorComponent* Component : A->GetComponents())
                        if (const auto* Flag = FindFProperty<FBoolProperty>(Component->GetClass(), TEXT("InCombat")))
                            UE_LOG(LogTemp, Display, TEXT("[VTGGoTo] %s InCombat=%d hittable=%d"), *A->GetName(),
                                   Flag->GetPropertyValue_InContainer(Component), A->CanBeDamaged());
                return false;
            }));
        }));

/**
 * Try the seed on what is already in the map: every actor whose class name contains the part goes into a new
 * Start Hidden encounter (they vanish), and VTG.Wake brings every waiting encounter's enemies out.
 */
static FAutoConsoleCommandWithWorldAndArgs GVTGSeed(
    TEXT("VTG.Seed"), TEXT("VTG.Seed <class name part>: hide those enemies in a new Start Hidden encounter (wake with VTG.Wake)"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda(
        [](const TArray<FString>& Args, UWorld* World)
        {
            if (Args.IsEmpty() || !World)
                return;
            TArray<TObjectPtr<AActor>> Found;
            for (TActorIterator<APawn> It(World); It; ++It)
                if (It->GetClass()->GetName().Contains(Args[0]) && UVTGCombatStatics::IsAlive(*It))
                    Found.Add(*It);
            auto* Seed = World->SpawnActorDeferred<AVTGEncounter>(AVTGEncounter::StaticClass(), FTransform::Identity, nullptr, nullptr,
                                                                  ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
            Seed->Enemies = Found;
            Seed->bStartHidden = true;
            Seed->FinishSpawning(FTransform::Identity);
            UE_LOG(LogTemp, Display, TEXT("[VTGSeed] %d '%s' asleep"), Found.Num(), *Args[0]);
        }));

/**
 * Measure a hitbox while a move plays: every frame for N seconds, log where each component with that tag is
 * relative to its actor (flat distance, angle off the actor's forward, height) and its traced radius, then the
 * farthest it reached. For sizing a move's trigger range to what it can actually hit.
 */
static FAutoConsoleCommandWithWorldAndArgs GVTGReach(
    TEXT("VTG.Reach"), TEXT("VTG.Reach <class name part> <component tag> [seconds = 3]: log that hitbox's distance/angle/radius every frame"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda(
        [](const TArray<FString>& Args, UWorld* World)
        {
            if (Args.Num() < 2 || !World)
                return;
            AActor* Target = nullptr;
            for (TActorIterator<APawn> It(World); It && !Target; ++It)
                if (It->GetClass()->GetName().Contains(Args[0]))
                    Target = *It;
            if (!Target)
                return;
            UE_LOG(LogTemp, Display, TEXT("[VTGReach] %s scale %s"), *Target->GetName(), *Target->GetActorScale3D().ToCompactString());
            const double Until = FPlatformTime::Seconds() + (Args.Num() > 2 ? FCString::Atof(*Args[2]) : 3.f);
            const double Started = FPlatformTime::Seconds();
            TWeakObjectPtr<AActor> Weak(Target);
            const FName Tag(*Args[1]);
            FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak, Tag, Until, Started, Far = 0.f](float) mutable
            {
                AActor* A = Weak.Get();
                if (!A || FPlatformTime::Seconds() > Until)
                {
                    UE_LOG(LogTemp, Display, TEXT("[VTGReach] farthest edge %.0f cm"), Far);
                    return false;
                }
                FString Line;
                for (UActorComponent* C : A->GetComponentsByTag(UPrimitiveComponent::StaticClass(), Tag))
                {
                    const auto* Shape = CastChecked<UPrimitiveComponent>(C);
                    const FBoxSphereBounds B = Shape->CalcBounds(Shape->GetComponentTransform());
                    const FVector Local = A->GetActorTransform().InverseTransformPositionNoScale(B.Origin);
                    const float Flat = FVector2D(Local.X, Local.Y).Size();
                    Far = FMath::Max(Far, Flat + float(B.SphereRadius));
                    Line += FString::Printf(TEXT(" %s d%.0f a%.0f z%.0f r%.0f"), *C->GetName(), Flat,
                                            FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X)), Local.Z, B.SphereRadius);
                }
                UE_LOG(LogTemp, Display, TEXT("[VTGReach] %.2f%s"), FPlatformTime::Seconds() - Started, *Line);
                return true;
            }));
        }));

static FAutoConsoleCommandWithWorld GVTGWake(
    TEXT("VTG.Wake"), TEXT("VTG.Wake: every Start Hidden encounter still waiting brings its enemies out"),
    FConsoleCommandWithWorldDelegate::CreateLambda(
        [](UWorld* World)
        {
            for (TActorIterator<AVTGEncounter> It(World); It; ++It)
                if (!It->IsAwake())
                    It->WakeEnemies();
        }));
#endif
