// =================================================================================================
//  The charged attacks' own montages: -ChargedInspect reads what the heavy montages carry and how
//  the two charged animations move, so the charged montages can be built to match.
//  Included into VTGComboCommandlet.cpp's VTGCombo namespace after VTGChargeSetup.inl.
//  Rules: Docs/Combat/Charge.zh-CN.md.
// =================================================================================================

/** Every property a notify object was given that differs from its class default, "Name=Value". */
FString NotifySettings(const UObject* Object)
{
    if (!Object)
        return FString();
    const UObject* Default = Object->GetClass()->GetDefaultObject();
    TArray<FString> Parts;
    for (TFieldIterator<FProperty> It(Object->GetClass()); It; ++It)
    {
        const FProperty* Property = *It;
        if (Property->HasAnyPropertyFlags(CPF_Transient) || Property->GetOwnerClass() == UObject::StaticClass())
            continue;
        if (Property->Identical_InContainer(Object, Default))
            continue;
        FString Value;
        Property->ExportText_InContainer(0, Value, Object, Default, nullptr, PPF_None);
        Parts.Add(Property->GetName() + TEXT("=") + Value.Left(140));
    }
    return FString::Join(Parts, TEXT(" "));
}

void DumpMontageFull(const UAnimMontage* Montage)
{
    if (!Montage)
        return;
    Say(FString::Printf(TEXT("== montage %s length=%.3f rate=%.2f blendIn=%.2f blendOut=%.2f trigger=%.2f"), *Montage->GetName(),
                        Montage->GetPlayLength(), Montage->RateScale, Montage->BlendIn.GetBlendTime(),
                        Montage->BlendOut.GetBlendTime(), Montage->BlendOutTriggerTime));
    for (const FSlotAnimationTrack& Slot : Montage->SlotAnimTracks)
        for (const FAnimSegment& Segment : Slot.AnimTrack.AnimSegments)
        {
            const auto* Sequence = Cast<UAnimSequence>(Segment.GetAnimReference());
            Say(FString::Printf(TEXT("   slot %s: %s %.3f-%.3f x%.2f rootmotion=%d lock=%d"), *Slot.SlotName.ToString(),
                                Segment.GetAnimReference() ? *Segment.GetAnimReference()->GetName() : TEXT("-"), Segment.AnimStartTime,
                                Segment.AnimEndTime, Segment.AnimPlayRate, Sequence ? Sequence->bEnableRootMotion : -1,
                                Sequence ? (int32)Sequence->RootMotionRootLock : -1));
        }
    for (const FCompositeSection& Section : Montage->CompositeSections)
        Say(FString::Printf(TEXT("   section %s at %.3f next=%s"), *Section.SectionName.ToString(), Section.GetTime(),
                            *Section.NextSectionName.ToString()));
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
    {
        const UObject* Kind = Event.NotifyStateClass ? (const UObject*)Event.NotifyStateClass : (const UObject*)Event.Notify;
#if WITH_EDITORONLY_DATA
        const FString Track = Montage->AnimNotifyTracks.IsValidIndex(Event.TrackIndex)
                                  ? Montage->AnimNotifyTracks[Event.TrackIndex].TrackName.ToString()
                                  : FString::FromInt(Event.TrackIndex);
#else
        const FString Track;
#endif
        Say(FString::Printf(TEXT("   [%s] %.3f -> %.3f %s name=%s %s"), *Track, Event.GetTriggerTime(), Event.GetEndTriggerTime(),
                            *ClassOf(Event), *Event.NotifyName.ToString(), *NotifySettings(Kind)));
    }
}

/**
 * A bone in component space at Time, from the animation's raw tracks (bones without a track sit at
 * the reference pose). Commandlets have no compressed data to sample, so GetBoneTransform reads zeros.
 */
FTransform RawComponentSpace(const UAnimSequence* Sequence, int32 Bone, double Time)
{
    const FReferenceSkeleton& Bones = Sequence->GetSkeleton()->GetReferenceSkeleton();
    const IAnimationDataModel* Model = Sequence->GetDataModel();
    const FFrameTime Frame = Model->GetFrameRate().AsFrameTime(Time);
    FTransform Total = FTransform::Identity;
    for (int32 Each = Bone; Each != INDEX_NONE; Each = Bones.GetParentIndex(Each))
    {
        const FName Name = Bones.GetBoneName(Each);
        const FTransform Local = Model->IsValidBoneTrackName(Name) ? Model->EvaluateBoneTrackTransform(Name, Frame, EAnimInterpolationType::Linear)
                                                                    : Bones.GetRefBonePose()[Each];
        Total = Total * Local;
    }
    return Total;
}

