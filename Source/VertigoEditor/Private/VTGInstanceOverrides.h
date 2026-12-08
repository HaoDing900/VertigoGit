#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/Level.h"
#include "Engine/LevelStreaming.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "UObject/UnrealType.h"

/**
 * Instance overrides: a combat number set on an actor placed in a map that differs from what its
 * Blueprint says.
 *
 * The rule they break: combat numbers live in the Blueprint, so the value you see when you open
 * the Blueprint is the value the game runs. An override hides from that view - the Blueprint says
 * one number, the map quietly runs another - and keeps winning after the Blueprint changes, because the
 * map stores the old number as its own.
 *
 * The balance sheet lists them (section 6); the list should stay empty. To fix a row: set the value
 * in the Blueprint, then right-click the field on the placed copy and Reset to Default.
 */
namespace VTGInstanceOverrides
{
/** The combat maps. A new fight's map needs a line here - the balance sheet reads this same list. */
inline const TArray<FString>& Maps()
{
    static const TArray<FString> List{
        TEXT("/Game/ThirdPerson/Maps/L_SewerUnderApartment"),
        TEXT("/Game/ThirdPerson/Maps/CombatLab/CombatLab1"),
        TEXT("/Game/ThirdPerson/Maps/L_CombatTest"),
    };
    return List;
}

inline bool IsReferenceContent(const FString& Path)
{
    return Path.StartsWith(TEXT("/Game/AI/BossAIToolkit")) || Path.StartsWith(TEXT("/Game/Resource"));
}

/** Enemies by the project's naming convention, and Sa. Toolkit samples are not this game's actors. */
inline bool IsCombatClass(const UClass* Class)
{
    if (!Class || IsReferenceContent(Class->GetOutermost()->GetName()))
        return false;
    const FString Name = Class->GetName();
    for (const TCHAR* Prefix : {TEXT("BP_Enm"), TEXT("BP_Boss"), TEXT("BP_SeaMonster"), TEXT("BP_Enemy"), TEXT("BP_Player_Sa")})
        if (Name.StartsWith(Prefix))
            return true;
    return false;
}

/** The components whose knobs the two generated tables print: ours, and the toolkit's behaviour. */
inline bool IsCombatComponent(const UActorComponent* Component)
{
    const FString Name = Component ? Component->GetClass()->GetName() : FString();
    return Name.StartsWith(TEXT("VTG")) || Name.StartsWith(TEXT("BPC_Boss_Behavior"));
}

/**
 * A number someone tunes. Only what this game's own classes declare - Blueprint variables and VTG
 * component knobs - never the engine's own actor and component properties (transform, tags,
 * activation): those are placement, and legitimately differ per copy.
 */
inline bool IsTunable(const FProperty* Property)
{
    if (!Property->HasAnyPropertyFlags(CPF_Edit) ||
        Property->HasAnyPropertyFlags(CPF_Transient | CPF_EditConst | CPF_DisableEditOnInstance | CPF_Deprecated |
                                      CPF_InstancedReference | CPF_ContainsInstancedReference))
        return false;
    const UClass* Owner = Property->GetOwnerClass();
    return Owner && (Cast<UBlueprintGeneratedClass>(Owner) || Owner->GetName().StartsWith(TEXT("VTG")));
}

inline FString Export(const FProperty* Property, const UObject* Object)
{
    FString Text;
    Property->ExportTextItem_Direct(Text, Property->ContainerPtrToValuePtr<void>(Object), nullptr, nullptr, PPF_None);
    return Text;
}


/**
 * The component templates a Blueprint's instances actually derive from, inherited ones included.
 * For a component inherited from a parent Blueprint that the child overrides, this is the CHILD's
 * override - reading the parent's SCS template instead shows the parent's numbers, not this
 * Blueprint's. FindArchetype is the engine's own answer to "what does this instance come from".
 */
inline TArray<UActorComponent*> EffectiveTemplates(UClass* Class)
{
    TArray<UActorComponent*> Out;
    auto* Generated = Cast<UBlueprintGeneratedClass>(Class);
    if (!Generated)
        return Out;
    for (UClass* Step = Generated; Step; Step = Step->GetSuperClass())
        if (const auto* Owner = Cast<UBlueprintGeneratedClass>(Step))
            if (Owner->SimpleConstructionScript)
                for (const USCS_Node* Node : Owner->SimpleConstructionScript->GetAllNodes())
                {
                    if (!Node || !Node->ComponentTemplate)
                        continue;
                    UObject* Effective =
                        Generated->FindArchetype(Node->ComponentTemplate->GetClass(), Node->GetVariableName());
                    auto* Template = Cast<UActorComponent>(Effective);
                    Out.AddUnique(Template ? Template : Node->ComponentTemplate.Get());
                }
    return Out;
}

/** Every level of a map: the persistent one and its streamed sublevels. */
inline TArray<ULevel*> LevelsOf(const FString& MapPath)
{
    TArray<ULevel*> Levels;
    UWorld* World = LoadObject<UWorld>(nullptr, *MapPath);
    if (!World)
        return Levels;
    if (World->PersistentLevel)
        Levels.Add(World->PersistentLevel);
    for (ULevelStreaming* Streaming : World->GetStreamingLevels())
        if (Streaming)
            if (UWorld* Sub = Cast<UWorld>(Streaming->GetWorldAsset().LoadSynchronous()))
                if (Sub->PersistentLevel)
                    Levels.AddUnique(Sub->PersistentLevel);
    return Levels;
}

/** One placed copy. */
struct FSite
{
    FString Map;
    AActor* Actor = nullptr;
    UObject* Object = nullptr; // the actor itself, or one of its components
    FString Value;
    bool bOverrides = false;
};

/** One tunable property of one Blueprint, across every copy of it placed in the combat maps. */
struct FOverride
{
    UClass* Class = nullptr;   // the placed actor's class
    FName Component;           // NAME_None = the actor itself
    const FProperty* Property = nullptr;
    UObject* Archetype = nullptr;
    FString Default;           // what the Blueprint says now
    TArray<FSite> Sites;

