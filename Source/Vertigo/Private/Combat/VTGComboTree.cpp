#include "Combat/VTGComboTree.h"

#include "Animation/AnimMontage.h"
#include "Combat/VTGActionWindowNotify.h"

const FVTGComboMove* UVTGComboTree::FindMove(FName Id) const
{
    return Id.IsNone() ? nullptr : Moves.FindByPredicate([Id](const FVTGComboMove& Move) { return Move.Id == Id; });
}

const FVTGComboMove* UVTGComboTree::Opener(EVTGAttackInput Input) const
{
    for (FName Id : Openers)
        if (const FVTGComboMove* Move = FindMove(Id); Move && Move->Input == Input)
            return Move;
    return nullptr;
}

const FVTGComboMove* UVTGComboTree::Follow(FName From, EVTGAttackInput Input) const
{
    if (const FVTGComboMove* Move = FindMove(From))
        for (FName Id : Move->Next)
            if (const FVTGComboMove* Candidate = FindMove(Id); Candidate && Candidate->Input == Input)
                return Candidate;
    return nullptr;
}

int32 UVTGComboTree::Depth(FName Id) const
{
    // Breadth-first from the openers: the shortest way in is the move's place in the chain.
    TMap<FName, int32> Seen;
    TArray<FName> Frontier;
    for (FName Opener : Openers)
        if (FindMove(Opener) && !Seen.Contains(Opener))
        {
            Seen.Add(Opener, 0);
            Frontier.Add(Opener);
        }
    for (int32 Index = 0; Index < Frontier.Num(); ++Index)
    {
        const int32 Here = Seen[Frontier[Index]];
        for (FName Next : FindMove(Frontier[Index])->Next)
            if (FindMove(Next) && !Seen.Contains(Next))
            {
                Seen.Add(Next, Here + 1);
                Frontier.Add(Next);
            }
    }
    const int32* Found = Seen.Find(Id);
    return Found ? *Found : -1;
}

bool UVTGComboTree::Contains(const UAnimMontage* Montage) const
{
    return Montage && Moves.ContainsByPredicate([Montage](const FVTGComboMove& Move) { return Move.Montage == Montage; });
}

bool UVTGComboTree::IsFinisher(FName Id) const
{
    const FVTGComboMove* Move = FindMove(Id);
    if (!Move)
        return false;
    for (FName Next : Move->Next)
        if (const FVTGComboMove* Candidate = FindMove(Next); Candidate && Candidate->Input == Move->Input)
            return false;
    return true;
}

namespace
{
bool IsInputString(const FString& Inputs)
{
    if (Inputs.IsEmpty())
        return false;
    EVTGAttackInput Unused;
    for (TCHAR Char : Inputs)
        if (!VTGCombat::InputOfLetter(Char, Unused))
            return false;
    return true;
}
} // namespace

const FVTGComboOverride* UVTGComboTree::OverrideFor(const FString& Inputs) const
{
    // Anchored at the chain start and exact: "LRL" means left, right, left from idle and nothing else.
    // Validate refuses two enabled entries for one sequence, so the first match is the only one.
    for (const FVTGComboOverride& Override : Overrides)
        if (Override.bEnabled && Override.Inputs.Equals(Inputs, ESearchCase::IgnoreCase))
            return &Override;
    return nullptr;
}

const FVTGAttackType* UVTGComboTree::FindType(FName Name) const
{
    return Name.IsNone() ? nullptr
                         : AttackTypes.FindByPredicate([Name](const FVTGAttackType& Type) { return Type.Name == Name; });
}

const FVTGAttackType* UVTGComboTree::TypeFor(const UAnimMontage* Montage, FName Fallback) const
{
    // The animation decides: whichever move owns this montage says how hard it hits.
    for (const FVTGComboMove& Move : Moves)
        if (Montage && Move.Montage == Montage && !Move.AttackType.IsNone())
            return FindType(Move.AttackType);
    return FindType(Fallback);
}

