// =================================================================================================
//  Holding LMB: the charge attack, in both trees, and the button the player component watches
//
//  Included into VTGComboCommandlet.cpp's VTGCombo namespace, so it uses the same Load / Backup /
//  Save / Say helpers and the same report. Additive and idempotent like VTGWeaponSwitch.inl: it
//  fills in what is missing and never writes over anything somebody tuned. In particular the Next
//  lists are only touched the one time the charge move is added - remove C01 from a move's Next
//  afterwards and it stays removed.
//  Rules: Docs/Combat/Charge.zh-CN.md.
// =================================================================================================

inline const TCHAR* ChargeActionPath = TEXT("/Game/ThirdPerson/Input/Actions/IA_Fire");
inline const TCHAR* ChargeCueTable = TEXT("/Game/Characters/DT_CombatStateCues");

/** One tree's charge, as first authored. After -Apply it lives in the asset; edit that, not this. */
struct FChargeSpec
{
    const TCHAR* Id;
    /** What plays when a full charge is let go: until it has an animation of its own, the finisher's. */
    const TCHAR* Montage;
    /** The new attack type, and the row it is derived from: the weapon's Left Heavy. */
    const TCHAR* Type;
    const TCHAR* BaseType;
    /** What may follow the charge attack - the same as the finisher whose animation it borrows. */
    TArray<FName> Next;
    bool bChargeDuringRightAttack;
};

/**
 * The five charge rows of DT_CombatStateCues, added when missing - stand-ins from sounds and effects
 * already in the project, so a charge can be felt before it has assets of its own. Swap them in the
 * table; a row that exists is never touched again.
 */
bool EnsureChargeCueRows(bool bApply)
{
    auto* Table = Load<UDataTable>(ChargeCueTable);
    if (!Table)
    {
        Say(TEXT("charge: MISSING DT_CombatStateCues"));
        return false;
    }
    struct FRowSpec
    {
        const TCHAR* Name;
        const TCHAR* Sound;
        const TCHAR* Effect;
        const TCHAR* Socket;
        bool bFollow;
        float Volume;
    };
    const FRowSpec Specs[] = {
        {TEXT("ChargeStart"), TEXT("/Game/SFX/Real_Science_Fiction_Weapons/Cues/Mono/Recharging/C_energy_charging_1_Mono"), nullptr,
         TEXT("spine_03_x"), true, .6f},
        {TEXT("ChargeLoop"), nullptr, TEXT("/Game/VFX/SlashTrail_SoftTofu/Niagara/Scifi/NS_AuraFX_Scifi"), TEXT("spine_03_x"), true, 1.f},
        {TEXT("ChargeReady"), TEXT("/Game/SFX/Ovani/UI4/Signals/Positive/Signals_Positive_Glitch_001"), nullptr, TEXT("head_x"), true, 1.f},
        {TEXT("ChargeRelease"), TEXT("/Game/SFX/Real_Science_Fiction_Weapons/Cues/Mono/Miscellaneous/Whooshes/C_simple_energy_whoosh_1_Mono"),
         nullptr, TEXT("spine_03_x"), true, 1.f},
        {TEXT("ChargeImpact"),
         TEXT("/Game/SFX/FootstepAndFoleySounds/ProSoundCollectionBonusSounds/MonoVersions/Cues/cinematic_deep_low_whoosh_impact_02_Cue"),
         nullptr, nullptr, false, 1.f},
    };
    bool bChanged = false;
    for (const FRowSpec& Spec : Specs)
    {
        if (Table->FindRowUnchecked(FName(Spec.Name)))
            continue;
        Say(FString::Printf(TEXT("charge: %scue row %s"), bApply ? TEXT("add ") : TEXT("would add "), Spec.Name));
        if (!bApply)
            continue;
        if (!bChanged)
        {
            Backup(Table);
            Table->Modify();
        }
        bChanged = true;
        FVTGStateCueRow Row;
        if (Spec.Sound)
            Row.Sound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(FString(Spec.Sound) + TEXT(".") + FPackageName::GetShortName(Spec.Sound)));
        if (Spec.Effect)
            Row.Effect = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(FString(Spec.Effect) + TEXT(".") + FPackageName::GetShortName(Spec.Effect)));
        Row.Socket = Spec.Socket ? FName(Spec.Socket) : NAME_None;
        Row.bFollow = Spec.bFollow;
        Row.Volume = Spec.Volume;
        Table->AddRow(FName(Spec.Name), Row);
    }
    return !bChanged || Save(Table);
}

/** Point a charge cue at its DT_CombatStateCues row when the row exists; leave a handle somebody set alone. */
void FillCue(FDataTableRowHandle& Handle, UDataTable* Table, const TCHAR* Row)
{
    if (Handle.DataTable || !Table || !Table->FindRowUnchecked(FName(Row)))
        return;
    Handle.DataTable = Table;
    Handle.RowName = FName(Row);
}

