#include "Combat/VTGHitDaze.h"

UVTGHitDazeModifier::UVTGHitDazeModifier()
{
    // The look has its own envelope; the base class's alpha would only fade it a second time.
    AlphaInTime = 0.f;
    AlphaOutTime = 0.f;
}

void UVTGHitDazeModifier::Play(const FVTGHitDazeLook& InLook, float Seconds)
{
    Look = InLook;
    Duration = FMath::Max(0.f, Seconds);
    Elapsed = Duration > 0.f ? 0.f : -1.f;
    EnableModifier();
}

float UVTGHitDazeModifier::GetStrength() const
{
    if (!IsPlaying())
        return 0.f;
    const float In = Look.InSeconds > 0.f ? FMath::Clamp(Elapsed / Look.InSeconds, 0.f, 1.f) : 1.f;
    const float Out = Look.OutSeconds > 0.f ? FMath::Clamp((Duration - Elapsed) / Look.OutSeconds, 0.f, 1.f) : 1.f;
    return FMath::Min(In, Out);
}

void UVTGHitDazeModifier::ModifyCamera(float DeltaTime, FVector ViewLocation, FRotator ViewRotation, float FOV,
                                       FVector& NewViewLocation, FRotator& NewViewRotation, float& NewFOV)
{
    // Called once a frame before ModifyPostProcess, so the clock lives here.
    if (Elapsed >= 0.f)
    {
        Elapsed += DeltaTime;
        if (Elapsed >= Duration)
            Elapsed = -1.f;
    }
    NewViewLocation = ViewLocation;
    NewViewRotation = ViewRotation;
    NewFOV = FOV;
    const float Strength = GetStrength();
    if (Strength <= 0.f)
        return;
    const float Zoom = Look.ZoomInSeconds > 0.f ? FMath::SmoothStep(0.f, Look.ZoomInSeconds, Elapsed) : 1.f;
    NewFOV = FMath::Max(5.f, FOV - Look.ZoomFOV * Zoom * Strength);
    // Three sines at unrelated rates, so the drift never reads as a loop.
    const float Phase = 2.f * PI * Look.SwayHz * Elapsed;
    const float Sway = Look.SwayDegrees * Strength;
    NewViewRotation.Roll += Sway * FMath::Sin(Phase);
    NewViewRotation.Yaw += .5f * Sway * FMath::Sin(Phase * .71f + 1.3f);
    NewViewRotation.Pitch += .5f * Sway * FMath::Sin(Phase * 1.37f + 2.1f);
}

void UVTGHitDazeModifier::ModifyPostProcess(float DeltaTime, float& PostProcessBlendWeight, FPostProcessSettings& Settings)
{
    const float Strength = GetStrength();
    PostProcessBlendWeight = Strength;
    if (Strength <= 0.f)
        return;
    Settings.bOverride_ColorSaturation = true;
    Settings.ColorSaturation = FVector4(Look.Saturation, Look.Saturation, Look.Saturation, 1.f);
    Settings.bOverride_ColorGain = true;
    Settings.ColorGain = FVector4(Look.Brightness, Look.Brightness, Look.Brightness, 1.f);
    // Split toning: red highlights, cyan shadows. Gain comes after saturation, so it tints grey too.
    Settings.bOverride_ColorGainHighlights = true;
    Settings.ColorGainHighlights = FVector4(Look.HighlightTint.R, Look.HighlightTint.G, Look.HighlightTint.B, 1.f);
    Settings.bOverride_ColorGainMidtones = true;
    Settings.ColorGainMidtones = FVector4(Look.MidtoneTint.R, Look.MidtoneTint.G, Look.MidtoneTint.B, 1.f);
    Settings.bOverride_ColorGainShadows = true;
    Settings.ColorGainShadows = FVector4(Look.ShadowTint.R, Look.ShadowTint.G, Look.ShadowTint.B, 1.f);
    Settings.bOverride_ColorOffsetShadows = true;
    Settings.ColorOffsetShadows = FVector4(Look.ShadowLift.R, Look.ShadowLift.G, Look.ShadowLift.B, 0.f);
    if (Look.Bloom > 0.f)
    {
        Settings.bOverride_BloomIntensity = true;
        Settings.BloomIntensity = Look.Bloom;
    }
    Settings.bOverride_VignetteIntensity = true;
    Settings.VignetteIntensity = Look.Vignette;
    if (Look.Fringe > 0.f)
    {
        Settings.bOverride_SceneFringeIntensity = true;
        Settings.SceneFringeIntensity = Look.Fringe;
    }
    if (Look.MotionBlur > 0.f)
    {
        Settings.bOverride_MotionBlurAmount = true;
        Settings.MotionBlurAmount = Look.MotionBlur;
    }
    if (Look.Blur > 0.f && Duration > 0.f)
    {
        // Softer as it goes on, the way the reference ends up doubled just before colour comes back.
        const float Growth = FMath::Lerp(.35f, 1.f, FMath::SmoothStep(0.f, Duration * .7f, Elapsed));
        // Focus a hand's breadth from the lens, so the whole scene is behind the focal plane; the f-stop
        // then decides how soft it is. f/16 is barely soft at this distance, f/1.2 is a smear.
        Settings.bOverride_DepthOfFieldFocalDistance = true;
        Settings.DepthOfFieldFocalDistance = 25.f;
        Settings.bOverride_DepthOfFieldFstop = true;
        Settings.DepthOfFieldFstop = FMath::Lerp(16.f, 1.2f, FMath::Clamp(Look.Blur * Growth, 0.f, 1.f));
        Settings.bOverride_DepthOfFieldMinFstop = true;
        Settings.DepthOfFieldMinFstop = 1.2f;
    }
}