    int32 Overriding() const
    {
        int32 Count = 0;
        for (const FSite& Site : Sites)
            Count += Site.bOverrides ? 1 : 0;
        return Count;
    }
    /** Every copy, overriding or not, holds the same value: then it is a class fact, not a per-copy one. */
    bool AllAgree() const
    {
        for (const FSite& Site : Sites)
            if (Site.Value != Sites[0].Value)
                return false;
        return true;
    }
    FString Why() const
    {
        return AllAgree() ? TEXT("每个实例都一样 → 写进蓝图，实例 Reset to Default")
                          : TEXT("各个实例不一样 → 先决定该不该一样");
    }
};

/**
 * Every tunable property on every combat actor placed in the combat maps that at least one copy
 * overrides. Copies that do NOT override are recorded too: a value only some copies carry is not a
 * class fact, and promoting it would change the copies that never had it.
 */
inline TArray<FOverride> Collect()
{
    TArray<FOverride> Out;
    TMap<FString, int32> Index;
    for (const FString& MapPath : Maps())
    {
        const FString Map = FPaths::GetBaseFilename(MapPath);
        for (const ULevel* Level : LevelsOf(MapPath))
            for (AActor* Actor : Level->Actors)
            {
                if (!Actor || !IsCombatClass(Actor->GetClass()))
                    continue;
                TArray<TPair<UObject*, FName>> Objects{{Actor, NAME_None}};
                for (UActorComponent* Component : Actor->GetComponents())
                    if (IsCombatComponent(Component))
                        Objects.Add({Component, Component->GetFName()});
                for (const TPair<UObject*, FName>& Each : Objects)
                {
                    UObject* Object = Each.Key;
                    UObject* Archetype = Object->GetArchetype();
                    if (!Archetype)
                        continue;
                    for (TFieldIterator<FProperty> It(Object->GetClass()); It; ++It)
                    {
                        // On the actor itself only numbers count: a name or a stage there says where this
                        // copy sits in the level (which stage wakes it), not how hard it hits.
                        if (!IsTunable(*It) || (Each.Value.IsNone() && !It->IsA<FNumericProperty>()))
                            continue;
                        const FString Key = FString::Printf(TEXT("%s|%s|%s"), *Actor->GetClass()->GetPathName(),
                                                            *Each.Value.ToString(), *It->GetName());
                        int32* Found = Index.Find(Key);
                        if (!Found)
                        {
                            FOverride& New = Out.AddDefaulted_GetRef();
                            New.Class = Actor->GetClass();
                            New.Component = Each.Value;
                            New.Property = *It;
                            New.Archetype = Archetype;
                            New.Default = Export(*It, Archetype);
                            Found = &Index.Add(Key, Out.Num() - 1);
                        }
                        FSite& Site = Out[*Found].Sites.AddDefaulted_GetRef();
                        Site.Map = Map;
                        Site.Actor = Actor;
                        Site.Object = Object;
                        Site.Value = Export(*It, Object);
                        Site.bOverrides = !It->Identical_InContainer(Object, Archetype, 0, PPF_None);
                    }
                }
            }
    }
    Out.RemoveAll([](const FOverride& Each) { return Each.Overriding() == 0; });
    Out.Sort([](const FOverride& A, const FOverride& B)
             {
                 if (A.Class != B.Class)
                     return A.Class->GetName() < B.Class->GetName();
                 if (A.Component != B.Component)
                     return A.Component.LexicalLess(B.Component);
                 return A.Property->GetName() < B.Property->GetName();
             });
    return Out;
}

/** "BP_SeaMonster_Egg" from "BP_SeaMonster_Egg_C". */
inline FString ClassLabel(const UClass* Class)
{
    FString Name = Class ? Class->GetName() : FString();
    Name.RemoveFromEnd(TEXT("_C"));
    return Name;
}

/** Long struct/array values make a table unreadable; the start is enough to recognise one. */
inline FString Short(FString Text, int32 Max = 60)
{
    Text.ReplaceInline(TEXT("|"), TEXT("\\|"));
    Text.ReplaceInline(TEXT("\n"), TEXT(" "));
    return Text.Len() > Max ? Text.Left(Max) + TEXT("…") : Text;
}

/** The balance sheet's section: what the maps override. Empty is the healthy state. */
inline FString Table(const TArray<FOverride>& Overrides)
{
    if (Overrides.IsEmpty())
        return TEXT("**没有。** 地图里每个战斗角色的数都和它的蓝图一致：打开蓝图看到的就是游戏里跑的。\n");
    FString Out = TEXT("| 蓝图 | 组件 | 属性 | 蓝图里 | 地图里 | 几个实例覆盖了 | 结论 |\n|---|---|---|---|---|---|---|\n");
    for (const FOverride& Each : Overrides)
    {
        FString Seen;
        for (const FSite& Site : Each.Sites)
            if (Site.bOverrides && !Seen.Contains(Site.Value))
                Seen += (Seen.IsEmpty() ? TEXT("") : TEXT(" / ")) + FString::Printf(TEXT("`%s`"), *Short(Site.Value));
        Out += FString::Printf(TEXT("| `%s` | %s | `%s` | `%s` | %s | %d / %d | %s |\n"), *ClassLabel(Each.Class),
                               Each.Component.IsNone() ? TEXT("（角色本身）") : *FString::Printf(TEXT("`%s`"), *Each.Component.ToString()),
                               *Each.Property->GetAuthoredName(), *Short(Each.Default), *Seen, Each.Overriding(),
                               Each.Sites.Num(), *Each.Why());
    }
    return Out;
}
} // namespace VTGInstanceOverrides
