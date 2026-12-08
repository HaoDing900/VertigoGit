#include "UI/VTGEnemyIdentityComponent.h"
#include "Combat/VTGCombatPresentation.h"
#include "Components/WidgetComponent.h"
#include "Components/TextBlock.h"
#include "Blueprint/UserWidget.h"
#include "Engine/Font.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/UnrealType.h"
UVTGEnemyIdentityComponent::UVTGEnemyIdentityComponent()
{
 PrimaryComponentTick.bCanEverTick=true;
 FallbackName=NSLOCTEXT("VTG","EnemyNameFallback","Enemy");
}
void UVTGEnemyIdentityComponent::BeginPlay()
{
 Super::BeginPlay();
 if (GetOwner()) GetOwner()->OnTakeAnyDamage.AddUniqueDynamic(this,&UVTGEnemyIdentityComponent::HandleOwnerDamaged);
 RefreshName();
 UpdateBar(0.f);
}
void UVTGEnemyIdentityComponent::RefreshName()
{
 if (!GetOwner()) return;
 auto Name=FallbackName;
 if (auto* Prop=FindFProperty<FTextProperty>(GetOwner()->GetClass(),TEXT("EnemyDisplayName")))
 {
  auto Value=Prop->GetPropertyValue_InContainer(GetOwner());
  if (!Value.IsEmpty()) Name=Value;
 }
 for (UActorComponent* C : GetOwner()->GetComponents())
  if (auto* Bar=Cast<UWidgetComponent>(C))
  {
   auto* Widget=Bar->GetUserWidgetObject();
   auto* Text=Widget ? Cast<UTextBlock>(Widget->GetWidgetFromName(TEXT("EnemyName"))) : nullptr;
   if (!Text) continue;
   // Enforce the shared overhead typeface even for a custom enemy widget.
   static TWeakObjectPtr<UFont> LightFont;
   if (!LightFont.IsValid()) LightFont=LoadObject<UFont>(nullptr,TEXT("/Game/Fonts/Noto_Sans_SC/static/NotoSansSC-Light_Font"));
   if (LightFont.IsValid())
   {
    auto Font=Text->GetFont();
    if (Font.FontObject!=LightFont.Get())
    {Font.FontObject=LightFont.Get();Font.TypefaceFontName=NAME_None;Text->SetFont(Font);}
   }
   const auto Size=Bar->GetDrawSize();
   if (Size.X<180 || Size.Y<40) Bar->SetDrawSize(FVector2D(FMath::Max(Size.X,180),FMath::Max(Size.Y,40)));
   if (!Text->GetText().EqualTo(Name)) Text->SetText(Name);
  }
}
void UVTGEnemyIdentityComponent::HandleOwnerDamaged(AActor*,float,const UDamageType*,AController*,AActor*)
{
 IdleFor=0.f;
 UpdateBar(0.f);
}
bool UVTGEnemyIdentityComponent::IsLockedOn() const
{
 const APawn* Player=UGameplayStatics::GetPlayerPawn(this,0);
 const auto* Presentation=Player ? Player->FindComponentByClass<UVTGPlayerPresentationComponent>() : nullptr;
 return Presentation && Presentation->GetLockOnTarget()==GetOwner();
}
void UVTGEnemyIdentityComponent::UpdateBar(float DeltaSeconds)
{
 if (!GetOwner()) return;
 if (IdleFor<TNumericLimits<float>::Max()) IdleFor+=DeltaSeconds;
 const bool bWanted=HideAfterIdleSeconds<=0.f || IdleFor<HideAfterIdleSeconds || IsLockedOn();
 BarOpacity=bWanted ? 1.f : (HideFadeSeconds>0.f ? FMath::Max(0.f,BarOpacity-DeltaSeconds/HideFadeSeconds) : 0.f);
 for (UActorComponent* C : GetOwner()->GetComponents())
  if (auto* Bar=Cast<UWidgetComponent>(C))
   if (auto* Widget=Bar->GetUserWidgetObject(); Widget && Widget->GetWidgetFromName(TEXT("EnemyName")) && Widget->GetRenderOpacity()!=BarOpacity)
    Widget->SetRenderOpacity(BarOpacity);
}
void UVTGEnemyIdentityComponent::TickComponent(float Dt,ELevelTick Type,FActorComponentTickFunction* Fn)
{
 Super::TickComponent(Dt,Type,Fn);
 // The name rarely changes; the bar fade wants every frame.
 if ((NameRefreshIn-=Dt)<=0.f) {NameRefreshIn=.1f;RefreshName();}
 UpdateBar(Dt);
}