/** Where the hands are, per frame, relative to the body - to find the wind-up's peak and the strike. */
void DumpMotion(UAnimSequence* Sequence)
{
    if (!Sequence)
        return;
    Say(FString::Printf(TEXT("== sequence %s length=%.3f frames=%d rootmotion=%d lock=%d force=%d notifies=%d"), *Sequence->GetName(),
                        Sequence->GetPlayLength(), Sequence->GetNumberOfSampledKeys(), Sequence->bEnableRootMotion,
                        (int32)Sequence->RootMotionRootLock, Sequence->bForceRootLock, Sequence->Notifies.Num()));
    for (const FAnimNotifyEvent& Event : Sequence->Notifies)
        Say(FString::Printf(TEXT("   notify %.3f -> %.3f %s"), Event.GetTriggerTime(), Event.GetEndTriggerTime(), *ClassOf(Event)));
    const USkeleton* Skeleton = Sequence->GetSkeleton();
    if (!Skeleton)
        return;
    const FReferenceSkeleton& Bones = Skeleton->GetReferenceSkeleton();
    auto Find = [&](const TCHAR* Name) { return Bones.FindBoneIndex(Name); };
    const int32 Body = Find(TEXT("spine_01_x")) != INDEX_NONE ? Find(TEXT("spine_01_x")) : Find(TEXT("root"));
    const int32 Root = 0;
    const int32 HandL = Find(TEXT("hand_l")), HandR = Find(TEXT("hand_r")), FootR = Find(TEXT("foot_r"));
    auto At = [&](int32 Bone, double Time)
    {
        return RawComponentSpace(Sequence, Bone, Time).GetLocation();
    };
    {
        TArray<FString> Chain;
        for (int32 Each = Body; Each != INDEX_NONE; Each = Bones.GetParentIndex(Each))
        {
            const FName Name = Bones.GetBoneName(Each);
            const FVector Start = RawComponentSpace(Sequence, Each, 0).GetLocation();
            const FVector End = RawComponentSpace(Sequence, Each, Sequence->GetPlayLength()).GetLocation();
            Chain.Add(FString::Printf(TEXT("%s%s (%.0f,%.0f,%.0f)->(%.0f,%.0f,%.0f)"), *Name.ToString(),
                                      Sequence->GetDataModel()->IsValidBoneTrackName(Name) ? TEXT("") : TEXT("[no track]"), Start.X, Start.Y,
                                      Start.Z, End.X, End.Y, End.Z));
        }
        Say(TEXT("   chain ") + FString::Join(Chain, TEXT(" < ")));
    }
    Say(FString::Printf(TEXT("   bones body=%s handL=%d handR=%d"), Body != INDEX_NONE ? *Bones.GetBoneName(Body).ToString() : TEXT("-"),
                        HandL, HandR));
    const double Step = 1.0 / 30.0;
    FVector PrevL = FVector::ZeroVector, PrevR = FVector::ZeroVector;
    for (double Time = 0; Time <= Sequence->GetPlayLength() + 1e-4; Time += Step)
    {
        const FVector B = At(Body, Time);
        const FVector L = HandL != INDEX_NONE ? At(HandL, Time) - B : FVector::ZeroVector;
        const FVector R = HandR != INDEX_NONE ? At(HandR, Time) - B : FVector::ZeroVector;
        const FVector RootAt = At(Root, Time);
        Say(FString::Printf(TEXT("   t=%.3f root=(%.0f,%.0f,%.0f) body=(%.0f,%.0f,%.0f) L=(%.0f,%.0f,%.0f) v%.0f R=(%.0f,%.0f,%.0f) v%.0f"), Time,
                            RootAt.X, RootAt.Y, RootAt.Z, B.X, B.Y, B.Z, L.X, L.Y, L.Z, Time > 0 ? FVector::Dist(L, PrevL) / Step : 0.0, R.X,
                            R.Y, R.Z, Time > 0 ? FVector::Dist(R, PrevR) / Step : 0.0));
        PrevL = L;
        PrevR = R;
    }
}

