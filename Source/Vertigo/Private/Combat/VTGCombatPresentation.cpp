#include "Combat/VTGCombatPresentation.h"
#include "Combat/VTGPosture.h"
#include "Misc/ScopeExit.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Combat/VTGAttackDirector.h"
#include "Combat/VTGCombatComponent.h"
#include "Combat/VTGCombatStatics.h"
#include "Combat/VTGDamageTypes.h"
#include "Combat/VTGStateCue.h"
#include "GameFramework/DamageType.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Materials/MaterialInterface.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "HAL/IConsoleManager.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "TimerManager.h"
#include "UI/VTGActionHUD.h"
#include "UI/VTGUIFont.h"
#include "Save/VTGSaveCoordinator.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/ConstructorHelpers.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Components/WeaponBase_ISX.h"
#include "Objects/Item.h"
#include "Combat/VTGSmokeHazard.h"
#include "Animation/AnimInstance.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Animation/AnimMontage.h"
#include "Camera/CameraShakeBase.h"
#include "Camera/PlayerCameraManager.h"

namespace VTGPresentation
{
void Burst(UObject *Context, UNiagaraSystem *System, FVector Location, FRotator Rotation, float Seconds, float PlayRate=1.f, float EffectScale=1.f)
{
    if (!System || !Context || !Context->GetWorld() || Context->GetWorld()->GetNetMode() == NM_DedicatedServer)
        return;
    if (auto *FX = UNiagaraFunctionLibrary::SpawnSystemAtLocation(Context, System, Location, Rotation, FVector(FMath::Max(.01f,EffectScale)), true,
                                                                  false, ENCPoolMethod::None, true))
    {
        FX->SetCustomTimeDilation(FMath::Max(.01f,PlayRate));
        FX->Activate(true);
        FTimerHandle Handle;
        Context->GetWorld()->GetTimerManager().SetTimer(
            Handle, FTimerDelegate::CreateWeakLambda(FX, [FX]() { FX->Deactivate(); }), FMath::Max(.05f, Seconds),
            false);
        // A second bound limits even systems whose emitters do not complete after deactivation.
        FTimerHandle Cleanup;
        Context->GetWorld()->GetTimerManager().SetTimer(
            Cleanup, FTimerDelegate::CreateWeakLambda(FX, [FX]() { FX->DestroyComponent(); }),
            FMath::Max(.05f, Seconds) + 8.f, false);
    }
}
float Number(UObject *O, FName Name, float Fallback)
{
    auto *P = FindFProperty<FNumericProperty>(O->GetClass(), Name);
    if (!P)
        return Fallback;
    auto *V = P->ContainerPtrToValuePtr<void>(O);
    return P->IsInteger() ? float(P->GetSignedIntPropertyValue(V)) : float(P->GetFloatingPointPropertyValue(V));
}
FVector Vector(UObject *O, FName Name, const FVector &Fallback)
{
    auto *P = FindFProperty<FStructProperty>(O->GetClass(), Name);
    return P && P->Struct == TBaseStructure<FVector>::Get() ? *P->ContainerPtrToValuePtr<FVector>(O) : Fallback;
}
bool Flag(UObject *O, FName Name)
{
    auto *P = FindFProperty<FBoolProperty>(O->GetClass(), Name);
    return P && P->GetPropertyValue_InContainer(O);
}
/** Write back through the same reflection the readers use. False when the Blueprint has no such number. */
bool SetNumber(UObject *O, FName Name, float Value)
{
    auto *P = FindFProperty<FNumericProperty>(O->GetClass(), Name);
    if (!P)
        return false;
    void *V = P->ContainerPtrToValuePtr<void>(O);
    if (P->IsInteger())
        P->SetIntPropertyValue(V, int64(FMath::RoundToInt(Value)));
    else
        P->SetFloatingPointPropertyValue(V, Value);
    return true;
}
} // namespace VTGPresentation
UVTGEnemyFeedbackComponent::UVTGEnemyFeedbackComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
}
void UVTGEnemyFeedbackComponent::BeginPlay()
{
    Super::BeginPlay();
    if (Source.Find(GetOwner(), TEXT("Health"), TEXT("MaxHealth")))
        LastHealth = Source.GetHealth();
    GetOwner()->OnDestroyed.AddDynamic(this, &ThisClass::OwnerDestroyed);
}
void UVTGEnemyFeedbackComponent::CheckHealth()
{
    if (!Source.IsValid())
        return;
    const float H = Source.GetHealth();
    if (H > 0 && LastHealth <= 0)
        bDeathPlayed = false;
    if (H <= 0 && !bDeathPlayed && LastHealth > 0)
    {
        bDeathPlayed = true;
        if (bEndsSewerCombatOnDeath)
            if(auto* Player=UGameplayStatics::GetPlayerPawn(this,0))
                if(auto* Presentation=Player->FindComponentByClass<UVTGPlayerPresentationComponent>()) Presentation->FinishSewerCombat();
        VTGPresentation::Burst(this, DeathEffect, GetOwner()->GetActorTransform().TransformPositionNoScale(DeathEffectOffset),
                               FRotator::ZeroRotator, 2.f);
    }
    else if (H > 0 && H < LastHealth)
    {
        FVector HitPosition = GetOwner()->GetActorTransform().TransformPositionNoScale(HitEffectOffset);
        if(!HitEffectSocketName.IsNone())if(auto* C=Cast<ACharacter>(GetOwner()))HitPosition=C->GetMesh()->GetSocketLocation(HitEffectSocketName);
        // An enemy type that picks a hit effect shows it where the blow lands instead (UVTGPostureComponent::PlayHitEffect).
        if (!UVTGPostureComponent::HasHitEffect(GetOwner()))
            VTGPresentation::Burst(this, HitEffect, HitPosition, FRotator::ZeroRotator, .3f);
        if(HitReactionMontage && GetWorld()->GetTimeSeconds()-LastHitReactionTime>=HitReactionMinInterval)
            if(auto* Character=Cast<ACharacter>(GetOwner()))if(auto* Anim=Character->GetMesh()->GetAnimInstance())
            {Anim->Montage_Play(HitReactionMontage,1.f,EMontagePlayReturnType::MontageLength,0.f,false);LastHitReactionTime=GetWorld()->GetTimeSeconds();}
    }
    LastHealth = H;
}
void UVTGEnemyFeedbackComponent::TickComponent(float Dt, ELevelTick T, FActorComponentTickFunction *Fn)
{
    Super::TickComponent(Dt, T, Fn);
    CheckHealth();
    PulseWarning(Dt);
}

void UVTGEnemyFeedbackComponent::ShowAttackWarning(float Seconds)
{
    AActor* Owner = GetOwner();
    if (!WarningEffect || !Owner || bDeathPlayed || Seconds <= 0.f)
        return;
    const bool bWasUp = WarningLeft > 0.f && IsValid(Warning);
    WarningLeft = FMath::Max(WarningLeft, Seconds);
    // The off-screen marker too, so an attack from behind the camera is announced the same way.
    UVTGAttackDirectorStatics::WarnIncomingAttack(Owner, WarningLeft);
    if (bWasUp)
        return;

    float Lift = WarningHeight;
    if (const auto* Capsule = Cast<UCapsuleComponent>(Owner->GetRootComponent()))
        Lift += Capsule->GetScaledCapsuleHalfHeight();
    if (!IsValid(Warning))
        // No auto-activate (the pulse owns when it plays) and no pre-cull check: Niagara is allowed to
        // drop a small system at distance, which for a telegraph is the attack becoming unannounced.
        Warning = UNiagaraFunctionLibrary::SpawnSystemAttached(WarningEffect, Owner->GetRootComponent(), NAME_None,
                                                               FVector(0.f, 0.f, Lift), FRotator::ZeroRotator,
                                                               EAttachLocation::KeepRelativeOffset, false, false,
                                                               ENCPoolMethod::None, false);
    if (!IsValid(Warning))
        return;
    Warning->SetRelativeLocation(FVector(0.f, 0.f, Lift));
    Warning->SetRelativeScale3D(FVector(FMath::Max(.01f, WarningScale)));
    Warning->Activate(true);
    NextWarningPulseIn = WarningPulseSeconds;
}

