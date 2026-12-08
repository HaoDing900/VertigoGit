// =================================================================================================
//  The weapon she is holding: a second tree, a button to change between them, and what she owns
//
//  Included into VTGComboCommandlet.cpp's VTGCombo namespace, so it uses the same Load / Backup /
//  Save / Say helpers and the same report. Everything here is additive and idempotent: it fills in
//  what is missing and never writes over a number somebody tuned.
// =================================================================================================

/**
 * Where a hammer's head is, as a socket on the hammer's own mesh.
 *
 * It cannot be a socket on her skeleton: each level hands her a different hammer, and a head is a
 * different distance from the hand on each of them. So the mesh carries the answer, every hammer has
 * a socket of the same name, and the impact bar names that socket (UVTGHitEffectNotify::StrikePoint
 * looks on her skeleton first, then on what she is carrying).
 *
 * First authored from the mesh itself: along its longest axis, the end whose cross-section is wider
 * is the head rather than the handle. The numbers are printed, and a socket that already exists is
 * left exactly as it is - including one dragged into place by hand.
 */
bool EnsureHeadSocket(UStaticMesh* Mesh, bool bApply)
{
    if (!Mesh)
        return false;
    for (const UStaticMeshSocket* Socket : Mesh->Sockets)
        if (Socket && Socket->SocketName == FName(HammerHeadSocket))
        {
            Say(FString::Printf(TEXT("%s: head socket already at %s"), *Mesh->GetName(), *Socket->RelativeLocation.ToString()));
            return true;
        }
    const FStaticMeshRenderData* Render = Mesh->GetRenderData();
    if (!Render || Render->LODResources.IsEmpty())
    {
        Say(FString::Printf(TEXT("%s: no render data - cannot place a head socket"), *Mesh->GetName()));
        return false;
    }
    const FPositionVertexBuffer& Positions = Render->LODResources[0].VertexBuffers.PositionVertexBuffer;
    const uint32 Count = Positions.GetNumVertices();
    if (Count < 8)
    {
        Say(FString::Printf(TEXT("%s: only %u vertices - cannot place a head socket"), *Mesh->GetName(), Count));
        return false;
    }
    const FBox Bounds = Mesh->GetBoundingBox();
    const FVector Extent = Bounds.GetExtent();
    const int32 Axis = Extent.X >= Extent.Y && Extent.X >= Extent.Z ? 0 : Extent.Y >= Extent.Z ? 1 : 2;
    const double Low = Bounds.Min[Axis], High = Bounds.Max[Axis], Span = FMath::Max(KINDA_SMALL_NUMBER, High - Low);

    // How wide the shape is at each end: the mean distance from the long axis over the outer sixth.
    double Width[2] = {0., 0.};
    int32 Samples[2] = {0, 0};
    FVector Sum[2] = {FVector::ZeroVector, FVector::ZeroVector};
    for (uint32 Index = 0; Index < Count; ++Index)
    {
        const FVector At(Positions.VertexPosition(Index));
        const double Along = (At[Axis] - Low) / Span;
        const int32 End = Along <= 1. / 6. ? 0 : Along >= 5. / 6. ? 1 : INDEX_NONE;
        if (End == INDEX_NONE)
            continue;
        FVector Across = At - Bounds.GetCenter();
        Across[Axis] = 0.;
        Width[End] += Across.Size();
        Sum[End] += At;
        ++Samples[End];
    }
    if (!Samples[0] || !Samples[1])
    {
        Say(FString::Printf(TEXT("%s: could not sample both ends"), *Mesh->GetName()));
        return false;
    }
    const int32 Head = (Width[0] / Samples[0]) >= (Width[1] / Samples[1]) ? 0 : 1;
    const FVector At = Sum[Head] / double(Samples[Head]);
    Say(FString::Printf(TEXT("%s: axis=%d thick ends %.1f / %.1f -> head at %s"), *Mesh->GetName(), Axis,
                        Width[0] / Samples[0], Width[1] / Samples[1], *At.ToString()));
    if (!bApply)
    {
        Say(FString::Printf(TEXT("%s: would add socket %s"), *Mesh->GetName(), HammerHeadSocket));
        return true;
    }
    Backup(Mesh);
    Mesh->Modify();
    auto* Socket = NewObject<UStaticMeshSocket>(Mesh);
    Socket->SetFlags(RF_Transactional);
    Socket->SocketName = FName(HammerHeadSocket);
    Socket->RelativeLocation = At;
    Mesh->AddSocket(Socket);
    Mesh->PostEditChange();
    return Save(Mesh);
}