bool EnsureCharge(UVTGComboTree* Tree, const TCHAR* Root, const FChargeSpec& Spec, bool bApply)
{
    if (!Tree)
        return false;
    const FName Id(Spec.Id);
    if (Tree->FindMove(Id))
    {
        Say(FString::Printf(TEXT("%s: charge move %s already there"), *Tree->GetName(), Spec.Id));
        return true;
    }
    UAnimMontage* Montage = Load<UAnimMontage>(MontagePath(Root, Spec.Montage));
    if (!Montage)
    {
        Say(FString::Printf(TEXT("%s: MISSING montage %s for the charge move"), *Tree->GetName(), Spec.Montage));
        return false;
    }
    TArray<FString> Fed;
    for (const FVTGComboMove& Move : Tree->Moves)
        if (Move.Input != EVTGAttackInput::Charge && !Tree->Follow(Move.Id, EVTGAttackInput::Charge))
            Fed.Add(Move.Id.ToString());
    Say(FString::Printf(TEXT("%s: %scharge move %s (%s, type %s = %s x1 damage x2 posture), reachable from idle and %s"),
                        *Tree->GetName(), bApply ? TEXT("add ") : TEXT("would add "), Spec.Id, *Montage->GetName(), Spec.Type,
                        Spec.BaseType, *FString::Join(Fed, TEXT(","))));
    if (!bApply)
        return true;

    Backup(Tree);
    Tree->Modify();
    if (!Tree->FindType(FName(Spec.Type)))
    {
        FVTGAttackType& Type = Tree->AttackTypes.AddDefaulted_GetRef();
        Type.Name = FName(Spec.Type);
        Type.BaseType = FName(Spec.BaseType);
        Type.DamageScale = 1.f;
        Type.PostureScale = 2.f;
    }
    FVTGComboMove& Move = Tree->Moves.AddDefaulted_GetRef();
    Move.Id = Id;
    Move.Input = EVTGAttackInput::Charge;
    Move.Montage = Montage;
    Move.AttackType = FName(Spec.Type);
    Move.Next = Spec.Next;
    for (FVTGComboMove& Other : Tree->Moves)
        if (Other.Input != EVTGAttackInput::Charge && !Tree->Follow(Other.Id, EVTGAttackInput::Charge))
            Other.Next.Add(Id);
    Tree->Openers.AddUnique(Id);

    FVTGChargeSettings& Charge = Tree->Charge;
    Charge.bEnabled = true;
    Charge.bChargeDuringRightAttack = Spec.bChargeDuringRightAttack;
    UDataTable* Cues = Load<UDataTable>(ChargeCueTable);
    FillCue(Charge.StartCue, Cues, TEXT("ChargeStart"));
    FillCue(Charge.LoopCue, Cues, TEXT("ChargeLoop"));
    FillCue(Charge.ReadyCue, Cues, TEXT("ChargeReady"));
    FillCue(Charge.ReleaseCue, Cues, TEXT("ChargeRelease"));
    FillCue(Charge.ImpactCue, Cues, TEXT("ChargeImpact"));
    Tree->RefreshDerivedTypes();
    for (const FString& Problem : Tree->Validate())
        Say(FString::Printf(TEXT("%s: after adding the charge: %s"), *Tree->GetName(), *Problem));
    return Save(Tree);
}

/** The player's combat component watches LMB for holding: IA_Fire, filled in when empty. */
int32 WireChargeAction(bool bApply)
{
    auto* Blueprint = Load<UBlueprint>(PlayerBlueprint);
    auto* Action = Load<UInputAction>(ChargeActionPath);
    USCS_Node* Node = Blueprint ? Blueprint->SimpleConstructionScript->FindSCSNode(TEXT("Combat")) : nullptr;
    auto* Template = Node ? Cast<UVTGCombatComponent>(Node->ComponentTemplate) : nullptr;
    if (!Template || !Action)
    {
        Say(TEXT("charge: MISSING player Combat component or IA_Fire"));
        return 30;
    }
    if (Template->ChargeAction)
    {
        Say(FString::Printf(TEXT("charge: player watches %s"), *Template->ChargeAction->GetName()));
        return 0;
    }
    Say(FString::Printf(TEXT("charge: %swatch %s for holding"), bApply ? TEXT("") : TEXT("would "), *Action->GetName()));
    if (!bApply)
        return 0;
    Backup(Blueprint);
    Blueprint->Modify();
    Template->Modify();
    Template->ChargeAction = Action;
    FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
    FCompilerResultsLog Results;
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
    Say(FString::Printf(TEXT("charge: player compile errors=%d warnings=%d"), Results.NumErrors, Results.NumWarnings));
    if (Results.NumErrors || Blueprint->Status == BS_Error)
        return 31;
    return Save(Blueprint) ? 0 : 32;
}

int32 EnsureChargeAll(UVTGComboTree* Unarmed, UVTGComboTree* Hammered, bool bApply)
{
    int32 Problems = !EnsureChargeCueRows(bApply);
    // Fists: kick, kick and let go - the hold keeps counting through right attacks.
    Problems += !EnsureCharge(Unarmed, TEXT("/Game/Characters/Sa/Anm/Combat/"),
                              {TEXT("C01"), TEXT("FistFight/ANM_Sa_FightFist03_Inplace1_Montage"), TEXT("LeftCharged"),
                               TEXT("LeftHeavy"), {TEXT("R01")}, true},
                              bApply);
    // Hammer: a kick throws the charge away, and the swing in progress has to reach its Attack bar first.
    Problems += !EnsureCharge(Hammered, Hammer,
                              {TEXT("C01"), TEXT("Hammer_Attack_Infinite_1_Montage"), TEXT("HammerCharged"), TEXT("HammerHeavy"),
                               {TEXT("R01")}, false},
                              bApply);
    Problems += WireChargeAction(bApply) != 0;
    return Problems;
}