const TCHAR* ChargedFistClip = TEXT("/Game/Characters/Sa/Anm/Combat/ANM_Sa_Charged_Fist11_1_Root");
const TCHAR* ChargedHammerClip = TEXT("/Game/Characters/Sa/Anm/Combat/ANM_Sa_Charged_Hammer_Attack_3Combo_1_Root1");

// =================================================================================================
//  Building them
// =================================================================================================

const TCHAR* ChargedFistMontage = TEXT("/Game/Characters/Sa/Anm/Combat/ANM_Sa_Charged_Fist11_1_Root_Montage");
/** The hammer clip with its forward travel moved onto the root bone (see MoveTravelToRoot). The original stays untouched. */
const TCHAR* ChargedHammerRootMotionClip = TEXT("/Game/Characters/Sa/Anm/Combat/ANM_Sa_Charged_Hammer_Attack_3Combo_1_RM");
const TCHAR* ChargedHammerMontage = TEXT("/Game/Characters/Sa/Anm/Combat/ANM_Sa_Charged_Hammer_Attack_3Combo_1_RM_Montage");
const TCHAR* ChargedHitSystem = TEXT("/Game/VFX/SlashTrail_SoftTofu/Niagara/NS_Hit_ChargedAttack.NS_Hit_ChargedAttack");
/** What C01 played before it had animations of its own; a C01 still on one of these is moved to its own montage. */
const TCHAR* BorrowedChargeMontages[] = {TEXT("ANM_Sa_FightFist03_Inplace1_Montage"), TEXT("Hammer_Attack_Infinite_1_Montage")};

/**
 * One charged montage, as first authored. Times are montage seconds, read off the clip's own motion
 * (-ChargedInspect): the hold is the slowest frame between wind-up and strike, the damage window is
 * where the striking hand moves fastest. Everything after that copies the weapon's own Left Heavy
 * montage (the finisher it stands in for): its trail, its swing sounds, the same distances from the
 * hit to each window. A first draft - drag the bars, the tool never moves them again.
 */
struct FChargedSpec
{
    const TCHAR* Clip;
    const TCHAR* Montage;
    /** The weapon's Left Heavy montage: what the trail, the sounds and the damage notify are copied from. */
    const TCHAR* Heavy;
    float Hold;
    float Strike;
    float StrikeEnd;
    FName TrailJoint;
    FName HitJoint;
};

int32 EnsureTrackNamed(UAnimMontage* Montage, const TCHAR* Name) { return EnsureTrack(Montage, FName(Name)); }

void AddPoint(UAnimMontage* Montage, UAnimNotify* Notify, const TCHAR* Track, float Time, bool bBranching = false)
{
    Time = FMath::Clamp(Time, 0.f, Montage->GetPlayLength());
    FAnimNotifyEvent Event;
    Event.Notify = Notify;
    Event.NotifyName = FName(*Notify->GetNotifyName());
    Event.TrackIndex = EnsureTrackNamed(Montage, Track);
    Event.Guid = FGuid::NewGuid();
    Event.Link(Montage, Time);
    if (bBranching)
        Event.MontageTickType = EMontageNotifyTickType::BranchingPoint;
    Montage->Notifies.Add(Event);
}

/**
 * The hammer clip moves her 2.25 m forward, but on root_x - the root bone itself never moves. Played
 * as it is, she would lunge, then snap back the whole distance when the montage ends. So a copy gets
 * that travel (the horizontal part, measured from its first frame) moved onto the root bone, and root
 * motion turned on: the capsule now goes where she goes. The body pose is untouched - root_x keeps its
 * height, its turn and its sway, only minus the distance the root now covers.
 */