/** Every melee weapon mesh the player's own WeaponDataMap names gets the same head socket. */
void EnsureHammerHeadSocket(bool bApply)
{
    auto* Blueprint = Load<UBlueprint>(PlayerBlueprint);
    UClass* Class = Blueprint ? Blueprint->GeneratedClass.Get() : nullptr;
    UObject* Defaults = Class ? Class->GetDefaultObject() : nullptr;
    auto* Map = Class ? FindFProperty<FMapProperty>(Class, TEXT("WeaponDataMap")) : nullptr;
    auto* Value = Map ? CastField<FStructProperty>(Map->ValueProp) : nullptr;
    auto* Key = Map ? CastField<FNumericProperty>(Map->KeyProp) : nullptr;
    if (!Defaults || !Value || !Key)
    {
        Say(TEXT("head socket: no WeaponDataMap on the player"));
        return;
    }
    FScriptMapHelper Entries(Map, Map->ContainerPtrToValuePtr<void>(Defaults));
    for (int32 Index = 0; Index < Entries.GetMaxIndex(); ++Index)
    {
        if (!Entries.IsValidIndex(Index) || Key->GetSignedIntPropertyValue(Entries.GetKeyPtr(Index)) == 0)
            continue;
        for (TFieldIterator<FObjectPropertyBase> It(Value->Struct); It; ++It)
            if (It->PropertyClass && It->PropertyClass->IsChildOf(UStaticMesh::StaticClass()))
                EnsureHeadSocket(Cast<UStaticMesh>(It->GetObjectPropertyValue(It->ContainerPtrToValuePtr<void>(
                                     Entries.GetValuePtr(Index)))),
                                 bApply);
    }
}

/**
 * Moves and attack types a tree is missing, added without touching the ones it has. This is how a
 * weapon gains a button it never had (the hammer gaining the kick) on a tree somebody has been
 * tuning - rebuilding it from the spec would throw those numbers away.
 *
 * A new attack type starts as the same-named row of From (the kick hits for what the kick hits), or
 * at the struct's own defaults when there is no such row.
 */
bool AddMissingMoves(UVTGComboTree* Tree, const TArray<FMoveSpec>& Specs, const TCHAR* Root, const UVTGComboTree* From,
                     bool bApply)
{
    if (!Tree)
        return false;
    bool bChanged = false;
    for (const FMoveSpec& Spec : Specs)
    {
        if (Tree->Moves.ContainsByPredicate([&](const FVTGComboMove& M) { return M.Id == FName(Spec.Id); }))
            continue;
        UAnimMontage* Montage = Load<UAnimMontage>(MontagePath(Root, Spec.Montage));
        if (!Montage)
        {
            Say(FString::Printf(TEXT("%s: MISSING montage for new move %s"), *Tree->GetName(), Spec.Id));
            return false;
        }
        Say(FString::Printf(TEXT("%s: %smove %s (%s) -> %s"), *Tree->GetName(), bApply ? TEXT("add ") : TEXT("would add "),
                            Spec.Id, *Montage->GetName(), *FString::JoinBy(Spec.Next, TEXT(","), [](FName N) { return N.ToString(); })));
        bChanged = true;
        if (!bApply)
            continue;
        FVTGComboMove& Move = Tree->Moves.AddDefaulted_GetRef();
        Move.Id = Spec.Id;
        Move.Input = Spec.Input;
        Move.Montage = Montage;
        Move.Next = Spec.Next;
        Move.AttackType = Spec.Type;
    }
    for (const FMoveSpec& Spec : Specs)
    {
        if (!*Spec.Type || Tree->FindType(FName(Spec.Type)))
            continue;
        FVTGAttackType Type;
        if (const FVTGAttackType* Source = From ? From->FindType(FName(Spec.Type)) : nullptr)
            Type = *Source;
        Type.Name = FName(Spec.Type);
        Say(FString::Printf(TEXT("%s: %sattack type %s = %.1f damage, %.2fs hit stop, %.0f posture%s"), *Tree->GetName(),
                            bApply ? TEXT("add ") : TEXT("would add "), Spec.Type, Type.Damage, Type.HitStop, Type.Posture,
                            From && From->FindType(FName(Spec.Type)) ? TEXT(" (as the unarmed row)") : TEXT("")));
        bChanged = true;
        if (bApply)
            Tree->AttackTypes.Add(Type);
    }
    // An opener for every button the tree now answers to, or that button does nothing from idle.
    TSet<EVTGAttackInput> Opened;
    for (const FMoveSpec& Spec : Specs)
        if (Spec.Next.Num() && !Tree->Opener(Spec.Input) && !Opened.Contains(Spec.Input) &&
            !Tree->Openers.ContainsByPredicate([&](FName Id) { return Id == FName(Spec.Id); }))
        {
            Opened.Add(Spec.Input);
            Say(FString::Printf(TEXT("%s: %sopener %s"), *Tree->GetName(), bApply ? TEXT("add ") : TEXT("would add "), Spec.Id));
            bChanged = true;
            if (bApply)
                Tree->Openers.Add(FName(Spec.Id));
        }
    if (bChanged && bApply)
    {
        Backup(Tree);
        Tree->Modify();
        return Save(Tree);
    }
    return true;
}

