#include "Combat/VTGActionWindowNotify.h"

#include "Animation/AnimMontage.h"

UVTGActionWindowNotify::UVTGActionWindowNotify()
{
    RefreshColour();
}

FString UVTGActionWindowNotify::GetNotifyName_Implementation() const
{
    switch (Window)
    {
    case EVTGActionWindow::Buffer:
        return TEXT("Buffer 预输入");
    case EVTGActionWindow::Attack:
        return TEXT("Attack Cancel 攻击接管");
    case EVTGActionWindow::Dodge:
        return TEXT("Dodge Cancel 闪避接管");
    case EVTGActionWindow::Move:
        return TEXT("Move Cancel 恢复移动");
    default:
        return TEXT("Window ?");
    }
}

#if WITH_EDITOR
bool UVTGActionWindowNotify::CanBePlaced(UAnimSequenceBase* Animation) const
{
    // The combat component only ever reads montages; a bar on a sequence would never be seen.
    return Animation && Animation->IsA<UAnimMontage>();
}

void UVTGActionWindowNotify::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
    Super::PostEditChangeProperty(Event);
    RefreshColour();
}
#endif

void UVTGActionWindowNotify::PostLoad()
{
    Super::PostLoad();
    RefreshColour();
}

void UVTGActionWindowNotify::RefreshColour()
{
#if WITH_EDITORONLY_DATA
    // One colour per permission, so a montage's cancel table reads as a colour bar chart.
    switch (Window)
    {
    case EVTGActionWindow::Buffer:
        NotifyColor = FColor(80, 150, 255);
        break;
    case EVTGActionWindow::Attack:
        NotifyColor = FColor(235, 80, 70);
        break;
    case EVTGActionWindow::Dodge:
        NotifyColor = FColor(70, 200, 120);
        break;
    case EVTGActionWindow::Move:
        NotifyColor = FColor(170, 170, 170);
        break;
    default:
        break;
    }
#endif
}

bool UVTGActionWindowNotify::IsOpenAt(const UAnimMontage* Montage, EVTGActionWindow Window, float Position)
{
    if (!Montage)
        return false;
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
    {
        const auto* Bar = Cast<UVTGActionWindowNotify>(Event.NotifyStateClass);
        if (Bar && Bar->Window == Window && Position >= Event.GetTriggerTime() && Position < Event.GetEndTriggerTime())
            return true;
    }
    return false;
}

bool UVTGActionWindowNotify::HasAny(const UAnimMontage* Montage)
{
    if (!Montage)
        return false;
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
        if (Cast<UVTGActionWindowNotify>(Event.NotifyStateClass))
            return true;
    return false;
}

bool UVTGActionWindowNotify::FindWindow(const UAnimMontage* Montage, EVTGActionWindow Window, float& OutStart,
                                        float& OutEnd)
{
    if (!Montage)
        return false;
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
    {
        const auto* Bar = Cast<UVTGActionWindowNotify>(Event.NotifyStateClass);
        if (Bar && Bar->Window == Window)
        {
            OutStart = Event.GetTriggerTime();
            OutEnd = Event.GetEndTriggerTime();
            return true;
        }
    }
    return false;
}
