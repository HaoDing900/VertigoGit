#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "VTGEnemyIdentityComponent.generated.h"
/**
 * Looks after the enemy's overhead bar (WBP_EnemyHealthBar):
 *  - writes the owner's editable EnemyDisplayName into it;
 *  - hides it while nobody is fighting this enemy. Being hit or being the player's lock-on target
 *    brings it back at once; after Hide After Idle Seconds of neither it fades out.
 * Hiding is the widget's own opacity, so whatever Blueprint shows or hides the bar component keeps working.
 */
UCLASS(ClassGroup=(Vertigo),meta=(BlueprintSpawnableComponent))
class VERTIGO_API UVTGEnemyIdentityComponent : public UActorComponent
{
 GENERATED_BODY()
public:
 UVTGEnemyIdentityComponent();
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Enemy UI") FText FallbackName;
 /** Seconds without a hit or lock-on before the overhead bar hides. 0 = never hide. */
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Enemy UI",meta=(ClampMin="0")) float HideAfterIdleSeconds=4.f;
 /** How long the hide fade takes. Showing again is instant. */
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Enemy UI",meta=(ClampMin="0")) float HideFadeSeconds=.3f;
 void RefreshName();
 /** Current overhead bar opacity, 0 hidden .. 1 shown. */
 float GetBarOpacity() const {return BarOpacity;}
 /** Advance the idle timer and apply the opacity; split out so tests can drive it. */
 void UpdateBar(float DeltaSeconds);
protected:
 virtual void BeginPlay() override;
 virtual void TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* Fn) override;
private:
 friend struct FVTGActionHUDRegression;
 UFUNCTION() void HandleOwnerDamaged(AActor* Damaged,float Damage,const class UDamageType* Type,class AController* By,AActor* Causer);
 bool IsLockedOn() const;
 /** Seconds since the last hit; starts large so a fresh enemy's bar stays hidden. */
 float IdleFor=TNumericLimits<float>::Max();
 float BarOpacity=0.f;
 float NameRefreshIn=0.f;
};