UAnimSequence* MoveTravelToRoot(const TCHAR* From, const TCHAR* To, bool bApply)
{
    if (auto* Existing = Load<UAnimSequence>(To))
        return Existing;
    auto* Source = Load<UAnimSequence>(From);
    if (!Source)
    {
        Say(FString::Printf(TEXT("charged: MISSING %s"), From));
        return nullptr;
    }
    const FReferenceSkeleton& Bones = Source->GetSkeleton()->GetReferenceSkeleton();
    const FName Root = Bones.GetBoneName(0), Body = TEXT("root_x");
    const IAnimationDataModel* SourceModel = Source->GetDataModel();
    if (!SourceModel->IsValidBoneTrackName(Body))
    {
        Say(FString::Printf(TEXT("charged: %s has no root_x track to take the travel from"), *Source->GetName()));
        return nullptr;
    }
    TArray<FTransform> BodyKeys;
    SourceModel->GetBoneTrackTransforms(Body, BodyKeys);
    if (BodyKeys.IsEmpty())
        return nullptr;
    // root_x sits under c_traj under the root. Those two may hold a pose (c_traj is turned 180 degrees
    // on this rig) but must not move: then root_x alone carries the travel, in their frame.
    for (const FName Above : {Root, FName(TEXT("c_traj"))})
        if (SourceModel->IsValidBoneTrackName(Above))
        {
            TArray<FTransform> Keys;
            SourceModel->GetBoneTrackTransforms(Above, Keys);
            for (const FTransform& Key : Keys)
                if (!Key.Equals(Keys[0], .01) || (Above == Root && !Key.Equals(FTransform::Identity, .01)))
                {
                    Say(FString::Printf(TEXT("charged: %s moves %s itself (key %s, first %s); not touching it"), *Source->GetName(),
                                        *Above.ToString(), *Key.ToString(), *Keys[0].ToString()));
                    return nullptr;
                }
        }
    const int32 BodyIndex = Bones.FindBoneIndex(Body);
    const int32 ParentIndex = Bones.GetParentIndex(BodyIndex);
    const FTransform Frame = ParentIndex == INDEX_NONE ? FTransform::Identity : RawComponentSpace(Source, ParentIndex, 0);
    // The travel in component space: root_x's horizontal displacement from its first frame.
    auto TravelAt = [&](int32 Key)
    {
        FVector Moved = Frame.TransformVector(BodyKeys[Key].GetLocation() - BodyKeys[0].GetLocation());
        Moved.Z = 0.;
        return Moved;
    };
    const FVector Travel = TravelAt(BodyKeys.Num() - 1);
    Say(FString::Printf(TEXT("charged: %s travels (%.0f, %.0f) cm on root_x; %s a root-motion copy %s"), *Source->GetName(), Travel.X,
                        Travel.Y, bApply ? TEXT("making") : TEXT("would make"), To));
    if (!bApply)
        return nullptr;
    IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
    auto* Copy = Cast<UAnimSequence>(Tools.DuplicateAsset(FPackageName::GetShortName(To), FPackageName::GetLongPackagePath(To), Source));
    if (!Copy)
        return nullptr;
    TArray<FVector> RootPos, BodyPos, BodyScale, RootScale;
    TArray<FQuat> RootRot, BodyRot;
    for (int32 Key = 0; Key < BodyKeys.Num(); ++Key)
    {
        const FVector Moved = TravelAt(Key);
        RootPos.Add(Moved);
        RootRot.Add(FQuat::Identity);
        RootScale.Add(FVector::OneVector);
        BodyPos.Add(BodyKeys[Key].GetLocation() - Frame.InverseTransformVector(Moved));
        BodyRot.Add(BodyKeys[Key].GetRotation());
        BodyScale.Add(BodyKeys[Key].GetScale3D());
    }
    IAnimationDataController& Controller = Copy->GetController();
    Controller.OpenBracket(FText::FromString(TEXT("Move root_x travel onto the root bone")), false);
    if (!Copy->GetDataModel()->IsValidBoneTrackName(Root))
        Controller.AddBoneCurve(Root, false);
    Controller.SetBoneTrackKeys(Root, RootPos, RootRot, RootScale, false);
    Controller.SetBoneTrackKeys(Body, BodyPos, BodyRot, BodyScale, false);
    Controller.CloseBracket(false);
    Copy->bEnableRootMotion = true;
    Copy->RootMotionRootLock = ERootMotionRootLock::RefPose;
    Copy->PostEditChange();
    Save(Copy);
    return Copy;
}