// =================================================================================================
//  The switch button
// =================================================================================================

inline const TCHAR* SwitchAction = TEXT("/Game/ThirdPerson/Input/Actions/IA_SwitchWeapon");

UInputAction* EnsureSwitchAction(bool bApply)
{
    if (auto* Existing = Load<UInputAction>(SwitchAction))
        return Existing;
    if (!bApply)
    {
        Say(FString::Printf(TEXT("would create %s"), SwitchAction));
        return nullptr;
    }
    UPackage* Package = CreatePackage(SwitchAction);
    auto* Action = NewObject<UInputAction>(Package, *FPackageName::GetShortName(SwitchAction), RF_Public | RF_Standalone);
    Action->ValueType = EInputActionValueType::Boolean;
    FAssetRegistryModule::AssetCreated(Action);
    Save(Action);
    return Action;
}

/**
 * E changes weapon. Anything else already on E is reported and nothing is written: two actions on one
 * key is the kind of fault that only shows up as "sometimes it interacts instead", so it is refused
 * rather than guessed at.
 */
void EnsureSwitchKey(UInputAction* Action, bool bApply)
{
    auto* Context = Load<UInputMappingContext>(InputContext);
    if (!Context)
    {
        Say(FString::Printf(TEXT("MISSING %s"), InputContext));
        return;
    }
    for (const FEnhancedActionKeyMapping& Mapping : Context->GetMappings())
        if (Mapping.Key == EKeys::E)
        {
            if (Action && Mapping.Action == Action)
                return;
            Say(FString::Printf(TEXT("switch key: REFUSED - E is already %s in %s"), *GetNameSafe(Mapping.Action.Get()),
                                *Context->GetName()));
            return;
        }
    if (!Action)
    {
        Say(FString::Printf(TEXT("switch key: E is free in %s (%d mappings)"), *Context->GetName(), Context->GetMappings().Num()));
        return;
    }
    if (!bApply)
    {
        Say(TEXT("would map E -> IA_SwitchWeapon"));
        return;
    }
    Backup(Context);
    Context->Modify();
    Context->MapKey(Action, EKeys::E);
    Save(Context);
    Say(TEXT("switch key: E -> IA_SwitchWeapon"));
}

// =================================================================================================
//  What she owns, and what a save remembers
// =================================================================================================

/**
 * The owned-weapons mask on the player, and the SaveGame tick on it and on the weapon in hand.
 *
 * Without the tick the save keeps neither: a checkpoint taken holding the hammer comes back holding
 * her fists, and the hammer she picked up is gone with the actor she picked it up from - unreachable
 * for the rest of the level. The mask is an integer, one bit per E_MeleeType value.
 */
