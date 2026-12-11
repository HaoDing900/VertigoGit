#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "VTGHitDaze.generated.h"

/**
 * What the dazed screen looks like after a hit that knocks the sense out of her (a heavy hit, 重击).
 * How long it lasts is the hit-table row's Daze; this is only the look, one set for every weight.
 *
 * Timing measured off "being hit heavy.mp4" (30 fps): on the frame the blow lands the picture cuts to a
 * drained, dark-edged look, the camera is a little closer, and over the next second it gets softer and
 * doubled; then colour snaps straight back. The colour is split toned - bright parts warm red, dark parts
 * cold cyan - with a glow on the lights, for a stunned rather than a flat black-and-white feel.
 * All of it is colour grading plus the bloom the engine already runs every frame: no extra pass.
 */
USTRUCT(BlueprintType)
struct VERTIGO_API FVTGHitDazeLook
{
    GENERATED_BODY()

    /** 0 = black and white, 1 = untouched. A little colour left lets the tints below read. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Daze", meta = (ClampMin = "0", ClampMax = "1"))
    float Saturation = .25f;
    /** Colour multiplied into the bright parts. White = no tint. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Daze")
    FLinearColor HighlightTint = FLinearColor(1.4f, .85f, .78f);
    /** Colour multiplied into the middle tones - most of the picture. A light warm tint, so the red reaches past the brightest spots. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Daze")
    FLinearColor MidtoneTint = FLinearColor(1.12f, .96f, .95f);
    /** Colour multiplied into the dark parts. White = no tint. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Daze")
    FLinearColor ShadowTint = FLinearColor(.75f, 1.05f, 1.15f);
    /** Colour added to the dark parts, so black itself leans cyan instead of staying black. Keep tiny. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Daze")
    FLinearColor ShadowLift = FLinearColor(0.f, .012f, .018f, 0.f);
    /** Bloom intensity while dazed - the glow round the lights (engine default 0.675). 0: leave bloom alone. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Daze", meta = (ClampMin = "0", ClampMax = "8"))
    float Bloom = 2.5f;
    /** Post-process vignette intensity while dazed (the engine's own default is 0.4). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Daze", meta = (ClampMin = "0", ClampMax = "2"))
    float Vignette = 1.1f;
    /** Overall brightness: below 1 darkens the whole picture. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Daze", meta = (ClampMin = "0", ClampMax = "2"))
    float Brightness = .8f;
    /** How out of focus it gets by the end, 0..1. It starts at about a third of this and grows. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Daze", meta = (ClampMin = "0", ClampMax = "1"))
    float Blur = .55f;
    /** Colour fringing at the edges - the doubled, smeared look. 0: none. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Daze", meta = (ClampMin = "0", ClampMax = "5"))
    float Fringe = 2.5f;
    /** Motion blur while dazed, so the drift smears. 0..1. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Daze", meta = (ClampMin = "0", ClampMax = "1"))
    float MotionBlur = 1.f;
    /** How much closer the camera gets, in degrees of FOV taken off. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Daze", meta = (ClampMin = "0", ClampMax = "30"))
    float ZoomFOV = 7.f;
    /** Seconds to get all the way in. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Daze", meta = (ClampMin = "0", ForceUnits = "s"))
    float ZoomInSeconds = .2f;
    /** The dizzy drift: how far the camera rolls each way, in degrees (yaw and pitch drift by half that). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Daze", meta = (ClampMin = "0", ClampMax = "15"))
    float SwayDegrees = 2.5f;
    /** Drift speed, swings per second. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Daze", meta = (ClampMin = "0"))
    float SwayHz = .8f;
    /** Fade in. The reference cuts on the hit frame, so this is near zero. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Daze", meta = (ClampMin = "0", ForceUnits = "s"))
    float InSeconds = .03f;
    /** Fade out at the end. The reference snaps back, so this is short. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Daze", meta = (ClampMin = "0", ForceUnits = "s"))
    float OutSeconds = .1f;
};

/**
 * Plays an FVTGHitDazeLook on the player's camera. A camera modifier rather than writing to the camera
 * component: it is applied on top of whatever the camera ends up doing that frame (combat camera, arm pull,
 * FOV punch, a sequence), and its post process blends in last, so nothing has to be captured and put back.
 * Added to the player camera manager the first time it is needed (UVTGPlayerPresentationComponent::PlayDaze).
 */
UCLASS()
class VERTIGO_API UVTGHitDazeModifier : public UCameraModifier
{
    GENERATED_BODY()

  public:
    UVTGHitDazeModifier();

    /** Start (or restart) for Seconds. A hit during a daze starts it over rather than stacking. */
    void Play(const FVTGHitDazeLook& InLook, float Seconds);
    void Stop() { Elapsed = -1.f; }
    bool IsPlaying() const { return Elapsed >= 0.f && Elapsed < Duration; }
    /** 0..1: how much of the look is on right now. */
    float GetStrength() const;

  protected:
    using Super::ModifyCamera;
    virtual void ModifyCamera(float DeltaTime, FVector ViewLocation, FRotator ViewRotation, float FOV,
                              FVector& NewViewLocation, FRotator& NewViewRotation, float& NewFOV) override;
    virtual void ModifyPostProcess(float DeltaTime, float& PostProcessBlendWeight, FPostProcessSettings& PostProcessSettings) override;

  private:
    FVTGHitDazeLook Look;
    float Duration = 0.f;
    float Elapsed = -1.f;
};