UAnimMontage* EnsureChargedMontage(const FChargedSpec& Spec, bool bApply)
{
    if (auto* Existing = Load<UAnimMontage>(Spec.Montage))
        return Existing;
    auto* Clip = Load<UAnimSequence>(Spec.Clip);
    auto* Heavy = Load<UAnimMontage>(Spec.Heavy);
    auto* Hit = LoadObject<UNiagaraSystem>(nullptr, ChargedHitSystem);
    if (!Clip || !Heavy || !Hit)
    {
        Say(FString::Printf(TEXT("charged: MISSING clip=%d heavy=%d hit vfx=%d for %s"), Clip != nullptr, Heavy != nullptr, Hit != nullptr,
                            Spec.Montage));
        return nullptr;
    }
    if (!bApply)
    {
        Say(FString::Printf(TEXT("charged: would create %s (hold %.2f, hit %.2f-%.2f)"), Spec.Montage, Spec.Hold, Spec.Strike, Spec.StrikeEnd));
        return nullptr;
    }
    auto* Factory = NewObject<UAnimMontageFactory>();
    Factory->SourceAnimation = Clip;
    IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
    auto* Montage = Cast<UAnimMontage>(Tools.CreateAsset(FPackageName::GetShortName(Spec.Montage), FPackageName::GetLongPackagePath(Spec.Montage),
                                                         UAnimMontage::StaticClass(), Factory));
    if (!Montage)
        return nullptr;
    const float Length = Montage->GetPlayLength();
    // The press's punch hands over to the wind-up: a longer blend than a punch-to-punch cut.
    Montage->BlendIn.SetBlendTime(.2f);
    Montage->BlendOut.SetBlendTime(Heavy->BlendOut.GetBlendTime());
    Montage->BlendOutTriggerTime = Heavy->BlendOutTriggerTime;

    // Where it freezes while held.
    AddPoint(Montage, NewObject<UVTGChargeHoldNotify>(Montage, NAME_None, RF_Transactional), TEXT("8 Charge Hold"), Spec.Hold, true);

    // Copied from the heavy: the damage notify, the trail, the swing sounds - at the same distance from the hit.
    const FAnimNotifyEvent* HeavyDamage = FindEvent(Heavy, TEXT("Notify_Damage_C"));
    const float HeavyStrike = HeavyDamage ? HeavyDamage->GetTriggerTime() : 0.f;
    const float HeavyEnd = HeavyDamage ? HeavyDamage->GetEndTriggerTime() : 0.f;
    if (HeavyDamage)
    {
        FAnimNotifyEvent Copy = *HeavyDamage;
        Copy.NotifyStateClass = DuplicateObject(HeavyDamage->NotifyStateClass.Get(), Montage);
        Copy.Notify = nullptr;
        Copy.Guid = FGuid::NewGuid();
        Copy.Link(Montage, Spec.Strike);
        Copy.SetDuration(Spec.StrikeEnd - Spec.Strike);
        Copy.EndLink.Link(Montage, Spec.StrikeEnd);
        Montage->Notifies.Add(Copy);
    }
    else
        Say(FString::Printf(TEXT("charged: %s has no Notify_Damage_C - %s deals no damage until one is added"), *Heavy->GetName(),
                            *Montage->GetName()));
    // Nothing of the swing may start inside the wind-up: it would hang there, frozen, for as long as she holds.
    const float AfterHold = Spec.Hold + .03f;
    for (const FAnimNotifyEvent& Event : Heavy->Notifies)
    {
        const float Offset = Event.GetTriggerTime() - HeavyStrike;
        if (Event.NotifyStateClass && Event.NotifyStateClass->GetClass()->GetPathName() == TimedNiagaraClass)
        {
            auto* Trail = DuplicateObject(Event.NotifyStateClass.Get(), Montage);
            SetByName<FName>(Trail, TEXT("SocketName"), Spec.TrailJoint);
            const float Start = FMath::Max(AfterHold, Spec.Strike + Offset);
            AddBar(Montage, Trail, TEXT("5 Trail"), Start, FMath::Max(Start + .1f, Spec.StrikeEnd + .03f));
        }
        else if (Event.Notify && Event.Notify->GetClass()->GetName() == TEXT("AnimNotify_PlaySound"))
            AddPoint(Montage, DuplicateObject(Event.Notify.Get(), Montage), TEXT("VTG Sound"), FMath::Max(AfterHold, Spec.Strike + Offset));
    }
    // The impact: this attack's own hit effect, in place of her usual sparks.
    auto* Bar = NewObject<UVTGHitEffectNotify>(Montage, NAME_None, RF_Transactional);
    Bar->System = Hit;
    Bar->Socket = Spec.HitJoint;
    AddBar(Montage, Bar, TEXT("6 Hit VFX"), FMath::Max(AfterHold, Spec.Strike - HitLead), Spec.StrikeEnd + HitTail);
    // Interruptible like the heavy: the wind-up (and the hold) and the recovery, never the swing itself.
    AddBar(Montage, NewObject<UVTGInterruptibleNotify>(Montage, NAME_None, RF_Transactional), TEXT("7 Interruptible"), 0.f, Spec.Strike - .01f);
    AddBar(Montage, NewObject<UVTGInterruptibleNotify>(Montage, NAME_None, RF_Transactional), TEXT("7 Interruptible"), Spec.StrikeEnd - .01f, Length);
    // The four windows, the heavy's distances from the end of the hit.
    for (const EVTGActionWindow Window : {EVTGActionWindow::Buffer, EVTGActionWindow::Attack, EVTGActionWindow::Dodge, EVTGActionWindow::Move})
    {
        float Start = 0.f, End = 0.f;
        if (UVTGActionWindowNotify::FindWindow(Heavy, Window, Start, End))
            AddWindow(Montage, Window, Spec.StrikeEnd + (Start - HeavyEnd), Length);
    }
    Montage->SortNotifies();
#if WITH_EDITOR
    Montage->RefreshCacheData();
#endif
    Montage->PostEditChange();
    Say(FString::Printf(TEXT("charged: made %s from %s (%.2fs): holds at %.2f, hits %.2f-%.2f"), *Montage->GetName(), *Clip->GetName(), Length,
                        Spec.Hold, Spec.Strike, Spec.StrikeEnd));
    Save(Montage);
    return Montage;
}