int32 EnsureOwnedVariable(bool bApply)
{
    auto* Blueprint = Load<UBlueprint>(PlayerBlueprint);
    if (!Blueprint)
        return 30;
    const FName Owned = GetDefault<UVTGCombatComponent>()->OwnedWeaponsVariable;
    const FName Held = GetDefault<UVTGCombatComponent>()->WeaponVariable;
    const bool bHasOwned = Blueprint->NewVariables.ContainsByPredicate([&](const FBPVariableDescription& V) { return V.VarName == Owned; });
    TArray<FName> NeedSave;
    for (FName Name : {Owned, Held})
    {
        const FBPVariableDescription* Found =
            Blueprint->NewVariables.FindByPredicate([&](const FBPVariableDescription& V) { return V.VarName == Name; });
        // Said out loud for both: a weapon that is not saved is the difference between a checkpoint
        // that comes back holding the hammer and one that comes back empty-handed, with the hammer
        // she picked it up from already destroyed. Silence here would hide exactly that.
        Say(FString::Printf(TEXT("player: %s %s"), *Name.ToString(),
                            !Found ? TEXT("is NOT a Blueprint variable - cannot be saved")
                            : (Found->PropertyFlags & CPF_SaveGame) ? TEXT("is saved")
                                                                    : TEXT("is NOT saved")));
        if (Found && !(Found->PropertyFlags & CPF_SaveGame))
            NeedSave.Add(Name);
    }
    if (bHasOwned && NeedSave.IsEmpty())
        return 0;
    Say(FString::Printf(TEXT("player: %s%s%s"), bApply ? TEXT("") : TEXT("would "),
                        bHasOwned ? TEXT("") : *FString::Printf(TEXT("add %s; "), *Owned.ToString()),
                        NeedSave.IsEmpty() ? TEXT("")
                                           : *FString::Printf(TEXT("tick SaveGame on %s"),
                                                              *FString::JoinBy(NeedSave, TEXT(", "), [](FName N) { return N.ToString(); }))));
    if (!bApply)
        return 0;
    Backup(Blueprint);
    Blueprint->Modify();
    if (!bHasOwned)
    {
        const FEdGraphPinType Integer(UEdGraphSchema_K2::PC_Int, NAME_None, nullptr, EPinContainerType::None, false,
                                      FEdGraphTerminalType());
        if (!FBlueprintEditorUtils::AddMemberVariable(Blueprint, Owned, Integer, TEXT("0")))
        {
            Say(FString::Printf(TEXT("player: could not add %s"), *Owned.ToString()));
            return 31;
        }
        for (FBPVariableDescription& Variable : Blueprint->NewVariables)
            if (Variable.VarName == Owned)
            {
                Variable.Category = FText::FromString(TEXT("Combat"));
                Variable.FriendlyName = TEXT("Owned Melee Mask");
                Variable.SetMetaData(TEXT("tooltip"),
                                     TEXT("One bit per E_MeleeType value she has picked up in this level (fists are always "
                                          "owned, so bit 0 is unused). The switch button moves between the bits that are set. "
                                          "Written by UVTGCombatComponent; a pickup only has to equip."));
            }
    }
    for (FBPVariableDescription& Variable : Blueprint->NewVariables)
        if (Variable.VarName == Owned || Variable.VarName == Held)
            Variable.PropertyFlags |= CPF_SaveGame;
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FCompilerResultsLog Results;
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
    Say(FString::Printf(TEXT("player variables: compile errors=%d warnings=%d"), Results.NumErrors, Results.NumWarnings));
    if (Results.NumErrors || Blueprint->Status == BS_Error)
        return 32;
    return Save(Blueprint) ? 0 : 33;
}

/**
 * The hit search reads its radius from the attack playing, keeping whatever the Blueprint fed it as
 * the value to fall back on. So nothing reaches differently until an attack type is given a radius,
 * and from then on reach is edited next to damage instead of in a graph.
 */
