#pragma once

#include "Combat/VTGComboTree.h"
#include "CoreMinimal.h"

/**
 * The combo list: every legal input sequence, read off a tree through the same resolver the game
 * uses, so the list can never disagree with play. Used by the generated registry and -Resolve.
 */
namespace VTGComboList
{
/** One input sequence, resolved. */
struct FRow
{
    FString Inputs;
    bool bLegal = false;
    FString Logical;  // "L01 > R01 > L01"
    FString Played;   // "L01 > R01 > L02*" (* = an override changed what plays or what it counts as)
    bool bOverride = false;
    bool bFinisher = false; // the last move ends its button's chain
    FString AllowedNext;    // "L/R/C", "R", "—"
    int32 Lap = 1;
    float Scale = 1.f;
};

inline FString PlayedLabel(const UVTGComboTree& Tree, const FVTGComboStep& Step)
{
    for (const FVTGComboMove& Move : Tree.Moves)
        if (Move.Montage == Step.Montage)
            return Move.Id.ToString();
    return GetNameSafe(Step.Montage);
}

inline FRow Describe(const UVTGComboTree& Tree, const FString& Inputs)
{
    FRow Row;
    Row.Inputs = Inputs.ToUpper();
    const TArray<FVTGComboStep> Steps = Tree.ResolveSequence(Row.Inputs);
    Row.bLegal = Steps.Num() == Row.Inputs.Len() && Steps.Num() > 0;
    for (const FVTGComboStep& Step : Steps)
    {
        Row.Logical += (Row.Logical.IsEmpty() ? TEXT("") : TEXT(" > ")) + Step.Move->Id.ToString();
        Row.Played += (Row.Played.IsEmpty() ? TEXT("") : TEXT(" > ")) + PlayedLabel(Tree, Step) +
                      (Step.Override ? TEXT("*") : TEXT(""));
        Row.bOverride |= Step.Override != nullptr;
    }
    if (!Row.bLegal)
        return Row;
    const FVTGComboStep& Last = Steps.Last();
    Row.bFinisher = Tree.IsFinisher(Last.Move->Id);
    Row.Lap = Last.Lap;
    Row.Scale = Last.Scale;
    FVTGComboStep Probe;
    for (const TCHAR* Key : {TEXT("L"), TEXT("R"), TEXT("C")})
        if (Tree.Resolve(Last.Move->Id, Row.Inputs + Key, Probe))
            Row.AllowedNext += (Row.AllowedNext.IsEmpty() ? TEXT("") : TEXT("/")) + FString(Key);
    if (Row.AllowedNext.IsEmpty())
        Row.AllowedNext = TEXT("—");
    return Row;
}

/** Every legal sequence of 1..MaxLength presses, shortest first. C (a full charge let go) only where the tree has charge moves. */
inline TArray<FRow> All(const UVTGComboTree& Tree, int32 MaxLength = 5)
{
    TArray<FRow> Rows;
    TArray<FString> Frontier{FString()};
    for (int32 Length = 1; Length <= MaxLength; ++Length)
    {
        TArray<FString> Next;
        for (const FString& Prefix : Frontier)
            for (const TCHAR* Key : {TEXT("L"), TEXT("R"), TEXT("C")})
            {
                FRow Row = Describe(Tree, Prefix + Key);
                if (!Row.bLegal)
                    continue;
                Next.Add(Row.Inputs);
                Rows.Add(MoveTemp(Row));
            }
        Frontier = MoveTemp(Next);
    }
    return Rows;
}

/** A markdown table of Rows. */
inline FString Table(const TArray<FRow>& Rows)
{
    FString Out = TEXT("| 输入 | 逻辑动作 | 实际动画 | Override | 终段 | 可接 | 重复 |\n|---|---|---|---|---|---|---|\n");
    for (const FRow& Row : Rows)
        Out += FString::Printf(TEXT("| `%s` | %s | %s | %s | %s | %s | %s |\n"), *Row.Inputs, *Row.Logical, *Row.Played,
                               Row.bOverride ? TEXT("✅") : TEXT(""), Row.bFinisher ? TEXT("✅") : TEXT(""), *Row.AllowedNext,
                               Row.Lap > 1 ? *FString::Printf(TEXT("第 %d 圈 ×%.2f"), Row.Lap, Row.Scale) : TEXT(""));
    return Out;
}
} // namespace VTGComboList