/**
 * The wind-up is not committed to anything yet: an Attack bar and a Dodge bar over it (to just past the
 * hold, since a frozen montage sits exactly on the marker) let a kick or a dodge take it over, read off
 * the timeline like every other cancel - the Blueprint's dodge gate included. Added only while the
 * montage has neither opening before its hold, so bars dragged by hand stay.
 */
bool EnsureWindUpWindows(UAnimMontage* Montage, bool bApply)
{
    float Hold = 0.f;
    if (!Montage || !UVTGChargeHoldNotify::FindHold(Montage, Hold))
        return Montage != nullptr;
    const bool bHas = Montage->Notifies.ContainsByPredicate(
        [Hold](const FAnimNotifyEvent& Event)
        {
            const auto* Bar = Cast<UVTGActionWindowNotify>(Event.NotifyStateClass);
            return Bar && (Bar->Window == EVTGActionWindow::Attack || Bar->Window == EVTGActionWindow::Dodge) && Event.GetTriggerTime() < Hold;
        });
    if (bHas)
        return true;
    Say(FString::Printf(TEXT("charged: %s%s: Attack + Dodge bars over the wind-up (0 -> %.2f)"), bApply ? TEXT("") : TEXT("would give "),
                        *Montage->GetName(), Hold + .01f));
    if (!bApply)
        return true;
    Backup(Montage);
    Montage->Modify();
    AddWindow(Montage, EVTGActionWindow::Attack, 0.f, Hold + .01f);
    AddWindow(Montage, EVTGActionWindow::Dodge, 0.f, Hold + .01f);
    Montage->SortNotifies();
#if WITH_EDITOR
    Montage->RefreshCacheData();
#endif
    Montage->PostEditChange();
    return Save(Montage);
}

/** C01 still playing the finisher it borrowed moves to its own montage. One picked by hand is left alone. */
bool RetargetCharge(UVTGComboTree* Tree, UAnimMontage* Montage, bool bApply)
{
    if (!Tree || !Montage)
        return false;
    FVTGComboMove* Move = Tree->Moves.FindByPredicate([](const FVTGComboMove& M) { return M.Input == EVTGAttackInput::Charge; });
    if (!Move || Move->Montage == Montage)
        return true;
    const FString Was = GetNameSafe(Move->Montage);
    bool bBorrowed = Move->Montage == nullptr;
    for (const TCHAR* Name : BorrowedChargeMontages)
        bBorrowed |= Was == Name;
    if (!bBorrowed)
    {
        Say(FString::Printf(TEXT("%s: %s plays %s, picked by hand - left alone"), *Tree->GetName(), *Move->Id.ToString(), *Was));
        return true;
    }
    Say(FString::Printf(TEXT("%s: %s%s %s -> %s"), *Tree->GetName(), bApply ? TEXT("") : TEXT("would move "), *Move->Id.ToString(), *Was,
                        *Montage->GetName()));
    if (!bApply)
        return true;
    Backup(Tree);
    Tree->Modify();
    Move->Montage = Montage;
    return Save(Tree);
}

