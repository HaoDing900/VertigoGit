#include "VTGGameInstanceBase.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Save/VTGSaveCoordinator.h"

void UVTGGameInstanceBase::Init()
{
 Super::Init();
#if !WITH_EDITOR
 // Playtest builds must not draw editor map diagnostics over the game. UE 5.3
 // also draws these through AddDrawCanvasPass during MoviePlayer's viewport
 // handoff, when the output target can be unavailable (ScreenPass.h:678).
 // Keep the editor diagnostics and file logs intact.
 if(GEngine)GEngine->bSuppressMapWarnings=true;
#endif
}

void UVTGGameInstanceBase::SetCurrentStage(FName NewStage)
{
 const bool Changed=CurrentStage!=NewStage;CurrentStage=NewStage;bHasExplicitStage=true;
 if(Changed && GetWorld() && GetWorld()->IsGameWorld() && GetWorld()->HasBegunPlay())
  if(auto* Save=GetSubsystem<UVTGSaveCoordinator>())Save->StoryAutoSave(GetWorld(),NewStage);
}

void UVTGGameInstanceBase::OnWorldChanged(UWorld* OldWorld, UWorld* NewWorld)
{
 // Also cover plain OpenLevel/reload. Initial setup may replace a dummy world,
 // so only leaving a world that actually began play ends direct-entry testing.
 if (OldWorld && OldWorld != NewWorld && OldWorld->IsGameWorld() && OldWorld->HasBegunPlay())
  bHasExplicitStage = true;
 Super::OnWorldChanged(OldWorld, NewWorld);
}