bool UVTGComboTree::Resolve(FName From, const FString& Inputs, FVTGComboStep& Out) const
{
    Out = FVTGComboStep();
    EVTGAttackInput Input = EVTGAttackInput::Left;
    if (!IsInputString(Inputs) || !VTGCombat::InputOfLetter(Inputs[Inputs.Len() - 1], Input))
        return false;

    // 1. the override for exactly this sequence; 2. the default rule; 3. nothing.
    const FVTGComboOverride* Override = OverrideFor(Inputs);
    if (Override && Override->bBlock)
        return false;
    const FVTGComboMove* Default = From.IsNone() ? Opener(Input) : Follow(From, Input);
    const FVTGComboMove* Move = Override && !Override->Move.IsNone() ? FindMove(Override->Move) : Default;
    if (!Move)
        return false;
    Out.Move = Move;
    Out.Override = Override;
    Out.Montage = Override && Override->Montage ? Override->Montage.Get() : Move->Montage.Get();
    if (!Out.Montage)
        return false;
    Out.PlayRate = Override && Override->PlayRate > 0.f ? Override->PlayRate : Move->PlayRate;
    Out.BlendIn = Override ? Override->BlendIn : -1.f;
    // A move playing its own montage hits with its own type. Only a borrowed montage asks who owns
    // it - which is what lets the charge move reuse a finisher's animation with a type of its own.
    Out.Type = Override && !Override->AttackType.IsNone() ? FindType(Override->AttackType)
               : Out.Montage == Move->Montage             ? FindType(Move->AttackType)
                                                          : TypeFor(Out.Montage, Move->AttackType);
    Out.Lap = Lap(Inputs);
    Out.Scale = ScaleForLap(Out.Lap);
    return true;
}

TArray<FVTGComboStep> UVTGComboTree::ResolveSequence(const FString& Inputs) const
{
    TArray<FVTGComboStep> Steps;
    FName From = NAME_None;
    for (int32 Count = 1; Count <= Inputs.Len(); ++Count)
    {
        FVTGComboStep Step;
        if (!Resolve(From, Inputs.Left(Count), Step))
            break;
        From = Step.Move->Id;
        Steps.Add(Step);
    }
    return Steps;
}

int32 UVTGComboTree::Lap(const FString& Inputs)
{
    // For every pattern length, how far back the end of the chain keeps repeating it. A pattern only
    // counts once it has gone round twice; the answer is the lap the last press is in, for whichever
    // pattern has gone round most. "LRLRLRL" -> LR, lap 4. "LLLRRLLL" -> LLLRR only 1.6 laps, so 1.
    // One button pressed again and again is that button's own chain, which its finisher already ends:
    // patterns start at two presses, or LLL alone would count as three laps.
    const FString Upper = Inputs.ToUpper();
    const int32 Length = Upper.Len();
    int32 Best = 1;
    for (int32 Period = 2; Period * 2 <= Length; ++Period)
    {
        int32 Run = 0;
        for (int32 Index = Length - 1; Index - Period >= 0 && Upper[Index] == Upper[Index - Period]; --Index)
            ++Run;
        const int32 Repeating = Run + Period;
        if (Repeating >= Period * 2)
            Best = FMath::Max(Best, (Repeating + Period - 1) / Period);
    }
    return Best;
}

float UVTGComboTree::ScaleForLap(int32 InLap) const
{
    if (!bRepetitionDecay || InLap <= FreeLaps)
        return 1.f;
    return FMath::Max(DecayFloor, FMath::Pow(DecayPerLap, float(InLap - FreeLaps)));
}