/**
 * The five charge cue rows, moved from the first stand-ins to what the user picked (2026-12-07):
 * charging = NS_Charging + Charging_Cue, full = NS_ChargeComplete + ChargeComplete; the start, the
 * release and the impact rows go quiet - the swing sound and the hit sound are the heavy's own, and
 * the hit effect is the montage's Hit VFX bar. A row is only rewritten while it still holds exactly
 * the stand-in this tool first wrote, so anything changed by hand stays.
 */
bool UpdateChargeCueRows(bool bApply)
{
    auto* Table = Load<UDataTable>(ChargeCueTable);
    if (!Table)
        return false;
    struct FSwap
    {
        const TCHAR* Row;
        const TCHAR* WasSound;
        const TCHAR* WasEffect;
        const TCHAR* Sound;
        const TCHAR* Effect;
    };
    const FSwap Swaps[] = {
        {TEXT("ChargeStart"), TEXT("C_energy_charging_1_Mono"), nullptr, nullptr, nullptr},
        {TEXT("ChargeLoop"), nullptr, TEXT("NS_AuraFX_Scifi"), TEXT("/Game/SFX/Ovani/UI4/Signals/Update/Charging_Cue"),
         TEXT("/Game/VFX/SlashTrail_SoftTofu/Niagara/NS_Charging")},
        {TEXT("ChargeReady"), TEXT("Signals_Positive_Glitch_001"), nullptr, TEXT("/Game/SFX/Ovani/UI4/Miscellaneous/Popup/ChargeComplete"),
         TEXT("/Game/VFX/SlashTrail_SoftTofu/Niagara/NS_ChargeComplete")},
        {TEXT("ChargeRelease"), TEXT("C_simple_energy_whoosh_1_Mono"), nullptr, nullptr, nullptr},
        {TEXT("ChargeImpact"), TEXT("cinematic_deep_low_whoosh_impact_02_Cue"), nullptr, nullptr, nullptr},
    };
    auto Path = [](const TCHAR* Long) { return FSoftObjectPath(FString(Long) + TEXT(".") + FPackageName::GetShortName(Long)); };
    bool bChanged = false;
    for (const FSwap& Swap : Swaps)
    {
        auto* Row = Table->FindRow<FVTGStateCueRow>(FName(Swap.Row), TEXT("charge cues"), false);
        if (!Row)
            continue;
        const bool bStandIn = (Swap.WasSound ? Row->Sound.GetAssetName() == Swap.WasSound : Row->Sound.IsNull()) &&
                              (Swap.WasEffect ? Row->Effect.GetAssetName() == Swap.WasEffect : Row->Effect.IsNull());
        if (!bStandIn)
            continue;
        Say(FString::Printf(TEXT("charge: %scue row %s -> sound %s, effect %s"), bApply ? TEXT("") : TEXT("would set "), Swap.Row,
                            Swap.Sound ? Swap.Sound : TEXT("none"), Swap.Effect ? Swap.Effect : TEXT("none")));
        if (!bApply)
            continue;
        if (!bChanged)
        {
            Backup(Table);
            Table->Modify();
        }
        bChanged = true;
        Row->Sound = Swap.Sound ? TSoftObjectPtr<USoundBase>(Path(Swap.Sound)) : TSoftObjectPtr<USoundBase>();
        Row->Effect = Swap.Effect ? TSoftObjectPtr<UNiagaraSystem>(Path(Swap.Effect)) : TSoftObjectPtr<UNiagaraSystem>();
        Row->Volume = 1.f;
    }
    if (USoundBase* Loop = TSoftObjectPtr<USoundBase>(Path(TEXT("/Game/SFX/Ovani/UI4/Signals/Update/Charging_Cue"))).LoadSynchronous())
        Say(FString::Printf(TEXT("charge: Charging_Cue lasts %.2fs%s"), Loop->GetDuration(),
                            Loop->GetDuration() >= INDEFINITELY_LOOPING_DURATION ? TEXT(" (loops; stopped when full)") : TEXT("")));
    if (bChanged)
        Table->HandleDataTableChanged();
    return !bChanged || Save(Table);
}

