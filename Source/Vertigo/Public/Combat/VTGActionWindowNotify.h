#pragma once

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "Combat/VTGCombatTypes.h"
#include "CoreMinimal.h"
#include "VTGActionWindowNotify.generated.h"

class UAnimMontage;

/**
 * One permission bar on a montage's timeline: inside it, the action it names may happen.
 *
 * Drop one bar per window on the montage and drag its ends - that IS the tuning. Nothing in code or
 * Blueprint holds these timings, so changing how early the next punch may start is an animation edit,
 * not a code change, and the whole cancel table of a move reads off one timeline at a glance.
 *
 * The bar is pure data. It deliberately does nothing in NotifyBegin/NotifyEnd: the combat component
 * asks "is this window open at the montage's current position?" instead. Callbacks from a montage that
 * was interrupted keep arriving while it blends out, in the middle of the move that replaced it, and
 * every counter or flag built from them eventually lies (CombatLevelNote rules 9 and 15). A position
 * on a timeline cannot be stale.
 */
UCLASS(meta = (DisplayName = "VTG Action Window"))
class VERTIGO_API UVTGActionWindowNotify : public UAnimNotifyState
{
    GENERATED_BODY()

  public:
    UVTGActionWindowNotify();

    /**
     * Which permission this bar grants. Defaults to Dodge because the bars authored on her dodge
     * montages before the other windows existed all meant "a dodge may cancel this", and an asset
     * saved with the default does not store the value - it loads as whatever the default is now.
     */
    UPROPERTY(EditAnywhere, Category = "Window")
    EVTGActionWindow Window = EVTGActionWindow::Dodge;

    virtual FString GetNotifyName_Implementation() const override;
#if WITH_EDITOR
    virtual bool CanBePlaced(UAnimSequenceBase* Animation) const override;
    virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
#endif
    virtual void PostLoad() override;

    /** Is Window open on Montage at Position (montage seconds)? */
    static bool IsOpenAt(const UAnimMontage* Montage, EVTGActionWindow Window, float Position);
    /** Does Montage carry any window at all - is it an authored combat action? */
    static bool HasAny(const UAnimMontage* Montage);
    /** Start/end of the first bar of this kind, false if the montage has none. For tools and tests. */
    static bool FindWindow(const UAnimMontage* Montage, EVTGActionWindow Window, float& OutStart, float& OutEnd);

  private:
    void RefreshColour();
};