TArray<FString> UVTGComboTree::Validate() const
{
    TArray<FString> Problems;
    TSet<FName> Ids;
    for (const FVTGComboMove& Move : Moves)
    {
        if (Move.Id.IsNone())
            Problems.Add(TEXT("a move has no Id"));
        else if (Ids.Contains(Move.Id))
            Problems.Add(FString::Printf(TEXT("%s: Id used twice"), *Move.Id.ToString()));
        Ids.Add(Move.Id);
        if (!Move.Montage)
            Problems.Add(FString::Printf(TEXT("%s: no montage"), *Move.Id.ToString()));
        else
        {
            float Start = 0.f, End = 0.f;
            // Without an Attack bar the chain can never continue; without Buffer every early press is lost.
            if (!UVTGActionWindowNotify::FindWindow(Move.Montage, EVTGActionWindow::Attack, Start, End))
                Problems.Add(FString::Printf(TEXT("%s: %s has no Attack window"), *Move.Id.ToString(),
                                             *Move.Montage->GetName()));
            if (!UVTGActionWindowNotify::FindWindow(Move.Montage, EVTGActionWindow::Buffer, Start, End))
                Problems.Add(FString::Printf(TEXT("%s: %s has no Buffer window"), *Move.Id.ToString(),
                                             *Move.Montage->GetName()));
        }
        TArray<EVTGAttackInput, TInlineAllocator<2>> Inputs;
        for (FName Next : Move.Next)
        {
            const FVTGComboMove* Target = FindMove(Next);
            if (!Target)
                Problems.Add(FString::Printf(TEXT("%s: Next '%s' is not a move"), *Move.Id.ToString(),
                                             *Next.ToString()));
            else if (Inputs.Contains(Target->Input))
                Problems.Add(FString::Printf(TEXT("%s: two Next entries for the same button; only the first is ever used"),
                                             *Move.Id.ToString()));
            else
                Inputs.Add(Target->Input);
        }
    }
    for (FName Opener : Openers)
        if (!FindMove(Opener))
            Problems.Add(FString::Printf(TEXT("opener '%s' is not a move"), *Opener.ToString()));
    for (const FVTGComboMove& Move : Moves)
        if (!Move.Id.IsNone() && Depth(Move.Id) < 0)
            Problems.Add(FString::Printf(TEXT("%s: unreachable from any opener"), *Move.Id.ToString()));

    // Attack types: one row per name, and every move says which one it is.
    TSet<FName> Types;
    for (const FVTGAttackType& Type : AttackTypes)
    {
        if (Type.Name.IsNone())
            Problems.Add(TEXT("an attack type has no Name"));
        else if (Types.Contains(Type.Name))
            Problems.Add(FString::Printf(TEXT("attack type %s defined twice"), *Type.Name.ToString()));
        Types.Add(Type.Name);
    }
    for (const FVTGComboMove& Move : Moves)
        if (!FindType(Move.AttackType))
            Problems.Add(FString::Printf(TEXT("%s: attack type '%s' is not in AttackTypes"), *Move.Id.ToString(),
                                         *Move.AttackType.ToString()));
    for (const FVTGAttackType& Type : AttackTypes)
    {
        if (Type.BaseType.IsNone())
            continue;
        const FVTGAttackType* Base = FindType(Type.BaseType);
        if (!Base || Base == &Type)
            Problems.Add(FString::Printf(TEXT("attack type %s: BaseType '%s' is not another row of AttackTypes"),
                                         *Type.Name.ToString(), *Type.BaseType.ToString()));
        else if (!Base->BaseType.IsNone())
            Problems.Add(FString::Printf(TEXT("attack type %s: BaseType %s is itself derived; derive from a row with numbers"),
                                         *Type.Name.ToString(), *Base->BaseType.ToString()));
    }

    // Charge: switched on means there is something to release into, from idle at least.
    const bool bHasCharge = Moves.ContainsByPredicate([](const FVTGComboMove& Move) { return Move.Input == EVTGAttackInput::Charge; });
    if (Charge.bEnabled && !Opener(EVTGAttackInput::Charge))
        Problems.Add(TEXT("Charge is enabled but no opener has Input = Charge: a full charge from idle would do nothing"));
    if (!Charge.bEnabled && bHasCharge)
        Problems.Add(TEXT("there are Charge moves but Charge is not enabled: they can never play"));

    // Overrides: well formed, pointing at real things, and never two live answers for one sequence.
    TMap<FString, int32> Live;
    for (int32 Index = 0; Index < Overrides.Num(); ++Index)
    {
        const FVTGComboOverride& Override = Overrides[Index];
        const FString Label = FString::Printf(TEXT("override %d '%s'"), Index, *Override.Inputs);
        if (!IsInputString(Override.Inputs))
            Problems.Add(Label + TEXT(": Inputs must be L, R and C only"));
        if (!Override.Move.IsNone() && !FindMove(Override.Move))
            Problems.Add(Label + FString::Printf(TEXT(": Move '%s' is not a move"), *Override.Move.ToString()));
        if (!Override.AttackType.IsNone() && !FindType(Override.AttackType))
            Problems.Add(Label + FString::Printf(TEXT(": attack type '%s' is not in AttackTypes"), *Override.AttackType.ToString()));
        if (Override.Montage && !Contains(Override.Montage) && Override.AttackType.IsNone())
            Problems.Add(Label + TEXT(": its montage belongs to no move, so it needs an AttackType"));
        if (!Override.bEnabled)
            continue;
        const FString Key = Override.Inputs.ToUpper();
        if (const int32* Earlier = Live.Find(Key))
            Problems.Add(Label + FString::Printf(TEXT(": conflicts with override %d - two enabled entries for one sequence"), *Earlier));
        else
            Live.Add(Key, Index);
    }
    return Problems;
}