/** The charged fist montage gets the brass-knuckle wind like every punch: the fist-wind list on the player. */
int32 AddChargedFistToWind(UAnimMontage* Montage, bool bApply)
{
    auto* Blueprint = Load<UBlueprint>(PlayerBlueprint);
    auto* Heavy = Load<UAnimMontage>(TEXT("/Game/Characters/Sa/Anm/Combat/FistFight/ANM_Sa_FightFist03_Inplace1_Montage"));
    UVTGFistWindComponent* Wind = nullptr;
    if (Blueprint && Blueprint->SimpleConstructionScript)
        for (USCS_Node* Node : Blueprint->SimpleConstructionScript->GetAllNodes())
            if (auto* Template = Node ? Cast<UVTGFistWindComponent>(Node->ComponentTemplate) : nullptr)
                Wind = Template;
    if (!Wind || !Montage)
        return 0;
    if (Wind->PunchMontages.Contains(Montage) || !Wind->PunchMontages.Contains(Heavy))
        return 0;
    Say(FString::Printf(TEXT("charged: %sadd %s to the fist wind list"), bApply ? TEXT("") : TEXT("would "), *Montage->GetName()));
    if (!bApply)
        return 0;
    Backup(Blueprint);
    Blueprint->Modify();
    Wind->Modify();
    Wind->PunchMontages.Add(Montage);
    FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
    FCompilerResultsLog Results;
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
    if (Results.NumErrors || Blueprint->Status == BS_Error)
        return 1;
    return Save(Blueprint) ? 0 : 1;
}

int32 EnsureChargedMontages(UVTGComboTree* Unarmed, UVTGComboTree* Hammered, bool bApply)
{
    int32 Problems = 0;
    UAnimSequence* HammerClip = MoveTravelToRoot(ChargedHammerClip, ChargedHammerRootMotionClip, bApply);
    Problems += bApply && !HammerClip;
    UAnimMontage* Fist = EnsureChargedMontage({ChargedFistClip, ChargedFistMontage,
                                               TEXT("/Game/Characters/Sa/Anm/Combat/FistFight/ANM_Sa_FightFist03_Inplace1_Montage"), .133f,
                                               .233f, .333f, TEXT("hand_r"), TEXT("hand_r")},
                                              bApply);
    UAnimMontage* Hammered_ = EnsureChargedMontage({ChargedHammerRootMotionClip, ChargedHammerMontage,
                                                    TEXT("/Game/Characters/Sa/Anm/Sa_Hammer/Combo/Hammer_Attack_Infinite_1_Montage"), .833f,
                                                    1.03f, 1.30f, TEXT("hand_r"), FName(HammerHeadSocket)},
                                                   bApply);
    Problems += bApply && (!Fist || !Hammered_);
    Problems += !EnsureWindUpWindows(Fist, bApply) && Fist;
    Problems += !EnsureWindUpWindows(Hammered_, bApply) && Hammered_;
    Problems += !RetargetCharge(Unarmed, Fist, bApply) && Fist;
    Problems += !RetargetCharge(Hammered, Hammered_, bApply) && Hammered_;
    Problems += !UpdateChargeCueRows(bApply);
    Problems += AddChargedFistToWind(Fist, bApply);
    return Problems;
}

int32 InspectCharged()
{
    for (const TCHAR* Path : {ChargedFistMontage, ChargedHammerMontage, TEXT("/Game/Characters/Sa/Anm/Combat/FistFight/ANM_Sa_FightFist03_Inplace1_Montage"),
                              TEXT("/Game/Characters/Sa/Anm/Sa_Hammer/Combo/Hammer_Attack_Infinite_1_Montage")})
        DumpMontageFull(Load<UAnimMontage>(Path));
    if (FParse::Param(FCommandLine::Get(), TEXT("Motion")))
        for (const TCHAR* Path : {ChargedFistClip, ChargedHammerClip, ChargedHammerRootMotionClip})
            DumpMotion(Load<UAnimSequence>(Path));
    return 0;
}