int32 WireAttackRadius(bool bApply)
{
    auto* Blueprint = Load<UBlueprint>(PlayerBlueprint);
    UK2Node_CustomEvent* Event = Blueprint ? FindEventNode(Blueprint, TEXT("DealPunchDmg")) : nullptr;
    if (!Event)
    {
        Say(TEXT("attack radius: no DealPunchDmg event"));
        return 34;
    }
    UK2Node_CallFunction* Search = nullptr;
    TSet<UEdGraphNode*> Seen;
    TArray<UEdGraphNode*> Queue{Event};
    while (Queue.Num() && Seen.Num() < 80)
    {
        UEdGraphNode* Node = Queue.Pop();
        if (Seen.Contains(Node))
            continue;
        Seen.Add(Node);
        if (auto* Call = Cast<UK2Node_CallFunction>(Node); Call && Call->FunctionReference.GetMemberName() == TEXT("FindMeleeTargets"))
            Search = Call;
        for (UEdGraphPin* Pin : Node->Pins)
            if (Pin->Direction == EGPD_Output && Pin->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec)
                for (UEdGraphPin* Linked : Pin->LinkedTo)
                    Queue.Add(Linked->GetOwningNode());
    }
    UEdGraphPin* Radius = Search ? ValueEntry(Search->FindPin(TEXT("Radius"))) : nullptr;
    if (!Radius)
    {
        Say(TEXT("attack radius: REFUSED - no FindMeleeTargets Radius pin under DealPunchDmg"));
        return 35;
    }
    if (FedBy(Radius, TEXT("GetAttackRadius")))
        return 0;
    Say(FString::Printf(TEXT("attack radius: %sroute the hit radius through the attack type (was %s)"),
                        bApply ? TEXT("") : TEXT("would "),
                        Radius->LinkedTo.Num() ? *Describe(Radius->LinkedTo[0]->GetOwningNode()) : *Radius->DefaultValue));
    if (!bApply)
        return 0;
    Backup(Blueprint);
    Blueprint->Modify();
    const UEdGraphSchema_K2* Schema = GetDefault<UEdGraphSchema_K2>();
    UEdGraphNode* Owner = Radius->GetOwningNode();
    UEdGraph* Graph = Owner->GetGraph();
    auto* Call = NewObject<UK2Node_CallFunction>(Graph);
    Graph->AddNode(Call, false, false);
    Call->CreateNewGuid();
    Call->PostPlacedNewNode();
    Call->SetFromFunction(UVTGCombatStatics::StaticClass()->FindFunctionByName(TEXT("GetAttackRadius")));
    Call->AllocateDefaultPins();
    Call->NodePosX = Owner->NodePosX - 340;
    Call->NodePosY = Owner->NodePosY + 230;
    Call->NodeComment = Marker + TEXT(": the attack type's Radius, or this value when it has none");
    Call->bCommentBubbleVisible = true;
    UEdGraphPin* Fallback = Call->FindPin(TEXT("Fallback"));
    if (!Fallback)
    {
        Say(TEXT("attack radius: GetAttackRadius has no Fallback pin"));
        return 36;
    }
    // Keep what fed the pin, as the fallback: a link is moved across, a typed-in number copied.
    if (Radius->LinkedTo.Num() == 1)
    {
        UEdGraphPin* Source = Radius->LinkedTo[0];
        Radius->BreakAllPinLinks(true);
        if (!Schema->TryCreateConnection(Source, Fallback))
        {
            Say(TEXT("attack radius: could not move the old radius onto Fallback"));
            return 37;
        }
    }
    else
    {
        Fallback->DefaultValue = Radius->DefaultValue.IsEmpty() ? TEXT("0") : Radius->DefaultValue;
        Radius->BreakAllPinLinks(true);
    }
    if (!Schema->TryCreateConnection(Call->GetReturnValuePin(), Radius))
    {
        Say(TEXT("attack radius: could not connect GetAttackRadius"));
        return 38;
    }
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FCompilerResultsLog Results;
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
    Say(FString::Printf(TEXT("attack radius: compile errors=%d warnings=%d"), Results.NumErrors, Results.NumWarnings));
    if (Results.NumErrors || Blueprint->Status == BS_Error)
        return 39;
    return Save(Blueprint) ? 0 : 40;
}

/** The switch action on the combat component, filled only when nobody has chosen one by hand. */
void WireSwitchAction(UInputAction* Action, bool bApply)
{
    auto* Blueprint = Load<UBlueprint>(PlayerBlueprint);
    USCS_Node* Node = Blueprint ? Blueprint->SimpleConstructionScript->FindSCSNode(TEXT("Combat")) : nullptr;
    auto* Template = Node ? Cast<UVTGCombatComponent>(Node->ComponentTemplate) : nullptr;
    if (!Template || !Action || Template->SwitchWeaponAction == Action)
        return;
    if (Template->SwitchWeaponAction)
    {
        Say(FString::Printf(TEXT("switch action: left as %s"), *GetNameSafe(Template->SwitchWeaponAction.Get())));
        return;
    }
    if (!bApply)
    {
        Say(TEXT("would set the combat component's Switch Weapon Action"));
        return;
    }
    Backup(Blueprint);
    Blueprint->Modify();
    Template->SwitchWeaponAction = Action;
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FCompilerResultsLog Results;
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
    if (!Results.NumErrors && Blueprint->Status != BS_Error)
        Save(Blueprint);
    Say(FString::Printf(TEXT("switch action: set on the component (errors=%d)"), Results.NumErrors));
}

/** The HUD's own copy of the switch action, so the dial shows the key it is actually on. */
void WireSwitchHint(UInputAction* Action, bool bApply)
{
    auto* Blueprint = Load<UBlueprint>(TEXT("/Game/Blueprints/Widget/WBP_Action"));
    auto* Default = Blueprint && Blueprint->GeneratedClass ? Cast<UVTGActionHUD>(Blueprint->GeneratedClass->GetDefaultObject()) : nullptr;
    if (!Default || !Action || Default->SwitchWeaponAction == Action)
    {
        if (!Default)
            Say(TEXT("switch hint: WBP_Action is not a UVTGActionHUD"));
        return;
    }
    if (!bApply)
    {
        Say(TEXT("would set WBP_Action's Switch Weapon Action"));
        return;
    }
    Backup(Blueprint);
    Blueprint->Modify();
    Default->SwitchWeaponAction = Action;
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FCompilerResultsLog Results;
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
    if (!Results.NumErrors && Blueprint->Status != BS_Error)
        Save(Blueprint);
    Say(FString::Printf(TEXT("switch hint: set on WBP_Action (errors=%d)"), Results.NumErrors));
}