void UVTGEnemyFeedbackComponent::PulseWarning(float DeltaTime)
{
    if (WarningLeft <= 0.f)
        return;
    WarningLeft -= DeltaTime;
    if (WarningLeft <= 0.f || bDeathPlayed)
    {
        WarningLeft = 0.f;
        if (IsValid(Warning))
            Warning->Deactivate();
        return;
    }
    if (!IsValid(Warning) || WarningPulseSeconds <= 0.f)
        return;
    NextWarningPulseIn -= DeltaTime;
    if (NextWarningPulseIn <= 0.f)
    {
        // Re-fired rather than restarted, so a burst that is still playing is not cut short.
        Warning->Activate(true);
        NextWarningPulseIn = WarningPulseSeconds;
    }
}
void UVTGEnemyFeedbackComponent::OwnerDestroyed(AActor *)
{
    CheckHealth();
}
void UVTGAttackEffectNotify::Notify(USkeletalMeshComponent *Mesh, UAnimSequenceBase *Animation,
                                    const FAnimNotifyEventReference &Ref)
{
    Super::Notify(Mesh, Animation, Ref);
    if (!Mesh || !Mesh->GetOwner() || !Mesh->GetWorld()->IsGameWorld())
        return;
    const float Scale = Mesh->GetOwner()->GetActorScale3D().GetAbsMax();
    auto *Selected = Scale >= 1.8f && LargeEffect    ? LargeEffect.Get()
                     : Scale >= 1.2f && MediumEffect ? MediumEffect.Get()
                                                     : Effect.Get();
    float VisualScale=EffectScale;AActor* CurrentAbility=nullptr;
    for(auto* C:Mesh->GetOwner()->GetComponents())if(auto* P=FindFProperty<FObjectPropertyBase>(C->GetClass(),TEXT("CurrentAbility")))CurrentAbility=Cast<AActor>(P->GetObjectPropertyValue_InContainer(C));
    if(EffectReferenceRadius>0)
        for(auto* Component:Mesh->GetOwner()->GetComponents())
            if(auto* P=FindFProperty<FObjectPropertyBase>(Component->GetClass(),TEXT("CurrentAbility")))
                if(auto* Ability=P->GetObjectPropertyValue_InContainer(Component))
                    if(auto* Radius=FindFProperty<FNumericProperty>(Ability->GetClass(),TEXT("Radius")))
                        VisualScale*=FMath::Max(0.01f,float(Radius->GetFloatingPointPropertyValue(Radius->ContainerPtrToValuePtr<void>(Ability)))/EffectReferenceRadius);
    if(bPersistentSmokeDamage)
    {AVTGSmokeHazard::Spawn(Mesh->GetOwner(),CurrentAbility,this,Selected,CurrentAbility?CurrentAbility->GetActorLocation():Mesh->GetOwner()->GetActorLocation(),VisualScale);return;}
    if (bFollowSocket && !SocketName.IsNone() && Selected)
    {
        // No pre-cull check (rule 13): a boss's aura dropped at distance is the warning going missing.
        if (auto* FX = UNiagaraFunctionLibrary::SpawnSystemAttached(Selected, Mesh, SocketName, FVector::ZeroVector, FRotator::ZeroRotator,
                                                                     EAttachLocation::SnapToTarget, true, true, ENCPoolMethod::None, false))
        {
            FX->SetUsingAbsoluteScale(true);
            FX->SetWorldScale3D(FVector(FMath::Max(.01f, VisualScale)));
            FX->SetCustomTimeDilation(FMath::Max(.01f, EffectPlayRate));
            FTimerHandle Stop, Cleanup;
            Mesh->GetWorld()->GetTimerManager().SetTimer(Stop, FTimerDelegate::CreateWeakLambda(FX, [FX]() { FX->Deactivate(); }),
                                                         FMath::Max(.05f, ActiveSeconds), false);
            Mesh->GetWorld()->GetTimerManager().SetTimer(Cleanup, FTimerDelegate::CreateWeakLambda(FX, [FX]() { FX->DestroyComponent(); }),
                                                         FMath::Max(.05f, ActiveSeconds) + 8.f, false);
        }
        return;
    }
    FVector Origin =
        SocketName.IsNone() ? Mesh->GetOwner()->GetActorLocation() : Mesh->GetSocketLocation(SocketName);
    if (bOnGround)
    {
        // Level geometry only: Sa or a summon standing underneath is not the floor.
        FHitResult Floor;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(VTGEffectFloor), false, Mesh->GetOwner());
        if (Mesh->GetWorld()->LineTraceSingleByObjectType(Floor, Origin, Origin - FVector(0, 0, 5000), FCollisionObjectQueryParams(ECC_WorldStatic), Query))
        {
            UE_LOG(LogTemp, Verbose, TEXT("[VTGAttackEffect] %s dropped %.0f cm to the floor"), *GetNameSafe(Effect), Origin.Z - Floor.ImpactPoint.Z);
            Origin = Floor.ImpactPoint;
        }
    }
    FRotator Facing = Mesh->GetOwner()->GetActorRotation();
    if (bOrientToTarget)
        if (APawn *Player = UGameplayStatics::GetPlayerPawn(Mesh, 0); Player && Player != Mesh->GetOwner())
            if (const FVector ToTarget = Player->GetActorLocation() - Origin; !ToTarget.IsNearlyZero())
                Facing = ToTarget.Rotation();
    VTGPresentation::Burst(Mesh, Selected, Origin, Facing, ActiveSeconds, EffectPlayRate, VisualScale);
}
void UVTGDodgeInvincibleNotify::NotifyBegin(USkeletalMeshComponent *Mesh, UAnimSequenceBase *Animation,
                                           float TotalDuration, const FAnimNotifyEventReference &Ref)
{
    Super::NotifyBegin(Mesh, Animation, TotalDuration, Ref);
    if (Mesh && Mesh->GetOwner())
        if (auto *Presentation = Mesh->GetOwner()->FindComponentByClass<UVTGPlayerPresentationComponent>())
            Presentation->SetDodgeInvincible(true);
}
void UVTGDodgeInvincibleNotify::NotifyEnd(USkeletalMeshComponent *Mesh, UAnimSequenceBase *Animation,
                                          const FAnimNotifyEventReference &Ref)
{
    Super::NotifyEnd(Mesh, Animation, Ref);
    // An interrupted montage still reports its notify states ending, so the flag cannot be left stuck on.
    if (Mesh && Mesh->GetOwner())
        if (auto *Presentation = Mesh->GetOwner()->FindComponentByClass<UVTGPlayerPresentationComponent>())
            Presentation->SetDodgeInvincible(false);
}
FString UVTGDodgeInvincibleNotify::GetNotifyName_Implementation() const
{
    return TEXT("Dodge I-Frames");
}
float UVTGPlayerHearts::GetHeartFill(int32 Index) const
{
    return MaxHealth > 0 && Index >= 0 && Index < 8 ? FMath::Clamp(Health / MaxHealth * 8.f - Index, 0.f, 1.f) : 0.f;
}
void UVTGPlayerHearts::PaintAuxPump(const FGeometry &Geo, FSlateWindowElementList &Out, int32 Layer, double Time) const
{
    // Laid out from the authored mock-up: pump on the left, the bar coming out of its big lobe, the
    // name tucked under the bar. The track runs on under the pump so no gap shows along its curve.
    const FVector2D IconAt(31.f, 82.f), IconSize(72.f, 72.f);
    const float BarLeft = 91.f, BarRight = 306.f, BarTop = 113.f, BarHeight = 7.f, Tuck = 9.f;
    const FSlateBrush *White = FCoreStyle::Get().GetBrush("WhiteBrush");
    auto Box = [&](int32 At, float X, float Y, float W, float H, const FLinearColor &Colour) {
        FSlateDrawElement::MakeBox(Out, At, Geo.ToPaintGeometry(FVector2D(W, H), FSlateLayoutTransform(FVector2D(X, Y))), White,
                                   ESlateDrawEffect::None, Colour);
    };
    // The bar and its track have fully round ends. The left one sits under the pump, so only the right shows.
    auto Pill = [&](int32 At, float X, float Y, float W, float H, const FLinearColor &Colour) {
        const FSlateRoundedBoxBrush Round(FLinearColor::White, H * .5f);
        FSlateDrawElement::MakeBox(Out, At, Geo.ToPaintGeometry(FVector2D(W, H), FSlateLayoutTransform(FVector2D(X, Y))), &Round,
                                   ESlateDrawEffect::None, Colour);
    };
    auto Painted = [&](int32 At, float X, float Y, float W, float H, UMaterialInterface *Material) {
        FSlateBrush Brush;
        Brush.DrawAs = ESlateBrushDrawType::Image;
        Brush.SetResourceObject(Material);
        FSlateDrawElement::MakeBox(Out, At, Geo.ToPaintGeometry(FVector2D(W, H), FSlateLayoutTransform(FVector2D(X, Y))), &Brush,
                                   ESlateDrawEffect::None);
    };
    // The metal rim brings its own dark track. Its box is 4 larger than the bar on every side but
    // the tucked one; the material's Width and Height are this size, so change them together.
    if (PumpTrim)
        Painted(Layer, BarLeft - Tuck, BarTop - 4.f, BarRight - BarLeft + Tuck + 4.f, BarHeight + 8.f, PumpTrim);
    else
        Pill(Layer, BarLeft - Tuck, BarTop - 2.f, BarRight - BarLeft + Tuck + 2.f, BarHeight + 4.f, FLinearColor(0.f, 0.f, 0.f, .6f));
    // The same blue full or filling: what says "ready" is the white current on its edges, and white
    // only shows against a bar that is not itself near white.
    const FLinearColor Fill(.35f, .75f, 1.f, .9f);
    const float FillWidth = (BarRight - BarLeft) * FMath::Clamp(Charge / ChargeMax, 0.f, 1.f);
    Pill(Layer + 1, BarLeft - Tuck, BarTop, FillWidth + Tuck, BarHeight, Fill);
    if (PumpCaustic && FillWidth > BarHeight * .5f)
    {
        // Drawn at full width and cut to the charge, so the water does not stretch as the bar fills.
        Out.PushClip(FSlateClippingZone(Geo.ToPaintGeometry(FVector2D(FillWidth - BarHeight * .5f, BarHeight), FSlateLayoutTransform(FVector2D(BarLeft, BarTop)))));
        Painted(Layer + 2, BarLeft, BarTop, BarRight - BarLeft, BarHeight, PumpCaustic);
        Out.PopClip();
    }

    if (bLeaking && FillWidth > 12.f)
    {
        // Full: sparks run along the two edges of the bar, away from the pump. Each pass rolls its own
        // speed, length and brightness from its number, so it never settles into a visible loop.
        auto Hash = [](double N) { return float(FMath::Frac(FMath::Abs(FMath::Sin(N * 12.9898) * 43758.5453))); };
        auto Streak = [&](float Centre, float Y, float Length, float Height, float Alpha) {
            TArray<FSlateGradientStop> Stops;
            const FLinearColor Clear(1.f, 1.f, 1.f, 0.f);
            Stops.Emplace(FVector2D(0.f, 0.f), Clear);
            Stops.Emplace(FVector2D(Length * .5f, 0.f), FLinearColor(1.f, 1.f, 1.f, Alpha));
            Stops.Emplace(FVector2D(Length, 0.f), Clear);
            FSlateDrawElement::MakeGradient(Out, Layer + 3,
                                            Geo.ToPaintGeometry(FVector2D(Length, Height), FSlateLayoutTransform(FVector2D(Centre - Length * .5f, Y - Height * .5f))),
                                            MoveTemp(Stops), Orient_Vertical, ESlateDrawEffect::None);
        };
        // Stops where the round end starts to curve away, or the edge light would hang in the air past it.
        Out.PushClip(FSlateClippingZone(Geo.ToPaintGeometry(FVector2D(FillWidth - BarHeight * .5f, BarHeight + 12.f),
                                                            FSlateLayoutTransform(FVector2D(BarLeft, BarTop - 6.f)))));
        // A faint live edge under the sparks, so a moment without any still looks charged.
        const float Hum = .28f + .22f * Hash(FMath::FloorToDouble(Time * 18.0));
        Box(Layer + 3, BarLeft, BarTop - 1.f, FillWidth, 1.f, FLinearColor(1.f, 1.f, 1.f, Hum));
        Box(Layer + 3, BarLeft, BarTop + BarHeight, FillWidth, 1.f, FLinearColor(1.f, 1.f, 1.f, Hum));
        for (int32 I = 0; I < 4; ++I)
        {
            const double Clock = Time / (.8 + .23 * I) + I * .37;
            const double Pass = FMath::FloorToDouble(Clock);
            const float U = float(Clock - Pass);
            const float Seed = Hash(Pass + I * 71.0);
            if (Seed < .2f)
                continue; // Some passes stay dark: the gaps are what makes it crackle instead of scroll.
            const float X = BarLeft + FillWidth * (Seed * .35f + U * (.65f + .35f * Seed));
            const float Y = I % 2 ? BarTop + BarHeight + .5f : BarTop - .5f;
            const float Flicker = .55f + .45f * Hash(FMath::FloorToDouble(Time * 22.0) + I * 13.0);
            const float Alpha = FMath::Sin(U * PI) * Flicker;
            Streak(X, Y, 60.f + 40.f * Seed, 2.f, Alpha);
            Streak(X, Y, 30.f, 4.f, Alpha * .7f);
            Streak(X, Y, 16.f, 7.f, Alpha * .45f);
            Streak(X, Y, 9.f, 10.f, Alpha * .3f);
        }
        Out.PopClip();
    }

    if (PumpIcon)
    {
        FSlateBrush Brush;
        Brush.DrawAs = ESlateBrushDrawType::Image;
        Brush.SetResourceObject(PumpIcon);
        FSlateDrawElement::MakeBox(Out, Layer + 4, Geo.ToPaintGeometry(IconSize, FSlateLayoutTransform(IconAt)), &Brush, ESlateDrawEffect::None);
    }
    if (PumpNameAlpha <= 0.f)
        return;
    // The device's name, the same in every language like everywhere else in the game.
    FSlateFontInfo Font(VTGUIFont::Get(TEXT("Medium")), 13);
    Font.OutlineSettings.OutlineSize = 1;
    Font.OutlineSettings.OutlineColor = FLinearColor(.62f, .72f, .76f, .9f * PumpNameAlpha);
    FSlateDrawElement::MakeText(Out, Layer + 4, Geo.ToPaintGeometry(FVector2D(120.f, 24.f), FSlateLayoutTransform(FVector2D(105.f, 122.f))),
                                FString(TEXT("AuxPump")), Font, ESlateDrawEffect::None, FLinearColor(.03f, .09f, .14f, PumpNameAlpha));
}
int32 UVTGPlayerHearts::NativePaint(const FPaintArgs &Args, const FGeometry &Geo, const FSlateRect &Cull,
                                    FSlateWindowElementList &Out, int32 Layer, const FWidgetStyle &Style,
                                    bool Enabled) const
{
    Layer = Super::NativePaint(Args, Geo, Cull, Out, Layer, Style, Enabled);
    const int32 Count = 8;
    const FVector2D Size(44, 44);
    for (int32 I = 0; I < Count; ++I)
    {
        const FVector2D Position(40 + I * 48, 40);
        FSlateBrush Brush;
        Brush.DrawAs = ESlateBrushDrawType::Image;
        // The rusted hearts are the ones at the far end, so the bar still fills left to right and
        // the lost capacity sits where the player last saw health, not scattered through the row.
        const bool bRusted = RustyCount > 0 && I >= Count - RustyCount;
        Brush.SetResourceObject(bRusted && Rusty ? Rusty.Get() : Empty.Get());
        FSlateDrawElement::MakeBox(Out, Layer + 1, Geo.ToPaintGeometry(Size, FSlateLayoutTransform(Position)), &Brush,
                                   ESlateDrawEffect::None);
        const float Fill = GetHeartFill(I);
        if (Fill > 0)
        {
            Brush.SetResourceObject(HitFlash > 0 && Hurt ? Hurt.Get() : Full.Get());
            // Healing brightens the hearts themselves rather than flashing the screen, so the reward
            // reads at a glance without competing with the red hit flash.
            const FLinearColor Tint = HealFlash > 0 ? FLinearColor(1.6f, 1.9f, 1.7f, 1.f) : FLinearColor::White;
            Out.PushClip(FSlateClippingZone(
                Geo.ToPaintGeometry(FVector2D(Size.X * Fill, Size.Y), FSlateLayoutTransform(Position))));
            FSlateDrawElement::MakeBox(Out, Layer + 2, Geo.ToPaintGeometry(Size, FSlateLayoutTransform(Position)),
                                       &Brush, ESlateDrawEffect::None, Tint);
            Out.PopClip();
        }
    }
    if (ChargeMax > 0.f && Charge > 0.f)
        PaintAuxPump(Geo, Out, Layer, Args.GetCurrentTime());
    if (HitFlash > 0)
    {
        // Same fade either way (linear over the flash); the picture has its own peak, plain red keeps the old one.
        const float Opacity = FMath::Min(.13f, HitFlash * .35f);
        if (HitOverlay)
        {
            const float PictureOpacity = HitOverlayOpacity * FMath::Clamp(HitFlash / .35f, 0.f, 1.f);
            FSlateBrush Picture;
            Picture.DrawAs = ESlateBrushDrawType::Image;
            Picture.SetResourceObject(HitOverlay);
            FSlateDrawElement::MakeBox(Out, Layer + 3, Geo.ToPaintGeometry(), &Picture, ESlateDrawEffect::None, FLinearColor(1.f, 1.f, 1.f, PictureOpacity));
        }
        else
        {
            FSlateDrawElement::MakeBox(Out, Layer + 3, Geo.ToPaintGeometry(), FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None,
                                       FLinearColor(.65f, .01f, .025f, Opacity));
        }
    }
    for (const FVTGEdgeWarning &Warning : EdgeWarnings)
    {
        // A diamond with an arrow in it, pinned to the edge, with rings closing on it. Brightness
        // and the rings both ride the same blink, so one glance reads as one event.
        const float Half = EdgeWarningSize * .5f;
        const FLinearColor Lit = EdgeWarningColour * (.45f + .55f * Warning.Pulse);
        const float Cos = FMath::Cos(Warning.Angle);
        const float Sin = FMath::Sin(Warning.Angle);
        auto Turn = [&](FVector2D Point) {
            return Warning.Centre + FVector2D(Point.X * Cos - Point.Y * Sin, Point.X * Sin + Point.Y * Cos);
        };
        auto Shape = [&](const TArray<FVector2D> &Local, float Thickness) {
            TArray<FVector2D> Points;
            Points.Reserve(Local.Num());
            for (const FVector2D &Each : Local)
                Points.Add(Turn(Each));
            FSlateDrawElement::MakeLines(Out, Layer + 5, Geo.ToPaintGeometry(), Points, ESlateDrawEffect::None, Lit,
                                         true, Thickness);
        };
        const TArray<FVector2D> Diamond{{Half, 0.f}, {0.f, Half}, {-Half, 0.f}, {0.f, -Half}, {Half, 0.f}};
        Shape(Diamond, 2.f);
        // Two rings converging on it over the blink: the reference uses them to say "closing", and
        // they are what makes a static marker read as something arriving.
        for (int32 Ring = 1; Ring <= 2; ++Ring)
        {
            const float Out2 = 1.f + (Ring * .55f) * (1.f - Warning.Pulse);
            TArray<FVector2D> Bigger;
            for (const FVector2D &Each : Diamond)
                Bigger.Add(Each * Out2);
            Shape(Bigger, 1.f);
        }
        // Solid arrow inside, pointing the way the player has to turn.
        const TArray<FVector2D> Arrow{{Half * .62f, 0.f}, {-Half * .3f, Half * .42f}, {-Half * .3f, -Half * .42f},
                                      {Half * .62f, 0.f}};
        Shape(Arrow, 3.f);
    }
    if (TargetSize > 0)
    {
        // Four corner brackets rather than a closed box: it marks the target without covering it.
        const float Half = TargetSize * .5f;
        const float Arm = FMath::Clamp(TargetSize * .3f, 6.f, 40.f);
        auto Line = [&](FVector2D A, FVector2D B)
        {
            const TArray<FVector2D> Points{TargetCentre + A, TargetCentre + B};
            FSlateDrawElement::MakeLines(Out, Layer + 4, Geo.ToPaintGeometry(), Points, ESlateDrawEffect::None,
                                         TargetColour, true, 2.f);
        };
        for (int32 X = -1; X <= 1; X += 2)
        {
            for (int32 Y = -1; Y <= 1; Y += 2)
            {
                const FVector2D Corner(Half * X, Half * Y);
                Line(Corner, Corner - FVector2D(Arm * X, 0.f));
                Line(Corner, Corner - FVector2D(0.f, Arm * Y));
            }
        }
        // The small tick under the box is the direction marker the reference keeps on its target.
        Line(FVector2D(-Arm * .5f, Half + Arm * .5f), FVector2D(0.f, Half));
        Line(FVector2D(Arm * .5f, Half + Arm * .5f), FVector2D(0.f, Half));
    }
    return Layer + 4;
}
UVTGPlayerPresentationComponent::UVTGPlayerPresentationComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    // The starting hit table. Normal is what the Egg's ram already did (the old damage-scaled
    // reaction at its 10%-of-100 hit), Heavy is 1.6x Normal, Light is what its gas did.
    NormalHit.Knockback = 105.f;
    NormalHit.Stun = .58f;
    NormalHit.Invincible = .6f;
    NormalHit.CameraPunch = 1.22f;
    NormalHit.CameraPull = 50.f;
    NormalHit.ShakeScale = .33f;
    HeavyHit.Knockback = 170.f;
    HeavyHit.Stun = .93f;
    HeavyHit.bLockMovement = true;
    HeavyHit.Invincible = .95f;
    HeavyHit.CameraPunch = 1.96f;
    HeavyHit.CameraPull = 80.f;
    HeavyHit.ShakeScale = .53f;
    // "being hit heavy.mp4": black and white from the hit frame for 31 frames at 30 fps.
    HeavyHit.Daze = 1.f;
    LightHit.CameraPunch = .22f;
    LightHit.ShakeScale = .08f;
    // The ram is a Blueprint damage type (it has to be, see UVTGImpactDamageType), so it is filed by hand.
    static ConstructorHelpers::FClassFinder<UDamageType> EggRam(TEXT("/Game/Characters/Monster/SeaMonsterBoss/DT_EggImpact"));
    if (EggRam.Succeeded())
        HitWeights.Add(EggRam.Class, EVTGHitWeight::Normal);
    // The other three heart pictures are set on her Blueprint; this one is defaulted here so the
    // rusting works on a fresh build with no asset to touch. Overriding it on the Blueprint wins.
    static ConstructorHelpers::FObjectFinder<UTexture2D> Rust(TEXT("/Game/2DArt/UI/Action/UI_SaHealth_Rust.UI_SaHealth_Rust"));
    if (Rust.Succeeded())
        HeartRusty = Rust.Object;
    static ConstructorHelpers::FObjectFinder<UTexture2D> Pump(TEXT("/Game/2DArt/UI/Combat/CombatUI_AuxPump.CombatUI_AuxPump"));
    if (Pump.Succeeded())
        AuxPumpIcon = Pump.Object;
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Trim(TEXT("/Game/2DArt/UI/Combat/M_AuxPump_Trim.M_AuxPump_Trim"));
    if (Trim.Succeeded())
        AuxPumpTrim = Trim.Object;
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Caustic(TEXT("/Game/2DArt/UI/Combat/M_AuxPump_Caustic.M_AuxPump_Caustic"));
    if (Caustic.Succeeded())
        AuxPumpCaustic = Caustic.Object;
    // Rows of DT_CombatStateCues, like every other combat state's look: what the leakage, the burst
    // and a shocked enemy look and sound like is tuned in those rows, not here. A missing row plays
    // nothing and breaks nothing.
    static ConstructorHelpers::FObjectFinder<UDataTable> Cues(TEXT("/Game/Characters/DT_CombatStateCues.DT_CombatStateCues"));
    if (Cues.Succeeded())
    {
        LeakageCue.DataTable = Cues.Object;
        LeakageCue.RowName = TEXT("AuxPumpLeakage");
        DischargeCue.DataTable = Cues.Object;
        DischargeCue.RowName = TEXT("AuxPumpDischarge");
        ShockedCue.DataTable = Cues.Object;
        ShockedCue.RowName = TEXT("AuxPumpShocked");
        ArcCue.DataTable = Cues.Object;
        ArcCue.RowName = TEXT("AuxPumpArc");
    }
    // The Boss AI Toolkit's own default, the family every enemy in the project already reads its hits
    // from. Only used if somebody turns DischargeDamage or ArcDamage above 0.
    static ConstructorHelpers::FClassFinder<UDamageType> ToolkitDefault(
        TEXT("/Game/AI/BossAIToolkit/Blueprints/DamageTypes/BP_DamageType_Default"));
    if (ToolkitDefault.Succeeded())
        DischargeDamageType = ToolkitDefault.Class;
}
void UVTGPlayerPresentationComponent::TickComponent(float Dt, ELevelTick T, FActorComponentTickFunction *Fn)
{
    Super::TickComponent(Dt, T, Fn);
    // Before the local-controller gate below: the lunge and the camera are gameplay, not HUD.
    IsHitInvincible(); // Asking is what hands her damage gate back when the window has run out.
    UpdateAttackLunge(Dt);
    UpdateCombatCamera(Dt);
    UpdateMovementLock();
    UpdateHitLights(Dt);
    // Above the local-controller gate with the rest of the gameplay: how much health she can hold is
    // not a HUD question, and a listen server's other pawns must not keep a stale ceiling.
    UpdateDrugState();
    UpdateAuxPump(Dt);
    if (bStoryCombatLocked) EnforceStoryCombatLock();
    auto *Pawn = Cast<APawn>(GetOwner());
    auto *PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
    if (!PC || !PC->IsLocalController())
        return;
    RefreshBrassKnuckles();
#if !UE_BUILD_SHIPPING
    // Up for as long as the override is set, so a forced state can never be mistaken for the save's.
    // A fixed key replaces the line each frame instead of stacking it.
    if (const int32 Override = GetDrugOverride(); Override != INDEX_NONE && GEngine)
        GEngine->AddOnScreenDebugMessage(int32(GetTypeHash(TEXT("VTG.DrugOverride"))), 0.f, FColor(255, 170, 60),
                                         Override == 1 ? TEXT("DRUG OVERRIDE: LEASHED  (VTG.DrugOverride -1 to clear)")
                                                       : TEXT("DRUG OVERRIDE: RAW  (VTG.DrugOverride -1 to clear)"));
#endif
    if (!Hearts)
    {
        Hearts = CreateWidget<UVTGPlayerHearts>(PC, ActionHUDClass ? ActionHUDClass.Get() : UVTGPlayerHearts::StaticClass());
        if (!Hearts)
            return;
        Hearts->Full = HeartFull;
        Hearts->Empty = HeartEmpty;
        Hearts->Hurt = HeartHurt;
        Hearts->Rusty = HeartRusty;
        Hearts->PumpIcon = AuxPumpIcon;
        Hearts->PumpTrim = AuxPumpTrim;
        Hearts->PumpCaustic = AuxPumpCaustic;
        Hearts->HitOverlay = HitOverlay.LoadSynchronous();
        Hearts->HitOverlayOpacity = HitOverlayOpacity;
        Hearts->SetVisibility(ESlateVisibility::Collapsed);
        Hearts->AddToViewport(ActionHUDZOrder);
    }
    for (UActorComponent* C : Pawn->GetComponents())
    {
        if (auto* Bar = Cast<UWidgetComponent>(C); Bar && Bar->GetFName() == TEXT("HealthBar") && Bar->IsVisible())
            Bar->SetVisibility(false);
    }
    const float H = VTGPresentation::Number(Pawn, TEXT("Health"), 100);
    Hearts->Health = H;
    // The authored maximum, not the rusted one: a heart has to stay the same slice of the bar, or
    // rusting two of them would redraw the remaining six as a full row and show nothing was lost.
    Hearts->MaxHealth = GetBaseMaxHealth();
    Hearts->RustyCount = GetRustyHeartCount();
    Hearts->Charge = bAuxPumpEnabled ? AuxPumpCharge : 0.f;
    Hearts->ChargeMax = MaxCharge;
    Hearts->bLeaking = bLeaking;
    Hearts->HitFlash = H < LastHealth ? .35f : FMath::Max(0.f, Hearts->HitFlash - Dt);
    // The mirror of the hit flash: health coming back is the only feedback a perfect dodge gets for free.
    Hearts->HealFlash = (LastHealth >= 0.f && H > LastHealth) ? .35f : FMath::Max(0.f, Hearts->HealFlash - Dt);
    LastHealth = H;
    const bool Hidden = !VTGPresentation::Flag(Pawn, TEXT("InCombat")) ||
                        VTGPresentation::Flag(Pawn, TEXT("HidePlayerNCam"));
    Hearts->SetVisibility(Hidden ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
    // Once a fight, from the first time the bar is really on screen. Spending the charge and filling
    // it again in the same fight does not bring the name back.
    if (!VTGPresentation::Flag(Pawn, TEXT("InCombat")))
        AuxPumpNameAge = 0.f;
    else if (!Hidden && Hearts->Charge > 0.f)
        AuxPumpNameAge += Dt;
    constexpr float NameFade = .6f;
    Hearts->PumpNameAlpha = AuxPumpNameSeconds > 0.f ? FMath::Clamp(1.f - (AuxPumpNameAge - AuxPumpNameSeconds) / NameFade, 0.f, 1.f) : 0.f;
    UpdateLockOn(PC);
    Hearts->TargetCentre = LockOnCentre;
    Hearts->TargetSize = LockOnSize;
    Hearts->TargetColour = LockOnColour;
    UpdateOffScreenWarnings(PC);
    Hearts->EdgeWarningColour = OffScreenWarningColour;
    Hearts->EdgeWarningSize = OffScreenWarningSize;
    if (auto* Action=Cast<UVTGActionHUD>(Hearts)) { Action->RefreshBloodOverlay(!Hidden && !VTGPresentation::Flag(Pawn,TEXT("IsDead?"))); Action->RefreshWeapons(Pawn); if(!Hidden)Action->RefreshHints(); }
}

// =================================================================================================
//  Drug state
//
//  RAW is her off her medication: the auxiliary heart runs badly and the top of her health bar is
//  not available. LEASHED is the medicated day and takes nothing away.
//
//  One number carries the whole penalty - the pawn's MaxHealth_Normal. Every heal in the project
//  already stops there (her Blueprint's UpdateHealthByItem, HealForPerfectDodge below, the fist
//  wind component's out-of-combat recovery), so lowering it is what makes the rusted hearts real,
//  and none of those three has to learn that this exists. The hearts widget is told the authored
//  maximum separately, purely so it can draw the missing capacity instead of a shorter bar.
// =================================================================================================
#if !UE_BUILD_SHIPPING
// A testing switch, never a story one. It answers IsLeashed for combat and nothing else: the
// GameInstance's flag is left untouched, so a save written while it is on still carries the
// player's real choice, and story Blueprints that read Leashed? themselves keep following it.
// Not remembered between editor sessions - a forgotten override would look like a bug.
static TAutoConsoleVariable<int32> CVarDrugOverride(
    TEXT("VTG.DrugOverride"), -1,
    TEXT("Combat drug state for testing. -1 = follow the GameInstance's Leashed? (default), 0 = force RAW, ")
    TEXT("1 = force LEASHED. Never written to the save. Also in the editor's Vertigo menu."),
    ECVF_Cheat);
#endif

int32 UVTGPlayerPresentationComponent::GetDrugOverride()
{
#if !UE_BUILD_SHIPPING
    const int32 Value = CVarDrugOverride.GetValueOnGameThread();
    return Value == 0 || Value == 1 ? Value : INDEX_NONE;
#else
    return INDEX_NONE;
#endif
}

bool UVTGPlayerPresentationComponent::IsLeashed() const
{
    const int32 Override = GetDrugOverride();
    if (Override != INDEX_NONE)
        return Override == 1;
    UGameInstance *GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
    const FBoolProperty *Flag = GI ? FindFProperty<FBoolProperty>(GI->GetClass(), LeashedFlagName) : nullptr;
    // No GameInstance, or one without the flag (a test world, a map booted on its own): medicated.
    // The fallback has to be the state that takes nothing away, or a missing variable would quietly
    // cost the player two hearts and look like a bug in the health bar.
    return !Flag || Flag->GetPropertyValue_InContainer(GI);
}
int32 UVTGPlayerPresentationComponent::GetRustyHeartCount() const
{
    return bRawHealthPenalty && !IsLeashed() ? FMath::Clamp(RawRustyHearts, 0, 7) : 0;
}
float UVTGPlayerPresentationComponent::GetBaseMaxHealth() const
{
    return BaseMaxHealth > 0.f ? BaseMaxHealth : 100.f;
}
float UVTGPlayerPresentationComponent::GetEffectiveMaxHealth() const
{
    // Eight hearts, so a rusted one is an eighth of the authored maximum. Nothing here assumes that
    // eighth is 5 points: the Blueprint's own number decides, and changing it changes this with it.
    return GetBaseMaxHealth() * float(8 - GetRustyHeartCount()) / 8.f;
}
void UVTGPlayerPresentationComponent::ApplyDrugState()
{
    AActor *Pawn = GetOwner();
    if (!Pawn)
        return;
    if (BaseMaxHealth <= 0.f)
        BaseMaxHealth = VTGPresentation::Number(Pawn, TEXT("MaxHealth_Normal"), 100.f);
    VTGPresentation::SetNumber(Pawn, TEXT("MaxHealth_Normal"), GetEffectiveMaxHealth());
    ClampHealthToMax();
    // A change of pill changes what the charge is for, so a pump filled under the other one is not
    // hers to spend. Only on an actual change: this runs once per change, not every frame.
    if (LastLeashed != INDEX_NONE)
        ResetAuxPump();
    LastLeashed = IsLeashed() ? 1 : 0;
}
/**
 * Health is clamped every frame rather than at each moment that could raise it.
 *
 * Those moments are not ours to order. The save coordinator's last act when a slot loads is a raw
 * write of Health with no clamp of its own; the out-of-combat recovery runs on its own timer; and
 * Leashed? is set by whichever level manager owns the map, which may well be after the first fight.
 * Any of them can land after the ceiling has come down, and each would need its own fix.
 *
 * Doing it here costs one comparison against two numbers this tick already reads for the hearts,
 * and it retires the ordering question instead of answering it once per caller. The project rule it
 * enforces is not new - see the one written out over HealForPerfectDodge.
 */
void UVTGPlayerPresentationComponent::ClampHealthToMax()
{
    AActor *Pawn = GetOwner();
    if (!Pawn || BaseMaxHealth <= 0.f)
        return;
    const float Max = GetEffectiveMaxHealth();
    if (VTGPresentation::Number(Pawn, TEXT("Health"), 0.f) > Max)
        VTGPresentation::SetNumber(Pawn, TEXT("Health"), Max);
}
// =================================================================================================
//  AuxPump
//
//  Charge comes from fighting well and from nothing else: a landed hit, and a dodge made at the last
//  moment. Both already have exactly one place they are decided - PlayMeleeHitFeedback knows a swing
//  connected and with what, TryPerfectDodge knows a dodge earned its payout - so neither needs a new
//  pipeline, and the de-duplication both of them already do is inherited rather than rebuilt.
//
//  Full, the pump leaks, and the drug state decides what spends it: RAW her next landed hit, LEASHED
//  her next perfect dodge. Either way the same burst goes off around her (TriggerElectricalDischarge).
//  While it leaks, a blow she dodges also stings whoever threw it (TryLeakageArc).
//
//  The action that fills the pump never spends it. Both triggers ask "already leaking?" before they
//  charge, so the hit or dodge that tops it up only starts the leakage and the next one spends it.
// =================================================================================================
float UVTGPlayerPresentationComponent::GetLeakageDecayPerSecond() const
{
    return IsLeashed() ? LeashedLeakageDecayPerSecond : LeakageDecayPerSecond;
}
float UVTGPlayerPresentationComponent::GetAuxPumpFraction() const
{
    return MaxCharge > 0.f ? FMath::Clamp(AuxPumpCharge / MaxCharge, 0.f, 1.f) : 0.f;
}
void UVTGPlayerPresentationComponent::AddAuxPumpCharge(float Amount)
{
    // Already leaking: nothing more fits, and topping it up would push the drain back for free.
    // Discharging: nothing the burst sets off may refill what it is in the middle of spending.
    if (!bAuxPumpEnabled || Amount <= 0.f || bLeaking || bDischarging)
        return;
    AuxPumpCharge = FMath::Clamp(AuxPumpCharge + Amount, 0.f, MaxCharge);
    if (AuxPumpCharge >= MaxCharge)
        BeginLeakage();
}
void UVTGPlayerPresentationComponent::NoteAttackLanded()
{
    const auto *Combat = GetOwner() ? GetOwner()->FindComponentByClass<UVTGCombatComponent>() : nullptr;
    // A charge attack pays the heavy rate: it is a committed, wound-up hit whether or not the combo
    // tree happens to call it a finisher. IsHeavyHit itself is deliberately left alone - it also
    // decides which enemies may be interrupted and which impact sound plays (CombatLevelNote 18).
    ChargeForAttack(Combat ? Combat->GetAttackInstanceId() : INDEX_NONE,
                    Combat && (Combat->IsHeavyHit() || Combat->IsChargeAttack()));
}
void UVTGPlayerPresentationComponent::ChargeForAttack(int32 AttackInstance, bool bHeavy)
{
    // One payout per attack, not per damage window. A montage may carry more than one Notify_Damage
    // and every one of them reaches DealPunchDmg and so this, which would charge twice for one swing.
    if (AttackInstance != INDEX_NONE && AttackInstance == LastChargedAttackInstance)
        return;
    LastChargedAttackInstance = AttackInstance;
    // RAW spends the leakage on the next hit that lands. The original hit has already resolved -
    // DealPunchDmg dealt it before this was reached - so the burst is added on top, never instead.
    // The second damage window of the very swing that filled the pump was stopped above, so it
    // cannot spend what that swing has only just filled.
    if (bLeaking && !IsLeashed())
    {
        TriggerElectricalDischarge();
        return;
    }
    AddAuxPumpCharge(bHeavy ? HeavyHitCharge : NormalHitCharge);
}
void UVTGPlayerPresentationComponent::BeginLeakage()
{
    if (bLeaking)
        return;
    bLeaking = true;
    LeakageAge = 0.f;
    const bool bFirst = !bLeakedThisSession;
    bLeakedThisSession = true;
    // Kept, not fired and forgotten: the state lasts until something spends or drains it, and
    // whatever is playing has to come down on the same call that ends it, however it ends.
    if (AActor *Pawn = GetOwner())
        UVTGStateCues::PlayStateCueKept(Pawn, LeakageCue, LeakageKept);
    OnElectricalLeakageReady.Broadcast(IsLeashed(), bFirst);
    UE_LOG(LogTemp, Display, TEXT("[VTGCombat] AuxPump leaking (%s, first=%d)"),
           IsLeashed() ? TEXT("LEASHED") : TEXT("RAW"), bFirst ? 1 : 0);
}
void UVTGPlayerPresentationComponent::EndLeakage(bool bSpent)
{
    if (!bLeaking)
        return;
    bLeaking = false;
    LeakageAge = 0.f;
    UVTGStateCues::StopKept(LeakageKept, LeakageFadeOutSeconds);
    // A spent leakage is announced by the discharge; "lost" is only for one that went to waste, so a
    // tutorial listening for it never hears it after the player did exactly the right thing.
    if (!bSpent)
        OnElectricalLeakageLost.Broadcast();
}
void UVTGPlayerPresentationComponent::ResetAuxPump()
{
    EndLeakage(false);
    AuxPumpCharge = 0.f;
    LastChargedAttackInstance = INDEX_NONE;
}
int32 UVTGPlayerPresentationComponent::TriggerElectricalDischarge()
{
    AActor *Pawn = GetOwner();
    if (!Pawn || !bLeaking || bDischarging)
        return 0;
    TGuardValue<bool> Guard(bDischarging, true);
    const bool bLeashed = IsLeashed();
    // Spent before anything is resolved. Whatever the burst sets off - the last enemy dying and the
    // fight ending, a break, a death event somewhere - finds the pump already empty, so nothing it
    // triggers can spend it a second time or announce it as lost.
    AuxPumpCharge = 0.f;
    EndLeakage(true);
    const FVector Centre = Pawn->GetActorLocation();
    // The search draws its own sphere on the hitbox overlay, the same as every swing of hers: that is
    // where the burst's reach gets compared against the effect that is supposed to show it.
    const TArray<AActor *> Targets = UVTGCombatStatics::FindMeleeTargets(Pawn, Centre, DischargeRadius, {Pawn});
    const int32 Hit = ResolveDischarge(Targets);
    UVTGStateCues::PlayStateCue(Pawn, DischargeCue);
    if (DischargeCameraPunch > 0.f)
        PlayCameraPunch(DischargeCameraPunch);
    // Her own camera only, like a landed hit's shake - and whether or not the burst reached anyone:
    // it went off around her either way.
    if (DischargeShakeScale > 0.f)
        if (const auto *Controller = Cast<APlayerController>(Pawn->GetInstigatorController()))
            if (APlayerCameraManager *Camera = Controller->PlayerCameraManager.Get())
                if (UClass *Shake = DischargeShake.LoadSynchronous())
                    Camera->StartCameraShake(Shake, DischargeShakeScale);
    if (DischargeHitStop > 0.f && Hit > 0)
    {
        UVTGCombatStatics::ApplyHitStop(Pawn, DischargeHitStop);
        for (AActor *Target : Targets)
            if (IsValid(Target) && Target != Pawn)
                UVTGCombatStatics::ApplyHitStop(Target, DischargeHitStop);
    }
    OnElectricalDischarge.Broadcast(bLeashed, Hit);
    UE_LOG(LogTemp, Display, TEXT("[VTGCombat] AuxPump discharge (%s): %d target(s) within %.0fcm, -%.0f posture -%.0f health each"),
           bLeashed ? TEXT("LEASHED, perfect dodge") : TEXT("RAW, landed hit"), Hit, DischargeRadius, DischargePosture,
           DischargeDamage);
    return Hit;
}
int32 UVTGPlayerPresentationComponent::ResolveDischarge(const TArray<AActor *> &Targets)
{
    // Once each, however the search reported them. The target the triggering hit struck is in here
    // too and gets the burst like everyone else - only the hit itself is never dealt twice.
    TSet<AActor *> Shocked;
    for (AActor *Target : Targets)
    {
        if (!IsValid(Target) || Target == GetOwner() || Shocked.Contains(Target) || !UVTGCombatStatics::IsAlive(Target))
            continue;
        Shocked.Add(Target);
        ShockTarget(Target, DischargePosture, DischargeDamage);
        UVTGStateCues::PlayStateCue(Target, ShockedCue);
    }
    return Shocked.Num();
}
void UVTGPlayerPresentationComponent::ShockTarget(AActor *Target, float Posture, float Damage)
{
    AActor *Pawn = GetOwner();
    if (!IsValid(Target) || !Pawn)
        return;
    // The posture component is the whole of the enemy's resistance rules: it takes nothing from an
    // enemy that ignores posture or is already broken, drains a crust before the bar, and decides the
    // break. Nothing here second-guesses it - the burst follows exactly the rules her fists do.
    if (Posture > 0.f)
        if (auto *Bar = Target->FindComponentByClass<UVTGPostureComponent>())
            Bar->ApplyPosture(Posture);
    if (Damage > 0.f)
    {
        const FVector Direction = (Target->GetActorLocation() - Pawn->GetActorLocation()).GetSafeNormal();
        UGameplayStatics::ApplyPointDamage(Target, Damage, Direction, FHitResult(), Pawn->GetInstigatorController(), Pawn,
                                           DischargeDamageType ? DischargeDamageType.Get() : UDamageType::StaticClass());
    }
}
FVector UVTGPlayerPresentationComponent::ArcSparkPoint(const AActor *Target) const
{
    // The arc has no point of impact of its own - nothing struck anything, she dodged. So it lands
    // where a spark jumping from her to them would: their near side, level with her middle. The
    // capsule rather than the mesh, so a boss and a human both get it on their skin, not inside them.
    const FVector Centre = Target->GetActorLocation();
    const FVector Her = GetOwner() ? GetOwner()->GetActorLocation() : Centre;
    float Radius = 0.f, HalfHeight = 0.f;
    if (const auto *Capsule = Cast<UCapsuleComponent>(Target->GetRootComponent()))
        Capsule->GetScaledCapsuleSize(Radius, HalfHeight);
    const FVector Toward = FVector(Her.X - Centre.X, Her.Y - Centre.Y, 0.f).GetSafeNormal();
    FVector At = Centre + Toward * Radius;
    At.Z = FMath::Clamp(Her.Z, Centre.Z - HalfHeight, Centre.Z + HalfHeight);
    return At;
}
void UVTGPlayerPresentationComponent::TryLeakageArc(AActor *Causer, EVTGHitWeight Weight)
{
    if (!bLeakageArc || !bLeaking || bArcPaid || bDischarging)
        return;
    // Standing in gas or acid is not a blow anyone threw. Without this, a hazard ticking on its own
    // timer would pay out every tick of every dodge - and its causer is usually the boss itself.
    if (Weight == EVTGHitWeight::Light)
        return;
    // A thrown thing is not who threw it: sting the thrower, not the projectile.
    AActor *Target = Causer;
    if (Target && !Target->FindComponentByClass<UVTGPostureComponent>() && !UVTGCombatStatics::CanReceiveDamage(Target))
        Target = Target->GetInstigator() ? static_cast<AActor *>(Target->GetInstigator()) : Target->GetOwner();
    if (!IsValid(Target) || Target == GetOwner() || !UVTGCombatStatics::IsAlive(Target))
        return;
    bArcPaid = true;
    ShockTarget(Target, ArcPosture, ArcDamage);
    UVTGCombatStatics::ApplyHitStop(Target, ArcHitStop);
    const FVector At = ArcSparkPoint(Target);
    const FVector Toward = GetOwner()->GetActorLocation() - At;
    UVTGStateCues::PlayStateCueAt(Target, ArcCue, At, Toward.IsNearlyZero() ? Target->GetActorRotation() : Toward.Rotation());
    UE_LOG(LogTemp, Display, TEXT("[VTGCombat] leakage arc: %s -%.0f posture"), *GetNameSafe(Target), ArcPosture);
}
void UVTGPlayerPresentationComponent::UpdateAuxPump(float Dt)
{
    AActor *Pawn = GetOwner();
    if (!Pawn)
        return;
    if (!bAuxPumpEnabled)
    {
        // Turning it off mid-fight has to take the leakage down with it, or its effects would hang
        // on her with nothing left running to ever stop them.
        if (bLeaking || AuxPumpCharge > 0.f)
            ResetAuxPump();
        return;
    }
    // Death and the end of a fight both empty it: it is a resource for the fight she is in, and one
    // carried into the next one would arrive already full for reasons the player never saw.
    const bool bInCombat = VTGPresentation::Flag(Pawn, TEXT("InCombat"));
    const bool bDead = VTGPresentation::Flag(Pawn, TEXT("IsDead?")) ||
                       VTGPresentation::Number(Pawn, TEXT("Health"), 1.f) <= 0.f;
    if (bDead || (bAuxPumpWasInCombat && !bInCombat))
    {
        if (bLeaking || AuxPumpCharge > 0.f)
            ResetAuxPump();
    }
    bAuxPumpWasInCombat = bInCombat;
    if (!bLeaking)
        return;
    // Charging never drains - only a full pump does, and only once the grace has run out. A meter
    // that fell while she was still filling it would punish exactly the players it is meant to help.
    // Only the part of this frame past the grace drains, so a long frame that crosses it is not
    // charged for time that was still grace.
    const float Before = LeakageAge;
    LeakageAge += FMath::Max(0.f, Dt);
    const float Decay = GetLeakageDecayPerSecond();
    if (Decay <= 0.f || LeakageAge <= LeakageGraceSeconds)
        return;
    const float Draining = LeakageAge - FMath::Max(Before, LeakageGraceSeconds);
    AuxPumpCharge = FMath::Max(0.f, AuxPumpCharge - Decay * Draining);
    if (AuxPumpCharge <= 0.f)
    {
        EndLeakage(false);
        UE_LOG(LogTemp, Display, TEXT("[VTGCombat] AuxPump leaked away unspent"));
    }
}
void UVTGPlayerPresentationComponent::UpdateDrugState()
{
    // Edge-triggered on the flag, so the waking-up scene, a loaded save, a fresh level and a hand
    // edit in PIE all arrive the same way and none of them has to call anything.
    const int32 Now = IsLeashed() ? 1 : 0;
    if (Now != LastLeashed)
        ApplyDrugState();
    else
        ClampHealthToMax();
}
bool UVTGPlayerPresentationComponent::ResolveCombatState(bool EnemyNearby,bool SewerLevel) const
{
 auto* Pawn=GetOwner();if(!Pawn || bStoryCombatLocked)return false;
 auto* GI=GetWorld()?GetWorld()->GetGameInstance():nullptr;
 auto* Save=GI?GI->GetSubsystem<UVTGSaveCoordinator>():nullptr;
 if(VTGPresentation::Number(Pawn,TEXT("Health"),100)<=0 || VTGPresentation::Flag(Pawn,TEXT("IsDead?")) || VTGPresentation::Flag(Pawn,TEXT("IsInCineCutscene_LockInput(NotWorkForMont)")) || (SewerLevel && Save && Save->GetPersistentInt(TEXT("L3SewerBossDefeated"),0)))return false;
 return EnemyNearby || SewerLevel;
}
void UVTGPlayerPresentationComponent::FinishSewerCombat()
{
 if(auto* GI=GetWorld()?GetWorld()->GetGameInstance():nullptr)
  if(auto* Save=GI->GetSubsystem<UVTGSaveCoordinator>())Save->SetPersistentInt(TEXT("L3SewerBossDefeated"),1);
 for(const auto& Pair:{TPair<FName,bool>(TEXT("InCombat"),false),TPair<FName,bool>(TEXT("StoryMode?"),true),TPair<FName,bool>(TEXT("GunOrFistEquipped"),false)})
  if(auto* P=FindFProperty<FBoolProperty>(GetOwner()->GetClass(),Pair.Key))P->SetPropertyValue_InContainer(GetOwner(),Pair.Value);
 RefreshBrassKnuckles();
 if(auto* Action=Cast<UVTGActionHUD>(Hearts)){Action->RefreshBloodOverlay(false);Action->SetVisibility(ESlateVisibility::Collapsed);}
}
void UVTGPlayerPresentationComponent::RefreshBrassKnuckles()
{
 auto* Pawn=GetOwner();if(!Pawn)return;
 bool Armed=VTGPresentation::Flag(Pawn,TEXT("HasWeaponInHand")) || VTGPresentation::Number(Pawn,TEXT("CurrentMeleeWeapon"),0)!=0;
 // WeaponBase_ISX owns the actual ranged equipment; the legacy hand flag is not updated by every inventory path.
 if(auto* Weapon=Pawn->FindComponentByClass<UWeaponBase_ISX>())Armed|=IsValid(Weapon->GetEquippedItem());
 const bool Show=VTGPresentation::Flag(Pawn,TEXT("InCombat")) && !Armed && VTGPresentation::Number(Pawn,TEXT("Health"),100)>0 && !VTGPresentation::Flag(Pawn,TEXT("HidePlayerNCam"));
 for(UActorComponent* C:Pawn->GetComponents())
  if(auto* Mesh=Cast<UStaticMeshComponent>(C);Mesh && (Mesh->GetName().Contains(TEXT("BrassKnuckle")) || (Mesh->GetStaticMesh() && Mesh->GetStaticMesh()->GetName().Contains(TEXT("BrassKnuckle")))))
  {Mesh->SetHiddenInGame(!Show);Mesh->SetVisibility(Show);}
}
void UVTGPlayerPresentationComponent::StartAttackLunge(AActor *Target)
{
    AActor *Pawn = GetOwner();
    if (!Pawn || LungeDistance <= 0.f || LungeDuration <= 0.f)
        return;
    FVector Direction = Pawn->GetActorForwardVector();
    float Distance = LungeDistance;
    if (IsValid(Target))
    {
        FVector ToTarget = Target->GetActorLocation() - Pawn->GetActorLocation();
        ToTarget.Z = 0.f;
        const float Gap = ToTarget.Size();
        if (Gap > LungeMaxTargetDistance)
        {
            // Too far to be an attack on this target: swinging on the spot is the honest read.
            CancelAttackLunge();
            return;
        }
        if (Gap > KINDA_SMALL_NUMBER)
            Direction = ToTarget / Gap;
        // Close the gap, but stop at arm's length instead of walking into the target.
        Distance = FMath::Clamp(Gap - LungeStopDistance, 0.f, LungeDistance);
    }
    if (Distance <= 1.f)
    {
        CancelAttackLunge();
        return;
    }
    LungeDirection = Direction;
    LungeRemaining = Distance;
    LungeElapsed = 0.f;
    BeginMotionStreak();
    // The lunge's streak behind her: a Niagara trail row, not pose copies (those drew her whole mesh again per ghost).
    UVTGStateCues::PlayStateCue(GetOwner(), LungeTrail);
}
void UVTGPlayerPresentationComponent::CancelAttackLunge()
{
    LungeElapsed = -1.f;
    LungeRemaining = 0.f;
}
void UVTGPlayerPresentationComponent::UpdateAttackLunge(float DeltaTime)
{
    AActor *Pawn = GetOwner();
    if (LungeElapsed < 0.f || !Pawn || LungeDuration <= 0.f)
        return;
    const float Before = FMath::Clamp(LungeElapsed / LungeDuration, 0.f, 1.f);
    LungeElapsed += DeltaTime;
    const float After = FMath::Clamp(LungeElapsed / LungeDuration, 0.f, 1.f);
    // Ease out: most of the ground is covered in the first frames, which is what reads as a lunge
    // rather than a glide. 1-(1-t)^2 integrates the same total distance whatever the frame rate.
    auto Eased = [](float T) { return 1.f - FMath::Square(1.f - T); };
    const float Step = (Eased(After) - Eased(Before)) * LungeRemaining;
    if (Step > KINDA_SMALL_NUMBER)
    {
        // Swept: a wall, a crate or another fighter stops the lunge exactly where it should.
        Pawn->SetActorLocation(Pawn->GetActorLocation() + LungeDirection * Step, true);
    }
    if (After >= 1.f)
        CancelAttackLunge();
}
AActor *UVTGPlayerPresentationComponent::LockOnTarget() const
{
    AActor *Pawn = GetOwner();
    if (!bShowLockOn || !Pawn || !VTGPresentation::Flag(Pawn, TEXT("InCombat")) ||
        VTGPresentation::Flag(Pawn, TEXT("HidePlayerNCam")))
        return nullptr;
    AActor *Target = nullptr;
    // Whoever the next swing goes to: the attack graph and the combat timer both keep this current.
    if (const auto *Property = FindFProperty<FObjectPropertyBase>(Pawn->GetClass(), TEXT("CurrentTarget")))
        Target = Cast<AActor>(Property->GetObjectPropertyValue_InContainer(Pawn));
    return UVTGCombatStatics::IsAlive(Target) ? Target : nullptr;
}
void UVTGPlayerPresentationComponent::SetLockOnBox(FVector2D CentrePixels, float PixelsPerMetre, float HeightCm,
                                                   float ViewportScale)
{
    const float Scale = FMath::Max(.01f, ViewportScale);
    LockOnCentre = CentrePixels / Scale;
    LockOnSize = FMath::Clamp(HeightCm / 100.f * PixelsPerMetre * LockOnScale / Scale, 16.f, 400.f);
}
bool UVTGPlayerPresentationComponent::PinToEdge(FVector2D Projected, bool bProjected, FVector2D Screen, float Margin,
                                                float Scale, float Pulse, FVTGEdgeWarning &Out)
{
    if (Screen.X <= 0.f || Screen.Y <= 0.f)
        return false;
    const FVector2D Centre = Screen * .5f;
    // Behind the camera projects to a mirrored point on the wrong side; flip it back, or the arrow
    // sends the player turning away from the thing about to hit them.
    if (!bProjected)
        Projected = Centre - (Projected - Centre);
    const bool bOnScreen = bProjected && Projected.X >= Margin && Projected.X <= Screen.X - Margin &&
                           Projected.Y >= Margin && Projected.Y <= Screen.Y - Margin;
    if (bOnScreen)
        return false;
    FVector2D Direction = (Projected - Centre).GetSafeNormal();
    if (Direction.IsNearlyZero())
        Direction = FVector2D(0.f, 1.f);
    // Pinned to whichever edge that direction leaves through, inset by the margin.
    const FVector2D Half(Centre.X - Margin, Centre.Y - Margin);
    const float Reach = FMath::Min(Half.X / FMath::Max(KINDA_SMALL_NUMBER, FMath::Abs(Direction.X)),
                                   Half.Y / FMath::Max(KINDA_SMALL_NUMBER, FMath::Abs(Direction.Y)));
    Out.Centre = (Centre + Direction * Reach) / FMath::Max(.01f, Scale);
    Out.Angle = FMath::Atan2(Direction.Y, Direction.X);
    Out.Pulse = Pulse;
    return true;
}
void UVTGPlayerPresentationComponent::UpdateOffScreenWarnings(APlayerController *Controller)
{
    if (!Hearts)
        return;
    Hearts->EdgeWarnings.Reset();
    UWorld *World = GetWorld();
    AActor *Pawn = GetOwner();
    if (!bShowOffScreenWarning || !Controller || !World || !Pawn)
        return;
    UVTGAttackDirector *Director = World->GetSubsystem<UVTGAttackDirector>();
    if (!Director)
        return;
    // Two sources, because they answer different questions. A permission says "it is this one's
    // turn", which an enemy can hold while it is still walking towards her; a warning says "this
    // one is swinging at you now", which is what the marker is for and what the toolkit's
    // abilities report. Everything found either way is then held for the linger, so the marker is
    // still there on the frame the blow lands.
    const float Now = World->GetTimeSeconds();
    TArray<AActor *> Found;
    Director->GetAttackers(Found);
    TArray<AActor *> Warned;
    Director->GetWarnings(Warned);
    Found.Append(Warned);
    for (AActor *Each : Found)
        if (IsValid(Each))
            EdgeWarningUntil.Add(Each, Now + FMath::Max(0.f, OffScreenWarningLinger));
    TArray<AActor *> Attackers;
    for (auto It = EdgeWarningUntil.CreateIterator(); It; ++It)
    {
        AActor *Attacker = It.Key().Get();
        if (!IsValid(Attacker) || Now >= It.Value())
        {
            It.RemoveCurrent();
            continue;
        }
        Attackers.Add(Attacker);
    }
    if (Attackers.IsEmpty())
        return;

    int32 Width = 0;
    int32 Height = 0;
    Controller->GetViewportSize(Width, Height);
    if (Width <= 0 || Height <= 0)
        return;
    const float Scale = FMath::Max(.01f, UWidgetLayoutLibrary::GetViewportScale(this));
    const FVector2D Screen(Width, Height);
    const float Margin = FMath::Clamp(OffScreenWarningMargin * Scale, 0.f, FMath::Min(Width, Height) * .4f);
    // One blink for all of them, so several markers read as one alarm rather than as a flicker.
    const float Pulse = OffScreenWarningHz > 0.f
                            ? .5f - .5f * FMath::Cos(2.f * PI * World->GetTimeSeconds() * OffScreenWarningHz)
                            : 1.f;

    for (AActor *Attacker : Attackers)
    {
        if (!IsValid(Attacker) || Attacker == Pawn)
            continue;
        FVector2D Where;
        const bool bProjected = UGameplayStatics::ProjectWorldToScreen(Controller, Attacker->GetActorLocation(), Where);
        FVTGEdgeWarning Warning;
        if (PinToEdge(Where, bProjected, Screen, Margin, Scale, Pulse, Warning))
            Hearts->EdgeWarnings.Add(Warning);
    }
}
void UVTGPlayerPresentationComponent::UpdateLockOn(APlayerController *Controller)
{
    LockOnSize = 0.f;
    AActor *Target = Controller ? LockOnTarget() : nullptr;
    if (!Target)
        return;
    // Two points a metre apart give both the centre and how big a metre is at this distance, so the
    // box tracks perspective without anybody having to author a size.
    FVector Origin, Extent;
    Target->GetActorBounds(true, Origin, Extent);
    FVector2D Centre, Above;
    if (!UGameplayStatics::ProjectWorldToScreen(Controller, Origin, Centre) ||
        !UGameplayStatics::ProjectWorldToScreen(Controller, Origin + FVector(0.f, 0.f, 100.f), Above))
        return;
    SetLockOnBox(Centre, FMath::Abs(Above.Y - Centre.Y), FMath::Max(2.f * Extent.Z, 100.f),
                 UWidgetLayoutLibrary::GetViewportScale(this));
}
void UVTGPlayerPresentationComponent::FlashHitLight(FVector Location, float Strength)
{
    if (HitLightIntensity <= 0.f || HitLightSeconds <= 0.f)
        return;
    int32 Slot = HitLightAge.IndexOfByPredicate([](float Age) { return Age < 0.f; });
    if (Slot == INDEX_NONE)
    {
        if (HitLights.Num() >= 4)
        {
            Slot = 0;
            for (int32 Index = 1; Index < HitLightAge.Num(); ++Index)
                if (HitLightAge[Index] > HitLightAge[Slot])
                    Slot = Index;
        }
        else
        {
            auto *Light = NewObject<UPointLightComponent>(GetOwner());
            Light->SetupAttachment(GetOwner()->GetRootComponent());
            Light->RegisterComponent();
            Light->SetAbsolute(true, true, true);
            Light->SetCastShadows(false);
            Light->SetMobility(EComponentMobility::Movable);
            HitLights.Add(Light);
            HitLightAge.Add(-1.f);
            HitLightStrength.Add(1.f);
            Slot = HitLights.Num() - 1;
        }
    }
    UPointLightComponent *Light = HitLights[Slot];
    Light->SetWorldLocation(Location);
    Light->SetAttenuationRadius(HitLightRadius);
    Light->SetLightColor(HitLightColour);
    Light->SetIntensity(HitLightIntensity * FMath::Clamp(Strength, 0.f, 1.f));
    Light->SetVisibility(true);
    HitLightAge[Slot] = 0.f;
    HitLightStrength[Slot] = FMath::Clamp(Strength, 0.f, 1.f);
}
void UVTGPlayerPresentationComponent::UpdateHitLights(float DeltaTime)
{
    for (int32 Slot = 0; Slot < HitLightAge.Num(); ++Slot)
    {
        if (HitLightAge[Slot] < 0.f)
            continue;
        HitLightAge[Slot] += DeltaTime;
        const float Left = 1.f - FMath::Clamp(HitLightAge[Slot] / FMath::Max(.01f, HitLightSeconds), 0.f, 1.f);
        if (Left <= 0.f)
        {
            HitLights[Slot]->SetVisibility(false);
            HitLightAge[Slot] = -1.f;
            continue;
        }
        // Falls off fast and then lingers, which is what the reference's ground pool does.
        HitLights[Slot]->SetIntensity(HitLightIntensity * HitLightStrength[Slot] * Left * Left);
    }
}
UCameraComponent *UVTGPlayerPresentationComponent::ActiveCamera() const
{
    AActor *Pawn = GetOwner();
    if (!Pawn)
        return nullptr;
    UCameraComponent *Fallback = nullptr;
    for (UActorComponent *Component : Pawn->GetComponents())
        if (auto *Camera = Cast<UCameraComponent>(Component))
        {
            if (Camera->IsActive())
                return Camera;
            Fallback = Fallback ? Fallback : Camera;
        }
    return Fallback;
}
void UVTGPlayerPresentationComponent::PlayCameraPunch(float Strength)
{
    UCameraComponent *Camera = ActiveCamera();
    if (!Camera || HitPunchFOV <= 0.f || HitPunchSeconds <= 0.f)
        return;
    // Restarting mid-push keeps the base the first one captured, so repeated hits cannot walk the FOV.
    if (PunchElapsed < 0.f || !PunchCamera.IsValid() || PunchCamera.Get() != Camera)
    {
        PunchCamera = Camera;
        PunchBaseFOV = Camera->FieldOfView;
    }
    PunchStrength = FMath::Clamp(Strength, 0.f, 1.f);
    PunchElapsed = 0.f;
}
void UVTGPlayerPresentationComponent::BeginMotionStreak()
{
    UCameraComponent *Camera = ActiveCamera();
    if (!Camera || DashMotionBlurSeconds <= 0.f)
        return;
    if (StreakElapsed < 0.f)
    {
        // Remember the override flag too: putting the camera back means putting the flag back.
        bStreakOverrodeBlur = Camera->PostProcessSettings.bOverride_MotionBlurAmount != 0;
        StreakPreviousBlur = Camera->PostProcessSettings.MotionBlurAmount;
        StreakArm = Cast<USpringArmComponent>(Camera->GetAttachParent());
        StreakBaseArm = StreakArm.IsValid() ? StreakArm->TargetArmLength : 0.f;
    }
    // Set here, then overridden by the caller when a hit rather than a dash started the streak.
    ActiveArmPull = DashArmPull;
    PunchCamera = PunchCamera.IsValid() ? PunchCamera : Camera;
    Camera->PostProcessSettings.bOverride_MotionBlurAmount = true;
    Camera->PostProcessSettings.MotionBlurAmount = DashMotionBlur;
    StreakElapsed = 0.f;
}
namespace VTGCombatCamera
{
/**
 * Which combat camera to use, switched from the editor's Vertigo menu or from the console.
 *
 * 1 (the default, and what ships) pulls the arm back to VTG.CombatCamera.Arm while she is in combat,
 * for a wider read of the fight. 0 is the over-the-shoulder one her Blueprint was authored with:
 * `Action Cam_Target Arm Length` (200). Either way she wears `Action Cam_Socket Offset` in a fight, and
 * out of one she goes back to the StoryMode camera - `Story Cam_Target Arm Length` (300) and
 * `Story Cam_Socket Offset` (centred). Before 2026-12-07 nothing ever set the offset, so the shoulder
 * offset stayed on out of combat too and peace looked like a closer over-the-shoulder camera.
 */
static TAutoConsoleVariable<int32> CVarCombatCamera(TEXT("VTG.CombatCamera"), 1,
                                                     TEXT("Combat camera: 1 pulled back (default), 0 over the shoulder (200)."),
                                                     ECVF_Default);
static TAutoConsoleVariable<float> CVarCombatCameraArm(TEXT("VTG.CombatCamera.Arm"), 550.f,
                                                        TEXT("Spring arm length for the pulled-back combat camera."),
                                                        ECVF_Default);
/** Fast enough to feel like a decision, slow enough not to snap. */
constexpr float Blend = 4.f;
const FVector ShoulderOffset(0.f, 50.f, 50.f);
} // namespace VTGCombatCamera

void UVTGPlayerPresentationComponent::ApplyCombatCameraDistance(float DeltaTime)
{
    AActor *Pawn = GetOwner();
    UCameraComponent *Camera = ActiveCamera();
    USpringArmComponent *Arm = Camera ? Cast<USpringArmComponent>(Camera->GetAttachParent()) : nullptr;
    if (!Pawn || !Arm)
        return;
    ON_SCOPE_EXIT { LastArmLength = Arm->TargetArmLength; };
    // Fixed-camera rooms frame her with a camera of their own; the follow arm is not what is on screen.
    if (VTGPresentation::Flag(Pawn, TEXT("FixedCameraLevel?")))
    {
        bHoldingCombatCamera = false;
        return;
    }
    const bool bFight = VTGPresentation::Flag(Pawn, TEXT("InCombat"));
    // ToggleCombatMode sets the new distance in one frame (200 going in, 300 coming out), which is a
    // cut. On the frame combat flips, put back the distance there was and blend from it instead.
    if (bCombatCameraStarted && bFight != bCameraWasInFight && LastArmLength > 0.f)
        Arm->TargetArmLength = LastArmLength;
    bCameraWasInFight = bFight;
    const FVector StoryOffset = VTGPresentation::Vector(Pawn, TEXT("Story Cam_Socket Offset"), FVector::ZeroVector);
    if (!bCombatCameraStarted)
    {
        // Her arm's own offset is the shoulder one and nothing in her Blueprint ever changes it, so
        // the level would open on a shoulder camera. Out of combat is StoryMode: start centred. Only
        // the offset - the distance may already have been set by the level and is left to it.
        bCombatCameraStarted = true;
        if (!bFight)
            Arm->SocketOffset = StoryOffset;
    }
    if (!bFight && !bHoldingCombatCamera)
        return; // At peace and nothing to give back: her Blueprint owns the camera.
    const bool bPulledBack = VTGCombatCamera::CVarCombatCamera.GetValueOnGameThread() != 0;
    float WantArm;
    FVector WantOffset;
    if (bFight)
    {
        WantArm = bPulledBack ? FMath::Max(50.f, VTGCombatCamera::CVarCombatCameraArm.GetValueOnGameThread())
                              : VTGPresentation::Number(Pawn, TEXT("Action Cam_Target Arm Length"), 200.f);
        WantOffset = VTGPresentation::Vector(Pawn, TEXT("Action Cam_Socket Offset"), VTGCombatCamera::ShoulderOffset);
    }
    else
    {
        // The fight just ended: ease back to StoryMode, then let go.
        WantArm = VTGPresentation::Number(Pawn, TEXT("Story Cam_Target Arm Length"), 300.f);
        WantOffset = StoryOffset;
    }
    Arm->TargetArmLength = FMath::FInterpTo(Arm->TargetArmLength, WantArm, DeltaTime, VTGCombatCamera::Blend);
    Arm->SocketOffset = FMath::VInterpTo(Arm->SocketOffset, WantOffset, DeltaTime, VTGCombatCamera::Blend);
    bHoldingCombatCamera = bFight || !FMath::IsNearlyEqual(Arm->TargetArmLength, WantArm, 1.f) ||
                           !Arm->SocketOffset.Equals(WantOffset, 1.f);
    if (!bHoldingCombatCamera)
    {
        Arm->TargetArmLength = WantArm;
        Arm->SocketOffset = WantOffset;
    }
}
void UVTGPlayerPresentationComponent::UpdateCombatCamera(float DeltaTime)
{
    // First, so the dash and hit pulls below ride on top of whatever distance is in force rather
    // than fighting it for the same value.
    ApplyCombatCameraDistance(DeltaTime);
    if (PunchElapsed >= 0.f)
    {
        PunchElapsed += DeltaTime;
        const float T = FMath::Clamp(PunchElapsed / HitPunchSeconds, 0.f, 1.f);
        UCameraComponent *Camera = PunchCamera.Get();
        if (!Camera)
        {
            PunchElapsed = -1.f;
        }
        else if (T >= 1.f)
        {
            Camera->SetFieldOfView(PunchBaseFOV);
            PunchElapsed = -1.f;
        }
        else
        {
            // In and back out over the window: a dent in the frame, not a zoom that has to be undone.
            Camera->SetFieldOfView(PunchBaseFOV - HitPunchFOV * PunchStrength * FMath::Sin(PI * T));
        }
    }
    if (StreakElapsed >= 0.f)
    {
        StreakElapsed += DeltaTime;
        const float T = FMath::Clamp(StreakElapsed / DashMotionBlurSeconds, 0.f, 1.f);
        UCameraComponent *Camera = ActiveCamera();
        if (USpringArmComponent *Arm = StreakArm.Get(); Arm && ActiveArmPull > 0.f)
            Arm->TargetArmLength = StreakBaseArm - ActiveArmPull * (1.f - T);
        if (T >= 1.f)
        {
            if (Camera)
            {
                Camera->PostProcessSettings.MotionBlurAmount = StreakPreviousBlur;
                Camera->PostProcessSettings.bOverride_MotionBlurAmount = bStreakOverrodeBlur;
            }
            if (USpringArmComponent *Arm = StreakArm.Get())
                Arm->TargetArmLength = StreakBaseArm;
            StreakElapsed = -1.f;
        }
    }
}
void UVTGPlayerPresentationComponent::SetMeshOverlay(UMaterialInterface *Material)
{
    AActor *Pawn = GetOwner();
    if (!Pawn)
        return;
    // Sa wears a body mesh and an outline mesh; the overlay has to read on both or it looks half-lit.
    for (UActorComponent *Component : Pawn->GetComponents())
        if (auto *Mesh = Cast<USkeletalMeshComponent>(Component))
            Mesh->SetOverlayMaterial(Material);
}
void UVTGPlayerPresentationComponent::ClearPerfectDodgeOverlay()
{
    SetMeshOverlay(nullptr);
}
void UVTGPlayerPresentationComponent::SetDodgeInvincible(bool Open)
{
    bDodgeInvincible = Open;
    // A dodge takes the character's motion over from whatever attack it just cancelled. Its look is not
    // part of that: an ordinary dodge happens several times a fight and reads as noise, so the flash and
    // trail are paid out by TryPerfectDodge instead and mark the dodge that earned something.
    if (Open)
    {
        CancelAttackLunge();
        BeginMotionStreak();
    }
    if (!Open)
    {
        DodgeWindowOpenTime = -1.f;
        return;
    }
    // Each window arms exactly one payout, and the clock the reward is judged against starts here.
    DodgeWindowOpenTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
    bPerfectDodgePaid = false;
    bArcPaid = false;
}
bool UVTGPlayerPresentationComponent::ConsumePerfectDodgeFollowUp(float Window)
{
    const UWorld* World = GetWorld();
    if (!World || PerfectDodgeFollowUpFrom < 0.0)
        return false;
    const bool bInTime = World->GetTimeSeconds() - PerfectDodgeFollowUpFrom <= FMath::Max(0.f, Window);
    PerfectDodgeFollowUpFrom = -1.0;
    return bInTime;
}
bool UVTGPlayerPresentationComponent::TryPerfectDodge()
{
    UWorld *World = GetWorld();
    AActor *Pawn = GetOwner();
    if (!World || !Pawn || !bDodgeInvincible || bPerfectDodgePaid || DodgeWindowOpenTime < 0.f)
        return false;
    // Dodging early still denies the hit for the whole authored window - it just earns nothing.
    if (World->GetTimeSeconds() - DodgeWindowOpenTime > FMath::Max(0.f, PerfectDodgeWindow))
        return false;
    bPerfectDodgePaid = true;
    PerfectDodgeFollowUpFrom = World->GetTimeSeconds();
    // On the payout, not on the dodge: bPerfectDodgePaid already makes this once per window, so the
    // charge and the discharge both inherit the guard that keeps a hazard's ticks from farming it.
    // LEASHED spends a leaking pump here; otherwise this dodge charges it. The heal, the slow motion
    // and the rest of the reward below happen either way - the discharge adds, it replaces nothing.
    if (bLeaking && IsLeashed())
        TriggerElectricalDischarge();
    else
        AddAuxPumpCharge(PerfectDodgeCharge);
    const float Restored = HealForPerfectDodge();
    StartPerfectDodgeSlowMotion();
    // The flash and trail only ever play here, so seeing them means the window was hit. (The pose-copy
    // ghosts used to be this mark; a Niagara trail reads the same for a fraction of the draw cost.)
    UVTGStateCues::PlayStateCue(Pawn, PerfectDodgeFlash);
    UVTGStateCues::PlayStateCue(Pawn, PerfectDodgeTrail);
    if (PerfectDodgeOverlay && PerfectDodgeOverlaySeconds > 0.f)
    {
        SetMeshOverlay(PerfectDodgeOverlay);
        World->GetTimerManager().SetTimer(OverlayTimer, this, &ThisClass::ClearPerfectDodgeOverlay,
                                          PerfectDodgeOverlaySeconds, false);
    }
    OnPerfectDodge.Broadcast(Restored);
    // One line per payout: the numbers the Combat Lab is tuning, at the moment they were used.
    UE_LOG(LogTemp, Display, TEXT("[VTGCombat] perfect dodge: +%.0f health at %.3fs of a %.3fs window, %.2fx for %.2fs"),
           Restored, World->GetTimeSeconds() - DodgeWindowOpenTime, PerfectDodgeWindow, PerfectDodgeSlowMoScale,
           PerfectDodgeSlowMoDuration);
    return true;
}
/**
 * Rule for every heal in this project, not just this one: HEALTH MUST NEVER EXCEED MaxHealth_Normal.
 * Overshooting it is not a cosmetic bug - the HUD bar, the low-health flag, the boss-fight
 * checkpoints and the save file all read Health as a fraction of max, so a Health above max shows a
 * bar past the end of its own frame and survives into a save.
 *
 * So a heal is written one of exactly two ways, and anything added later picks one:
 *   1. through the Blueprint's own UpdateHealthByItem(int), which clamps and resets ShowLowHealth? -
 *      preferred, because that clamp then has one implementation rather than one per caller; or
 *   2. with an explicit FMath::Min(Max, ...) at the write, as the fallback below does.
 * Never a bare write of Health + Amount. UVTGFistWindComponent::RecoverHealth takes a third road
 * that is safe for the same reason: it heals exactly the missing amount, so it cannot overshoot.
 */
float UVTGPlayerPresentationComponent::HealForPerfectDodge()
{

    AActor *Pawn = GetOwner();
    if (!Pawn || PerfectDodgeHealPercent <= 0.f)
        return 0.f;
    const float Before = VTGPresentation::Number(Pawn, TEXT("Health"), 0.f);
    const float Max = VTGPresentation::Number(Pawn, TEXT("MaxHealth_Normal"), 100.f);
    const int32 Amount = FMath::Max(1, FMath::RoundToInt(Max * PerfectDodgeHealPercent));
    // UpdateHealthByItem already clamps to max health and clears the low-health flag, so the heal
    // a perfect dodge pays and the heal an item pays stay the same code.
    UFunction *Heal = Pawn->FindFunction(TEXT("UpdateHealthByItem"));
    bool bHealed = false;
    if (Heal && Heal->ParmsSize > 0)
    {
        uint8 *Params = (uint8 *)FMemory_Alloca(Heal->ParmsSize);
        FMemory::Memzero(Params, Heal->ParmsSize);
        for (TFieldIterator<FProperty> It(Heal); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
        {
            auto *Number = CastField<FNumericProperty>(*It);
            if (!Number || It->HasAnyPropertyFlags(CPF_ReturnParm | CPF_OutParm) || bHealed)
                continue;
            Number->SetIntPropertyValue(Number->ContainerPtrToValuePtr<void>(Params), int64(Amount));
            bHealed = true;
        }
        if (bHealed)
            Pawn->ProcessEvent(Heal, Params);
    }
    if (!bHealed)
    {
        // Renaming the Blueprint event would otherwise make the reward silently stop paying out.
        UE_LOG(LogTemp, Warning, TEXT("[VTGCombat] %s: no UpdateHealthByItem(int) to heal through, writing Health"),
               *GetNameSafe(Pawn));
        // FMath::Min is the rule above, not a nicety: this path bypasses the Blueprint clamp, so
        // it has to do the clamping itself or a reward could push her over max health.
        VTGPresentation::SetNumber(Pawn, TEXT("Health"), FMath::Min(Max, Before + float(Amount)));
    }
    return FMath::Max(0.f, VTGPresentation::Number(Pawn, TEXT("Health"), Before) - Before);
}
void UVTGPlayerPresentationComponent::StartPerfectDodgeSlowMotion()
{
    UWorld *World = GetWorld();
    const float Scale = FMath::Clamp(PerfectDodgeSlowMoScale, .05f, 1.f);
    if (!World || Scale >= 1.f || PerfectDodgeSlowMoDuration <= 0.f)
        return;
    UGameplayStatics::SetGlobalTimeDilation(World, Scale);
    if (AActor *Pawn = GetOwner(); Pawn && bPerfectDodgeKeepsPlayerSpeed)
    {
        SlowMoPlayerDilation = 1.f / Scale;
        Pawn->CustomTimeDilation = SlowMoPlayerDilation;
    }
    // Timers run on dilated world time, so the real-time reward asked for is Duration * Scale here.
    World->GetTimerManager().SetTimer(SlowMoTimer, this, &ThisClass::EndPerfectDodgeSlowMotion,
                                      FMath::Max(.01f, PerfectDodgeSlowMoDuration * Scale), false);
}
void UVTGPlayerPresentationComponent::CancelPerfectDodgeSlowMotion()
{
    const UWorld *World = GetWorld();
    if (SlowMoPlayerDilation > 0.f || (World && World->GetTimerManager().IsTimerActive(SlowMoTimer)))
        EndPerfectDodgeSlowMotion();
}
void UVTGPlayerPresentationComponent::EndPerfectDodgeSlowMotion()
{
    if (UWorld *World = GetWorld())
    {
        World->GetTimerManager().ClearTimer(SlowMoTimer);
        UGameplayStatics::SetGlobalTimeDilation(World, 1.f);
    }
    // A hit stop landing inside the slow motion owns the pawn's dilation from then on; leave it alone.
    if (AActor *Pawn = GetOwner();
        Pawn && SlowMoPlayerDilation > 0.f && FMath::IsNearlyEqual(Pawn->CustomTimeDilation, SlowMoPlayerDilation))
        Pawn->CustomTimeDilation = 1.f;
    SlowMoPlayerDilation = 0.f;
}
void UVTGPlayerPresentationComponent::BeginPlay()
{
    Super::BeginPlay();
    // Bound here rather than called from her graph: every damage path in the game already ends at
    // this event, so nothing new has to remember to report a hit.
    if (AActor *Pawn = GetOwner())
        Pawn->OnTakeAnyDamage.AddUniqueDynamic(this, &ThisClass::HandleOwnerDamaged);
    for (const FDataTableRowHandle *Cue : {&PerfectDodgeFlash, &PerfectDodgeTrail, &LungeTrail, &LeakageCue, &DischargeCue, &ShockedCue, &ArcCue})
        LoadedDodgeCues.Append(UVTGStateCues::Preload(*Cue));
}
void UVTGPlayerPresentationComponent::HandleOwnerDamaged(AActor *Damaged, float Damage, const UDamageType *Type,
                                                        AController *, AActor *Causer)
{
    if (Damage <= 0.f || !Damaged)
        return;
    // Where it came from, with the attacker's own position when there is one. A hazard with no
    // causer reads as a hit from straight ahead, which at least pushes her backwards.
    const FVector From = Causer ? Causer->GetActorLocation()
                                : Damaged->GetActorLocation() + Damaged->GetActorForwardVector() * 100.f;
    // The damage type decides how hard it lands, never the amount: an acid pool that ticks for a
    // lot is still a place she is standing in, not a blow.
    const EVTGHitWeight Weight = ResolveHitWeight(Type ? Type->GetClass() : nullptr);
    // A blow she dodged still reaches here: the dodge window deliberately leaves bCanBeDamaged alone
    // so the perfect dodge has a real damage event to judge (CombatLevelNote rule 6). Her graph
    // already drops the health loss on that branch; the flinch, blood and shove have to go too, or
    // a dodge she made reads on screen as a hit she took.
    if (bDodgeInvincible)
    {
        TryLeakageArc(Causer, Weight);
        return;
    }
    // Mid-strike, a normal hit does not stop the swing (the montage's VTG Interruptible windows say
    // when it can). No mercy frames either: she is not helpless, so she is not protected.
    if (IsArmouredAgainst(Weight))
    {
        PlayArmouredHit(From, Weight, Damage);
        return;
    }
    // Opened by the hit that got through, so this one still hurts and the next few do not.
    OpenHitInvincibility(GetHitRow(Weight).Invincible);
    PlayHitReaction(From, Weight, Damage);
}

bool UVTGPlayerPresentationComponent::IsHitInvincible() const
{
    const UWorld *World = GetWorld();
    const bool bOpen = World && HitInvincibleUntil > 0.f && World->GetTimeSeconds() < HitInvincibleUntil;
    // Handed back here as well as on tick, so a window can never outlive its own clock because
    // something stopped ticking this component. Asking is what closes it; the tick just asks every
    // frame on nobody's behalf.
    if (!bOpen && bHoldingDamageGate)
    {
        bHoldingDamageGate = false;
        HitInvincibleUntil = -1.f;
        if (AActor *Pawn = GetOwner())
            Pawn->SetCanBeDamaged(true);
    }
    return bOpen;
}

void UVTGPlayerPresentationComponent::OpenHitInvincibility(float Seconds)
{
    AActor *Pawn = GetOwner();
    const UWorld *World = GetWorld();
    if (!Pawn || !World || Seconds <= 0.f)
        return;
    // Never shorten a window already running longer: a gas tick landing inside the mercy frames of
    // a ram must not cut them short.
    IsHitInvincible(); // Clears a spent one first, so Max below never extends a window already over.
    HitInvincibleUntil = FMath::Max(HitInvincibleUntil, World->GetTimeSeconds() + Seconds);
    // Clearing bCanBeDamaged is what makes this real rather than cosmetic: every damage path in the
    // game ends at TakeDamage, which refuses before any event fires, so nothing has to remember to
    // ask and no Blueprint graph has to change. The dodge window deliberately does NOT work this
    // way - it needs the damage event to fire so the same window can pay the perfect-dodge reward.
    //
    // Taken only when it is hers to take: if something else is already holding the gate shut (a
    // cutscene, a death), this leaves it alone and never hands it back on that thing's behalf.
    if (!bHoldingDamageGate && Pawn->CanBeDamaged())
    {
        Pawn->SetCanBeDamaged(false);
        bHoldingDamageGate = true;
    }
}
float UVTGPlayerPresentationComponent::SpeedForKnockback(const ACharacter *Character, float Distance) const
{
    const UCharacterMovementComponent *Movement = Character ? Character->GetCharacterMovement() : nullptr;
    if (!Movement || Distance <= 0.f)
        return 0.f;
    // CharacterMovement brakes with a drag term and a constant term, which has no closed-form
    // inverse worth writing out; simulating the slide is exact enough and uses her real numbers.
    const float Friction =
        FMath::Max(0.f, Movement->bUseSeparateBrakingFriction
                            ? Movement->BrakingFriction * Movement->BrakingFrictionFactor
                            : Movement->GroundFriction * Movement->BrakingFrictionFactor);
    const float Deceleration = FMath::Max(1.f, Movement->BrakingDecelerationWalking);
    auto Slide = [Friction, Deceleration](float Speed)
    {
        float Travelled = 0.f;
        const float Step = 1.f / 120.f;
        for (int32 Tick = 0; Tick < 360 && Speed > 1.f; ++Tick)
        {
            Speed = FMath::Max(0.f, Speed - (Speed * Friction + Deceleration) * Step);
            Travelled += Speed * Step;
        }
        return Travelled;
    };
    // Bisection, because the slide is monotonic in speed and twenty steps is already exact to a
    // millimetre at these magnitudes.
    float Low = 0.f;
    float High = 4000.f;
    for (int32 Step = 0; Step < 20; ++Step)
    {
        const float Middle = (Low + High) * .5f;
        (Slide(Middle) < Distance ? Low : High) = Middle;
    }
    return (Low + High) * .5f;
}
bool UVTGInterruptibleNotify::HasAny(const UAnimMontage *Montage)
{
    if (Montage)
        for (const FAnimNotifyEvent &Event : Montage->Notifies)
            if (Cast<UVTGInterruptibleNotify>(Event.NotifyStateClass))
                return true;
    return false;
}
bool UVTGInterruptibleNotify::IsInterruptibleAt(const UAnimMontage *Montage, float Position)
{
    if (!HasAny(Montage))
        return true;
    for (const FAnimNotifyEvent &Event : Montage->Notifies)
        if (Cast<UVTGInterruptibleNotify>(Event.NotifyStateClass) && Position >= Event.GetTriggerTime() &&
            Position <= Event.GetEndTriggerTime())
            return true;
    return false;
}
bool UVTGPlayerPresentationComponent::IsArmouredAgainst(EVTGHitWeight Weight) const
{
    if (Weight != EVTGHitWeight::Normal)
        return false;
    const auto *Character = Cast<ACharacter>(GetOwner());
    const UAnimInstance *Animation = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
    const UAnimMontage *Montage = Animation ? Animation->GetCurrentActiveMontage() : nullptr;
    return Montage && !UVTGInterruptibleNotify::IsInterruptibleAt(Montage, Animation->Montage_GetPosition(Montage));
}
void UVTGPlayerPresentationComponent::PlayArmouredHit(FVector FromLocation, EVTGHitWeight Weight, float Damage)
{
    AActor *Owner = GetOwner();
    UWorld *World = GetWorld();
    if (!Owner || !World)
        return;
    const FVector Here = Owner->GetActorLocation();
    FVector Away = (Here - FromLocation).GetSafeNormal2D();
    if (Away.IsNearlyZero())
        Away = -Owner->GetActorForwardVector().GetSafeNormal2D();
    if (HitBlood)
        UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, HitBlood, Here + FVector(0.f, 0.f, HitBloodHeight),
                                                       (-Away).Rotation(), FVector(FMath::Max(.01f, HitBloodScale)));
    PlayCameraPunch(GetHitRow(Weight).CameraPunch);
    OnHitTaken.Broadcast(Away, Damage);
    UE_LOG(LogTemp, Display, TEXT("[VTGCombat] swung through a %s hit (%.1f damage) - outside every Interruptible window"),
           *UEnum::GetValueAsString(Weight), Damage);
}
void UVTGPlayerPresentationComponent::HoldMovementLock(float Seconds)
{
    const auto *Pawn = Cast<APawn>(GetOwner());
    AController *Controller = Pawn ? Pawn->GetController() : nullptr;
    const UWorld *World = GetWorld();
    if (!Controller || !World || Seconds <= 0.f)
        return;
    // The lock is a counter on the controller (cutscenes use it too), so take it once and give back once.
    if (!MoveLockedController.IsValid())
    {
        Controller->SetIgnoreMoveInput(true);
        MoveLockedController = Controller;
    }
    MoveLockUntil = FMath::Max(MoveLockUntil, World->GetTimeSeconds() + Seconds);
}
void UVTGPlayerPresentationComponent::UpdateMovementLock()
{
    const UWorld *World = GetWorld();
    if (!MoveLockedController.IsValid() || (World && World->GetTimeSeconds() < MoveLockUntil))
        return;
    MoveLockedController->SetIgnoreMoveInput(false);
    MoveLockedController = nullptr;
    MoveLockUntil = -1.0;
}
bool UVTGPlayerPresentationComponent::IsInHitStun() const
{
    const UWorld *World = GetWorld();
    return World && LastHitStun > 0.f && World->GetTimeSeconds() - LastHitReactionAt < LastHitStun;
}
EVTGHitWeight UVTGPlayerPresentationComponent::ResolveHitWeight(TSubclassOf<UDamageType> Type) const
{
    // Up the parents, so one entry for a family covers everything in it.
    for (UClass *Step = Type; Step; Step = Step->GetSuperClass())
        if (const EVTGHitWeight *Found = HitWeights.Find(TSubclassOf<UDamageType>(Step)))
            return *Found;
    return Type && Type->IsChildOf(UVTGImpactDamageType::StaticClass()) ? EVTGHitWeight::Normal : EVTGHitWeight::Light;
}
FVTGHitWeightRow UVTGPlayerPresentationComponent::GetHitRow(EVTGHitWeight Weight) const
{
    switch (Weight)
    {
    case EVTGHitWeight::Heavy:
        return HeavyHit;
    case EVTGHitWeight::Normal:
        return NormalHit;
    default:
        return LightHit;
    }
}
void UVTGPlayerPresentationComponent::PlayHitReaction(FVector FromLocation, EVTGHitWeight Weight, float Damage)
{
    UWorld *World = GetWorld();
    auto *Character = Cast<ACharacter>(GetOwner());
    if (!World || !Character)
        return;
    const double Now = World->GetTimeSeconds();
    if (Now - LastHitReactionAt < FMath::Max(0.f, HitReactionCooldown) && Weight <= LastHitWeight)
        return;
    const FVTGHitWeightRow &Row = GetHitRow(Weight);
    LastHitReactionAt = Now;
    LastHitWeight = Weight;
    LastHitStun = Row.Stun;

    const FVector Here = Character->GetActorLocation();
    FVector Away = (Here - FromLocation).GetSafeNormal2D();
    if (Away.IsNearlyZero())
        Away = -Character->GetActorForwardVector().GetSafeNormal2D();

    if (HitBlood)
        UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, HitBlood, Here + FVector(0.f, 0.f, HitBloodHeight),
                                                       (-Away).Rotation(), FVector(FMath::Max(.01f, HitBloodScale)));
    // Horizontal only, and the existing vertical velocity is kept, so she skids instead of popping
    // into the air and losing control of the landing.
    LastHitShove = Away * SpeedForKnockback(Character, Row.Knockback);
    if (!LastHitShove.IsNearlyZero())
        Character->LaunchCharacter(LastHitShove, true, false);
    PlayCameraPunch(Row.CameraPunch);
    // The reference closes the camera in on her while she reels rather than only denting its FOV,
    // so the dash's streak machinery is reused with this weight's own pull.
    if (Row.CameraPull > 0.f)
    {
        BeginMotionStreak();
        ActiveArmPull = Row.CameraPull;
    }
    if (Row.Shake)
        if (auto *Controller = Cast<APlayerController>(Character->GetController()))
            Controller->ClientStartCameraShake(Row.Shake, Row.ShakeScale);
    if (Row.Daze > 0.f)
        PlayDaze(Row.Daze);
    // A stun ends whatever she was doing, and forgets the press she had queued: otherwise the swing
    // she was in, or the next one, comes straight back out of the flinch.
    if (Row.Stun > 0.f)
    {
        if (auto *Combat = Character->FindComponentByClass<UVTGCombatComponent>())
            Combat->Interrupt(true);
        if (Row.bLockMovement)
            HoldMovementLock(Row.Stun);
    }
    // A heavy hit squares her up to whatever hit her, so its one big reaction always reads as
    // "knocked back from there".
    const bool bHeavyReaction = Weight == EVTGHitWeight::Heavy && HitReactHeavy;
    if (bHeavyReaction)
        Character->SetActorRotation(FRotator(0.f, (-Away).Rotation().Yaw, 0.f));
    // No stun, no flinch: a light hit never takes her out of what she was doing.
    if (bPlayHitReactMontage && Row.Stun > 0.f)
        if (UAnimInstance *Animation = Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr)
        {
            // Which way the blow came from, in her own frame: forward, behind, or either side.
            const FVector Facing = Character->GetActorForwardVector().GetSafeNormal2D();
            const float Ahead = FVector::DotProduct(Facing, -Away);
            const float Side = FVector::DotProduct(Character->GetActorRightVector().GetSafeNormal2D(), -Away);
            UAnimMontage *Reaction = nullptr;
            if (bHeavyReaction)
                Reaction = HitReactHeavy;
            else if (FMath::Abs(Ahead) >= FMath::Abs(Side))
                Reaction = Ahead >= 0.f ? HitReactFront : HitReactBack;
            else
                Reaction = Side >= 0.f ? HitReactRight : HitReactLeft;
            // Retimed to the stun, so the montage's own RateScale is a starting point rather than
            // the thing that decides how long she is out of the fight.
            if (Reaction && Reaction->GetPlayLength() > 0.f)
                Animation->Montage_Play(Reaction, Reaction->GetPlayLength() /
                                                      (FMath::Max(.01f, Reaction->RateScale) * Row.Stun));
        }
    OnHitTaken.Broadcast(Away, Damage);
    UE_LOG(LogTemp, Verbose, TEXT("[VTGCombat] hit taken: %s, %.1f damage from %s, shove %.0f"),
           *UEnum::GetValueAsString(Weight), Damage, *FromLocation.ToCompactString(), Row.Knockback);
}
void UVTGPlayerPresentationComponent::PlayDaze(float Seconds)
{
    auto *Pawn = Cast<APawn>(GetOwner());
    auto *Controller = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
    // Only the screen of the player who was hit, and only if there is a screen (not on a server's copy).
    if (!Controller || !Controller->IsLocalController() || !Controller->PlayerCameraManager || Seconds <= 0.f)
        return;
    UVTGHitDazeModifier *Modifier = DazeModifier.Get();
    if (!Modifier || Modifier->GetOuter() != Controller->PlayerCameraManager)
    {
        Modifier = Cast<UVTGHitDazeModifier>(Controller->PlayerCameraManager->FindCameraModifierByClass(UVTGHitDazeModifier::StaticClass()));
        if (!Modifier)
            Modifier = Cast<UVTGHitDazeModifier>(Controller->PlayerCameraManager->AddNewCameraModifier(UVTGHitDazeModifier::StaticClass()));
        DazeModifier = Modifier;
    }
    if (Modifier)
        Modifier->Play(DazeLook, Seconds);
}
bool UVTGPlayerPresentationComponent::IsDazed() const
{
    return DazeModifier.IsValid() && DazeModifier->IsPlaying();
}
void UVTGPlayerPresentationComponent::PlayShove(FVector FromLocation, float Distance, float Stun)
{
    UWorld *World = GetWorld();
    auto *Character = Cast<ACharacter>(GetOwner());
    if (!World || !Character)
        return;
    // Her swing ends here, or it would carry on into the counter that is coming.
    if (auto *Combat = Character->FindComponentByClass<UVTGCombatComponent>())
        Combat->Interrupt(true);
    FVector Away = (Character->GetActorLocation() - FromLocation).GetSafeNormal2D();
    if (Away.IsNearlyZero())
        Away = -Character->GetActorForwardVector().GetSafeNormal2D();
    LastHitShove = Away * SpeedForKnockback(Character, Distance);
    if (!LastHitShove.IsNearlyZero())
        Character->LaunchCharacter(LastHitShove, true, false);
    PlayCameraPunch(LightHit.CameraPunch);
    if (Stun <= 0.f)
        return;
    // Counted as the lightest reaction, so a real hit landing during it still plays its own.
    LastHitReactionAt = World->GetTimeSeconds();
    LastHitWeight = EVTGHitWeight::Light;
    LastHitStun = Stun;
    UAnimInstance *Animation = bPlayHitReactMontage && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
    const bool bFacing = FVector::DotProduct(Character->GetActorForwardVector().GetSafeNormal2D(), -Away) >= 0.f;
    if (UAnimMontage *Reaction = bFacing ? HitReactFront : HitReactBack; Animation && Reaction && Reaction->GetPlayLength() > 0.f)
        Animation->Montage_Play(Reaction, Reaction->GetPlayLength() / (FMath::Max(.01f, Reaction->RateScale) * Stun));
    UE_LOG(LogTemp, Display, TEXT("[VTGCombat] shoved off a guard: %.0f cm, %.2fs"), Distance, Stun);
}
void UVTGPlayerPresentationComponent::EndPlay(EEndPlayReason::Type Reason)
{
    if (Hearts)
    {
        Hearts->RemoveFromParent();
        Hearts = nullptr;
    }
    // Nor holding her damage gate shut: a window that outlives the component would make her
    // permanently invulnerable with nothing left alive to notice.
    bHoldingDamageGate = false;
    HitInvincibleUntil = -1.f;
    // The camera manager outlives her: a daze running at death or a level change must not carry over.
    if (UVTGHitDazeModifier *Modifier = DazeModifier.Get())
        Modifier->Stop();
    MoveLockUntil = -1.0;
    UpdateMovementLock();
    if (AActor *Owner = GetOwner())
        Owner->SetCanBeDamaged(true);
    // Never leave a level, a reload or a death holding the world at the reward's time scale.
    if (SlowMoTimer.IsValid() || SlowMoPlayerDilation > 0.f)
        EndPerfectDodgeSlowMotion();
    // Same reason the slow motion is undone here: the leakage keeps a Niagara system and a sound
    // alive on her, and nothing else would ever come back to stop them.
    ResetAuxPump();
    if (AActor *Pawn = GetOwner())
        Pawn->OnTakeAnyDamage.RemoveDynamic(this, &ThisClass::HandleOwnerDamaged);
    Super::EndPlay(Reason);
}
