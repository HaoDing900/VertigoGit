#pragma once
#include "Combat/VTGCombatPresentation.h"

/**
 * Friend of the player's presentation component, for the combat feel passes' tests.
 *
 * The lunge and the camera effects ride on the component tick, which is protected: a test that
 * calls the real tick exercises the same path the game does instead of a copy of it.
 */
struct FVTGCombatStage1Regression
{
    static void Tick(UVTGPlayerPresentationComponent* Component, float DeltaTime)
    {
        Component->TickComponent(DeltaTime, LEVELTICK_All, nullptr);
    }
    /** The camera the component itself drives - the player carries more than one. */
    static class UCameraComponent* Camera(UVTGPlayerPresentationComponent* Component)
    {
        return Component->ActiveCamera();
    }
    /** Lock-on, split so the gate and the screen maths can be checked without a viewport. */
    static AActor* LockOnTarget(UVTGPlayerPresentationComponent* Component) { return Component->LockOnTarget(); }
    static void SetLockOnBox(UVTGPlayerPresentationComponent* Component, FVector2D Centre, float PixelsPerMetre,
                             float HeightCm, float ViewportScale)
    {
        Component->SetLockOnBox(Centre, PixelsPerMetre, HeightCm, ViewportScale);
    }
    static FVector2D LockOnCentre(UVTGPlayerPresentationComponent* Component) { return Component->LockOnCentre; }
    static float LockOnSize(UVTGPlayerPresentationComponent* Component) { return Component->LockOnSize; }
    /** What the last hit reaction asked the engine for, which is the part this code decides. */
    static FVector LastHitShove(UVTGPlayerPresentationComponent* Component) { return Component->LastHitShove; }
    /** The edge-marker maths, which has no viewport to run against in a commandlet. */
    static bool PinToEdge(FVector2D Projected, bool bProjected, FVector2D Screen, float Margin, float Scale,
                          float Pulse, FVTGEdgeWarning& Out)
    {
        return UVTGPlayerPresentationComponent::PinToEdge(Projected, bProjected, Screen, Margin, Scale, Pulse, Out);
    }
};