TArray<FString> UVTGComboTree::Warnings() const
{
    TArray<FString> Out;
    for (int32 Index = 0; Index < Overrides.Num(); ++Index)
    {
        const FVTGComboOverride& Override = Overrides[Index];
        if (!Override.bEnabled || Override.bBlock || Override.Inputs.IsEmpty())
            continue;
        const FString Label = FString::Printf(TEXT("override %d '%s'"), Index, *Override.Inputs);
        // Can it ever be reached? Every press before it has to resolve.
        const TArray<FVTGComboStep> Before = ResolveSequence(Override.Inputs.LeftChop(1));
        if (Before.Num() != Override.Inputs.Len() - 1)
        {
            Out.Add(Label + TEXT(": never reached - the presses before it do not chain"));
            continue;
        }
        FVTGComboStep Step;
        if (!Resolve(Before.Num() ? Before.Last().Move->Id : NAME_None, Override.Inputs, Step))
            continue;
        // A light step wearing a finisher's animation can be cancelled like a light: probably not meant.
        for (const FVTGComboMove& Owner : Moves)
            if (Owner.Montage == Step.Montage && IsFinisher(Owner.Id) && !IsFinisher(Step.Move->Id))
                Out.Add(Label + FString::Printf(TEXT(": plays %s's finisher animation but counts as %s; set Move to a finisher"),
                                                *Owner.Id.ToString(), *Step.Move->Id.ToString()));
    }
    return Out;
}

void UVTGComboTree::RefreshDerivedTypes()
{
    // Copied from the base, never chained: Validate refuses a base that is itself derived, so one pass is exact.
    for (FVTGAttackType& Type : AttackTypes)
    {
        Type.bDerived = false;
        if (Type.BaseType.IsNone() || Type.BaseType == Type.Name)
            continue;
        const FVTGAttackType* Base = FindType(Type.BaseType);
        if (!Base || !Base->BaseType.IsNone())
            continue;
        Type.bDerived = true;
        Type.Damage = Base->Damage * Type.DamageScale;
        Type.Posture = Base->Posture * Type.PostureScale;
        Type.HitStop = Base->HitStop;
        Type.Radius = Base->Radius;
    }
}

void UVTGComboTree::PostLoad()
{
    Super::PostLoad();
    RefreshDerivedTypes();
}

void UVTGComboTree::PreSave(FObjectPreSaveContext SaveContext)
{
    RefreshDerivedTypes();
    Super::PreSave(SaveContext);
}

#if WITH_EDITOR
void UVTGComboTree::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
    Super::PostEditChangeProperty(Event);
    RefreshDerivedTypes();
    for (const FString& Problem : Validate())
        UE_LOG(LogTemp, Warning, TEXT("[VTGCombo] %s: %s"), *GetName(), *Problem);
    for (const FString& Warning : Warnings())
        UE_LOG(LogTemp, Display, TEXT("[VTGCombo] %s: note: %s"), *GetName(), *Warning);
}
#endif
